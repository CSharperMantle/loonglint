// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/ScannedRegion.hpp"

#include "loonglint/Decoder.hpp"
#include "loonglint/ImmEngine/ImmEngine.hpp"

#include "llvm/ADT/SmallVector.h"
#include "llvm/MC/MCInstrAnalysis.h"
#include "llvm/Support/Error.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

using namespace llvm;

namespace loonglint {

ScannedRegion::ScannedRegion(const TargetDescription &TD, const Decoder &Dec,
                             ArrayRef<uint8_t> Bytes, uint64_t Address, size_t CellCount,
                             uint64_t TrailingBytes)
    : TD(TD), Dec(Dec), Bytes(Bytes), Address(Address), CellCount(CellCount), Starts(CellCount),
      Boundaries(static_cast<unsigned>(CellCount + 1)), TrailingBytes(TrailingBytes) {
    Boundaries.set(0);
    Boundaries.set(static_cast<unsigned>(CellCount));
}

std::optional<DecodedInstruction> ScannedRegion::decodeAtOffset(uint64_t Offset) const {
    return Dec.decodeInst(Bytes.drop_front(Offset), Address + Offset);
}

Expected<ScannedRegion> ScannedRegion::create(const TargetDescription &TD, const Decoder &Dec,
                                              ArrayRef<uint8_t> Bytes, uint64_t Address) {
    if (Bytes.size() > std::numeric_limits<uint64_t>::max() - Address)
        return createStringError("decode address range overflows");

    const size_t FullSize = Bytes.size() - Bytes.size() % TD.getCellSize();
    const size_t CellCount = FullSize / TD.getCellSize();
    if (CellCount > static_cast<size_t>(std::numeric_limits<unsigned>::max() - 1U))
        return createStringError("region contains too many instruction words");

    ScannedRegion Region(TD, Dec, Bytes, Address, CellCount, Bytes.size() - FullSize);
    const uint64_t EndAddress = Address + FullSize;
    const TargetContext TC = TD.getContext();
    MCInstrAnalysis &MIA = Dec.getMIA();
    MIA.resetState();

    size_t Pos = 0;
    while (Pos + TD.getCellSize() <= FullSize) {
        const unsigned CellIndex = static_cast<unsigned>(Pos / TD.getCellSize());
        const uint64_t InstAddress = Address + Pos;
        auto Decoded = Region.decodeAtOffset(Pos);
        if (!Decoded) {
            Region.OpaqueWords.set(CellIndex);
            MIA.resetState();
            Pos += TD.getCellSize();
            continue;
        }
        const auto &[Inst, Size] = *Decoded;

        // The current instruction decodes well. Mark it as a start.
        Region.Starts.set(CellIndex);

        const bool IsBranch = MIA.isBranch(Inst);
        const bool IsCall = MIA.isCall(Inst);
        const bool IsTerminator = MIA.isTerminator(Inst);

        uint64_t TargetAddress = 0;
        if ((IsBranch || IsCall) && MIA.evaluateBranch(Inst, InstAddress, Size, TargetAddress) &&
            TargetAddress >= Address && TargetAddress < EndAddress) {
            const uint64_t TargetOffset = TargetAddress - Address;
            if (TargetOffset % TD.getCellSize() == 0)
                Region.Boundaries.set(static_cast<unsigned>(TargetOffset / TD.getCellSize()));
        }

        if (IsCall || IsTerminator)
            Region.Boundaries.set(CellIndex + 1);

        MIA.updateState(Inst, &TC.MSTI, InstAddress);
        Pos += Size;
    }

    MIA.resetState();
    return Region;
}

RegionSummary ScannedRegion::summarize() const {
    const uint64_t SkippedWords = OpaqueWords.count();
    return {CellCount - SkippedWords, SkippedWords, TrailingBytes,
            Address + CellCount * TD.getCellSize()};
}

void ScannedRegion::forEachGap(GapHandler HandleGap) const {
    const auto EmitGap = [&](unsigned BeginCell, unsigned EndCell) {
        HandleGap(Address + static_cast<uint64_t>(BeginCell) * TD.getCellSize(),
                  Address + static_cast<uint64_t>(EndCell) * TD.getCellSize());
    };

    std::optional<unsigned> GapBegin;
    unsigned GapEnd = 0;
    for (unsigned CellIndex : OpaqueWords) {
        if (!GapBegin) {
            GapBegin = CellIndex;
        } else if (CellIndex != GapEnd) {
            EmitGap(*GapBegin, GapEnd);
            GapBegin = CellIndex;
        }
        GapEnd = CellIndex + 1;
    }

    if (GapBegin)
        EmitGap(*GapBegin, GapEnd);
}

std::optional<DecodedInstruction> ScannedRegion::decodeAt(uint64_t InstAddress) const {
    if (InstAddress < Address)
        return std::nullopt;
    const uint64_t Offset = InstAddress - Address;
    if (Offset >= Bytes.size() || Offset % TD.getCellSize() != 0)
        return std::nullopt;
    const unsigned CellIndex = static_cast<unsigned>(Offset / TD.getCellSize());
    if (!Starts.test(CellIndex))
        return std::nullopt;
    return decodeAtOffset(Offset);
}

Expected<uint64_t> ScannedRegion::runRules(const RuleManager &Manager,
                                           FindingHandler HandleFinding) const {
    const unsigned MaxInstCount = Manager.getMaxInstCount();
    if (MaxInstCount == 0)
        return 0;

    const TargetContext TC = TD.getContext();
    const unsigned MaxCellsPerInst = TC.MAI.getMaxInstLength(&TC.MSTI) / TD.getCellSize();
    const ImmEngine IE(*this, TD.getImmSema(), Manager.getMaxInstCount() * MaxCellsPerInst);

    SmallVector<Instruction> Window;
    Window.reserve(MaxInstCount);

    uint64_t FindingCount = 0;
    size_t NextCell = 0;
    for (size_t StartCell = 0; StartCell < CellCount; ++StartCell) {
        if (OpaqueWords.test(static_cast<unsigned>(StartCell))) {
            Window.clear();
            NextCell = StartCell + 1;
            continue;
        }
        if (!Starts.test(static_cast<unsigned>(StartCell)))
            // |StartCell| is not a start of an instruction. Skip this cell.
            continue;

        while (Window.size() < MaxInstCount && NextCell < CellCount) {
            const unsigned NextCellBit = static_cast<unsigned>(NextCell);
            if (OpaqueWords.test(NextCellBit) || (!Window.empty() && Boundaries.test(NextCellBit)))
                break;
            if (!Starts.test(NextCellBit)) {
                // The current instruction has not finished yet.
                ++NextCell;
                continue;
            }

            const size_t Offset = NextCell * TD.getCellSize();
            const uint64_t InstructionAddress = Address + Offset;
            auto Decoded = decodeAtOffset(Offset);
            if (!Decoded)
                return createStringError("instruction at 0x%llx became undecodable",
                                         static_cast<unsigned long long>(InstructionAddress));

            auto &[Inst, Size] = *Decoded;
            Window.emplace_back(InstructionAddress, Size, std::move(Inst));
            ++NextCell;
        }

        assert(!Window.empty() &&
               Window.front().Address == Address + StartCell * TD.getCellSize() &&
               "bounded instruction window lost synchronization");

        FindingCount += Manager.runWindow(Window, HandleFinding, IE, Dec);

        Window.erase(Window.begin());
    }

    return FindingCount;
}

} // namespace loonglint
