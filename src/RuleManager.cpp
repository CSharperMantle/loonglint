// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/RuleManager.hpp"

#include "loonglint/ArchSpec.hpp"
#include "loonglint/Decoder.hpp"
#include "loonglint/DisassemblerTarget.hpp"
#include "loonglint/ImmEngine/ImmEngine.hpp"

#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Debug.h"

#include <algorithm>
#include <cassert>
#include <utility>

#ifdef DEBUG_TYPE
#undef DEBUG_TYPE
#endif
#define DEBUG_TYPE "rule-manager"

using namespace llvm;

namespace loonglint {

RuleManager::RuleManager(const DisassemblerTarget &DT, const RuleFilter &Filter)
    : DT(DT), Filter(Filter) {
    for (std::unique_ptr<Rule> &R : DT.getArchSpec().createRules())
        registerRule(std::move(R));
}

unsigned RuleManager::getMaxInstCount() const {
    return accumulate(getRules(), 0U, [](unsigned Acc, const Rule &R) {
        return std::max(Acc, R.getInstructionCount());
    });
}

uint64_t RuleManager::runWindow(ArrayRef<Instruction> Window, FindingHandler HandleFinding,
                                const ImmEngine &IE, const Decoder &Dec) const {
    const Rule::Context Ctx(DT.getContext(), Dec.getMIA(), IE);
    uint64_t FindingCount = 0;
    for (const auto &R : getRules()) {
        const unsigned InstructionCount = R.getInstructionCount();
        if (InstructionCount > Window.size() || !R.shouldRun(Ctx))
            continue;

        const ArrayRef<Instruction> Instructions(Window.data(), InstructionCount);
        if (std::optional<Rule::Match> Match = R.match(Instructions, Ctx)) {
            assert(is_sorted(Match->SeeAlso) && "SeeAlso must be ascending");
            assert(std::adjacent_find(Match->SeeAlso.begin(), Match->SeeAlso.end()) ==
                       Match->SeeAlso.end() &&
                   "SeeAlso must be unique");
            assert(
                (Match->SeeAlso.empty() || Match->SeeAlso.back() < Instructions.front().Address) &&
                "SeeAlso must strictly precede the window");
            HandleFinding({R, Instructions, *Match});
            ++FindingCount;
        }
    }
    return FindingCount;
}

void RuleManager::registerRule(std::unique_ptr<Rule> NewRule) {
    LLVM_DEBUG({
        assert(NewRule && "cannot register a null rule");
        const StringRef ID = NewRule->getID();
        assert(!ID.empty() && "cannot register a rule without an ID");
        assert(NewRule->getInstructionCount() != 0 && "rule has zero instruction count");

        for (const auto &ExistingRule : getRules())
            assert(ExistingRule.getID() != ID && "duplicate rule ID");
    });

    if (Filter.excludes(NewRule->getID()))
        return;

    Rules.emplace_back(std::move(NewRule));
}

} // namespace loonglint
