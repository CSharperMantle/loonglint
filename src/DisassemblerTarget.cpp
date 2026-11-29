// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/DisassemblerTarget.hpp"

#include "loonglint/ArchSpec.hpp"

#include "llvm/MC/MCTargetOptions.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/TargetParser/Triple.h"

#include <cassert>
#include <memory>
#include <string>
#include <utility>

using namespace llvm;

namespace loonglint {

Expected<DisassemblerTarget> DisassemblerTarget::create(const ArchSpec &AS) {
    const Triple TheTriple = AS.getTriple();

    std::string Error;
    const Target *TheTarget = TargetRegistry::lookupTarget(TheTriple, Error);
    if (!TheTarget)
        return createStringError("cannot find target '%s': %s", TheTriple.str().c_str(),
                                 Error.c_str());

    auto MRI = std::unique_ptr<MCRegisterInfo>(TheTarget->createMCRegInfo(TheTriple));
    if (!MRI)
        return createStringError("cannot initialize MCRegisterInfo");

    auto MII = std::unique_ptr<MCInstrInfo>(TheTarget->createMCInstrInfo());
    if (!MII)
        return createStringError("cannot initialize MCInstrInfo");

    const MCSubtarget Subtarget = AS.getMCSubtarget();
    auto MSTI = std::unique_ptr<MCSubtargetInfo>(
        TheTarget->createMCSubtargetInfo(TheTriple, Subtarget.CPU, Subtarget.Features));
    if (!MSTI)
        return createStringError("cannot initialize MCSubtargetInfo");

    DisassemblerTarget DT(AS, *TheTarget);
    DT.MCTOpts = std::make_unique<MCTargetOptions>();
    DT.MRI = std::move(MRI);
    DT.MII = std::move(MII);
    DT.MSTI = std::move(MSTI);

    DT.MAI.reset(TheTarget->createMCAsmInfo(*DT.MRI, TheTriple, *DT.MCTOpts));
    if (!DT.MAI)
        return createStringError("cannot initialize MCAsmInfo");

    DT.IS = AS.createImmSema(DT.getContext());
    if (!DT.IS)
        return createStringError("cannot initialize ImmSema");

    return DT;
}

TargetContext DisassemblerTarget::getContext() const {
    return {*MII, *MRI, *MAI, *MSTI};
}

const ArchSpec &DisassemblerTarget::getArchSpec() const {
    return AS;
}

const Target &DisassemblerTarget::getTarget() const {
    return TheTarget;
}

ImmSema &DisassemblerTarget::getImmSema() const {
    return *IS;
}

unsigned DisassemblerTarget::getCellSize() const {
    return AS.getCellSize();
}

unsigned DisassemblerTarget::getInstSize(const MCInst &MI) const {
    return MII->get(MI.getOpcode()).getSize();
}

} // namespace loonglint
