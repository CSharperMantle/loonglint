## Near-misses for integer/reg-to-imm-field: every constant sits one step
## outside its field, one case per distinct check.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch64-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=_start %t.o -o %t.exe
# RUN: loonglint --filter '^loongarch:integer/reg-to-imm-field$' %t.exe | FileCheck %s

# CHECK: 0 finding(s)

.text
.globl _start
_start:
  ## Full SI12 upper edge: 2048.
  ori $t2, $zero, 2048
  add.d $t0, $t1, $t2
  ## Full SI12 lower edge: -2049 (built without an addi pair on one dest).
  addi.w $t2, $zero, -2048
  addi.w $t2, $t2, -1
  slt $t0, $t1, $t2
  ## Low32 SI12: bits [31:0] equal 2048, not representable.
  ori $t2, $zero, 2048
  add.w $t0, $t1, $t2
  ## UI12 upper edge: 4096.
  lu12i.w $t2, 1
  and $t0, $t1, $t2
  ## Low5 mask incomplete: bits [2:0] unknown after the shift.
  srli.d $t2, $a1, 3
  sll.w $t0, $t1, $t2
  ## Low6 mask incomplete: bits [6:0] unknown.
  srli.d $t2, $a1, 7
  sra.d $t0, $t1, $t2
  ## Memory SI12, load side and store side: 2048.
  ori $t2, $zero, 2048
  ldx.w $t0, $t1, $t2
  stx.w $t4, $t1, $t2
  ## Unknown operands.
  add.w $t0, $a0, $a1
