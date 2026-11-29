// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_DISASSEMBLERTARGET_HPP
#define LOONGLINT_DISASSEMBLERTARGET_HPP

#include "loonglint/ImmEngine/ImmSema.hpp"
#include "loonglint/TargetContext.hpp"

#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCTargetOptions.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Error.h"

#include <cstdint>
#include <memory>
#include <tuple>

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

    TargetContext getContext() const;
    const ArchSpec &getArchSpec() const;
    const llvm::Target &getTarget() const;
    ImmSema &getImmSema() const;

    unsigned getCellSize() const;
    unsigned getInstSize(const llvm::MCInst &MI) const;

  private:
    DisassemblerTarget(const ArchSpec &AS, const llvm::Target &TheTarget)
        : AS(AS), TheTarget(TheTarget) {}

    const ArchSpec &AS;
    const llvm::Target &TheTarget;
    std::unique_ptr<llvm::MCTargetOptions> MCTOpts;
    std::unique_ptr<llvm::MCRegisterInfo> MRI;
    std::unique_ptr<llvm::MCInstrInfo> MII;
    std::unique_ptr<llvm::MCAsmInfo> MAI;
    std::unique_ptr<llvm::MCSubtargetInfo> MSTI;
    std::unique_ptr<ImmSema> IS;
};

} // namespace loonglint

#endif
