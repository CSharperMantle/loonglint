// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/Rules/LoongArch/RegToImmFieldRule.hpp"

#include "MCTargetDesc/LoongArchMCTargetDesc.h"

#include "llvm/ADT/STLExtras.h"
#include "llvm/MC/MCInstBuilder.h"
#include "llvm/MC/MCRegister.h"
#include "llvm/Support/KnownBits.h"

#include <cassert>
#include <cstdint>
#include <optional>

using namespace llvm;

namespace loonglint::LoongArch {

namespace LoongArch = ::llvm::LoongArch;

namespace {
enum class Shape { Full, Low32, Low5, Low6 };
enum class Field { SI12, UI12, Shift };
struct Entry {
    unsigned ROp;
    unsigned IOp;
    Shape ShapeKind;
    Field FieldKind;
    bool Commutative;
};
} // namespace

static constexpr Entry SupportedInstructions[] = {
    {LoongArch::ADD_W, LoongArch::ADDI_W, Shape::Low32, Field::SI12, true},
    {LoongArch::ADD_D, LoongArch::ADDI_D, Shape::Full, Field::SI12, true},
    {LoongArch::AND, LoongArch::ANDI, Shape::Full, Field::UI12, true},
    {LoongArch::OR, LoongArch::ORI, Shape::Full, Field::UI12, true},
    {LoongArch::XOR, LoongArch::XORI, Shape::Full, Field::UI12, true},
    {LoongArch::SLT, LoongArch::SLTI, Shape::Full, Field::SI12, false},
    {LoongArch::SLTU, LoongArch::SLTUI, Shape::Full, Field::SI12, false},
    {LoongArch::SLL_W, LoongArch::SLLI_W, Shape::Low5, Field::Shift, false},
    {LoongArch::SRL_W, LoongArch::SRLI_W, Shape::Low5, Field::Shift, false},
    {LoongArch::SRA_W, LoongArch::SRAI_W, Shape::Low5, Field::Shift, false},
    {LoongArch::ROTR_W, LoongArch::ROTRI_W, Shape::Low5, Field::Shift, false},
    {LoongArch::SLL_D, LoongArch::SLLI_D, Shape::Low6, Field::Shift, false},
    {LoongArch::SRL_D, LoongArch::SRLI_D, Shape::Low6, Field::Shift, false},
    {LoongArch::SRA_D, LoongArch::SRAI_D, Shape::Low6, Field::Shift, false},
    {LoongArch::ROTR_D, LoongArch::ROTRI_D, Shape::Low6, Field::Shift, false},
    {LoongArch::LDX_B, LoongArch::LD_B, Shape::Full, Field::SI12, true},
    {LoongArch::LDX_H, LoongArch::LD_H, Shape::Full, Field::SI12, true},
    {LoongArch::LDX_W, LoongArch::LD_W, Shape::Full, Field::SI12, true},
    {LoongArch::LDX_D, LoongArch::LD_D, Shape::Full, Field::SI12, true},
    {LoongArch::LDX_BU, LoongArch::LD_BU, Shape::Full, Field::SI12, true},
    {LoongArch::LDX_HU, LoongArch::LD_HU, Shape::Full, Field::SI12, true},
    {LoongArch::LDX_WU, LoongArch::LD_WU, Shape::Full, Field::SI12, true},
    {LoongArch::STX_B, LoongArch::ST_B, Shape::Full, Field::SI12, true},
    {LoongArch::STX_H, LoongArch::ST_H, Shape::Full, Field::SI12, true},
    {LoongArch::STX_W, LoongArch::ST_W, Shape::Full, Field::SI12, true},
    {LoongArch::STX_D, LoongArch::ST_D, Shape::Full, Field::SI12, true},
};

static std::optional<int64_t> immFromConstant(const APInt &C, Field F) {
    switch (F) {
    case Field::SI12:
        if (!C.isSignedIntN(12))
            return std::nullopt;
        return C.getSExtValue();
    case Field::UI12:
        if (!C.isIntN(12))
            return std::nullopt;
        return C.getZExtValue();
    case Field::Shift:
        return C.getZExtValue();
    }
    return std::nullopt;
}

static std::optional<int64_t> immFromKnownBits(const KnownBits &KB, const Entry &E) {
    unsigned Width = 0;
    switch (E.ShapeKind) {
    case Shape::Full:
        if (!KB.isConstant())
            return std::nullopt;
        return immFromConstant(KB.getConstant(), E.FieldKind);
    case Shape::Low32:
        Width = 32;
        break;
    case Shape::Low5:
        Width = 5;
        break;
    case Shape::Low6:
        Width = 6;
        break;
    }
    if (KB.getBitWidth() < Width)
        return std::nullopt;
    const APInt Known = (KB.Zero | KB.One).extractBits(Width, 0);
    if (!Known.isAllOnes())
        return std::nullopt;
    return immFromConstant(KB.One.extractBits(Width, 0), E.FieldKind);
}

StringRef RegToImmFieldRule::getID() const {
    return "loongarch:integer/reg-to-imm-field";
}

StringRef RegToImmFieldRule::getDescription() const {
    return "replaced GPR-materialized constant with immediate";
}

unsigned RegToImmFieldRule::getInstructionCount() const {
    return 1;
}

std::optional<Rule::Match> RegToImmFieldRule::match(ArrayRef<Instruction> Instructions,
                                                    const Context &Ctx) const {
    assert(Instructions.size() == 1 && "integer/reg-to-imm-field requires one instruction");

    const Instruction &I = Instructions[0];

    const unsigned Op = I.Inst.getOpcode();

    const auto *II = find_if(SupportedInstructions, [&](const auto &E) { return E.ROp == Op; });
    if (II == std::end(SupportedInstructions))
        return std::nullopt;

    unsigned CandidateSlot;
    MCRegister CandidateReg;
    int64_t Imm;
    bool Found = false;

    const auto tryOperand = [&](unsigned Slot) { // NOLINT(readability-identifier-naming)
        const MCRegister R = I.Inst.getOperand(Slot).getReg();
        const KnownBits V = Ctx.IE.query(R, I.Address);
        if (V.isConstant() && V.getConstant().isZero())
            // Don't snatch the job for LoongArch/ZeroExtendRule.
            return false;
        if (const std::optional<int64_t> Val = immFromKnownBits(V, *II)) {
            CandidateSlot = Slot;
            CandidateReg = R;
            Imm = *Val;
            Found = true;
            return true;
        }
        return false;
    };

    if (II->Commutative) {
        // Rk first, then Rj.
        for (const unsigned Slot : {2, 1}) {
            if (tryOperand(Slot))
                break;
        }
    } else {
        // Rk.
        tryOperand(2);
    }
    if (!Found)
        return std::nullopt;

    const unsigned OtherSlot = CandidateSlot == 2 ? 1 : 2;

    SmallVector<uint64_t> Provenance;
    Ctx.IE.queryProvenance(CandidateReg, I.Address, Provenance);
    sort(Provenance);
    Provenance.erase(unique(Provenance), Provenance.end());

    Rule::Match Result;
    Result.Replacement.emplace_back(MCInstBuilder(II->IOp)
                                        .addReg(I.Inst.getOperand(0).getReg())
                                        .addReg(I.Inst.getOperand(OtherSlot).getReg())
                                        .addImm(Imm));
    Result.SeeAlso = std::move(Provenance);
    return Result;
}

} // namespace loonglint::LoongArch
