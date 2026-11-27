// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOONGLINT_IMMENGINE_IMMENGINE_HPP
#define LOONGLINT_IMMENGINE_IMMENGINE_HPP

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCRegister.h"
#include "llvm/Support/KnownBits.h"

#include <cstdint>

namespace loonglint {

class ImmSema;
class ScannedRegion;

class ImmEngine {
  public:
    class KnownBitsProvider {
      public:
        llvm::KnownBits get(llvm::MCRegister Reg) const;

      private:
        friend class ImmEngine;

        KnownBitsProvider(const llvm::SmallDenseMap<llvm::MCRegister, llvm::KnownBits> &Row,
                          const ImmSema &IS);

        const llvm::SmallDenseMap<llvm::MCRegister, llvm::KnownBits> &Row;
        const ImmSema &IS;
    };

    ImmEngine(const ScannedRegion &Region, const ImmSema &IS, unsigned Depth);

    llvm::KnownBits queryAfter(llvm::MCRegister Reg, uint64_t Address) const;

  private:
    class State {
      public:
        explicit State(const ImmSema &IS, unsigned Depth);

        unsigned getFrontier() const;
        // Move |Frontier| forward by 1.
        void step();
        // Commit the state at |Frontier| to |Frontier+1|.
        void commit();
        // Reset the state at |Frontier| to all-unknown.
        void reset();
        // Transition the state at |Frontier|, according to |Inst|.
        void transition(const llvm::MCInst &Inst);
        llvm::KnownBits valueAt(llvm::MCRegister Reg, unsigned Cell) const;

      private:
        const ImmSema &IS;
        // Number of the max active DP rows. Queries can only be made on cells within
        // [Frontier-Depth, Frontier).
        unsigned Depth;
        // Cells before |Frontier| have register states settled.
        unsigned Frontier = 0;
        // The active DP rows. All-unknown registers, which should be the majority, does NOT earn a
        // place here. |Depth+1| cells.
        llvm::SmallVector<llvm::SmallDenseMap<llvm::MCRegister, llvm::KnownBits>, 0> Rows;
    };

    void advanceTo(unsigned Cell) const;

    const ScannedRegion &Region;
    mutable State State;
};

} // namespace loonglint

#endif
