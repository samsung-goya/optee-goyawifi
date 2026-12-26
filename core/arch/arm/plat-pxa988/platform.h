/* SPDX-License-Identifier: BSD-2-Clause */

#ifndef PLATFORM_H
#define PLATFORM_H

#include <types_ext.h>

struct serial_chip *ram_console_init(void);
vaddr_t pxa988_scu_base(void);
vaddr_t pxa988_apmu_base(void);
vaddr_t pxa988_ciu_base(void);

/* pm/pm_entry.S */
void pxa988_warm_entry(void);
int pxa988_cpu_suspend(uint32_t arg, int (*fn)(uint32_t));
void pxa988_coherency_on(void);
/* pm/psci.c, called from pxa988_cpu_suspend() */
struct sm_pm_ctx;
void pxa988_suspend_save(struct sm_pm_ctx *ctx, uint32_t sp);

#endif /* PLATFORM_H */
