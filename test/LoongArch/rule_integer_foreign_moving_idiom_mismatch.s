## Reject near misses: wrong immediates, non-zero sources, LA64 word forms (sext.w), canonical moves.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch64-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=_start %t.o -o %t.exe
# RUN: loonglint %t.exe | FileCheck %s

# CHECK: 0 finding(s)

.text
.globl _start
_start:
  ori        $t0, $t1, 1
  xori       $t2, $t3, 1
  addi.d     $t4, $t5, 1
  add.d      $s0, $s1, $a0
  slli.d     $a2, $a3, 1
  bstrins.d  $a4, $a5, 62, 0
  bstrpick.d $a6, $a7, 63, 1
  bytepick.d $t0, $a0, $a1, 1
  addi.w     $t2, $t3, 0
  slli.w     $t4, $t5, 0
  bstrpick.w $s0, $s1, 31, 0
  move       $a2, $a3
  or         $a4, $a5, $zero
