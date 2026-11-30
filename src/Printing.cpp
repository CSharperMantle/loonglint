// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/Printing.hpp"

#include "loonglint/Decoder.hpp"
#include "loonglint/FunctionSymbols.hpp"
#include "loonglint/InstDiff.hpp"
#include "loonglint/RuleManager.hpp"
#include "loonglint/ScannedRegion.hpp"
#include "loonglint/TargetDescription.hpp"

#include "loonglint/ArchIncludes.inl"

#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/SmallVectorExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/Demangle/Demangle.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/WithColor.h"
#include "llvm/Support/raw_ostream.h"

#include <string>

using namespace llvm;

namespace loonglint {

namespace opts {

extern cl::opt<bool> NoFunctionLabels;
extern cl::opt<std::string> InputFile;

} // namespace opts

static raw_ostream::Colors lineColor(FindingLineKind Kind) {
    switch (Kind) {
    case FindingLineKind::SeeAlso:
    case FindingLineKind::Kept:
        return raw_ostream::SAVEDCOLOR;
    case FindingLineKind::Removed:
        return raw_ostream::RED;
    case FindingLineKind::Added:
        return raw_ostream::GREEN;
    }
    llvm_unreachable("unhandled finding line kind");
}

static void printDiffLine(raw_ostream &Out, const Decoder &Dec, FindingLineKind Kind,
                          bool SideBySideAddress, unsigned AddressWidth, uint64_t OldAddress,
                          uint64_t NewAddress, const MCInst &Inst) {
    WithColor LineColor(Out, lineColor(Kind));
    LineColor << '\t';
    switch (Kind) {
    case FindingLineKind::SeeAlso:
    case FindingLineKind::Kept:
        LineColor << "  ";
        break;
    case FindingLineKind::Removed:
        LineColor << "- ";
        break;
    case FindingLineKind::Added:
        LineColor << "+ ";
        break;
    }
    if (!SideBySideAddress) {
        switch (Kind) {
        case FindingLineKind::SeeAlso:
        case FindingLineKind::Removed:
            LineColor << format_hex(OldAddress, AddressWidth);
            break;
        case FindingLineKind::Added:
            LineColor << format_hex(NewAddress, AddressWidth);
            break;
        default:
            llvm_unreachable("Kind==Kept cannot be used with SideBySideAddress==false");
        }
    } else {
        if (Kind != FindingLineKind::Added)
            LineColor << format_hex(OldAddress, AddressWidth);
        else
            LineColor << indent(AddressWidth);
        LineColor << '\t';
        if (Kind != FindingLineKind::Removed)
            LineColor << format_hex(NewAddress, AddressWidth);
        else
            LineColor << indent(AddressWidth);
    }
    switch (Kind) {
    case FindingLineKind::SeeAlso:
    case FindingLineKind::Removed:
        Dec.printInst(Inst, OldAddress, LineColor);
        break;
    case FindingLineKind::Kept: // FIXME: We can't really decide this.
    case FindingLineKind::Added:
        Dec.printInst(Inst, NewAddress, LineColor);
        break;
    }
    Out << '\n';
}

static void printSeeAlso(raw_ostream &Out, const Decoder &Dec, const ScannedRegion &Region,
                         ArrayRef<uint64_t> Addresses, bool SideBySideAddress,
                         unsigned AddressWidth) {
    std::optional<uint64_t> PrevEnd;
    for (const uint64_t Address : Addresses) {
        if (PrevEnd && Address < *PrevEnd)
            continue;
        const auto Decoded = Region.decodeAt(Address);
        if (!Decoded) {
            PrevEnd.reset();
            continue;
        }
        const auto &[Inst, Offset] = *Decoded;
        if (PrevEnd && *PrevEnd != Address)
            // Print ellipsis for any non-contiguous regions. Just align with printDiffLine()'s
            // markers.
            Out << "\t  ...\n";
        printDiffLine(Out, Dec, FindingLineKind::SeeAlso, SideBySideAddress, AddressWidth, Address,
                      Address, Inst);
        PrevEnd = Address + Offset;
    }
}

void printFinding(raw_ostream &Out, const TargetDescription &TD, const Decoder &Dec,
                  const ScannedRegion &Region, StringRef RegionName, const FunctionSymbols *FS,
                  bool Demangle, const Finding &TheFinding) {
    const uint64_t Address = TheFinding.Instructions.front().Address;

    const auto *const Entry = (!opts::NoFunctionLabels && FS) ? FS->find(Address) : nullptr;

    Out << opts::InputFile << ':';

    if (!FS) {
        // Raw input keeps its region label verbatim.
        WithColor(Out, HighlightColor::String) << RegionName;
        // The colon itself is not part of an address.
        Out << ':';
        WithColor(Out, HighlightColor::Address) << format_hex(Address, 0);
    } else if (Entry) {
        // Symbol-offset format.
        const uint64_t Offset = Address - Entry->Address;
        if (Demangle)
            WithColor(Out, HighlightColor::String) << demangle(Entry->Name);
        else
            WithColor(Out, HighlightColor::String) << Entry->Name;
        // "+offset" as a whole is considered an address.
        WithColor(Out, HighlightColor::Address) << '+' << format_hex(Offset, 0);
    } else {
        // Section-address format.
        WithColor(Out, HighlightColor::String)
            << '<' << (RegionName.empty() ? "unnamed" : RegionName) << '>';
        // The colon itself is not part of an address.
        Out << ':';
        WithColor(Out, HighlightColor::Address) << format_hex(Address, 0);
    }

    Out << ": " << TheFinding.MatchedRule.getDescription() << ' ';
    WithColor(Out, HighlightColor::Tag) << '[' << TheFinding.MatchedRule.getID() << ']';
    Out << '\n';

    const SmallVector<MCInst> OldInsts = map_to_vector(
        TheFinding.Instructions, [](const loonglint::Instruction &I) { return I.Inst; });

    const auto Ops = computeInstDiff(OldInsts, TheFinding.Match.Replacement);
    const bool HasKeptRegion =
        any_of(Ops, [](const DiffOp &Op) { return Op.K == DiffOp::Kind::Keep; });

    const uint64_t MaxAddress = std::max(
        accumulate(
            TheFinding.Instructions, Address,
            [](uint64_t Acc, const loonglint::Instruction &I) { return std::max(Acc, I.Address); }),
        accumulate(TheFinding.Match.Replacement, Address,
                   [&](uint64_t Acc, const MCInst &MI) { return Acc + TD.getInstSize(MI); }));
    const unsigned AddressWidth = MaxAddress > UINT64_C(0xffffffff) ? 18U : 10U;

    printSeeAlso(Out, Dec, Region, TheFinding.Match.SeeAlso, HasKeptRegion, AddressWidth);
    if (!HasKeptRegion) {
        for (const auto &I : TheFinding.Instructions)
            printDiffLine(Out, Dec, FindingLineKind::Removed, false, AddressWidth, I.Address, 0,
                          I.Inst);
        uint64_t AddedAddress = Address;
        for (const MCInst &MI : TheFinding.Match.Replacement) {
            printDiffLine(Out, Dec, FindingLineKind::Added, false, AddressWidth, 0, AddedAddress,
                          MI);
            AddedAddress += TD.getInstSize(MI);
        }
    } else {
        uint64_t OldCursor = Address;
        uint64_t NewCursor = Address;
        for (const DiffOp &Op : Ops) {
            switch (Op.K) {
            case DiffOp::Kind::Keep: {
                const MCInst &Inst = OldInsts[Op.OldIdx];
                printDiffLine(Out, Dec, FindingLineKind::Kept, true, AddressWidth, OldCursor,
                              NewCursor, Inst);
                const uint64_t Size = TD.getInstSize(Inst);
                OldCursor += Size;
                NewCursor += Size;
                break;
            }
            case DiffOp::Kind::Remove: {
                const MCInst &Inst = OldInsts[Op.OldIdx];
                printDiffLine(Out, Dec, FindingLineKind::Removed, true, AddressWidth, OldCursor,
                              NewCursor, Inst);
                OldCursor += TD.getInstSize(Inst);
                break;
            }
            case DiffOp::Kind::Insert: {
                const MCInst &Inst = TheFinding.Match.Replacement[Op.NewIdx];
                printDiffLine(Out, Dec, FindingLineKind::Added, true, AddressWidth, OldCursor,
                              NewCursor, Inst);
                NewCursor += TD.getInstSize(Inst);
                break;
            }
            }
        }
    }

    Out << '\n';
}

void printRegionWarnings(raw_ostream &Err, StringRef RegionName, const ScannedRegion &Region,
                         const RegionSummary &Summary) {
    Region.forEachGap([&](uint64_t Begin, uint64_t End) {
        WithColor::warning(Err, "loonglint")
            << opts::InputFile << ':' << RegionName << ": skipped undecodable words in ["
            << format_hex(Begin, 0) << ", " << format_hex(End, 0) << ")\n";
    });

    if (Summary.TrailingBytes)
        WithColor::warning(Err, "loonglint")
            << opts::InputFile << ':' << RegionName << ": ignored " << Summary.TrailingBytes
            << " trailing bytes at " << format_hex(Summary.TrailingAddress, 0) << '\n';
}

void printVersion(raw_ostream &Output) {
    Output << "loonglint (LLVM " LLVM_VERSION_STRING ")\n";
}

void printError(StringRef Message) {
    WithColor::error(errs(), "loonglint") << Message << '\n';
}

} // namespace loonglint
