/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Entry for the device benchmark in fm1-emu: the loader jumps to the first byte (a jump over an rts),
 * we set the two stacks and run the benchmark; it ends by calling an address with nothing behind it,
 * which stops the emulator and makes it report the instructions it ran. */
	.section .text.crt0,"ax",@progbits
	.globl _start
_start:
	goto 1f
	rts
1:	cli
	sp = 0x01C7E000
	ssp = 0x01C7F000
	call bench_main
2:	goto 2b
