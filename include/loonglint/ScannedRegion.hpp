// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_SCANNEDREGION_HPP
#define LOONGLINT_SCANNEDREGION_HPP

#include "loonglint/DisassemblerTarget.hpp"
#include "loonglint/ImmEngine/ImmEngine.hpp"
#include "loonglint/RuleManager.hpp"

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SparseBitVector.h"
#include "llvm/Support/Error.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace loonglint {

class Decoder;

using GapHandler = llvm::function_ref<void(uint64_t Begin, uint64_t End)>;

struct RegionSummary {
    uint64_t DecodedInstructions;
    uint64_t SkippedWords;
    uint64_t TrailingBytes;
    uint64_t TrailingAddress;
};

class ScannedRegion {
  public:
    static llvm::Expected<ScannedRegion> create(const DisassemblerTarget &DT, const Decoder &Dec,
                                                llvm::ArrayRef<uint8_t> Bytes, uint64_t Address);

    llvm::Expected<uint64_t> runRules(const RuleManager &Manager,
                                      FindingHandler HandleFinding) const;

    RegionSummary summarize() const;
    void forEachGap(GapHandler HandleGap) const;
    std::optional<DecodedInstruction> decodeAt(uint64_t Address) const;

  private:
    friend class ImmEngine;

    ScannedRegion(const DisassemblerTarget &DT, const Decoder &Dec, llvm::ArrayRef<uint8_t> Bytes,
                  uint64_t Address, size_t CellCount, uint64_t TrailingBytes);

    std::optional<DecodedInstruction> decodeAtOffset(uint64_t Offset) const;

    const DisassemblerTarget &DT;
    const Decoder &Dec;
    llvm::ArrayRef<uint8_t> Bytes;
    uint64_t Address;
    size_t CellCount;
    // Set the corresponding bit to 1 to indicate that an instruction starts at this cell. Indexed
    // by cell.
    llvm::BitVector Starts;
    // Set the corresponding bit to 1 to indicate an opaque cell whose decoding failed. Indexed by
    // cell.
    llvm::SparseBitVector<> OpaqueWords;
    // Set the corresponding bit to 1 to indicate a sequence boundary before a cell. Indexed by
    // cell, with the final bit denoting the region end.
    llvm::BitVector Boundaries;
    uint64_t TrailingBytes;
};

} // namespace loonglint

#endif
