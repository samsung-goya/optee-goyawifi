/* SPDX-License-Identifier: BSD-2-Clause */

#ifndef PLATFORM_H
#define PLATFORM_H

#include <types_ext.h>

struct serial_chip *ram_console_init(void);
vaddr_t pxa988_scu_base(void);
vaddr_t pxa988_apmu_base(void);
vaddr_t pxa988_ciu_base(void);

#endif /* PLATFORM_H */
