// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_DECODER_HPP
#define LOONGLINT_DECODER_HPP

#include "loonglint/DisassemblerTarget.hpp"

#include "llvm/ADT/ArrayRef.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDisassembler/MCDisassembler.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstPrinter.h"
#include "llvm/MC/MCInstrAnalysis.h"
#include "llvm/Support/Error.h"

#include <cstdint>
#include <memory>
#include <optional>

namespace loonglint {

class Decoder {
  public:
    static llvm::Expected<Decoder> create(const DisassemblerTarget &DT, bool UseColor);

    void setABIVersion(unsigned Version);
    std::optional<DecodedInstruction> decodeInst(llvm::ArrayRef<uint8_t> Bytes,
                                                 uint64_t Address) const;
    void printInst(const llvm::MCInst &MI, uint64_t Address, llvm::raw_ostream &Output) const;
    llvm::MCInstrAnalysis &getMIA() const;

  private:
    explicit Decoder(const DisassemblerTarget &DT) : DT(DT) {}

    const DisassemblerTarget &DT;
    std::unique_ptr<llvm::MCContext> Ctx;
    std::unique_ptr<llvm::MCInstrAnalysis> MIA;
    std::unique_ptr<llvm::MCInstPrinter> InstPrinter;
    std::unique_ptr<llvm::MCDisassembler> Disasm;
};

} // namespace loonglint

#endif
