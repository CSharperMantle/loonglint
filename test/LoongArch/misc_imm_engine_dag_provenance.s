## SPDX-License-Identifier: GPL-3.0-or-later
## Assisted-by: glm-5.3-flash max (provider: https://www.bigmodel.cn/glm-coding; agent: Pi.dev 1.6.1)
##
## Demonstrate LoongLint under-reporting the context of a materialized
## foldable constant (reg-to-imm-field): the display shows one context
## line, while the fold spans three instructions.

# RUN: llvm-mc -triple=loongarch64-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld --entry=mix %t.o -o %t.exe
# RUN: not loonglint --input-format=elf %t.exe | FileCheck %s

# CHECK:      [loongarch:integer/reg-to-imm-field]
# CHECK-NEXT:     0x{{[0-9a-f]+}}   addi.d  $a0, $zero, 31
# CHECK-NEXT:     ...
# CHECK-NEXT:     0x{{[0-9a-f]+}}   slli.w  $s3, $a0, 0
# CHECK-NEXT:   - 0x{{[0-9a-f]+}}   xor     $a0, $t6, $s3
# CHECK-NEXT:   + 0x{{[0-9a-f]+}}   xori    $a0, $t6, 31

.text
.globl mix
mix:
.Lbegin:
    srli.w   $a0, $a3, 0x1
    addi.d   $t3, $zero, 25
    sub.w    $t3, $t3, $a0
    addi.d   $a0, $zero, 31
    slli.w   $t6, $a3, 0
    slli.w   $s3, $a0, 0
    xor      $a0, $t6, $s3
    sltu     $a0, $zero, $a0
    jirl     $zero, $ra, 0
