// SPDX-License-Identifier: GPL-2.0-or-later
// Only the package linker consumes generated code. The Android ELF loader
// installs it directly into an RX segment without a writable code phase.
.section .text.saria,"ax",%progbits
.balign 16
.global saria_code
.hidden saria_code
.type saria_code,%function
saria_code:
.incbin "arm64.bin"
.size saria_code,.-saria_code

.section .rodata.saria,"a",%progbits
.balign 16
.global saria_entries
.hidden saria_entries
saria_entries:
.incbin "entries.bin"
.size saria_entries,.-saria_entries

.balign 16
.global saria_initial_data
.hidden saria_initial_data
saria_initial_data:
.incbin "initial.bin"
.size saria_initial_data,.-saria_initial_data
.section .note.GNU-stack,"",%progbits
