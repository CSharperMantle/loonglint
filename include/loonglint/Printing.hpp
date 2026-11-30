// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_PRINTING_HPP
#define LOONGLINT_PRINTING_HPP

#include "loonglint/Decoder.hpp"
#include "loonglint/FunctionSymbols.hpp"
#include "loonglint/RuleManager.hpp"
#include "loonglint/ScannedRegion.hpp"
#include "loonglint/TargetDescription.hpp"

#include "llvm/ADT/StringRef.h"
#include "llvm/Support/raw_ostream.h"

namespace loonglint {

enum class FindingLineKind { Kept, Removed, Added, SeeAlso };

void printFinding(llvm::raw_ostream &Out, const TargetDescription &TD, const Decoder &Dec,
                  const ScannedRegion &Region, llvm::StringRef RegionName,
                  const FunctionSymbols *FS, bool Demangle, const Finding &TheFinding);
void printRegionWarnings(llvm::raw_ostream &Err, llvm::StringRef RegionName,
                         const ScannedRegion &Region, const RegionSummary &Summary);
void printVersion(llvm::raw_ostream &Output);
void printError(llvm::StringRef Message);

} // namespace loonglint

#endif
