// SPDX-License-Identifier: BSD-2-Clause
/*
 * PSCI for Marvell PXA988/PXA986. Linux sees PSCI 0.1: cpu_on, cpu_off
 * and cpu_suspend. It programs the power controller (APMU, MPMU, ICU) itself;
 * this only takes the core down and brings it back.
 */

#include <arm.h>
#include <arm32.h>
#include <initcall.h>
#include <io.h>
#include <drivers/gic.h>
#include <kernel/boot.h>
#include <kernel/cache_helpers.h>
#include <kernel/delay.h>
#include <kernel/misc.h>
#include <kernel/spinlock.h>
#include <kernel/thread.h>
#include <kernel/thread_private.h>
#include <mm/core_memprot.h>
#include <kernel/tz_ssvce_def.h>
#include <kernel/tz_ssvce_pl310.h>
#include <platform.h>
#include <platform_config.h>
#include <sm/pm.h>
#include <sm/psci.h>
#include <sm/sm.h>
#include <trace.h>

#define CPU_RESETS(n)		(SHIFT_U32(0xd, 4 * (n) + 16)) /* core, dbg, wdog */

#define SCU_POWER_NORMAL	0
#define SCU_POWER_OFF		3

/*
 * power_state from Linux. The SCU and GIC go down with the last core in both,
 * as Linux always sends both cores down together.
 */
#define PXA988_STATE_L2_KEPT	0	/* C2, D1p, D1 */
#define PXA988_STATE_L2_OFF	1	/* D2 */

#define GICD_VA		(pxa988_scu_base() + GICD_BASE - SCU_BASE)
#define GICD_CTLR		0x000
#define GICD_IGROUPR(n)		(0x080 + 4 * (n))
#define GICD_TYPER		0x004
#define GICD_ISPENDR0		0x200

/* Read by pxa988_warm_entry() with the caches off */
uint32_t pxa988_resume_flag[CFG_TEE_CORE_NB_CORE];

/*
 * Taken by pxa988_warm_entry() with the caches off, so it has a cache line to
 * itself and is written back once, before the first use.
 */
struct {
	uint32_t lock;
	uint8_t pad[60];
} pxa988_resume_lock __aligned(64);

/* CPU1 is in reset until its first psci_cpu_on() */
static bool core_is_off[CFG_TEE_CORE_NB_CORE] = { false, true };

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

	pxa988_resume_flag[pos] = 0;
	core_is_off[pos] = false;
	boot_set_core_ns_entry(pos, entry, context_id);
	clean_caches();
	scu_set_power(pos, SCU_POWER_NORMAL);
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
	core_is_off[pos] = true;
	psci_armv7_cpu_off();
	/* From here on psci_cpu_on() may reset this core at any time. */
	scu_set_power(pos, SCU_POWER_OFF);

	while (true)
		wfi();

}

/* Write back to DDR what the core reads before its caches are on again. */
static void clean_to_ddr(void *va, size_t len)
{
	paddr_t pa = virt_to_phys(va);

	dcache_clean_range(va, len);
	arm_cl2_cleanbypa(pl310_base(), pa, pa + len - 1);
}

static TEE_Result init_resume_lock(void)
{
	paddr_t pa = virt_to_phys(&pxa988_resume_lock);

	dcache_cleaninv_range(&pxa988_resume_lock, sizeof(pxa988_resume_lock));
	arm_cl2_cleaninvbypa(pl310_base(), pa,
			     pa + sizeof(pxa988_resume_lock) - 1);

	return TEE_SUCCESS;
}
service_init(init_resume_lock);

void pxa988_suspend_save(struct sm_pm_ctx *ctx, uint32_t sp)
{
	struct thread_core_local *l = thread_get_core_local();
	uint32_t *flag = &pxa988_resume_flag[get_core_pos()];

	l->sm_pm_ctx_phys = virt_to_phys(ctx);
	ctx->sp = sp;
	ctx->cpu_resume_addr = virt_to_phys((void *)(vaddr_t)sm_pm_cpu_do_resume);
	sm_pm_cpu_do_suspend(ctx->suspend_regs);

	clean_to_ddr(ctx, sizeof(*ctx));
	clean_to_ddr(l, sizeof(*l));
	clean_to_ddr(&thread_core_local_pa, sizeof(thread_core_local_pa));
	clean_to_ddr(flag, sizeof(*flag));
	dsb();
}

static int power_down(uint32_t state)
{
	size_t pos = get_core_pos();
	vaddr_t l2 = pl310_base();

	psci_armv7_cpu_off();

	if (state == PXA988_STATE_L2_OFF) {
		/* Only this core is running, so the L2 is all ours. */
		write_actlr(read_actlr() & ~ACTLR_L2_FEATURES);
		isb();
		arm_cl2_cleaninvbyway(l2);
		io_write32(l2 + PL310_CTRL, 0);
		dsb();
	}

	scu_set_power(pos, SCU_POWER_OFF);

	/*
	 * The core can power down with an SGI or PPI already pending, and then
	 * nothing would wake it.
	 */
	if (!io_read32(GICD_VA + GICD_ISPENDR0))
		wfi();

	/* Still here: go back to where we were. */
	scu_set_power(pos, SCU_POWER_NORMAL);
	if (state == PXA988_STATE_L2_OFF)
		arm_cl2_enable(l2);
	pxa988_coherency_on();

	return 0;
}

/*
 * The GIC loses its security setup along with the cluster. Both cores can get
 * here at once: the second must not see it half done, or have the Group 1
 * enable that Linux sets next cleared by the first.
 */
static void restore_gic(void)
{
	static unsigned int lock = SPINLOCK_UNLOCK;
	vaddr_t gicd = GICD_VA;
	size_t n = 0;

	__cpu_spin_lock(&lock);
	if (io_read32(gicd + GICD_IGROUPR(1)) != 0xffffffff) {
		size_t regs = (io_read32(gicd + GICD_TYPER) & 0x1f) + 1;

		/*
		 * Leave Group 1 off: Linux restores the distributor if it
		 * finds it disabled.
		 */
		io_write32(gicd + GICD_CTLR, 0);
		for (n = 1; n < regs; n++)
			io_write32(gicd + GICD_IGROUPR(n), 0xffffffff);
		io_write32(gicd + GICD_CTLR, 1);
		dsb();
	}
	__cpu_spin_unlock(&lock);
	gic_init_per_cpu();
}

static void count_suspend(size_t pos, uint32_t state, bool aborted)
{
	static struct io_pa_va base = { .pa = PM_STATS_BASE };

	if (IS_ENABLED(CFG_TEE_CORE_DEBUG)) {
		vaddr_t va = io_pa_or_va_nsec(&base, SMALL_PAGE_SIZE) +
			     (pos * 4 + state * 2 + aborted) * 4;

		io_write32(va, io_read32(va) + 1);
	}
}

int psci_cpu_suspend(uint32_t power_state, uintptr_t entry,
		     uint32_t context_id, struct sm_nsec_ctx *nsec)
{
	size_t pos = get_core_pos();
	size_t other = pos ^ 1;
	vaddr_t cc2 = pxa988_apmu_base() + APMU_CC2_AP;

	if (power_state > PXA988_STATE_L2_OFF)
		return PSCI_RET_INVALID_PARAMETERS;

	/* The cluster can only go down if an offline core is held in reset. */
	if (core_is_off[other] &&
	    (io_read32(cc2) & CPU_RESETS(other)) != CPU_RESETS(other)) {
		if (!wait_core_off(other))
			return PSCI_RET_DENIED;
		io_setbits32(cc2, CPU_RESETS(other));
		dsb();
	}

	pxa988_resume_flag[pos] = power_state == PXA988_STATE_L2_OFF ?
				  PXA988_RESUME_L2_LOST : PXA988_RESUME_L2_KEPT;
	sm_save_unbanked_regs(&nsec->ub_regs);

	if (pxa988_cpu_suspend(power_state, power_down)) {
		count_suspend(pos, power_state, true);
		return PSCI_RET_SUCCESS;
	}

	restore_gic();
	sm_restore_unbanked_regs(&nsec->ub_regs);
	count_suspend(pos, power_state, false);

	nsec->mon_lr = entry & ~1;
	nsec->mon_spsr = CPSR_MODE_SVC | CPSR_I | CPSR_F | CPSR_A;
	if (entry & 1)
		nsec->mon_spsr |= CPSR_T;

	return context_id;
}
