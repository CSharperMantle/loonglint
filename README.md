# LoongLint

<p align="center">
  <img src="assets/icon/loonglint.svg" alt="LoongLint logo" width="256px">
</p>

LoongLint (also stylized as "loonglint" and "LOONGLINT" in the source code) checks [LoongArch](https://docs.kernel.org/arch/loongarch/introduction.html) and [RISC-V](https://docs.riscv.org/reference/isa/unpriv/unpriv-index.html) binaries for common optimizable peephole patterns. Thanks to LLVM's analysis facilities, it can be generalized to any architectures LLVM supports.

<p align="center">
  <img src="assets/img/screenshot-loonglint.webp" alt="A screenshot of LoongLint linting itself">
</p>

## Overview

This is a peephole linter for LoongArch{32S,64} and RV{32,64} ELF and raw binaries. It scans the input binary, linearly, for pre-defined patterns that are often optimizable. For example, the following two-instruction sequences can be fused into one:

```asm
addi.d $t0, $t0, 8
ld.d $t0, $t0, 0

# ->

ld.d $t0, $t0, 8
```

For a list of implemented peephole rules, please refer to [RULES.md](./RULES.md).

Note that due to the intrinsic limitation of linear scan, there might be false positives due to unrecognized entries. Please take the lint results with a grain of salt.

This project is inspired by [gaul/armlint](https://github.com/gaul/armlint). The disassembly and analysis infrastructure is provided by [LLVM](https://llvm.org/). Matching is done by a [BOLT](https://github.com/llvm/llvm-project/blob/main/bolt/README.md)-inspired DSL.

## Optimization showcase

The following is a list of optimization opportunities found with the help of LoongLint. Note that this list is not complete and will be amended from time to time.

### [SpiderMonkey](https://spidermonkey.dev/)

* [Bug 2066681](https://bugzil.la/2066681): Stop generating no-op self addi.d
* [Bug 2066686](https://bugzil.la/2066686): Fuse or32+not32 into NOR in EmitInitDependentStringBase
* [Bug 2067472](https://bugzil.la/2067472): Refactor to use a more idiomatic `move`-ing pattern
* [Bug 2067473](https://bugzil.la/2067473): Optimize BaseIndex-shaped ma_{load,store} with offset == 0 and scale == 1
* [Bug 2070770](https://bugzil.la/2070770): Use elidable moves more in word-sized arithmetic when applicable
* [Bug 2070557](https://bugzil.la/2070557): (RISC-V) Elide redundant no-op `mv`-like instructions when applicable

### [V8](https://v8.dev/)

* [Change 8680418](https://crrev.com/c/v8/v8/+/8680418): Return early on empty DoubleRegisterList in {Push,Pop}All
* [Change 8866502](https://crrev.com/c/v8/v8/+/8866502): Use elidable Move in MacroAssembler::MoveObjectAndSlot
* [Change 8867709](https://crrev.com/c/v8/v8/+/8867709): Delegate large offset adjustment to Ld_wu in PushBacktrack
* [Change 8868533](https://crrev.com/c/v8/v8/+/8868533): Delegate Add_d(rd, rs, 0) to Move(rd, rs)

## Installation

### From source

LoongLint is designed to build [as an external project](https://llvm.org/docs/CMake.html#:~:text=LLVM_EXTERNAL_PROJECTS) for LLVM.

Get a modern C++ toolchain that supports C++20. If your compiler can build modern LLVM, it's likely usable here as well.

Set the variable `LLVM_PROJECT` to a source clone of <https://github.com/llvm/llvm-project/>. Then configure and build as usual:

```sh
cd loonglint
cmake \
	-S "$LLVM_PROJECT"/llvm \
	-B build \
	-G Ninja \
	-DLLVM_EXTERNAL_PROJECTS='loonglint' \
	-DLLVM_EXTERNAL_LOONGLINT_SOURCE_DIR="$(pwd)" \
	-DLLVM_TARGETS_TO_BUILD='LoongArch' \
	-DCMAKE_EXPORT_COMPILE_COMMANDS=ON
ninja -C build
```

A sufficiently bleeding-edge version is needed. There's a GitHub Actions workflow running once per day to check LoongLint's compilation compatibility with [llvm/llvm-project's main branch](https://github.com/llvm/llvm-project/tree/main). Each job denotes the LLVM commit being checked in its "build summary" section.

[![LLVM main compat check](https://github.com/CSharperMantle/loonglint/actions/workflows/llvm-compat.yml/badge.svg)](https://github.com/CSharperMantle/loonglint/actions/workflows/llvm-compat.yml)

At the time of writing, the developing LLVM version is 24.0.0.

## License

Copyright (c) 2026 Rong Bao <<rong.bao@csmantle.top>>.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful, but **WITHOUT ANY WARRANTY**; without even the implied warranty of **MERCHANTABILITY** or **FITNESS FOR A PARTICULAR PURPOSE**. See the GNU General Public License for more details.

You should have received [a copy](./LICENSE) of the GNU General Public License along with this program. If not, see <https://www.gnu.org/licenses/>.

Some parts of the program are Derivative Works of the LLVM source. Each of such source is indicated by special comment headers. Please see [LICENSE-LLVM](./LICENSE-LLVM) for licensing information of such content.

The [icon](assets/icon/loonglint.svg) for this project ("the LoongLint logo") is a Modified Version of the Noto Emoji Fonts (<https://github.com/googlefonts/noto-emoji>). Noto Emoji Fonts are authored by Google LLC and licensed under the SIL Open Font License Version 1.1. Thus, the LoongLint logo is also licensed under the OFL v1.1. Other files under [assets/icon/](assets/icon/) are the Original Version of Noto Emoji Fonts to preserve provenance.
