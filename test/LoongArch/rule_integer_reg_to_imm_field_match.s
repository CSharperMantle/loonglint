## Exercise every RR->RI row of integer/reg-to-imm-field, both commutation
## orders, the partial-known shapes, and the full-zero cession to
## integer/zero-consumer.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch64-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=_start %t.o -o %t.exe
# RUN: not loonglint --filter '^loongarch:integer/reg-to-imm-field$' %t.exe | FileCheck %s

# CHECK-COUNT-30: [loongarch:integer/reg-to-imm-field]
# CHECK: 30 finding(s)
# CHECK: 30 loongarch:integer/reg-to-imm-field

.text
.globl _start
_start:
  ## ADD.W: rk constant, full case and commuted case.
  addi.w $t2, $zero, 100
  add.w $t0, $t1, $t2
  addi.w $t3, $zero, -1
  add.w $t0, $t3, $t1
  ## ADD.D: si12 upper edge.
  addi.d $t2, $zero, 2047
  add.d $t0, $t1, $t2
  ## SLT/SLTU: si12 lower edge; SLTUI keeps the sign-extended threshold.
  addi.w $t2, $zero, -2048
  slt $t0, $t1, $t2
  sltu $t0, $t1, $t2
  ## AND/OR/XOR: ui12 edges.
  ori $t2, $zero, 4095
  and $t0, $t1, $t2
  ori $t2, $zero, 255
  or $t0, $t1, $t2
  ori $t2, $zero, 4095
  xor $t0, $t1, $t2
  ## SLL.W.
  lu12i.w $t2, 1
  ori $t2, $t2, 1
  sll.w $t0, $t1, $t2
  ## SRL.W/SRA.W/ROTR.W: full-width constants used as shift amounts.
  addi.w $t2, $zero, 5
  srl.w $t0, $t1, $t2
  addi.w $t2, $zero, 31
  sra.w $t0, $t1, $t2
  addi.w $t2, $zero, 3
  rotr.w $t0, $t1, $t2
  ## SLL.D/SRL.D/SRA.D/ROTR.D: ui6.
  addi.w $t2, $zero, 33
  sll.d $t0, $t1, $t2
  addi.w $t2, $zero, 63
  srl.d $t0, $t1, $t2
  addi.w $t2, $zero, 1
  sra.d $t0, $t1, $t2
  addi.w $t2, $zero, 32
  rotr.d $t0, $t1, $t2
  ## LDX.W: constant index, then constant base.
  addi.d $t2, $zero, 8
  ldx.w $t0, $t1, $t2
  addi.d $t1, $zero, 16
  ldx.w $t0, $t1, $a1
  ## LDX.D: si12 lower edge.
  addi.d $t2, $zero, -2048
  ldx.d $t0, $t1, $t2
  ## LDX.B/LDX.BU/LDX.H/LDX.HU/LDX.WU
  ori $t2, $zero, 1
  ldx.b $t0, $t1, $t2
  ori $t2, $zero, 2
  ldx.bu $t0, $t1, $t2
  ori $t2, $zero, 3
  ldx.h $t0, $t1, $t2
  ori $t2, $zero, 4
  ldx.hu $t0, $t1, $t2
  ori $t2, $zero, 5
  ldx.wu $t0, $t1, $t2
  ## STX.B/STX.H/STX.W/STX.D
  ori $t2, $zero, 7
  stx.b $t4, $t1, $t2
  ori $t2, $zero, 9
  stx.h $t4, $t1, $t2
  ori $t2, $zero, 11
  stx.w $t4, $t1, $t2
  ori $t2, $zero, 13
  stx.d $t4, $t1, $t2
  ## Partial-zero: low 32 bits known zero, high bits unknown.
  slli.d $t2, $a1, 32
  add.w $t0, $t1, $t2
  ## Both operands constant: one finding, rk slot preferred.
  addi.w $t2, $zero, 1
  addi.w $t3, $zero, 2
  add.w $t0, $t2, $t3
