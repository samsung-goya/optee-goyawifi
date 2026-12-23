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

#define APMU_BASE			0xd4282800
#define APMU_CC2_AP			0x100
#define APMU_COREn_WAKEUP_CTL(n)	(0x12c + 4 * (n))

#define CIU_BASE			0xd4282c00
#define CIU_WARM_RESET_VECTOR		0x0d8

/* Reserved in the Linux device tree (pm@8000000) */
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

#define SCU_CTRL_INIT			0x00000001
#define SCU_INV_CTRL_INIT		0xffffffff
#define SCU_SAC_CTRL_INIT		0x0000000f
/* Non-secure gets the private and global timers, not the SCU itself */
#define SCU_NSAC_CTRL_INIT		0x00000ff0

#endif /* PLATFORM_CONFIG_H */
