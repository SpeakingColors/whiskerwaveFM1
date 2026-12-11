/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Device benchmark image: code and tables in the app's XIP flash window, data and bss in RAM. */
MEMORY
{
    XIP (rx)  : ORIGIN = 0x02000120, LENGTH = 0x000F0000
    RAM (rwx) : ORIGIN = 0x01C08000, LENGTH = 0x00074000
}
SECTIONS
{
    .text : { KEEP(*(.text.crt0)) *(.text*) . = ALIGN(4); } > XIP
    .rodata : { *(.rodata*) . = ALIGN(4); } > XIP
    .data : { __data_start = .; *(.data*) *(.sdata*) . = ALIGN(4); __data_end = .; } > RAM AT > XIP
    __data_load = LOADADDR(.data);
    .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > RAM
    /DISCARD/ : { *(.comment) *(.note*) }
}
