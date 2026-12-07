## LA32 copy idioms that are not the canonical `move` spelling.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch32-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=_start %t.o -o %t.exe
# RUN: not loonglint %t.exe | FileCheck %s

# CHECK-COUNT-16: [loongarch:integer/foreign-moving-idiom]
# CHECK: 16 finding(s)
# CHECK: 16 loongarch:integer/foreign-moving-idiom

.text
.globl _start
_start:
  ori        $t0, $t1, 0
  xori       $t2, $t3, 0
  addi.w     $t4, $t5, 0
  add.w      $s0, $s1, $zero
  sub.w      $a2, $a3, $zero
  sll.w      $a4, $a5, $zero
  srl.w      $a6, $a7, $zero
  sra.w      $t0, $s2, $zero
  rotr.w     $t1, $s3, $zero
  slli.w     $t2, $s4, 0
  srli.w     $t3, $s5, 0
  srai.w     $t4, $s6, 0
  rotri.w    $t5, $s7, 0
  bstrins.w  $a2, $a3, 31, 0
  bstrpick.w $a4, $a5, 31, 0
  bytepick.w $a6, $a0, $a1, 0
