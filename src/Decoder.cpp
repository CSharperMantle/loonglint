// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/Decoder.hpp"

#include "loonglint/ArchSpec.hpp"

#include "llvm/MC/MCTargetOptions.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Triple.h"

#include <cassert>
#include <memory>
#include <optional>
#include <utility>

using namespace llvm;

namespace loonglint {

Expected<Decoder> Decoder::create(const DisassemblerTarget &DT, bool UseColor) {
    const TargetContext TC = DT.getContext();
    const Triple TheTriple = DT.getArchSpec().getTriple();
    const Target &TheTarget = DT.getTarget();

    Decoder Dec(DT);

    Dec.Ctx = std::make_unique<MCContext>(TheTriple, TC.MAI, TC.MRI, TC.MSTI);

    Dec.MIA.reset(TheTarget.createMCInstrAnalysis(&TC.MII));
    if (!Dec.MIA)
        return createStringError("cannot initialize MCInstrAnalysis");

    const unsigned AsmPrinterVariant = TC.MAI.getAssemblerDialect();
    Dec.InstPrinter.reset(
        TheTarget.createMCInstPrinter(TheTriple, AsmPrinterVariant, TC.MAI, TC.MII, TC.MRI));
    if (!Dec.InstPrinter)
        return createStringError("cannot initialize MCInstPrinter");
    Dec.InstPrinter->setPrintBranchImmAsAddress(true);
    Dec.InstPrinter->setMCInstrAnalysis(Dec.MIA.get());
    Dec.InstPrinter->setUseColor(UseColor);

    Dec.Disasm.reset(TheTarget.createMCDisassembler(TC.MSTI, *Dec.Ctx));
    if (!Dec.Disasm)
        return createStringError("cannot initialize MCDisassembler");

    return Dec;
}

void Decoder::setABIVersion(unsigned Version) {
    Disasm->setABIVersion(Version);
}

std::optional<DecodedInstruction> Decoder::decodeInst(ArrayRef<uint8_t> Bytes,
                                                      uint64_t Address) const {
    const unsigned CellSize = DT.getCellSize();
    if (Bytes.size() < CellSize)
        return std::nullopt;

    MCInst Instr;
    uint64_t Size = 0;
    if (Disasm->getInstruction(Instr, Size, Bytes, Address, nulls()) != MCDisassembler::Success)
        return std::nullopt;
    assert(Size >= CellSize && Size % CellSize == 0 && Size <= Bytes.size() &&
           "decoder reported a length that is not a whole number of cells");

    return DecodedInstruction{std::move(Instr), static_cast<unsigned>(Size)};
}

void Decoder::printInst(const MCInst &MI, uint64_t Address, raw_ostream &Output) const {
    InstPrinter->printInst(&MI, Address, "", DT.getContext().MSTI, Output);
}

MCInstrAnalysis &Decoder::getMIA() const {
    return *MIA;
}

} // namespace loonglint
