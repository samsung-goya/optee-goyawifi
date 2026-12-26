/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Marvell PXA988/PXA986 warm reset entry and core suspend
 */

#include <arm.h>
#include <arm32_macros.S>
#include <asm.S>
#include <generated/asm-defines.h>
#include <kernel/tz_ssvce_def.h>
#include <platform_config.h>

/*
 * Every core comes here from reset (CIU warm reset vector), Secure, with the
 * MMU and caches off. pxa988_resume_flag[cpu] is zero for a core that Linux
 * just turned on, which then boots as a secondary.
 */
FUNC pxa988_warm_entry , : , .identity_map
UNWIND(	.cantunwind)
	cpsid	aif, #CPSR_MODE_SVC
	read_mpidr r4
	and	r4, r4, #1
	ldr	r5, =pxa988_resume_flag
	ldr	r6, [r5, r4, lsl #2]
	cmp	r6, #0
	beq	_start

	mov	r0, #0
	write_iciallu
	write_bpiall
	dsb
	isb

	/* Without the I-cache every instruction below is fetched from DDR. */
	read_sctlr r1
	orr	r1, r1, #(SCTLR_I | SCTLR_Z)
	write_sctlr r1
	isb

	/* Invalidate the L1 D-cache: 32 KiB, 4 ways, 256 sets */
	write_csselr r0
	isb
	mov	r1, #(3 << 30)
1:	mov	r2, #(255 << 5)
2:	orr	r3, r1, r2
	write_dcisw r3
	subs	r2, r2, #(1 << 5)
	bge	2b
	subs	r1, r1, #(1 << 30)
	bcs	1b
	dsb

	/*
	 * After a cluster power-down the first core sets up the SCU and L2.
	 * Both can wake at once. Nothing accesses this lock through a cache.
	 */
	ldr	r2, =pxa988_resume_lock
	mov	r1, #1
	dmb				/* Cortex-A9 erratum 782772 */
3:	ldrex	r0, [r2]
	teq	r0, #0
	wfene
	strexeq	r0, r1, [r2]
	teqeq	r0, #0
	bne	3b
	dmb

	mov_imm	r7, SCU_BASE
	ldr	r0, [r7, #SCU_CTRL]
	tst	r0, #1
	bne	scu_done
	mvn	r0, #0
	str	r0, [r7, #SCU_INV_SEC]
	mov	r0, #SCU_SAC_CTRL_INIT
	str	r0, [r7, #SCU_SAC]
	mov_imm	r0, SCU_NSAC_CTRL_INIT
	str	r0, [r7, #SCU_NSAC]
	ldr	r0, [r7, #SCU_ERRATA744369]
	orr	r0, r0, #1
	str	r0, [r7, #SCU_ERRATA744369]
	dsb
	mov	r0, #SCU_CTRL_INIT
	str	r0, [r7, #SCU_CTRL]
	dsb
scu_done:
	add	r1, r7, #SCU_POWER
	mov	r0, #0
	strb	r0, [r1, r4]
	dsb

	mov_imm	r7, PL310_BASE
	ldr	r0, [r7, #PL310_CTRL]
	tst	r0, #PL310_CTRL_ENABLE_BIT
	bne	l2_done
	mov_imm	r0, PL310_AUX_CTRL_INIT
	str	r0, [r7, #PL310_AUX_CTRL]
	mov	r0, #PL310_TAG_RAM_CTRL_INIT
	str	r0, [r7, #PL310_TAG_RAM_CTRL]
	mov	r0, #PL310_DATA_RAM_CTRL_INIT
	str	r0, [r7, #PL310_DATA_RAM_CTRL]
	mov	r0, #PL310_PREFETCH_CTRL_INIT
	str	r0, [r7, #PL310_PREFETCH_CTRL]
	mov	r0, #PL310_POWER_CTRL_INIT
	str	r0, [r7, #PL310_POWER_CTRL]
	/* Without the filter, DDR accesses leave through the wrong port. */
	mov_imm	r0, PL310_ADDR_FILTER_END_INIT
	str	r0, [r7, #PL310_ADDR_FILTER_END]
	mov	r0, #PL310_ADDR_FILTER_START_INIT
	str	r0, [r7, #PL310_ADDR_FILTER_START]
	/* The contents are still good unless the RAM was powered down too. */
	cmp	r6, #PXA988_RESUME_L2_LOST
	moveq	r0, r7
	bleq	arm_cl2_invbyway
	mov	r0, #PL310_CTRL_ENABLE_BIT
	str	r0, [r7, #PL310_CTRL]
	dsb
l2_done:
	ldr	r2, =pxa988_resume_lock
	mov	r0, #0
	dmb
	str	r0, [r2]
	dsb
	sev

	bl	plat_cpu_reset_early
	clrex

	/* psci_cpu_suspend() ran in monitor mode, on that stack */
	cps	#CPSR_MODE_MON
	b	sm_pm_cpu_resume
END_FUNC pxa988_warm_entry

/*
 * int pxa988_cpu_suspend(uint32_t arg, int (*fn)(uint32_t))
 *
 * sm_pm_cpu_suspend() without the L2 clean by way, which must not run while
 * Linux on the other core uses the L2. Returns 0 after a power-down and -1 if
 * @fn returned. sm_pm_cpu_do_resume() ends with "pop {r4 - r12, pc}".
 */
FUNC pxa988_cpu_suspend , :
UNWIND(	.cantunwind)
	push	{r4 - r12, lr}
	mov	r5, sp
	sub	sp, sp, #SM_PM_CTX_SIZE
	push	{r0, r1}

	mov	r1, r5
	add	r0, sp, #8
	bl	pxa988_suspend_save
	pop	{r0, r1}
	blx	r1

	add	sp, sp, #SM_PM_CTX_SIZE
	mov	r0, #-1
	pop	{r4 - r12, pc}
END_FUNC pxa988_cpu_suspend

/* Undo psci_armv7_cpu_off() when the core did not power down */
FUNC pxa988_coherency_on , :
	read_actlr r0
	orr	r0, r0, #ACTLR_SMP
	write_actlr r0
	isb
	read_sctlr r0
	orr	r0, r0, #SCTLR_C
	write_sctlr r0
	isb
	/* Maintenance broadcast by the other core was missed until now. */
	mov	r0, #0
	write_iciallu
	write_bpiall
	write_tlbiall
	dsb
	isb
	bx	lr
END_FUNC pxa988_coherency_on
