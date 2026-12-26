PLATFORM_FLAVOR ?= goyawifi

include core/arch/arm/cpu/cortex-a9.mk

$(call force,CFG_TEE_CORE_NB_CORE,2)
$(call force,CFG_GIC,y)
$(call force,CFG_PL310,y)
# Linux would lose the L2: it only unlocks the ways when it enables the cache.
$(call force,CFG_PL310_LOCKED,n)
# Linux must be entered with the L2 off: its decompressor only cleans the L1.
# Linux turns the L2 on with an SMC once its own MMU is up.
$(call force,CFG_PL310_SIP_PROTOCOL,y)
$(call force,CFG_SM_PLATFORM_HANDLER,y)
$(call force,CFG_CORE_HAS_GENERIC_TIMER,n)
$(call force,CFG_SECURE_TIME_SOURCE_REE,y)
$(call force,CFG_WITH_SOFTWARE_PRNG,y)
$(call force,CFG_PSCI_ARM32,y)
$(call force,CFG_PM_ARM32,y)
$(call force,CFG_BOOT_SECONDARY_REQUEST,y)
# CPU1 stays in reset until Linux asks for it through PSCI.
$(call force,CFG_BOOT_SYNC_CPU,n)
$(call force,CFG_DT,n)
$(call force,CFG_CORE_ASLR,n)
$(call force,CFG_CORE_RESERVED_SHM,n)
$(call force,CFG_CORE_DYN_SHM,y)

# The eMMC RPMB partition must never be accessed, let alone provisioned.
$(call force,CFG_RPMB_FS,n)
$(call force,CFG_RPMB_WRITE_KEY,n)
$(call force,CFG_RPMB_TESTKEY,n)
$(call force,CFG_RPMB_RESET_FAT,n)
$(call force,CFG_RPMB_ANNOUNCE_PROBE_CAP,n)
$(call force,CFG_REE_FS,y)

# The HUK and the random seed come from otp_rng.c, not from the zeroed defaults.
CFG_INSECURE ?= n
CFG_TEE_CORE_DEBUG ?= n
CFG_TEE_CORE_LOG_LEVEL ?= 1
CFG_TEE_TA_LOG_LEVEL ?= 1
CFG_CORE_RODATA_NOEXEC ?= y

CFG_TZDRAM_START ?= 0x16800000
CFG_TZDRAM_SIZE ?= 0x00800000
CFG_TEE_RAM_VA_SIZE ?= 0x00200000
CFG_CORE_HEAP_SIZE ?= 131072
CFG_NUM_THREADS ?= 4
