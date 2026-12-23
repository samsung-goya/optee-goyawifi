// SPDX-License-Identifier: BSD-2-Clause
/*
 * PSCI for Marvell PXA988/PXA986. Linux sees PSCI 0.1: cpu_on, cpu_off.
 */

#include <arm.h>
#include <io.h>
#include <kernel/boot.h>
#include <kernel/cache_helpers.h>
#include <kernel/delay.h>
#include <kernel/misc.h>
#include <kernel/thread.h>
#include <kernel/tz_ssvce_def.h>
#include <kernel/tz_ssvce_pl310.h>
#include <platform.h>
#include <platform_config.h>
#include <sm/psci.h>
#include <trace.h>

#define CPU_RESETS(n)		(SHIFT_U32(0xd, 4 * (n) + 16)) /* core, dbg, wdog */

#define SCU_POWER_NORMAL	0
#define SCU_POWER_OFF		3

static void scu_set_power(size_t pos, uint8_t mode)
{
	io_write8(pxa988_scu_base() + SCU_POWER + pos, mode);
	dsb();
}

/* The core is safe to reset once it has left coherency with clean caches. */
static bool wait_core_off(size_t pos)
{
	unsigned int n = 0;

	for (n = 0; n < 10000; n++) {
		if ((io_read8(pxa988_scu_base() + SCU_POWER + pos) & 3) ==
		    SCU_POWER_OFF)
			return true;
		udelay(1);
	}

	return false;
}

/*
 * A core starts with its caches off and uses its stack in that state. Leave
 * nothing about it in the caches that could be written back later. The other
 * core is off, so nobody else is using the L2.
 */
static void clean_caches(void)
{
	vaddr_t l2 = pl310_base();

	dcache_op_level1(DCACHE_OP_CLEAN_INV);
	dsb();
	if (io_read32(l2 + PL310_CTRL) & PL310_CTRL_ENABLE_BIT)
		arm_cl2_cleaninvbyway(l2);
	dsb();
}

int psci_cpu_on(uint32_t core_id, uint32_t entry, uint32_t context_id)
{
	size_t pos = get_core_pos_mpidr(core_id);
	vaddr_t cc2 = pxa988_apmu_base() + APMU_CC2_AP;

	if (pos >= CFG_TEE_CORE_NB_CORE)
		return PSCI_RET_INVALID_PARAMETERS;
	if (pos == get_core_pos())
		return PSCI_RET_ALREADY_ON;

	if ((io_read32(cc2) & CPU_RESETS(pos)) != CPU_RESETS(pos)) {
		if (!wait_core_off(pos))
			return PSCI_RET_ALREADY_ON;
		io_setbits32(cc2, CPU_RESETS(pos));
		dsb();
		udelay(1);
	}

	boot_set_core_ns_entry(pos, entry, context_id);
	clean_caches();
	scu_set_power(pos, SCU_POWER_NORMAL);
	io_write32(pxa988_ciu_base() + CIU_WARM_RESET_VECTOR, TEE_LOAD_ADDR);
	dsb();

	io_clrbits32(cc2, CPU_RESETS(pos));
	dsb();
	io_write32(pxa988_apmu_base() + APMU_COREn_WAKEUP_CTL(get_core_pos()),
		   BIT(pos));
	dsb();
	sev();

	return PSCI_RET_SUCCESS;
}

int __noreturn psci_cpu_off(void)
{
	size_t pos = get_core_pos();

	thread_mask_exceptions(THREAD_EXCP_ALL);
	psci_armv7_cpu_off();
	/* From here on psci_cpu_on() may reset this core at any time. */
	scu_set_power(pos, SCU_POWER_OFF);

	while (true)
		wfi();

}
