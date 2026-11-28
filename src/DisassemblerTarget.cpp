// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/DisassemblerTarget.hpp"

#include "loonglint/ArchSpec.hpp"

#include "llvm/MC/MCTargetOptions.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Triple.h"

#include <cassert>
#include <memory>
#include <string>

using namespace llvm;

namespace loonglint {

Expected<DisassemblerTarget> DisassemblerTarget::create(const ArchSpec &AS) {
    const Triple TheTriple = AS.getTriple();

    std::string Error;
    const Target *TheTarget = TargetRegistry::lookupTarget(TheTriple, Error);
    if (!TheTarget)
        return createStringError("cannot find target '%s': %s", TheTriple.str().c_str(),
                                 Error.c_str());

    DisassemblerTarget DT(AS);

    DT.MRI.reset(TheTarget->createMCRegInfo(TheTriple));
    if (!DT.MRI)
        return createStringError("cannot initialize MCRegisterInfo");

    DT.MII.reset(TheTarget->createMCInstrInfo());
    if (!DT.MII)
        return createStringError("cannot initialize MCInstrInfo");

    DT.MAI.reset(TheTarget->createMCAsmInfo(*DT.MRI, TheTriple, MCTargetOptions()));
    if (!DT.MAI)
        return createStringError("cannot initialize MCAsmInfo");

    const MCSubtarget Subtarget = AS.getMCSubtarget();
    DT.MSTI.reset(TheTarget->createMCSubtargetInfo(TheTriple, Subtarget.CPU, Subtarget.Features));
    if (!DT.MSTI)
        return createStringError("cannot initialize MCSubtargetInfo");

    DT.Ctx = std::make_unique<MCContext>(TheTriple, *DT.MAI, *DT.MRI, *DT.MSTI);

    DT.MIA.reset(TheTarget->createMCInstrAnalysis(DT.MII.get()));
    if (!DT.MIA)
        return createStringError("cannot initialize MCInstrAnalysis");

    const unsigned AsmPrinterVariant = DT.MAI->getAssemblerDialect();
    DT.InstPrinter.reset(
        TheTarget->createMCInstPrinter(TheTriple, AsmPrinterVariant, *DT.MAI, *DT.MII, *DT.MRI));
    if (!DT.InstPrinter)
        return createStringError("cannot initialize MCInstPrinter");
    DT.InstPrinter->setPrintBranchImmAsAddress(true);
    DT.InstPrinter->setMCInstrAnalysis(DT.MIA.get());

    DT.Disasm.reset(TheTarget->createMCDisassembler(*DT.MSTI, *DT.Ctx));
    if (!DT.Disasm)
        return createStringError("cannot initialize MCDisassembler");

    DT.IS = AS.createImmSema(DT.getContext());
    if (!DT.IS)
        return createStringError("cannot initialize ImmSema");

    return DT;
}

std::optional<DecodedInstruction> DisassemblerTarget::decodeInst(ArrayRef<uint8_t> Bytes,
                                                                 uint64_t Address) const {
    const unsigned CellSize = AS.getCellSize();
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

unsigned DisassemblerTarget::getCellSize() const {
    return AS.getCellSize();
}

unsigned DisassemblerTarget::getInstSize(const MCInst &MI) const {
    return MII->get(MI.getOpcode()).getSize();
}

TargetContext DisassemblerTarget::getContext() const {
    return {*MII, *MRI, *MIA};
}

void DisassemblerTarget::setABIVersion(unsigned Version) {
    Disasm->setABIVersion(Version);
}

void DisassemblerTarget::setUseColor(bool UseColor) {
    InstPrinter->setUseColor(UseColor);
}

void DisassemblerTarget::printInst(const MCInst &MI, uint64_t Address, raw_ostream &Output) const {
    InstPrinter->printInst(&MI, Address, "", *MSTI, Output);
}

} // namespace loonglint
