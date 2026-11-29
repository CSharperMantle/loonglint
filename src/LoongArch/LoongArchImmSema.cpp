// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/LoongArch/LoongArchImmSema.hpp"

#include "MCTargetDesc/LoongArchMCTargetDesc.h"

#include "llvm/ADT/APInt.h"
#include "llvm/MC/MCInst.h"
#include "llvm/Support/KnownBits.h"

#include <cassert>
#include <optional>
#include <utility>

using namespace llvm;

namespace loonglint::LoongArch {

namespace LoongArch = ::llvm::LoongArch;

// Helperzzz

// Bitwise not.
static KnownBits bitNot(const KnownBits &KB) {
    KnownBits Result = KB;
    std::swap(Result.Zero, Result.One);
    return Result;
}

static KnownBits makeIConst(unsigned Width, int64_t Value) {
    return KnownBits::makeConstant(APInt(Width, static_cast<uint64_t>(Value), /*isSigned=*/true));
}

static KnownBits makeUConst(unsigned Width, uint64_t Value) {
    return KnownBits::makeConstant(APInt(Width, Value, /*isSigned=*/false));
}

static std::optional<APInt> toConst(const KnownBits &KB) {
    if (!KB.isConstant()) {
        return std::nullopt;
    }
    return KB.getConstant();
}

unsigned LoongArchImmSema::getGRLen() const {
    return Is64 ? 64 : 32;
}

KnownBits LoongArchImmSema::toW(const KnownBits &KB) const {
    return KB.anyextOrTrunc(32);
}

KnownBits LoongArchImmSema::fromW(const KnownBits &KB) const {
    return Is64 ? KB.sext(getGRLen()) : KB;
}

KnownBits LoongArchImmSema::fromWU(const KnownBits &KB) const {
    return Is64 ? KB.zext(getGRLen()) : KB;
}

static KnownBits compareResult(const KnownBits &LHS, const KnownBits &RHS, bool Unsigned) {
    std::optional<bool> Lt;
    if (Unsigned) {
        Lt = KnownBits::ult(LHS, RHS);
    } else {
        Lt = KnownBits::slt(LHS, RHS);
    }
    if (!Lt) {
        return KnownBits();
    }
    return KnownBits::makeConstant(APInt(LHS.getBitWidth(), *Lt ? 1 : 0));
}

// Rearranges whole elements of ElementBits within every WindowBytes window, e.g. byte-per-halfword
// reversal for {8, 2} or bit-per-byte reversal for {1, 1}.
template <unsigned ElementBits, unsigned WindowBytes>
static KnownBits reverseElementsInWindows(const KnownBits &KB) {
    constexpr unsigned ElementCount = WindowBytes * 8 / ElementBits;
    constexpr unsigned WindowBits = WindowBytes * 8;

    KnownBits Result(KB.getBitWidth());
    Result.setAllZero();
    for (unsigned Base = 0; Base + WindowBits <= KB.getBitWidth(); Base += WindowBits) {
        for (unsigned Element = 0; Element < ElementCount; ++Element) {
            const unsigned SrcBit = Base + Element * ElementBits;
            const unsigned DstBit = Base + (ElementCount - 1 - Element) * ElementBits;
            Result.insertBits(KB.extractBits(ElementBits, SrcBit), DstBit);
        }
    }
    return Result;
}

template <bool Signed>
bool LoongArchImmSema::isDivWPredictable(const KnownBits &Num, const KnownBits &Den) const {
    if (!toW(Den).isNonZero()) {
        // > When the divisor is 0, the result can be any value, but no exception will be triggered.
        // https://loongson.github.io/LoongArch-Documentation/LoongArch-Vol1-EN.html#_div_wudu_mod_wudu
        return false;
    }
    // > 在 LoongArch64 位兼容的机器上，执行 DIV.W[U] 和 MOD.W[U] 指令时，如果通用寄存器 rj 或 rk
    // > 中的数值超过了 32 位有符号数/无符号数的数值范围，则指令执行结果可以为无意义的任意值。
    // https://github.com/loongson/LoongArch-Documentation/releases/latest/download/LoongArch-Vol1-v1.10-CN.pdf
    if ((toW(Num).isSignUnknown() || toW(Den).isSignUnknown()) && Is64 && Signed)
        return false;
    const auto IsInRange = [this](const KnownBits &KB) {
        return Signed ? fromW(toW(KB)) == KB : fromWU(toW(KB)) == KB;
    };
    return IsInRange(Num) && IsInRange(Den);
}

// > DIV.W:
// >     quotient = signed(GR[rj][31:0]) / signed(GR[rk][31:0])
// >     GR[rd] = SignExtend(quotient[31:0], GRLEN)
// https://loongson.github.io/LoongArch-Documentation/LoongArch-Vol1-EN.html#_div_wudu_mod_wudu
//
// The truncation formula defines MIN / -1 as MIN (sign bit one), while KnownBits::sdiv estimates it
// as non-negative under LLVM's poison convention.
static bool isDivIntMinMinusOne(const KnownBits &Num, const KnownBits &Den) {
    return Num.getSignedMinValue().isMinSignedValue() && Den.getSignedMaxValue().isAllOnes();
}

LoongArchImmSema::LoongArchImmSema(const LoongArchSpec &Spec, const TargetContext &Ctx)
    : Is64(Spec.is64()), MII(Ctx.MII) {}

std::optional<KnownBits> LoongArchImmSema::getIntrinsicValue(MCRegister Reg) const {
    if (Reg == LoongArch::R0) {
        return KnownBits::makeConstant(APInt(getGRLen(), 0));
    }
    return std::nullopt;
}

void LoongArchImmSema::getWrittenRegisters(const MCInst &Inst,
                                           SmallVectorImpl<MCRegister> &Out) const {
    Out.clear();
    const MCInstrDesc &MID = MII.get(Inst.getOpcode());
    for (unsigned I = 0; I < MID.getNumDefs(); ++I) {
        Out.emplace_back(Inst.getOperand(I).getReg());
    }
    for (const auto &Reg : MID.implicit_defs()) {
        Out.emplace_back(Reg);
    }
}

bool LoongArchImmSema::readsRegister(const MCInst &Inst, MCRegister Reg) const {
    const MCInstrDesc &MID = MII.get(Inst.getOpcode());
    for (unsigned I = MID.getNumDefs(); I < MID.getNumOperands(); ++I) {
        if (Inst.getOperand(I).isReg() && Inst.getOperand(I).getReg() == Reg)
            return true;
    }
    return false;
}

KnownBits LoongArchImmSema::computeKnownBits(const MCInst &Inst, MCRegister WrittenReg,
                                             const ImmEngine::KnownBitsProvider &KBP) const {
    const auto getReg = [&](unsigned Idx) { // NOLINT(readability-identifier-naming)
        const MCOperand &Op = Inst.getOperand(Idx);
        assert(Op.isReg() && "expected register operand");
        return Op.getReg();
    };
    const auto readReg = [&](unsigned Idx) { // NOLINT(readability-identifier-naming)
        return KBP.get(getReg(Idx)).anyextOrTrunc(getGRLen());
    };
    const auto getImm = [&](unsigned Idx) { // NOLINT(readability-identifier-naming)
        const MCOperand &Op = Inst.getOperand(Idx);
        assert(Op.isImm() && "expected immediate operand");
        return Op.getImm();
    };

    if (Inst.getNumOperands() == 0 || !Inst.getOperand(0).isReg() ||
        Inst.getOperand(0).getReg() != WrittenReg)
        return KnownBits();

    switch (Inst.getOpcode()) {
    case LoongArch::ADD_W:
        return fromW(
            KnownBits::add(toW(readReg(1)), toW(readReg(2)), false, false, getReg(1) == getReg(2)));
    case LoongArch::ADD_D:
        return KnownBits::add(readReg(1), readReg(2), false, false, getReg(1) == getReg(2));
    case LoongArch::SUB_W:
        if (getReg(1) == getReg(2)) {
            return fromW(makeIConst(32, 0));
        }
        return fromW(KnownBits::sub(toW(readReg(1)), toW(readReg(2))));
    case LoongArch::SUB_D:
        if (getReg(1) == getReg(2)) {
            return makeIConst(64, 0);
        }
        return KnownBits::sub(readReg(1), readReg(2));
    case LoongArch::ADDI_W:
        return fromW(KnownBits::add(toW(readReg(1)), makeIConst(32, getImm(2))));
    case LoongArch::ADDI_D:
        return KnownBits::add(readReg(1), makeIConst(64, getImm(2)));
    case LoongArch::ADDU16I_D:
        return KnownBits::add(
            readReg(1),
            makeIConst(32, static_cast<int64_t>(static_cast<uint64_t>(getImm(2)) << 16)).sext(64));
    case LoongArch::ALSL_W:
        return fromW(KnownBits::add(KnownBits::shl(toW(readReg(1)), makeIConst(32, getImm(3))),
                                    toW(readReg(2))));
    case LoongArch::ALSL_WU:
        return fromWU(KnownBits::add(KnownBits::shl(toW(readReg(1)), makeIConst(32, getImm(3))),
                                     toW(readReg(2))));
    case LoongArch::ALSL_D:
        return KnownBits::add(KnownBits::shl(readReg(1), makeIConst(64, getImm(3))), readReg(2));
    case LoongArch::LU12I_W:
        return fromW(makeIConst(32, static_cast<int64_t>(static_cast<uint64_t>(getImm(1)) << 12)));
    case LoongArch::LU32I_D:
        return makeIConst(20, getImm(2)).sext(32).concat(toW(readReg(1)));
    case LoongArch::LU52I_D:
        return makeIConst(12, getImm(2)).concat(readReg(1).trunc(52));
    case LoongArch::SLT:
    case LoongArch::SLTU: {
        const bool Unsigned = Inst.getOpcode() == LoongArch::SLTU;
        if (getReg(1) == getReg(2)) {
            return makeIConst(readReg(1).getBitWidth(), 0);
        }
        return compareResult(readReg(1), readReg(2), Unsigned);
    }
    case LoongArch::SLTI:
    case LoongArch::SLTUI: {
        const KnownBits Imm = makeIConst(readReg(1).getBitWidth(), getImm(2));
        const bool Unsigned = Inst.getOpcode() == LoongArch::SLTUI;
        return compareResult(readReg(1), Imm, Unsigned);
    }
    case LoongArch::AND:
        return readReg(1) & readReg(2);
    case LoongArch::OR:
        return readReg(1) | readReg(2);
    case LoongArch::NOR:
        return bitNot(readReg(1) | readReg(2));
    case LoongArch::XOR:
        if (getReg(1) == getReg(2)) {
            return makeIConst(readReg(1).getBitWidth(), 0);
        }
        return readReg(1) ^ readReg(2);
    case LoongArch::ANDN:
        return readReg(1) & bitNot(readReg(2));
    case LoongArch::ORN:
        return readReg(1) | bitNot(readReg(2));
    case LoongArch::ANDI:
        return readReg(1) & makeIConst(readReg(1).getBitWidth(), getImm(2));
    case LoongArch::ORI:
        return readReg(1) | makeIConst(readReg(1).getBitWidth(), getImm(2));
    case LoongArch::XORI:
        return readReg(1) ^ makeIConst(readReg(1).getBitWidth(), getImm(2));
    case LoongArch::MUL_W:
        return fromW(KnownBits::mul(toW(readReg(1)), toW(readReg(2))));
    case LoongArch::MUL_D:
        return KnownBits::mul(readReg(1), readReg(2));
    case LoongArch::MULH_W:
        return fromW(KnownBits::mulhs(toW(readReg(1)), toW(readReg(2))));
    case LoongArch::MULH_WU:
        return fromW(KnownBits::mulhu(toW(readReg(1)), toW(readReg(2))));
    case LoongArch::MULH_D:
        return KnownBits::mulhs(readReg(1), readReg(2));
    case LoongArch::MULH_DU:
        return KnownBits::mulhu(readReg(1), readReg(2));
    case LoongArch::MULW_D_W:
        return KnownBits::mul(fromW(toW(readReg(1))), fromW(toW(readReg(2))));
    case LoongArch::MULW_D_WU:
        return KnownBits::mul(fromWU(toW(readReg(1))), fromWU(toW(readReg(2))));
    case LoongArch::DIV_W: {
        const KnownBits Num = readReg(1);
        const KnownBits Den = readReg(2);
        if (!isDivWPredictable<true>(Num, Den)) {
            return KnownBits();
        }
        const KnownBits NumW = toW(Num);
        const KnownBits DenW = toW(Den);
        if (isDivIntMinMinusOne(NumW, DenW)) {
            return KnownBits();
        }
        return fromW(KnownBits::sdiv(NumW, DenW));
    }
    case LoongArch::DIV_WU: {
        const KnownBits Num = readReg(1);
        const KnownBits Den = readReg(2);
        if (!isDivWPredictable<false>(Num, Den)) {
            return KnownBits();
        }
        return fromW(KnownBits::udiv(toW(Num), toW(Den)));
    }
    case LoongArch::DIV_D: {
        const KnownBits Num = readReg(1);
        const KnownBits Den = readReg(2);
        if (!Den.isNonZero() || isDivIntMinMinusOne(Num, Den)) {
            return KnownBits();
        }
        return KnownBits::sdiv(Num, Den);
    }
    case LoongArch::DIV_DU: {
        const KnownBits Den = readReg(2);
        if (!Den.isNonZero()) {
            return KnownBits();
        }
        return KnownBits::udiv(readReg(1), Den);
    }
    case LoongArch::MOD_W: {
        const KnownBits Num = readReg(1);
        const KnownBits Den = readReg(2);
        if (!isDivWPredictable<true>(Num, Den)) {
            return KnownBits();
        }
        return fromW(KnownBits::srem(toW(Num), toW(Den)));
    }
    case LoongArch::MOD_WU: {
        const KnownBits Num = readReg(1);
        const KnownBits Den = readReg(2);
        if (!isDivWPredictable<false>(Num, Den)) {
            return KnownBits();
        }
        return fromW(KnownBits::urem(toW(Num), toW(Den)));
    }
    case LoongArch::MOD_D: {
        const KnownBits Den = readReg(2);
        if (!Den.isNonZero()) {
            return KnownBits();
        }
        return KnownBits::srem(readReg(1), Den);
    }
    case LoongArch::MOD_DU: {
        const KnownBits Den = readReg(2);
        if (!Den.isNonZero()) {
            return KnownBits();
        }
        return KnownBits::urem(readReg(1), Den);
    }
    case LoongArch::SLL_W:
        return fromW(KnownBits::shl(toW(readReg(1)), readReg(2).trunc(5)));
    case LoongArch::SRL_W:
        return fromW(KnownBits::lshr(toW(readReg(1)), readReg(2).trunc(5)));
    case LoongArch::SRA_W:
        return fromW(KnownBits::ashr(toW(readReg(1)), readReg(2).trunc(5)));
    case LoongArch::ROTR_W: {
        if (const std::optional<APInt> Amt = toConst(readReg(2).trunc(5))) {
            return fromW(KnownBits::fshr(toW(readReg(1)), toW(readReg(1)), *Amt));
        }
        return KnownBits();
    }
    case LoongArch::SLLI_W:
        return fromW(KnownBits::shl(toW(readReg(1)), makeUConst(5, getImm(2))));
    case LoongArch::SRLI_W:
        return fromW(KnownBits::lshr(toW(readReg(1)), makeUConst(5, getImm(2))));
    case LoongArch::SRAI_W:
        return fromW(KnownBits::ashr(toW(readReg(1)), makeUConst(5, getImm(2))));
    case LoongArch::ROTRI_W:
        return fromW(KnownBits::fshr(toW(readReg(1)), toW(readReg(1)),
                                     APInt(5, static_cast<uint64_t>(getImm(2)))));
    case LoongArch::SLL_D:
        return KnownBits::shl(readReg(1), readReg(2).trunc(6));
    case LoongArch::SRL_D:
        return KnownBits::lshr(readReg(1), readReg(2).trunc(6));
    case LoongArch::SRA_D:
        return KnownBits::ashr(readReg(1), readReg(2).trunc(6));
    case LoongArch::ROTR_D: {
        if (const std::optional<APInt> Amt = toConst(readReg(2).trunc(6))) {
            return KnownBits::fshr(readReg(1), readReg(1), *Amt);
        }
        return KnownBits();
    }
    case LoongArch::SLLI_D:
        return KnownBits::shl(readReg(1), makeUConst(6, getImm(2)));
    case LoongArch::SRLI_D:
        return KnownBits::lshr(readReg(1), makeUConst(6, getImm(2)));
    case LoongArch::SRAI_D:
        return KnownBits::ashr(readReg(1), makeUConst(6, getImm(2)));
    case LoongArch::ROTRI_D:
        return KnownBits::fshr(readReg(1), readReg(1), APInt(6, static_cast<uint64_t>(getImm(2))));
    case LoongArch::EXT_W_B:
        return readReg(1).sextInReg(8);
    case LoongArch::EXT_W_H:
        return readReg(1).sextInReg(16);
    case LoongArch::CLO_W: {
        const KnownBits Src = toW(readReg(1));
        if (const std::optional<APInt> SrcValue = toConst(Src)) {
            return fromW(makeIConst(32, SrcValue->countl_one()));
        }
        return fromW(bitNot(Src).ctlz(false));
    }
    case LoongArch::CLO_D: {
        const KnownBits Src = readReg(1);
        if (const std::optional<APInt> SrcValue = toConst(Src)) {
            return makeIConst(64, SrcValue->countl_one());
        }
        return bitNot(Src).ctlz(false);
    }
    case LoongArch::CLZ_W: {
        const KnownBits Src = toW(readReg(1));
        if (const std::optional<APInt> SrcValue = toConst(Src)) {
            return fromW(makeIConst(32, SrcValue->countl_zero()));
        }
        return fromW(Src.ctlz(false));
    }
    case LoongArch::CLZ_D: {
        const KnownBits Src = readReg(1);
        if (const std::optional<APInt> SrcValue = toConst(Src)) {
            return makeIConst(64, SrcValue->countl_zero());
        }
        return Src.ctlz(false);
    }
    case LoongArch::CTO_W: {
        const KnownBits Src = toW(readReg(1));
        if (const std::optional<APInt> SrcValue = toConst(Src)) {
            return fromW(makeIConst(32, SrcValue->countr_one()));
        }
        return fromW(bitNot(Src.reverseBits()).ctlz(false));
    }
    case LoongArch::CTO_D: {
        const KnownBits Src = readReg(1);
        if (const std::optional<APInt> SrcValue = toConst(Src)) {
            return makeIConst(64, SrcValue->countr_one());
        }
        return bitNot(Src.reverseBits()).ctlz(false);
    }
    case LoongArch::CTZ_W: {
        const KnownBits Src = toW(readReg(1));
        if (const std::optional<APInt> SrcValue = toConst(Src)) {
            return fromW(makeIConst(32, SrcValue->countr_zero()));
        }
        return fromW(Src.reverseBits().ctlz(false));
    }
    case LoongArch::CTZ_D: {
        const KnownBits Src = readReg(1);
        if (const std::optional<APInt> SrcValue = toConst(Src)) {
            return makeIConst(64, SrcValue->countr_zero());
        }
        return Src.reverseBits().ctlz(false);
    }
    case LoongArch::BYTEPICK_W: {
        const unsigned Sa = static_cast<unsigned>(getImm(3));
        if (Sa == 0) {
            return fromW(toW(readReg(2)));
        }
        const KnownBits Hi = toW(readReg(2)).extractBits(32 - 8 * Sa, 0);
        const KnownBits Lo = toW(readReg(1)).extractBits(8 * Sa, 32 - 8 * Sa);
        return fromW(Hi.concat(Lo));
    }
    case LoongArch::BYTEPICK_D: {
        const unsigned Sa = static_cast<unsigned>(getImm(3));
        if (Sa == 0) {
            return readReg(2);
        }
        const KnownBits Hi = readReg(2).extractBits(64 - 8 * Sa, 0);
        const KnownBits Lo = readReg(1).extractBits(8 * Sa, 64 - 8 * Sa);
        return Hi.concat(Lo);
    }
    case LoongArch::REVB_2H:
        return fromW(reverseElementsInWindows<8, 2>(toW(readReg(1))));
    case LoongArch::REVB_4H:
        return reverseElementsInWindows<8, 2>(readReg(1));
    case LoongArch::REVB_2W:
        return reverseElementsInWindows<8, 4>(readReg(1));
    case LoongArch::REVB_D:
        return readReg(1).byteSwap();
    case LoongArch::REVH_2W:
        return reverseElementsInWindows<16, 4>(readReg(1));
    case LoongArch::REVH_D:
        return reverseElementsInWindows<16, 8>(readReg(1));
    case LoongArch::BITREV_4B:
        return fromW(reverseElementsInWindows<1, 1>(toW(readReg(1))));
    case LoongArch::BITREV_8B:
        return reverseElementsInWindows<1, 1>(readReg(1));
    case LoongArch::BITREV_W:
        return fromW(reverseElementsInWindows<1, 4>(toW(readReg(1))));
    case LoongArch::BITREV_D:
        return readReg(1).reverseBits();
    case LoongArch::BSTRINS_W: {
        const unsigned Msbw = static_cast<unsigned>(getImm(3));
        const unsigned Lsbw = static_cast<unsigned>(getImm(4));
        if (Msbw < Lsbw) {
            return KnownBits();
        }
        KnownBits Result = toW(readReg(1));
        Result.insertBits(toW(readReg(2)).extractBits(Msbw - Lsbw + 1, 0), Lsbw);
        return fromW(Result);
    }
    case LoongArch::BSTRINS_D: {
        const unsigned Msbd = static_cast<unsigned>(getImm(3));
        const unsigned Lsbd = static_cast<unsigned>(getImm(4));
        if (Msbd < Lsbd) {
            return KnownBits();
        }
        KnownBits Result = readReg(1);
        Result.insertBits(readReg(2).extractBits(Msbd - Lsbd + 1, 0), Lsbd);
        return Result;
    }
    case LoongArch::BSTRPICK_W: {
        const unsigned Msbw = static_cast<unsigned>(getImm(2));
        const unsigned Lsbw = static_cast<unsigned>(getImm(3));
        if (Msbw < Lsbw) {
            return KnownBits();
        }
        return fromW(toW(readReg(1)).extractBits(Msbw - Lsbw + 1, Lsbw).zext(32));
    }
    case LoongArch::BSTRPICK_D: {
        const unsigned Msbd = static_cast<unsigned>(getImm(2));
        const unsigned Lsbd = static_cast<unsigned>(getImm(3));
        if (Msbd < Lsbd) {
            return KnownBits();
        }
        return readReg(1).extractBits(Msbd - Lsbd + 1, Lsbd).zext(64);
    }
    case LoongArch::MASKEQZ: {
        const KnownBits Rk = readReg(2);
        if (Rk.isZero()) {
            return makeIConst(readReg(1).getBitWidth(), 0);
        }
        if (Rk.isNonZero()) {
            return readReg(1);
        }
        return readReg(1).intersectWith(makeIConst(readReg(1).getBitWidth(), 0));
    }
    case LoongArch::MASKNEZ: {
        const KnownBits Rk = readReg(2);
        if (Rk.isZero()) {
            return readReg(1);
        }
        if (Rk.isNonZero()) {
            return makeIConst(readReg(1).getBitWidth(), 0);
        }
        return readReg(1).intersectWith(makeIConst(readReg(1).getBitWidth(), 0));
    }
    default:
        return KnownBits();
    }
}

} // namespace loonglint::LoongArch
