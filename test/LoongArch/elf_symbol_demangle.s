## Demangle symbol names in finding labels on request.
## SPDX-License-Identifier: GPL-3.0-or-later

# RUN: llvm-mc -triple=loongarch64-unknown-linux -filetype=obj %s -o %t.o
# RUN: ld.lld -Ttext=0x20120 --entry=_Z3foov %t.o -o %t.exe
# RUN: not loonglint %t.exe 2>&1 | FileCheck %s --check-prefix=MANGLED
# RUN: not loonglint --demangle %t.exe 2>&1 | FileCheck %s

# CHECK: foo()+0x0:
# MANGLED: _Z3foov+0x0:

.text
.globl _Z3foov
.type _Z3foov,@function
_Z3foov:
  addi.d $t0, $t0, 8
  ld.d   $t0, $t0, 0
  .size _Z3foov, .-_Z3foov
