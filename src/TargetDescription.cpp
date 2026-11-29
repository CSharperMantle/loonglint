// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/TargetDescription.hpp"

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

Expected<TargetDescription> TargetDescription::create(const ArchSpec &AS) {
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

    TargetDescription TD(AS, *TheTarget);
    TD.MCTOpts = std::make_unique<MCTargetOptions>();
    TD.MRI = std::move(MRI);
    TD.MII = std::move(MII);
    TD.MSTI = std::move(MSTI);

    TD.MAI.reset(TheTarget->createMCAsmInfo(*TD.MRI, TheTriple, *TD.MCTOpts));
    if (!TD.MAI)
        return createStringError("cannot initialize MCAsmInfo");

    TD.IS = AS.createImmSema(TD.getContext());
    if (!TD.IS)
        return createStringError("cannot initialize ImmSema");

    return TD;
}

TargetContext TargetDescription::getContext() const {
    return {*MII, *MRI, *MAI, *MSTI};
}

const ArchSpec &TargetDescription::getArchSpec() const {
    return AS;
}

const Target &TargetDescription::getTarget() const {
    return TheTarget;
}

ImmSema &TargetDescription::getImmSema() const {
    return *IS;
}

unsigned TargetDescription::getCellSize() const {
    return AS.getCellSize();
}

unsigned TargetDescription::getInstSize(const MCInst &MI) const {
    return MII->get(MI.getOpcode()).getSize();
}

} // namespace loonglint
