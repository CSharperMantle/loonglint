// SPDX-License-Identifier: GPL-3.0-or-later

#include "loonglint/ArchSpec.hpp"
#include "loonglint/Decoder.hpp"
#include "loonglint/FunctionSymbols.hpp"
#include "loonglint/Printing.hpp"
#include "loonglint/RuleFilter.hpp"
#include "loonglint/RuleManager.hpp"
#include "loonglint/ScannedRegion.hpp"
#include "loonglint/TargetDescription.hpp"

#include "loonglint/ArchIncludes.inl"

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/SmallVectorExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/BinaryFormat/Magic.h"
#include "llvm/Object/ELFObjectFile.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Parallel.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/Threading.h"
#include "llvm/Support/WithColor.h"
#include "llvm/Support/raw_ostream.h"

#include <cassert>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

using namespace llvm;

namespace loonglint {

enum class InputFormat { Auto, Elf, Raw };

namespace opts {

cl::OptionCategory LoongLintCategory("LoongLint Options");

cl::opt<std::string> InputFile(cl::Positional, cl::desc("<input file>"),
                               cl::cat(LoongLintCategory));
cl::opt<InputFormat> InputFormat("input-format", cl::desc("Input format"),
                                 cl::init(InputFormat::Auto),
                                 cl::values(clEnumValN(InputFormat::Auto, "auto",
                                                       "Automatically detect file format"),
                                            clEnumValN(InputFormat::Elf, "elf", "ELF object"),
                                            clEnumValN(InputFormat::Raw, "raw", "Raw binary")),
                                 cl::cat(LoongLintCategory));
cl::opt<std::string> Arch("arch",
                          cl::desc("Architecture for raw input:\n"
                                   "  loongarch32 - 32-bit LoongArch\n"
                                   "  loongarch64 - 64-bit LoongArch\n"
                                   "  rv{32,64}*  - RISC-V ISA string, e.g. rv64gc"),
                          cl::value_desc("arch"), cl::cat(LoongLintCategory));
cl::opt<uint64_t> BaseAddress("base-address", cl::desc("Base address for raw input"), cl::init(0),
                              cl::value_desc("integer"), cl::cat(LoongLintCategory));
cl::list<std::string> Exclude("exclude",
                              cl::desc("Exclude rules whose ID matches this POSIX ERE (repeatable, "
                                       "can't be used with --filter{,-file})"),
                              cl::value_desc("regex"), cl::cat(LoongLintCategory));
cl::alias ExcludeAlias("E", cl::desc("Alias for --exclude"), cl::aliasopt(Exclude), cl::NotHidden);
cl::list<std::string>
    ExcludeFile("exclude-file",
                cl::desc("Read one exclusion ERE per line from this file (repeatable); blank "
                         "lines and '#' comments are ignored"),
                cl::value_desc("file"), cl::cat(LoongLintCategory));
cl::list<std::string> Filter("filter",
                             cl::desc("Only include rules whose ID matches this POSIX ERE "
                                      "(repeatable, can't be used with --exclude{,-file})"),
                             cl::value_desc("regex"), cl::cat(LoongLintCategory));
cl::alias FilterAlias("F", cl::desc("Alias for --filter"), cl::aliasopt(Filter), cl::NotHidden);
cl::list<std::string>
    FilterFile("filter-file",
               cl::desc("Read one filter ERE per line from this file (repeatable); blank "
                        "lines and '#' comments are ignored"),
               cl::value_desc("file"), cl::cat(LoongLintCategory));
cl::opt<bool> NoFunctionLabels(
    "no-function-labels",
    cl::desc("Disable 'function+offset' locator in printout and fall back to 'section:address'"),
    cl::cat(LoongLintCategory));
cl::opt<unsigned> Threads("threads",
                          cl::desc("Number of threads to use (0 = hardware concurrency)"),
                          cl::init(0), cl::cat(LoongLintCategory));
cl::alias ThreadsAlias("T", cl::desc("Alias for --threads"), cl::aliasopt(Threads), cl::NotHidden);

} // namespace opts

} // namespace loonglint

using namespace loonglint;

static std::mutex OutputMutex;

class StatsReport {
  public:
    explicit StatsReport(const RuleManager &Manager)
        : RuleOrder(map_to_vector<0>(Manager.getRules(), [](const Rule &R) { return R.getID(); })) {
    }

    void addRuleHit(const Rule &MatchedRule) {
        ++RuleHits[MatchedRule.getID()];
    }

    void add(const RegionSummary &Summary, uint64_t RegionFindings) {
        Findings += RegionFindings;
        DecodedInstructions += Summary.DecodedInstructions;
        SkippedWords += Summary.SkippedWords;
        TrailingBytes += Summary.TrailingBytes;
    }

    void add(const StatsReport &Other) {
        Findings += Other.Findings;
        DecodedInstructions += Other.DecodedInstructions;
        SkippedWords += Other.SkippedWords;
        TrailingBytes += Other.TrailingBytes;
        for (const auto &[MatchedRule, Hits] : Other.RuleHits)
            RuleHits[MatchedRule] += Hits;
    }

    bool hasFindings() const {
        return Findings != 0;
    }

    void report(raw_ostream &Output) const {
        SmallVector<std::tuple<StringRef, uint64_t>> RankedRuleHits;
        RankedRuleHits.reserve(RuleHits.size());
        for (const auto &ID : RuleOrder)
            if (const uint64_t Hits = RuleHits.lookup(ID))
                RankedRuleHits.emplace_back(ID, Hits);

        stable_sort(RankedRuleHits, [](const auto &LHS, const auto &RHS) {
            return std::get<1>(LHS) > std::get<1>(RHS);
        });

        const unsigned HitWidth =
            !RankedRuleHits.empty()
                ? static_cast<unsigned>(utostr(std::get<1>(RankedRuleHits.front())).size())
                : 1;

        Output << Findings << " finding(s)\n";
        for (const auto &[ID, Hits] : RankedRuleHits) {
            const std::string HitText = utostr(Hits);
            Output << '\t' << right_justify(HitText, HitWidth) << '\t' << ID << '\n';
        }

        if (SkippedWords || TrailingBytes) {
            Output << "Scan incomplete:";
            if (SkippedWords)
                Output << ' ' << SkippedWords << " undecodable word(s) skipped";
            if (SkippedWords && TrailingBytes)
                Output << ';';
            if (TrailingBytes)
                Output << ' ' << TrailingBytes << " trailing byte(s) ignored";
            Output << ".\n";
        }
    }

  private:
    uint64_t Findings = 0;
    uint64_t DecodedInstructions = 0;
    uint64_t SkippedWords = 0;
    uint64_t TrailingBytes = 0;
    SmallVector<StringRef, 0> RuleOrder;
    DenseMap<StringRef, uint64_t> RuleHits;
};

static bool validateOptions() {
    if (opts::InputFile.empty()) {
        printError("no input file");
        return false;
    }
    if (opts::InputFormat == InputFormat::Raw) {
        if (opts::Arch.getNumOccurrences() == 0) {
            printError("--arch is required with --input-format=raw");
            return false;
        }
    } else if (opts::InputFormat == InputFormat::Elf) {
        if (opts::Arch.getNumOccurrences() != 0) {
            printError("--arch is valid only with --input-format=raw");
            return false;
        }
        if (opts::BaseAddress.getNumOccurrences() != 0) {
            printError("--base-address is valid only with --input-format=raw");
            return false;
        }
    }
    const bool Excluding =
        opts::Exclude.getNumOccurrences() != 0 || opts::ExcludeFile.getNumOccurrences() != 0;
    const bool Filtering =
        opts::Filter.getNumOccurrences() != 0 || opts::FilterFile.getNumOccurrences() != 0;
    if (Excluding && Filtering) {
        printError("--exclude{,-file} and --filter{,-file} are mutually exclusive");
        return false;
    }
    return true;
}

static bool detectColors(raw_ostream &OS) {
    return WithColor::defaultAutoDetectFunction()(OS);
}

static Expected<StatsReport> renderRegion(const RuleManager &Manager, const TargetDescription &TD,
                                          const Decoder &Dec, StringRef Name,
                                          ArrayRef<uint8_t> Bytes, uint64_t Address,
                                          const FunctionSymbols *FS) {
    Expected<ScannedRegion> Region = ScannedRegion::create(TD, Dec, Bytes, Address);
    if (auto E = Region.takeError())
        return E;

    const RegionSummary Summary = Region->summarize();
    {
        std::lock_guard<std::mutex> Lock(OutputMutex);
        printRegionWarnings(errs(), Name, *Region, Summary);
    }

    StatsReport SR(Manager);
    Expected<uint64_t> FindingCount = Region->runRules(Manager, [&](const Finding &F) {
        {
            std::lock_guard<std::mutex> Lock(OutputMutex);
            printFinding(outs(), TD, Dec, *Region, Name, FS, F);
        }
        SR.addRuleHit(F.MatchedRule);
    });

    if (!FindingCount)
        return FindingCount.takeError();

    SR.add(Summary, *FindingCount);
    return SR;
}

static std::unique_ptr<ArchSpec> makeArchSpec(const ArchQuery &AQ) {
    std::unique_ptr<ArchSpec> AS;
#define LOONGLINT_ARCH(ArchName)                                                                   \
    if (!AS)                                                                                       \
        loonglint::ArchName::queryArchSpec(AS, AQ);
#include "loonglint/ArchConfig.def"
#undef LOONGLINT_ARCH
    return AS;
}

static Expected<StatsReport> lintRaw(MemoryBufferRef Buffer, const RuleFilter &Filter) {
    if (opts::Arch.empty())
        return createStringError("--arch is required for raw input");

    const ArchQuery AQ = {ArchQuery::Raw{opts::Arch}};
    std::unique_ptr<ArchSpec> AS = makeArchSpec(AQ);
    if (!AS)
        return createStringError("unknown architecture '%s'", opts::Arch.c_str());

    Expected<TargetDescription> TD = TargetDescription::create(*AS);
    if (auto E = TD.takeError())
        return E;

    const bool OutUseColor = detectColors(outs());
    Expected<Decoder> Dec = Decoder::create(*TD, OutUseColor);
    if (auto E = Dec.takeError())
        return E;

    RuleManager Manager(*TD, Filter);
    return renderRegion(Manager, *TD, *Dec, "<raw>", arrayRefFromStringRef(Buffer.getBuffer()),
                        opts::BaseAddress, nullptr);
}

struct SectionJob {
    StringRef Name;
    ArrayRef<uint8_t> Bytes;
    uint64_t Address;
    std::optional<Expected<StatsReport>> Result;
};

static Expected<StatsReport> lintELF(MemoryBufferRef Buffer, const RuleFilter &Filter) {
    Expected<std::unique_ptr<object::ObjectFile>> Object =
        object::ObjectFile::createObjectFile(Buffer);
    if (auto E = Object.takeError())
        return createStringError("cannot open '%s' as an object file: %s", opts::InputFile.c_str(),
                                 toString(std::move(E)).c_str());

    auto *const TheELF = dyn_cast<object::ELFObjectFileBase>(Object->get());
    if (!TheELF)
        return createStringError("unsupported input format for '%s': expected ELF",
                                 opts::InputFile.c_str());

    Expected<SubtargetFeatures> Features = TheELF->getFeatures();
    if (auto E = Features.takeError())
        return E;

    if (!is_contained({ELF::ET_EXEC, ELF::ET_DYN}, TheELF->getEType()))
        return createStringError("unsupported ELF type in '%s': expected ET_EXEC or ET_DYN",
                                 opts::InputFile.c_str());

    if (!TheELF->isLittleEndian())
        return createStringError("big-endian ELF '%s' is not supported", opts::InputFile.c_str());

    const ArchQuery AQ = {
        ArchQuery::ELF{TheELF->getEMachine(), TheELF->is64Bit(), std::move(*Features)}};
    std::unique_ptr<ArchSpec> AS = makeArchSpec(AQ);
    if (!AS)
        return createStringError("unsupported ELF machine in '%s'", opts::InputFile.c_str());

    Expected<TargetDescription> TD = TargetDescription::create(*AS);
    if (auto E = TD.takeError())
        return E;

    const bool OutUseColor = detectColors(outs());
    const uint8_t ABIVersion = TheELF->getEIdentABIVersion();

    RuleManager Manager(*TD, Filter);

    // [start, end)
    const SmallVector<std::pair<uint64_t, uint64_t>> TextRanges = map_to_vector(
        make_filter_range(
            Object->get()->sections(),
            [](const auto &Section) { return Section.isText() && Section.getSize() != 0; }),
        [](const auto &Section) {
            return std::make_pair(Section.getAddress(), Section.getAddress() + Section.getSize());
        });
    const FunctionSymbols FS = FunctionSymbols::create(*TheELF, TextRanges);

    StatsReport SR(Manager);

    const auto runJobs = // NOLINT(readability-identifier-naming)
        [&](MutableArrayRef<SectionJob> Jobs) {
            parallelForEach(Jobs, [&](SectionJob &Job) {
                static thread_local std::optional<Decoder> Dec;
                if (!Dec) {
                    Expected<Decoder> Created = Decoder::create(*TD, OutUseColor);
                    if (!Created) {
                        Job.Result.emplace(Created.takeError());
                        return;
                    }
                    // HACK: Theoretically we should set attribute first then emplace, but since
                    // lambda invocations are serial within one thread, it should be fine.
                    Dec.emplace(std::move(*Created));
                    Dec->setABIVersion(ABIVersion);
                }
                Expected<StatsReport> RegionSR =
                    renderRegion(Manager, *TD, *Dec, Job.Name, Job.Bytes, Job.Address, &FS);
                Job.Result.emplace(std::move(RegionSR));
            });

            Error E = Error::success();
            for (SectionJob &Job : Jobs) {
                assert(Job.Result && "Unfinished job");
                if (*Job.Result)
                    SR.add(Job.Result->get());
                else
                    E = joinErrors(std::move(E), Job.Result->takeError());
            }
            return E;
        };

    SmallVector<SectionJob> Jobs;
    bool HasCode = false;
    for (const auto &Section : Object->get()->sections()) {
        if (!Section.isText() || Section.getSize() == 0)
            continue;

        Expected<StringRef> Name = Section.getName();
        if (auto E = Name.takeError())
            return E;
        Expected<StringRef> Contents = Section.getContents();
        if (auto E = Contents.takeError())
            return E;
        if (Contents->empty())
            continue;

        HasCode = true;
        Jobs.emplace_back(*Name, arrayRefFromStringRef(*Contents), Section.getAddress());
    }
    if (Error E = runJobs(Jobs))
        return std::move(E);

    if (!HasCode)
        return createStringError("no non-empty executable sections in '%s'",
                                 opts::InputFile.c_str());
    return SR;
}

static Expected<std::unique_ptr<MemoryBuffer>> readInput() {
    ErrorOr<std::unique_ptr<MemoryBuffer>> Buffer =
        MemoryBuffer::getFile(opts::InputFile, /*IsText=*/false,
                              /*RequiresNullTerminator=*/false);
    if (!Buffer)
        return createStringError(Buffer.getError(), "cannot read '%s'", opts::InputFile.c_str());
    if ((*Buffer)->getBufferSize() == 0)
        return createStringError("input '%s' is empty", opts::InputFile.c_str());
    return std::move(*Buffer);
}

static Expected<RuleFilter> buildRuleFilter() {
    const bool IsExclusion = opts::Filter.empty() && opts::FilterFile.empty();

    SmallVector<std::unique_ptr<MemoryBuffer>> FileBuffers;
    // Views into |opts::Exclude| or |opts::Filter| and elements from |FileBuffers|.
    SmallVector<StringRef> Patterns =
        to_vector_of<StringRef>(IsExclusion ? opts::Exclude : opts::Filter);

    for (const auto &Path : IsExclusion ? opts::ExcludeFile : opts::FilterFile) {
        ErrorOr<std::unique_ptr<MemoryBuffer>> Buffer = MemoryBuffer::getFileAsStream(Path);
        if (!Buffer)
            return createStringError(Buffer.getError(), "cannot read file '%s'", Path.c_str());
        StringRef Contents = (*Buffer)->getBuffer();
        // Ensure that |Buffer| lives long enough by remembering it.
        FileBuffers.emplace_back(std::move(*Buffer));

        const StringRef EOL = Contents.detectEOL();

        StringRef Line;
        while (!Contents.empty()) {
            std::tie(Line, Contents) = Contents.split(EOL);
            Line = Line.trim();
            if (Line.empty() || Line.front() == '#') // Comments
                continue;
            Patterns.emplace_back(Line);
        }
    }

    return RuleFilter::create(IsExclusion, Patterns);
}

static Expected<StatsReport> lintInput(const RuleFilter &Filter) {
    Expected<std::unique_ptr<MemoryBuffer>> Buffer = readInput();
    if (auto E = Buffer.takeError())
        return E;

    const MemoryBufferRef Ref = (*Buffer)->getMemBufferRef();

    switch (opts::InputFormat.getValue()) {
    case InputFormat::Auto:
        switch (identify_magic((*Buffer)->getBuffer())) {
        case file_magic::elf:
        case file_magic::elf_relocatable:
        case file_magic::elf_executable:
        case file_magic::elf_shared_object:
        case file_magic::elf_core:
            return lintELF(Ref, Filter);
        default:
            return lintRaw(Ref, Filter);
        }
    case InputFormat::Elf:
        return lintELF(Ref, Filter);
    case InputFormat::Raw:
        return lintRaw(Ref, Filter);
    }
    llvm_unreachable("unhandled input format");
}

int main(int argc, char **argv) {
    InitLLVM TheInitLLVM(argc, argv);

    cl::HideUnrelatedOptions({&opts::LoongLintCategory, &getColorCategory()});
    cl::SetVersionPrinter(printVersion);
    if (!cl::ParseCommandLineOptions(argc, argv, "Lint machine code from binaries\n", &errs()))
        return 2;
    if (!validateOptions())
        return 2;
    parallel::strategy = hardware_concurrency(opts::Threads);

    Expected<RuleFilter> TheRuleFilter = buildRuleFilter();
    if (auto E = TheRuleFilter.takeError()) {
        printError(toString(std::move(E)));
        return 2;
    }

#define LOONGLINT_ARCH(ArchName)                                                                   \
    LLVMInitialize##ArchName##TargetInfo();                                                        \
    LLVMInitialize##ArchName##TargetMC();                                                          \
    LLVMInitialize##ArchName##Disassembler();
#include "loonglint/ArchConfig.def"
#undef LOONGLINT_ARCH

    Expected<StatsReport> SR = lintInput(*TheRuleFilter);
    if (auto E = SR.takeError()) {
        printError(toString(std::move(E)));
        return 2;
    }
    SR->report(outs());
    return SR->hasFindings() ? 1 : 0;
}
