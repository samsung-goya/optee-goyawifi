// SPDX-License-Identifier: BSD-2-Clause
/*
 * SiP services for the Non-secure world
 */

#include <io.h>
#include <kernel/boot.h>
#include <kernel/tz_ssvce_def.h>
#include <kernel/tz_ssvce_pl310.h>
#include <platform.h>
#include <sm/optee_smc.h>
#include <sm/sm.h>

#define PXA988_SIP_L2_ENABLE	1

static uint32_t l2_enable(void)
{
	vaddr_t base = pl310_base();

	if (!(io_read32(base + PL310_CTRL) & PL310_CTRL_ENABLE_BIT)) {
		arm_cl2_config(base);
		arm_cl2_enable(base);
	}

	return OPTEE_SMC_RETURN_OK;
}

enum sm_handler_ret sm_platform_handler(struct sm_ctx *ctx)
{
	uint32_t *nsec_r0 = (uint32_t *)(&ctx->nsec.r0);

	if (OPTEE_SMC_OWNER_NUM(*nsec_r0) != OPTEE_SMC_OWNER_SIP)
		return SM_HANDLER_PENDING_SMC;

	switch (OPTEE_SMC_FUNC_NUM(*nsec_r0)) {
	case PXA988_SIP_L2_ENABLE:
		*nsec_r0 = l2_enable();
		break;
	default:
		*nsec_r0 = OPTEE_SMC_RETURN_UNKNOWN_FUNCTION;
		break;
	}

	return SM_HANDLER_SMC_HANDLED;
}
