// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_RISCV_RISCVIMMSEMA_HPP
#define LOONGLINT_RISCV_RISCVIMMSEMA_HPP

#include "loonglint/ImmEngine/ImmSema.hpp"
#include "loonglint/RISCV/RISCVSpec.hpp"
#include "loonglint/TargetContext.hpp"

#include <optional>

namespace loonglint::RISCV {

class RISCVImmSema final : public ImmSema {
  public:
    RISCVImmSema(const RISCVSpec &Spec, const TargetContext &Ctx);
    std::optional<llvm::KnownBits> getIntrinsicValue(llvm::MCRegister Reg) const override;
    void getWrittenRegisters(const llvm::MCInst &Inst,
                             llvm::SmallVectorImpl<llvm::MCRegister> &Out) const override;
    llvm::KnownBits computeKnownBits(const llvm::MCInst &Inst, llvm::MCRegister WrittenReg,
                                     const ImmEngine::KnownBitsProvider &KBP) const override;
    bool readsRegister(const llvm::MCInst &Inst, llvm::MCRegister Reg) const override;
};

} // namespace loonglint::RISCV

#endif
