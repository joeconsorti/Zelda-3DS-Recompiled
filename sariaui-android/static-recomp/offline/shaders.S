// SPDX-License-Identifier: GPL-2.0-or-later
.section .rodata.saria,"a",%progbits
.balign 16
.global saria_shader_words
.hidden saria_shader_words
saria_shader_words:
#ifdef ZELDA_LOCAL_RENDERER
.incbin "common/shaders.bin"
#else
.incbin "shaders.bin"
#endif
.size saria_shader_words,.-saria_shader_words
.section .note.GNU-stack,"",%progbits
