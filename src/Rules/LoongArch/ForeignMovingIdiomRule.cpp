// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/Rules/LoongArch/ForeignMovingIdiomRule.hpp"

#include "loonglint/MCInstMatcher.hpp"

#include "MCTargetDesc/LoongArchMCTargetDesc.h"

#include "llvm/MC/MCInstBuilder.h"
#include "llvm/MC/MCRegister.h"

#include <cassert>
#include <optional>

using namespace llvm;

namespace loonglint::LoongArch {

namespace LoongArch = ::llvm::LoongArch;

StringRef ForeignMovingIdiomRule::getID() const {
    return "loongarch:integer/foreign-moving-idiom";
}

StringRef ForeignMovingIdiomRule::getDescription() const {
    return "replace foreign move idiom with 'move rd, rj'";
}

unsigned ForeignMovingIdiomRule::getInstructionCount() const {
    return 1;
}

ForeignMovingIdiomRule::ForeignMovingIdiomRule(const LoongArchSpec &LoongAS) : LoongAS(LoongAS) {}

static std::optional<MCRegister> matchMoveSrc(const MCInst &Inst, bool Is64) {
    using namespace LowLevelInstMatcherDSL;

    const auto filtered = // NOLINT(readability-identifier-naming)
        [](MCRegister Dst, MCRegister Src) -> std::optional<MCRegister> {
        if (Dst == LoongArch::R0 || Dst == Src)
            // Do not report foreign NOPs.
            return std::nullopt;
        if (Src == LoongArch::R0)
            // Don't report foreign zeroing idioms.
            return std::nullopt;
        return Src;
    };

    Reg RdReg, RjReg, RkReg;

    switch (Inst.getOpcode()) {
    case LoongArch::ORI:
    case LoongArch::XORI:
    case LoongArch::ADDI_D:
    case LoongArch::SLLI_D:
    case LoongArch::SRLI_D:
    case LoongArch::SRAI_D:
    case LoongArch::ROTRI_D:
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RjReg, Imm(0)))
            return std::nullopt;
        return filtered(RdReg.get(), RjReg.get());
    case LoongArch::ADDI_W:
    case LoongArch::SLLI_W:
    case LoongArch::SRLI_W:
    case LoongArch::SRAI_W:
    case LoongArch::ROTRI_W:
        if (Is64)
            return std::nullopt;
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RjReg, Imm(0)))
            return std::nullopt;
        return filtered(RdReg.get(), RjReg.get());
    case LoongArch::ADD_D:
    case LoongArch::SUB_D:
    case LoongArch::SLL_D:
    case LoongArch::SRL_D:
    case LoongArch::SRA_D:
    case LoongArch::ROTR_D:
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RjReg, Reg(LoongArch::R0)))
            return std::nullopt;
        return filtered(RdReg.get(), RjReg.get());
    case LoongArch::ADD_W:
    case LoongArch::SUB_W:
    case LoongArch::SLL_W:
    case LoongArch::SRL_W:
    case LoongArch::SRA_W:
    case LoongArch::ROTR_W:
        if (Is64)
            return std::nullopt;
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RjReg, Reg(LoongArch::R0)))
            return std::nullopt;
        return filtered(RdReg.get(), RjReg.get());
    case LoongArch::BSTRINS_D:
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RdReg, RjReg, Imm(63), Imm(0)))
            return std::nullopt;
        return filtered(RdReg.get(), RjReg.get());
    case LoongArch::BSTRPICK_D:
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RjReg, Imm(63), Imm(0)))
            return std::nullopt;
        return filtered(RdReg.get(), RjReg.get());
    case LoongArch::BSTRINS_W:
        if (Is64)
            return std::nullopt;
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RdReg, RjReg, Imm(31), Imm(0)))
            return std::nullopt;
        return filtered(RdReg.get(), RjReg.get());
    case LoongArch::BSTRPICK_W:
        if (Is64)
            return std::nullopt;
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RjReg, Imm(31), Imm(0)))
            return std::nullopt;
        return filtered(RdReg.get(), RjReg.get());
    case LoongArch::BYTEPICK_D:
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RjReg, RkReg, Imm(0)))
            return std::nullopt;
        return filtered(RdReg.get(), RkReg.get());
    case LoongArch::BYTEPICK_W:
        if (Is64)
            return std::nullopt;
        if (!matchInst(Inst, Inst.getOpcode(), RdReg, RjReg, RkReg, Imm(0)))
            return std::nullopt;
        return filtered(RdReg.get(), RkReg.get());
    default:
        return std::nullopt;
    }
}

std::optional<Rule::Match> ForeignMovingIdiomRule::match(ArrayRef<Instruction> Instructions,
                                                         const Context &) const {
    assert(Instructions.size() == 1 && "integer/foreign-moving-idiom requires one instruction");

    const MCInst &I = Instructions.front().Inst;
    const std::optional<MCRegister> Src = matchMoveSrc(I, LoongAS.is64());
    if (!Src)
        return std::nullopt;

    Rule::Match Result;
    Result.Replacement.emplace_back(MCInstBuilder(LoongArch::OR)
                                        .addReg(I.getOperand(0).getReg())
                                        .addReg(*Src)
                                        .addReg(LoongArch::R0));
    return Result;
}

} // namespace loonglint::LoongArch
