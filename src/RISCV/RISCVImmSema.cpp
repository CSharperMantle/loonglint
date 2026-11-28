// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/RISCV/RISCVImmSema.hpp"

#include "MCTargetDesc/RISCVMCTargetDesc.h"

#include "llvm/ADT/APInt.h"
#include "llvm/Support/KnownBits.h"

#include <optional>

using namespace llvm;

namespace loonglint::RISCV {

namespace RISCV = ::llvm::RISCV;

RISCVImmSema::RISCVImmSema(const RISCVSpec &, const llvm::MCInstrInfo &) {}

std::optional<KnownBits> RISCVImmSema::getIntrinsicValue(MCRegister Reg) const {
    if (Reg == RISCV::X0)
        return KnownBits::makeConstant(APInt(64, 0));
    return std::nullopt;
}

void RISCVImmSema::getWrittenRegisters(const MCInst &Inst, SmallVectorImpl<MCRegister> &Out) const {
    // TODO: Implementation
    Out.clear();
}

KnownBits RISCVImmSema::computeKnownBits(const MCInst &Inst, MCRegister WrittenReg,
                                         const ImmEngine::KnownBitsProvider &KBP) const {
    // TODO: Implementation
    return KnownBits();
}

} // namespace loonglint::RISCV
