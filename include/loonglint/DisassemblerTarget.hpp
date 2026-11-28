// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_DISASSEMBLERTARGET_HPP
#define LOONGLINT_DISASSEMBLERTARGET_HPP

#include "loonglint/ImmEngine/ImmEngine.hpp"
#include "loonglint/ImmEngine/ImmSema.hpp"
#include "loonglint/TargetContext.hpp"

#include "llvm/ADT/ArrayRef.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDisassembler/MCDisassembler.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstPrinter.h"
#include "llvm/MC/MCInstrAnalysis.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/raw_ostream.h"

#include <cstdint>
#include <memory>
#include <optional>

namespace loonglint {

class ArchSpec;

// (Instruction, Size)
using DecodedInstruction = std::tuple<llvm::MCInst, unsigned>;

struct Instruction {
    uint64_t Address;
    unsigned Size;
    llvm::MCInst Inst;
};

class DisassemblerTarget {
  public:
    static llvm::Expected<DisassemblerTarget> create(const ArchSpec &AS);

    unsigned getCellSize() const;
    unsigned getInstSize(const llvm::MCInst &MI) const;

    TargetContext getContext() const;

    void setABIVersion(unsigned Version);
    void setUseColor(bool UseColor);

    void printInst(const llvm::MCInst &MI, uint64_t Address, llvm::raw_ostream &Output) const;

  private:
    friend class ScannedRegion;
    friend class RuleManager;
    friend class Rule;
    friend class ImmEngine;

    explicit DisassemblerTarget(const ArchSpec &AS) : AS(AS) {}

    std::optional<DecodedInstruction> decodeInst(llvm::ArrayRef<uint8_t> Bytes,
                                                 uint64_t Address) const;

    const ArchSpec &AS;
    std::unique_ptr<llvm::MCRegisterInfo> MRI;
    std::unique_ptr<llvm::MCInstrInfo> MII;
    std::unique_ptr<llvm::MCAsmInfo> MAI;
    std::unique_ptr<llvm::MCSubtargetInfo> MSTI;
    std::unique_ptr<llvm::MCContext> Ctx;
    std::unique_ptr<llvm::MCInstrAnalysis> MIA;
    std::unique_ptr<llvm::MCInstPrinter> InstPrinter;
    std::unique_ptr<llvm::MCDisassembler> Disasm;
    std::unique_ptr<ImmSema> IS;
};

} // namespace loonglint

#endif
