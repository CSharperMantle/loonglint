// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/ImmEngine/ImmEngine.hpp"

#include "loonglint/ImmEngine/ImmSema.hpp"
#include "loonglint/ScannedRegion.hpp"
#include "loonglint/TargetDescription.hpp"

#include "llvm/ADT/STLExtras.h"

#include <cassert>

using namespace llvm;

namespace loonglint {

// ImmEngine::KnownBitsProvider

ImmEngine::KnownBitsProvider::KnownBitsProvider(const SmallDenseMap<MCRegister, KnownBits> &Row,
                                                const ImmSema &IS)
    : Row(Row), IS(IS) {}

KnownBits ImmEngine::KnownBitsProvider::get(MCRegister Reg) const {
    if (const auto Intrinsic = IS.getIntrinsicValue(Reg))
        return *Intrinsic;
    return Row.lookup(Reg);
}

// ImmEngine::State

ImmEngine::State::State(const ImmSema &IS, unsigned Depth)
    : IS(IS), Depth(Depth), Rows(Depth + 1), Provenances(Depth + 1) {
    assert(Depth != 0);
}

unsigned ImmEngine::State::getFrontier() const {
    return Frontier;
}

void ImmEngine::State::step() {
    ++Frontier;
}

void ImmEngine::State::commit() {
    Rows[(Frontier + 1) % (Depth + 1)] = Rows[Frontier % (Depth + 1)];
    Provenances[(Frontier + 1) % (Depth + 1)] = Provenances[Frontier % (Depth + 1)];
}

void ImmEngine::State::reset() {
    Rows[Frontier % (Depth + 1)].clear();
    Provenances[Frontier % (Depth + 1)].clear();
}

void ImmEngine::State::transition(const MCInst &Inst) {
    auto &FrontierRow = Rows[Frontier % (Depth + 1)];
    auto &FrontierProvenance = Provenances[Frontier % (Depth + 1)];

    // It's very rare for one instruction to write 4+ registers!
    SmallVector<MCRegister, 4> Written;
    IS.getWrittenRegisters(Inst, Written);

    SmallVector<unsigned, 0> ReadProvs;
    for (const auto &[R, I] : FrontierProvenance) {
        if (IS.readsRegister(Inst, R) && !is_contained(ReadProvs, I)) {
            ReadProvs.emplace_back(I);
        }
    }

    SmallVector<std::pair<MCRegister, KnownBits>, 4> Updates;
    Updates.reserve(Written.size());
    for (const auto Rd : Written) {
        if (IS.getIntrinsicValue(Rd)) {
            continue;
        }
        Updates.emplace_back(Rd, IS.computeKnownBits(Inst, Rd, KnownBitsProvider(FrontierRow, IS)));
    }
    for (auto &[Rd, V] : Updates) {
        if (V.isUnknown()) {
            FrontierRow.erase(Rd);
            FrontierProvenance.erase(Rd);
        } else {
            FrontierRow[Rd] = std::move(V);
            Defs.emplace_back(Frontier, ReadProvs);
            FrontierProvenance.insert_or_assign(Rd, Defs.size() - 1);
        }
    }
}

KnownBits ImmEngine::State::valueAt(MCRegister Reg, unsigned Cell) const {
    assert((Frontier <= Cell + Depth && Cell < Frontier) && "Query outside the retained band");
    if (const auto Intrinsic = IS.getIntrinsicValue(Reg))
        return *Intrinsic;
    return Rows[Cell % (Depth + 1)].lookup(Reg);
}

void ImmEngine::State::provenanceAt(MCRegister Reg, unsigned Cell, uint64_t BaseAddress,
                                    unsigned CellSize, SmallVectorImpl<uint64_t> &Out) const {
    assert((Frontier <= Cell + Depth && Cell < Frontier) && "Query outside the retained band");
    Out.clear();
    if (IS.getIntrinsicValue(Reg))
        return;
    const auto &Row = Rows[Cell % (Depth + 1)];
    if (Row.find(Reg) == Row.end())
        return;
    const auto &Provs = Provenances[Cell % (Depth + 1)];
    const auto It = Provs.find(Reg);
    assert(It != Provs.end() && "Known value without provenance");

    // BFS the Def DAG.
    SmallVector<unsigned> Worklist;
    Worklist.emplace_back(It->second);
    while (!Worklist.empty()) {
        const unsigned I = Worklist.pop_back_val();
        Out.emplace_back(BaseAddress + static_cast<uint64_t>(Defs[I].Cell) * CellSize);
        for (const unsigned P : Defs[I].Prevs) {
            Worklist.emplace_back(P);
        }
    }
}

// ImmEngine

ImmEngine::ImmEngine(const ScannedRegion &Region, const ImmSema &IS, unsigned Depth)
    : Region(Region), IS(IS), State(IS, Depth) {}

void ImmEngine::advanceTo(unsigned Cell) const {
    const TargetDescription &TD = Region.TD;
    const unsigned CellSize = TD.getCellSize();
    while (State.getFrontier() <= Cell) {
        const unsigned F = State.getFrontier();
        if (Region.OpaqueWords.test(F)) {
            // Don't make states get across undecodable words.
            State.reset();
            State.commit();
            State.step();
            continue;
        }
        if (Region.Boundaries.test(F))
            // It's a new span, so kick off a new state.
            State.reset();
        if (!Region.Starts.test(F)) {
            // The current frontier is at the middle of an instruction. Preserve the state and move
            // on.
            State.commit();
            State.step();
            continue;
        }
        // Now we have F at the beginning of an actual instruction.
        const uint64_t Offset = static_cast<uint64_t>(F) * CellSize;
        const auto Decoded = Region.decodeAtOffset(Offset);
        assert(Decoded && "Start cells recorded by ScannedRegion should decode");
        State.transition(std::get<0>(*Decoded));
        State.commit();
        State.step();
    }
}

unsigned ImmEngine::cellIndexAt(uint64_t Address) const {
    const unsigned CellSize = Region.TD.getCellSize();
    assert(Address >= Region.Address && (Address - Region.Address) % CellSize == 0 &&
           "Query address is misaligned or outside the region");
    const uint64_t Offset = Address - Region.Address;
    assert(Offset / CellSize < Region.CellCount && "Query address is past the region end");
    return static_cast<unsigned>(Offset / CellSize);
}

KnownBits ImmEngine::query(MCRegister Reg, uint64_t Address) const {
    const unsigned Cell = cellIndexAt(Address);
    if (!Region.Boundaries.test(Cell)) {
        advanceTo(Cell - 1);
        return State.valueAt(Reg, Cell - 1);
    }
    if (const auto Intrinsic = IS.getIntrinsicValue(Reg))
        return *Intrinsic;
    return KnownBits();
}

void ImmEngine::queryProvenance(MCRegister Reg, uint64_t Address,
                                SmallVectorImpl<uint64_t> &Out) const {
    const unsigned Cell = cellIndexAt(Address);
    if (!Region.Boundaries.test(Cell)) {
        advanceTo(Cell - 1);
        State.provenanceAt(Reg, Cell - 1, Region.Address, Region.TD.getCellSize(), Out);
        return;
    }
    Out.clear();
}

} // namespace loonglint
