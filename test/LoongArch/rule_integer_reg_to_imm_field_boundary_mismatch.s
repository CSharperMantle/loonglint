## Boundary near-misses for integer/reg-to-imm-field: consumers of registers
## that are unknown because they predate the scanned span.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch64-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=_start %t.o -o %t.exe
# RUN: loonglint --filter '^loongarch:integer/reg-to-imm-field$' %t.exe | FileCheck %s

# CHECK: 0 finding(s)

.text
.globl _start
_start:
  add.w $t0, $a0, $a1
  sll.w $t2, $a0, $a1
  ldx.w $t3, $a0, $a1
