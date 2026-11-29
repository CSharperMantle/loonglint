## LA32 exercise for integer/reg-to-imm-field: the .W rows; .D and LDX/STX
## rows are unreachable because the LA32 decoder rejects those encodings.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch32-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=_start %t.o -o %t.exe
# RUN: not loonglint --filter '^loongarch:integer/reg-to-imm-field$' %t.exe | FileCheck %s

# CHECK-COUNT-5: [loongarch:integer/reg-to-imm-field]
# CHECK: 5 finding(s)
# CHECK: 5 loongarch:integer/reg-to-imm-field

.text
.globl _start
_start:
  addi.w $t2, $zero, 100
  add.w $t0, $t1, $t2
  ori $t2, $zero, 4095
  and $t0, $t1, $t2
  ori $t2, $zero, 255
  or $t0, $t1, $t2
  addi.w $t2, $zero, -2048
  slt $t0, $t1, $t2
  addi.w $t2, $zero, 5
  sll.w $t0, $t1, $t2
