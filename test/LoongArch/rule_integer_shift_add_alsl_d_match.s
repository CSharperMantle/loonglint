## Match LA64 shift-plus-ADD pairs representable by ALSL.D.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch64-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=_start %t.o -o %t.exe
# RUN: not loonglint --filter '^loongarch:integer/shift-add-alsl-d$' %t.exe | FileCheck %s

# CHECK-COUNT-4: [loongarch:integer/shift-add-alsl-d]
# CHECK: 4 finding(s)
# CHECK: 4 loongarch:integer/shift-add-alsl-d

.text
.globl _start
_start:
  slli.d $t0, $a0, 1
  add.d $t0, $t0, $a1
  slli.d $t1, $a2, 4
  add.d $t1, $a3, $t1
  slli.d $a4, $a4, 2
  add.d $a4, $a4, $a5
  slli.d $t2, $a6, 3
  add.d $t2, $t2, $a6
