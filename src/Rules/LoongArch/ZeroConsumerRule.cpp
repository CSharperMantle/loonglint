// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/Rules/LoongArch/ZeroConsumerRule.hpp"

#include "MCTargetDesc/LoongArchMCTargetDesc.h"

#include "llvm/ADT/STLExtras.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/Support/KnownBits.h"

#include <cassert>

using namespace llvm;

namespace loonglint::LoongArch {

namespace LoongArch = ::llvm::LoongArch;

// Reject if the register number itself has constraints.
static constexpr unsigned OpcodeBlacklist[] = {
    // For the AM* families:
    // - rd==rj -> INE
    // - rd==rk -> Unspecified behavior
    // Thus we cannot arbitrarily change the register encoding.
    // https://loongson.github.io/LoongArch-Documentation/LoongArch-Vol1-EN.html#atomic-memory-access-instructions
    LoongArch::AMSWAP_B,     LoongArch::AMSWAP_H,     LoongArch::AMSWAP_W,
    LoongArch::AMSWAP_D,     LoongArch::AMADD_B,      LoongArch::AMADD_H,
    LoongArch::AMADD_W,      LoongArch::AMADD_D,      LoongArch::AMAND_W,
    LoongArch::AMAND_D,      LoongArch::AMOR_W,       LoongArch::AMOR_D,
    LoongArch::AMXOR_W,      LoongArch::AMXOR_D,      LoongArch::AMMAX_W,
    LoongArch::AMMAX_D,      LoongArch::AMMIN_W,      LoongArch::AMMIN_D,
    LoongArch::AMMAX_WU,     LoongArch::AMMAX_DU,     LoongArch::AMMIN_WU,
    LoongArch::AMMIN_DU,     LoongArch::AMSWAP__DB_B, LoongArch::AMSWAP__DB_H,
    LoongArch::AMSWAP__DB_W, LoongArch::AMSWAP__DB_D, LoongArch::AMADD__DB_B,
    LoongArch::AMADD__DB_H,  LoongArch::AMADD__DB_W,  LoongArch::AMADD__DB_D,
    LoongArch::AMAND__DB_W,  LoongArch::AMAND__DB_D,  LoongArch::AMOR__DB_W,
    LoongArch::AMOR__DB_D,   LoongArch::AMXOR__DB_W,  LoongArch::AMXOR__DB_D,
    LoongArch::AMMAX__DB_W,  LoongArch::AMMAX__DB_D,  LoongArch::AMMIN__DB_W,
    LoongArch::AMMIN__DB_D,  LoongArch::AMMAX__DB_WU, LoongArch::AMMAX__DB_DU,
    LoongArch::AMMIN__DB_WU, LoongArch::AMMIN__DB_DU, LoongArch::AMCAS_B,
    LoongArch::AMCAS_H,      LoongArch::AMCAS_W,      LoongArch::AMCAS_D,
    LoongArch::AMCAS__DB_B,  LoongArch::AMCAS__DB_H,  LoongArch::AMCAS__DB_W,
    LoongArch::AMCAS__DB_D,
};

StringRef ZeroConsumerRule::getID() const {
    return "loongarch:integer/zero-consumer";
}

StringRef ZeroConsumerRule::getDescription() const {
    return "replace consumers of the materialized 0 with register '$zero'";
}

unsigned ZeroConsumerRule::getInstructionCount() const {
    return 1;
}

std::optional<Rule::Match> ZeroConsumerRule::match(ArrayRef<Instruction> Instructions,
                                                   const Context &Ctx) const {
    assert(Instructions.size() == 1 && "integer/zero-consumer requires one instruction");

    const Instruction &I = Instructions[0];

    if (is_contained(OpcodeBlacklist, I.Inst.getOpcode())) {
        return std::nullopt;
    }

    const MCInstrDesc &MID = Ctx.MII.get(I.Inst.getOpcode());

    MCInst Swapped = I.Inst;
    bool Changed = false;
    SmallVector<uint64_t> SeeAlso;
    // For each operand...
    for (const auto [Idx, MOI] : enumerate(MID.operands())) {
        // ...that is a use, ...
        if (Idx < MID.getNumDefs())
            continue;
        MCOperand &Op = Swapped.getOperand(Idx);
        // ...that reads a GPR other than $zero...
        if (!Op.isReg() || Op.getReg() == LoongArch::R0)
            continue;
        // ...and is not tied to any defs...
        const int Tied = MID.getOperandConstraint(Idx, MCOI::TIED_TO);
        if (Tied >= 0 && static_cast<unsigned>(Tied) < MID.getNumDefs())
            continue;
        assert(MOI.RegClass >= 0);
        // ...and its slot can house the zero register...
        if (!Ctx.MRI.getRegClass(MOI.RegClass).contains(LoongArch::R0))
            continue;
        // ...and if the span-local value at this location is 0...
        const KnownBits Value = Ctx.IE.query(Op.getReg(), I.Address);
        if (!Value.isConstant() || !Value.getConstant().isZero())
            continue;
        const MCRegister Rd = Op.getReg();
        // ...then plug $zero in.
        Op.setReg(LoongArch::R0);
        Changed = true;

        SmallVector<uint64_t> Provenance;
        Ctx.IE.queryProvenance(Rd, I.Address, Provenance);
        SeeAlso.append(Provenance.begin(), Provenance.end());
    }
    if (!Changed)
        return std::nullopt;

    sort(SeeAlso);
    SeeAlso.erase(unique(SeeAlso), SeeAlso.end());

    Rule::Match Result;
    Result.Replacement.emplace_back(Swapped);
    Result.SeeAlso = std::move(SeeAlso);
    return Result;
}

} // namespace loonglint::LoongArch
