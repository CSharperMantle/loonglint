// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_LOONGARCH_LOONGARCHIMMSEMA_HPP
#define LOONGLINT_LOONGARCH_LOONGARCHIMMSEMA_HPP

#include "loonglint/ImmEngine/ImmSema.hpp"
#include "loonglint/LoongArch/LoongArchSpec.hpp"
#include "loonglint/TargetContext.hpp"

#include "llvm/MC/MCInstrInfo.h"

#include <optional>

namespace loonglint::LoongArch {

class LoongArchImmSema final : public ImmSema {
  public:
    LoongArchImmSema(const LoongArchSpec &Spec, const TargetContext &Ctx);
    std::optional<llvm::KnownBits> getIntrinsicValue(llvm::MCRegister Reg) const override;
    void getWrittenRegisters(const llvm::MCInst &Inst,
                             llvm::SmallVectorImpl<llvm::MCRegister> &Out) const override;
    llvm::KnownBits computeKnownBits(const llvm::MCInst &Inst, llvm::MCRegister WrittenReg,
                                     const ImmEngine::KnownBitsProvider &KBP) const override;
    bool readsRegister(const llvm::MCInst &Inst, llvm::MCRegister Reg) const override;

  private:
    bool Is64;
    const llvm::MCInstrInfo &MII;

    unsigned getGRLen() const;
    llvm::KnownBits toW(const llvm::KnownBits &KB) const;
    llvm::KnownBits fromW(const llvm::KnownBits &KB) const;
    llvm::KnownBits fromWU(const llvm::KnownBits &KB) const;
    template <bool Signed>
    bool isDivWPredictable(const llvm::KnownBits &Num, const llvm::KnownBits &Den) const;
};

} // namespace loonglint::LoongArch

#endif
