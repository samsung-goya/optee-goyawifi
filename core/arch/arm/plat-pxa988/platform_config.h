/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Marvell PXA988/PXA986
 */

#ifndef PLATFORM_CONFIG_H
#define PLATFORM_CONFIG_H

#include <mm/generic_ram_layout.h>

#define STACK_ALIGNMENT			64

#ifndef TEE_LOAD_ADDR
#define TEE_LOAD_ADDR			TEE_RAM_START
#endif

/* PL310, SCU, private timers and GIC share one 1 MiB section */
#define PERIPH_BASE			0xd1d00000
#define PL310_BASE			0xd1dfb000
#define SCU_BASE			0xd1dfe000
#define GICC_BASE			0xd1dfe100
#define GICD_BASE			0xd1dff000

/*
 * DDR firewall. Region 0 is all memory outside the other regions. A region has
 * a start and a size in MiB. The lock holds until the next reset.
 */
#define DMCU_BASE			0xc0100000
#define DMCU_TZ_SEL			0x120
#define DMCU_TZ_SEL_LOCK		0x80000000
#define DMCU_TZ_RANGE0			0x124
#define DMCU_TZ_RANGE(start, size)	(SHIFT_U32((size) >> 20, 20) | \
					 SHIFT_U32((start) >> 20, 4))
#define DMCU_TZ_RANGE1			0x128
#define DMCU_TZ_PERM			0x12c
#define DMCU_TZ_PERM_EN			0x80000000
#define DMCU_TZ_PERM_NS_NONE(region)	SHIFT_U32(3, 3 * (region))

/* Fuses, read only */
#define GEU_BASE			0xd4201000
#define GEU_MAINFUSE_31_00		0x410
#define GEU_MAINFUSE_63_32		0x414
#define GEU_MAINFUSE_95_64		0x418
#define GEU_UID_H			0x48c
#define GEU_UID_L			0x4a8

#define APMU_BASE			0xd4282800
#define APMU_GEU			0x068
#define APMU_GEU_CLK_EN			0x00000009
#define APMU_CC2_AP			0x100
#define APMU_COREn_WAKEUP_CTL(n)	(0x12c + 4 * (n))

#define CIU_BASE			0xd4282c00
/*
 * The Non-secure world cannot write these. The debug enables can be cleared
 * but not set again until the next reset.
 */
#define CIU_MC_CONF			0x040
/* The firewall ignores its rules while this is set, as S-Boot leaves it */
#define CIU_MC_CONF_TZ_BYPASS		0x00000008
#define CIU_CORE_CONF(n)		(0x0d0 + 0x10 * (n))
#define CIU_CORE_CONF_SPIDEN		0x01000000
#define CIU_CORE_CONF_SPNIDEN		0x00800000
#define CIU_WARM_RESET_VECTOR		0x0d8

/* pxa988_resume_flag[] */
#define PXA988_RESUME_L2_KEPT		1
#define PXA988_RESUME_L2_LOST		2

/* Reserved in the Linux device tree (pm@8000000) */
/* Debug builds count suspends here: [cpu][state] {resumed, aborted} */
#define PM_STATS_BASE			0x0808f000
#define RAM_LOG_BASE			0x08090000
#define RAM_LOG_SIZE			0x00010000

/* Full line of zeros, L1 and L2 prefetch: as Linux sets once the L2 is on */
#define ACTLR_L2_FEATURES		0x0000000e

/* The values Linux programs when it runs without OP-TEE */
#define PL310_TAG_RAM_CTRL_INIT		0x00000010
#define PL310_DATA_RAM_CTRL_INIT	0x00000010
#define PL310_AUX_CTRL_INIT		0x76c50001
#define PL310_PREFETCH_CTRL_INIT	0x30000000
#define PL310_POWER_CTRL_INIT		0x00000003
/* As S-Boot leaves it: 0 to 0x7fffffff (DDR) goes to master port 1 */
#define PL310_ADDR_FILTER_START		0xc00
#define PL310_ADDR_FILTER_END		0xc04
#define PL310_ADDR_FILTER_START_INIT	0x00000001
#define PL310_ADDR_FILTER_END_INIT	0x7ff00000

#define SCU_CTRL_INIT			0x00000021 /* enable, standby */
#define SCU_INV_CTRL_INIT		0xffffffff
#define SCU_SAC_CTRL_INIT		0x0000000f
/* Non-secure gets the private and global timers, not the SCU itself */
#define SCU_NSAC_CTRL_INIT		0x00000ff0

#endif /* PLATFORM_CONFIG_H */
