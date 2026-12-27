// SPDX-License-Identifier: BSD-2-Clause
/*
 * Marvell PXA988/PXA986
 */

#include <arm32.h>
#include <console.h>
#include <drivers/gic.h>
#include <io.h>
#include <kernel/boot.h>
#include <kernel/misc.h>
#include <kernel/panic.h>
#include <kernel/tz_ssvce_def.h>
#include <kernel/tz_ssvce_pl310.h>
#include <mm/core_memprot.h>
#include <mm/core_mmu.h>
#include <platform.h>
#include <platform_config.h>

register_phys_mem_pgdir(MEM_AREA_IO_SEC, PERIPH_BASE, CORE_MMU_PGDIR_SIZE);
register_phys_mem_pgdir(MEM_AREA_IO_SEC,
			ROUNDDOWN(APMU_BASE, CORE_MMU_PGDIR_SIZE),
			CORE_MMU_PGDIR_SIZE);
register_phys_mem_pgdir(MEM_AREA_IO_SEC, DMCU_BASE, CORE_MMU_PGDIR_SIZE);
register_phys_mem_pgdir(MEM_AREA_IO_NSEC, PM_STATS_BASE,
			RAM_LOG_BASE + RAM_LOG_SIZE - PM_STATS_BASE);

/* DDR Linux may share: all but the CP, PM, ramoops, OP-TEE and fb areas */
register_ddr(0x00200000, 0x05e00000);
register_ddr(0x08180000, 0x0e680000);
register_ddr(0x17800000, 0x28800000);

static vaddr_t sec_io(struct io_pa_va *p)
{
	return io_pa_or_va_secure(p, SMALL_PAGE_SIZE);
}

vaddr_t pl310_base(void)
{
	static struct io_pa_va base = { .pa = PL310_BASE };

	return sec_io(&base);
}

vaddr_t pxa988_scu_base(void)
{
	static struct io_pa_va base = { .pa = SCU_BASE };

	return io_pa_or_va_secure(&base, SCU_SIZE);
}

vaddr_t pxa988_apmu_base(void)
{
	static struct io_pa_va base = { .pa = APMU_BASE };

	return io_pa_or_va_secure(&base, 0x400);
}

vaddr_t pxa988_ciu_base(void)
{
	static struct io_pa_va base = { .pa = CIU_BASE };

	return io_pa_or_va_secure(&base, 0x400);
}

/* Fastest CPU clock, so that udelay() never comes out short. */
unsigned long plat_get_freq(void)
{
	return 1205000000;
}

static vaddr_t dmcu_base(void)
{
	static struct io_pa_va base = { .pa = DMCU_BASE };

	return io_pa_or_va_secure(&base, SMALL_PAGE_SIZE);
}

/*
 * Keep Linux out of the memory of OP-TEE. This only stops the CPUs: the DMA
 * controller counts as Secure on this chip, whoever programs it.
 */
static void protect_ddr(void)
{
	vaddr_t dmcu = dmcu_base();

	COMPILE_TIME_ASSERT(!(CFG_TZDRAM_START & 0xfffff));
	COMPILE_TIME_ASSERT(!(CFG_TZDRAM_SIZE & 0xfffff));

	io_write32(dmcu + DMCU_TZ_SEL, 0);
	io_write32(dmcu + DMCU_TZ_RANGE0,
		   DMCU_TZ_RANGE(CFG_TZDRAM_START, CFG_TZDRAM_SIZE));
	io_write32(dmcu + DMCU_TZ_RANGE1, 0);
	io_write32(dmcu + DMCU_TZ_PERM,
		   DMCU_TZ_PERM_EN | DMCU_TZ_PERM_NS_NONE(1));
	io_write32(dmcu + DMCU_TZ_SEL, DMCU_TZ_SEL_LOCK);
	dsb();
	io_clrbits32(pxa988_ciu_base() + CIU_MC_CONF, CIU_MC_CONF_TZ_BYPASS);
	dsb();

	if (io_read32(dmcu + DMCU_TZ_RANGE0) !=
	    DMCU_TZ_RANGE(CFG_TZDRAM_START, CFG_TZDRAM_SIZE) ||
	    io_read32(dmcu + DMCU_TZ_PERM) !=
	    (DMCU_TZ_PERM_EN | DMCU_TZ_PERM_NS_NONE(1)) ||
	    io_read32(dmcu + DMCU_TZ_SEL) != DMCU_TZ_SEL_LOCK ||
	    io_read32(pxa988_ciu_base() + CIU_MC_CONF) & CIU_MC_CONF_TZ_BYPASS)
		panic();
}

void plat_primary_init_early(void)
{
	vaddr_t scu = pxa988_scu_base();
	size_t n = 0;

	io_write32(scu + SCU_INV_SEC, SCU_INV_CTRL_INIT);
	io_write32(scu + SCU_SAC, SCU_SAC_CTRL_INIT);
	io_write32(scu + SCU_NSAC, SCU_NSAC_CTRL_INIT);
	/* Erratum 764369, as in Linux scu_enable() */
	io_setbits32(scu + SCU_ERRATA744369, 1);
	io_setbits32(scu + SCU_CTRL, SCU_CTRL_INIT);

	protect_ddr();

	/* No debugging or tracing of the Secure world */
	for (n = 0; n < CFG_TEE_CORE_NB_CORE; n++)
		io_clrbits32(pxa988_ciu_base() + CIU_CORE_CONF(n),
			     CIU_CORE_CONF_SPIDEN | CIU_CORE_CONF_SPNIDEN);

	/* A core always leaves reset in Secure state: it must come to us. */
	io_write32(pxa988_ciu_base() + CIU_WARM_RESET_VECTOR,
		   (uint32_t)pxa988_warm_entry);
	dsb();
}

void plat_console_init(void)
{
	register_serial_console(ram_console_init());
}

void arm_cl2_config(vaddr_t base)
{
	io_write32(base + PL310_CTRL, 0);
	io_write32(base + PL310_TAG_RAM_CTRL, PL310_TAG_RAM_CTRL_INIT);
	io_write32(base + PL310_DATA_RAM_CTRL, PL310_DATA_RAM_CTRL_INIT);
	io_write32(base + PL310_AUX_CTRL, PL310_AUX_CTRL_INIT);
	io_write32(base + PL310_PREFETCH_CTRL, PL310_PREFETCH_CTRL_INIT);
	io_write32(base + PL310_POWER_CTRL, PL310_POWER_CTRL_INIT);
	arm_cl2_invbyway(base);
}

void arm_cl2_enable(vaddr_t base)
{
	io_write32(base + PL310_CTRL, PL310_CTRL_ENABLE_BIT);
	dsb();
	/* These need the L2 on, with full line of zeros enabled. */
	write_actlr(read_actlr() | ACTLR_L2_FEATURES);
	isb();
}

void boot_primary_init_intc(void)
{
	gic_init(GICC_BASE, GICD_BASE);
}

void boot_secondary_init_intc(void)
{
	gic_init_per_cpu();
}
