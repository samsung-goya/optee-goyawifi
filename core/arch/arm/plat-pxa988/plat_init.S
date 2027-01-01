/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Marvell PXA988/PXA986 early core setup
 */

#include <arm32.h>
#include <arm32_macros.S>
#include <arm32_macros_cortex_a9.S>
#include <asm.S>
#include <kernel/tz_ssvce_def.h>
#include <platform_config.h>

/*
 * Runs on every core with the MMU off and no stack. May use r0-r3.
 */
FUNC plat_cpu_reset_early , :
	/* Secure, FIQ to FIQ mode; Non-secure may mask aborts, not FIQ */
	mov	r0, #SCR_AW
	write_scr r0

	/* MMU and caches off */
	mov	r0, #0
	write_sctlr r0
	isb

	/*
	 * Cortex-A9 erratum 794072: bit 4 makes DMB behave as DSB. Writable in
	 * Secure state only. Bit 22, for the very rare 845369, is left clear:
	 * it makes a large memset() more than 6 times slower.
	 */
	read_diag r0
	orr	r0, r0, #(1 << 4)
	write_diag r0
	isb

	/*
	 * SMP and maintenance broadcast. The prefetch hints and full line of
	 * zeros need the L2 on: the boot core gets them in arm_cl2_enable().
	 */
	mov_imm	r0, 0x00000041
	mov_imm	r1, PL310_BASE
	ldr	r2, [r1, #PL310_CTRL]
	tst	r2, #PL310_CTRL_ENABLE_BIT
	orrne	r0, r0, #ACTLR_L2_FEATURES
	write_actlr r0
	isb

	/*
	 * Non-secure: VFP/NEON, TLB lockdown and ACTLR.SMP, no PLE. Without
	 * NS_SMP, the ACTLR write in Linux l2c310_starting_cpu() is undefined;
	 * with it, all bits but SMP are ignored.
	 */
	mov_imm	r0, 0x00060c00
	write_nsacr r0

	bx	lr
END_FUNC plat_cpu_reset_early
