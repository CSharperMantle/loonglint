## Reject consumers with no rewritable source operand.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch64-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=_start %t.o -o %t.exe
# RUN: loonglint --filter '^loongarch:integer/zero-consumer$' %t.exe | FileCheck %s

# CHECK: 0 finding(s)

.text
.globl _start
_start:
  or $a0, $zero, $zero
  amcas.w $a0, $a1, $a2
  or $a0, $zero, $zero
  .word 0x38611144
  or $t8, $zero, $zero
  add.w $t8, $a1, $a2
  ori $a0, $zero, 0
  lu32i.d $a0, 8
  li.d $t1, 42
  li.d $t0, 0
1:
  bgeu $t0, $t1, 2f
  addi.d $t0, $t0, 1
  b 1b
2:
  ## ImmEngine features
  ori $t7, $zero, 0
  addi.w $t7, $zero, 1
  st.w $t7, $t1, 12
  ori $t6, $zero, 0
  .word 0xdeadbeef
  st.w $t6, $t1, 16
  ori $t5, $zero, 0
1:
  add.w $a5, $t5, $a6
  b 1b
  ori $t4, $zero, 0
  beq $a6, $a7, 8
  nop
  nop
  st.w $t4, $t1, 20
  add.d $t2, $a1, $a2
  andi $t2, $t2, 1
  st.w $t2, $t1, 24
  add.d $t3, $a1, $a1
  andi $t3, $t3, 3
  st.w $t3, $t1, 32
