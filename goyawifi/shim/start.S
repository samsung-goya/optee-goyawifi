/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * S-Boot to OP-TEE shim for PXA988/PXA986.
 *
 * Looks like a zImage to S-Boot. Position independent: S-Boot's load address
 * is not relied on. The packer (goyawifi/mkbootimg.sh) fills in the
 * parameter words. MMU and caches are off throughout.
 */
	.arch armv7-a
	.arch_extension sec
	.syntax unified
	.arm
	.section .head, "ax"
	.globl _start
_start:
	.rept 8
	nop
	.endr
	b	1f
	.word	0x016f2818		@ zImage magic
	.word	0			@ start
	.word	0			@ end: image size, set by the packer
	.globl shim_params
shim_params:				@ 0x30: struct shim_params
	.fill	8, 4, 0
1:
	cpsid	aif, #0x13
	mov	r4, r0
	mov	r5, r1
	mov	r6, r2
	ldr	sp, =0x080ffff0		@ scratch in the reserved pm@8000000 area
	mov	r0, #0
	mcr	p15, 0, r0, c7, c5, 0	@ ICIALLU
	mcr	p15, 0, r0, c7, c5, 6	@ BPIALL
	dsb
	isb
	mrc	p15, 0, r7, c12, c0, 0	@ save VBAR
	adr	r0, vectors
	mcr	p15, 0, r0, c12, c0, 0
	isb
	adr	r0, _start
	mov	r1, r5
	mov	r2, r6
	bl	shim_main		@ r0 = entry, r1 = NS entry or 0
	mcr	p15, 0, r7, c12, c0, 0
	mov	r3, #0
	mcr	p15, 0, r3, c7, c5, 0
	mcr	p15, 0, r3, c7, c5, 6
	dsb
	isb
	mov	ip, r0
	mov	lr, r1			@ OP-TEE takes the NS entry from lr
	mov	r0, r4
	mov	r1, r5
	mov	r2, r6
	bx	ip

/* Probe reads load r0; a fault returns a marker instead. */
	.balign	32
vectors:
	b	.
	b	undef
	b	.
	b	.
	b	dabt
	b	.
	b	.
	b	.
undef:	ldr	r0, =0xdead0bad
	movs	pc, lr
dabt:	ldr	r0, =0xdeadab07
	subs	pc, lr, #4

/* u32 probe_read(u32 addr) */
	.globl	probe_read
probe_read:
	ldr	r0, [r0]
	dsb
	bx	lr

	.macro	cp15 name, op1, crn, crm, op2
	.globl	\name
\name:	mrc	p15, \op1, r0, \crn, \crm, \op2
	bx	lr
	.endm
	cp15	read_sctlr, 0, c1, c0, 0
	cp15	read_actlr, 0, c1, c0, 1
	cp15	read_scr, 0, c1, c1, 0
	cp15	read_nsacr, 0, c1, c1, 2
	cp15	read_pcr, 0, c15, c0, 0
	cp15	read_diag, 0, c15, c0, 1
	cp15	read_mpidr, 0, c0, c0, 5
	.ltorg
