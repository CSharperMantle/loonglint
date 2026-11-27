// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/LoongArch/LoongArchImmSema.hpp"

#include "MCTargetDesc/LoongArchMCTargetDesc.h"

#include "llvm/ADT/APInt.h"
#include "llvm/Support/KnownBits.h"

#include <optional>

using namespace llvm;

namespace loonglint::LoongArch {

namespace LoongArch = ::llvm::LoongArch;

std::optional<KnownBits> LoongArchImmSema::getIntrinsicValue(MCRegister Reg) const {
    if (Reg == LoongArch::R0)
        return KnownBits::makeConstant(APInt(64, 0));
    return std::nullopt;
}

void LoongArchImmSema::getWrittenRegisters(const MCInst &Inst,
                                           SmallVectorImpl<MCRegister> &Out) const {
    // TODO: Implementation
    Out.clear();
}

KnownBits LoongArchImmSema::computeKnownBits(const MCInst &Inst, MCRegister WrittenReg,
                                             const ImmEngine::KnownBitsProvider &KBP) const {
    // TODO: Implementation
    return KnownBits();
}

} // namespace loonglint::LoongArch
