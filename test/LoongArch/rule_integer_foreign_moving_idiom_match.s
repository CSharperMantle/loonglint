## LA64 copy idioms that are not the canonical `move` spelling.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch64-unknown-linux -filetype=obj %s -o %t.o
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
  add.d      $t4, $t5, $zero
  sub.d      $s0, $s1, $zero
  addi.d     $a2, $a3, 0
  sll.d      $a4, $a5, $zero
  srl.d      $a6, $a7, $zero
  sra.d      $t0, $s2, $zero
  rotr.d     $t1, $s3, $zero
  slli.d     $t2, $s4, 0
  srli.d     $t3, $s5, 0
  srai.d     $t4, $s6, 0
  rotri.d    $t5, $s7, 0
  bstrins.d  $a2, $a3, 63, 0
  bstrpick.d $a4, $a5, 63, 0
  bytepick.d $a6, $a0, $a1, 0
