// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_TARGETCONTEXT_HPP
#define LOONGLINT_TARGETCONTEXT_HPP

#include "llvm/MC/MCInstrAnalysis.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"

namespace loonglint {

struct TargetContext {
    const llvm::MCInstrInfo &MII;
    const llvm::MCRegisterInfo &MRI;
    const llvm::MCInstrAnalysis &MIA;
};

} // namespace loonglint

#endif
