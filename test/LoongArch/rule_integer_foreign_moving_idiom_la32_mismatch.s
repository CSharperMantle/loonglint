## Reject LA32 near misses: wrong immediates and non-zero sources.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch32-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=_start %t.o -o %t.exe
# RUN: loonglint %t.exe | FileCheck %s

# CHECK: 0 finding(s)

.text
.globl _start
_start:
  ori        $t0, $t1, 1
  xori       $t2, $t3, 1
  addi.w     $t4, $t5, 1
  add.w      $s0, $s1, $a0
  slli.w     $a2, $a3, 1
  bstrins.w  $a4, $a5, 30, 0
  bstrpick.w $a6, $a7, 31, 1
  bytepick.w $t0, $a0, $a1, 1
  move       $a2, $a3
  or         $a4, $a5, $zero
