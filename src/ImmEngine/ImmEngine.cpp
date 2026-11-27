// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/ImmEngine/ImmEngine.hpp"

#include "loonglint/DisassemblerTarget.hpp"
#include "loonglint/ImmEngine/ImmSema.hpp"
#include "loonglint/ScannedRegion.hpp"

#include <cassert>
#include <optional>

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

ImmEngine::State::State(const ImmSema &IS, unsigned Depth) : IS(IS), Depth(Depth), Rows(Depth + 1) {
    assert(Depth != 0);
}

unsigned ImmEngine::State::getFrontier() const {
    return Frontier;
}

void ImmEngine::State::step() {
    Frontier = Frontier + 1;
}

void ImmEngine::State::commit() {
    Rows[(Frontier + 1) % (Depth + 1)] = Rows[Frontier % (Depth + 1)];
}

void ImmEngine::State::reset() {
    Rows[Frontier % (Depth + 1)].clear();
}

void ImmEngine::State::transition(const MCInst &Inst) {
    auto &FrontierRow = Rows[Frontier % (Depth + 1)];

    // It's very rare for one instruction to write 4+ registers!
    SmallVector<MCRegister, 4> Defs;
    IS.getWrittenRegisters(Inst, Defs);

    SmallVector<std::pair<MCRegister, KnownBits>, 4> Updates;
    for (const auto Rd : Defs) {
        if (IS.getIntrinsicValue(Rd)) {
            continue;
        }
        Updates.emplace_back(Rd, IS.computeKnownBits(Inst, Rd, KnownBitsProvider(FrontierRow, IS)));
    }
    for (auto &[Rd, V] : Updates) {
        if (V.isUnknown()) {
            FrontierRow.erase(Rd);
        } else {
            FrontierRow[Rd] = std::move(V);
        }
    }
}

KnownBits ImmEngine::State::valueAt(MCRegister Reg, unsigned Cell) const {
    assert((Frontier <= Cell + Depth && Cell < Frontier) && "Query outside the retained band");
    if (const auto Intrinsic = IS.getIntrinsicValue(Reg))
        return *Intrinsic;
    return Rows[Cell % (Depth + 1)].lookup(Reg);
}

// ImmEngine

ImmEngine::ImmEngine(const ScannedRegion &Region, const ImmSema &IS, unsigned Depth)
    : Region(Region), State(IS, Depth) {}

void ImmEngine::advanceTo(unsigned Cell) const {
    const DisassemblerTarget &DT = Region.DT;
    const unsigned CellSize = DT.getCellSize();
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
        const uint64_t InstAddress = Region.Address + Offset;
        const auto Decoded = DT.decodeInst(Region.Bytes.slice(Offset), InstAddress);
        assert(Decoded && "Start cells recorded by ScannedRegion should decode");
        State.transition(std::get<0>(*Decoded));
        State.commit();
        State.step();
    }
}

KnownBits ImmEngine::queryAfter(MCRegister Reg, uint64_t Address) const {
    const unsigned CellSize = Region.DT.getCellSize();
    assert(Address >= Region.Address && (Address - Region.Address) % CellSize == 0 &&
           "Query address is misaligned or outside the region");
    const uint64_t Offset = Address - Region.Address;
    assert(Offset / CellSize < Region.CellCount && "Query address is past the region end");
    const unsigned CellIndex = static_cast<unsigned>(Offset / CellSize);
    advanceTo(CellIndex);
    return State.valueAt(Reg, CellIndex);
}

} // namespace loonglint
