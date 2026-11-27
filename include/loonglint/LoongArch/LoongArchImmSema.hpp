// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_LOONGARCH_LOONGARCHIMMSEMA_HPP
#define LOONGLINT_LOONGARCH_LOONGARCHIMMSEMA_HPP

#include "loonglint/ImmEngine/ImmSema.hpp"

#include <optional>

namespace loonglint::LoongArch {

class LoongArchImmSema final : public ImmSema {
  public:
    std::optional<llvm::KnownBits> getIntrinsicValue(llvm::MCRegister Reg) const override;
    void getWrittenRegisters(const llvm::MCInst &Inst,
                             llvm::SmallVectorImpl<llvm::MCRegister> &Out) const override;
    llvm::KnownBits computeKnownBits(const llvm::MCInst &Inst, llvm::MCRegister WrittenReg,
                                     const ImmEngine::KnownBitsProvider &KBP) const override;
};

} // namespace loonglint::LoongArch

#endif
