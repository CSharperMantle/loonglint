// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_IMMENGINE_IMMSEMA_HPP
#define LOONGLINT_IMMENGINE_IMMSEMA_HPP

#include "loonglint/ImmEngine/ImmEngine.hpp"

#include "llvm/ADT/SmallVector.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCRegister.h"
#include "llvm/Support/KnownBits.h"

#include <optional>

namespace loonglint {

class ImmSema {
  public:
    virtual ~ImmSema();

    virtual std::optional<llvm::KnownBits> getIntrinsicValue(llvm::MCRegister Reg) const = 0;
    virtual void getWrittenRegisters(const llvm::MCInst &Inst,
                                     llvm::SmallVectorImpl<llvm::MCRegister> &Out) const = 0;
    virtual llvm::KnownBits computeKnownBits(const llvm::MCInst &Inst, llvm::MCRegister WrittenReg,
                                             const ImmEngine::KnownBitsProvider &KBP) const = 0;
    virtual bool readsRegister(const llvm::MCInst &Inst, llvm::MCRegister Reg) const = 0;
};

} // namespace loonglint

#endif
