// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_RULE_HPP
#define LOONGLINT_RULE_HPP

#include "loonglint/DisassemblerTarget.hpp"
#include "loonglint/TargetContext.hpp"

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrAnalysis.h"

#include <optional>

namespace loonglint {

class ImmEngine;

class Rule {
  public:
    class Context : public TargetContext {
      public:
        const llvm::MCInstrAnalysis &MIA;
        const ImmEngine &IE;

        Context(const TargetContext &TC, const llvm::MCInstrAnalysis &MIA, const ImmEngine &IE)
            : TargetContext(TC), MIA(MIA), IE(IE) {}
    };

    struct Match {
        llvm::SmallVector<llvm::MCInst, 0> Replacement;
        // Addresses of "interesting" instructions to report alongside |Replacement|. Must be sorted
        // ascending, and must not intersect with |Replacement|.
        llvm::SmallVector<uint64_t, 0> SeeAlso;
    };

    virtual ~Rule();

    virtual llvm::StringRef getID() const = 0;
    virtual llvm::StringRef getDescription() const = 0;
    virtual unsigned getInstructionCount() const = 0;
    virtual bool shouldRun(const Context &) const {
        return true;
    }

    virtual std::optional<Match> match(llvm::ArrayRef<Instruction> Instructions,
                                       const Context &Ctx) const = 0;
};

} // namespace loonglint

#endif
