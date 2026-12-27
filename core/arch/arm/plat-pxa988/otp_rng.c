// SPDX-License-Identifier: BSD-2-Clause
/*
 * Hardware unique key, random seed and storage counter for Marvell
 * PXA988/PXA986
 */

#include <arm32.h>
#include <crypto/crypto.h>
#include <initcall.h>
#include <io.h>
#include <kernel/delay.h>
#include <kernel/nv_counter.h>
#include <kernel/panic.h>
#include <kernel/tee_common_otp.h>
#include <mm/core_memprot.h>
#include <platform.h>
#include <platform_config.h>
#include <string_ext.h>
#include <tee/tee_cryp_utl.h>
#include <tee_api_defines.h>
#include <utee_defines.h>

static uint32_t chip_id[5];

/* Fuses are only ever read. Linux also uses the block, but not this early. */
static TEE_Result read_chip_id(void)
{
	static const uint16_t fuse[ARRAY_SIZE(chip_id)] = {
		GEU_MAINFUSE_31_00, GEU_MAINFUSE_63_32, GEU_MAINFUSE_95_64,
		GEU_UID_H, GEU_UID_L,
	};
	static struct io_pa_va geu = { .pa = GEU_BASE };
	vaddr_t geu_clk = pxa988_apmu_base() + APMU_GEU;
	vaddr_t base = io_pa_or_va_secure(&geu, SMALL_PAGE_SIZE);
	uint32_t old = io_read32(geu_clk);
	uint32_t any = 0;
	size_t n = 0;

	io_write32(geu_clk, old | APMU_GEU_CLK_EN);
	dsb();
	udelay(10);
	for (n = 0; n < ARRAY_SIZE(chip_id); n++) {
		chip_id[n] = io_read32(base + fuse[n]);
		any |= chip_id[n];
	}
	io_write32(geu_clk, old);
	dsb();

	if (!any)
		panic("no chip ID");

	return TEE_SUCCESS;
}
early_init(read_chip_id);

static TEE_Result sha256_start(void **ctx)
{
	TEE_Result res = crypto_hash_alloc_ctx(ctx, TEE_ALG_SHA256);

	if (!res)
		res = crypto_hash_init(*ctx);

	return res;
}

/*
 * The key is unique to this chip but not secret: the Non-secure world can read
 * the chip ID too. The built-in key of the GEU (RKEK) would be no better, as
 * the Non-secure world can also encrypt with it.
 */
TEE_Result tee_otp_get_hw_unique_key(struct tee_hw_unique_key *hwkey)
{
	static const uint8_t label[] = "PXA988 OP-TEE HUK v1";
	uint8_t digest[TEE_SHA256_HASH_SIZE] = { };
	TEE_Result res = TEE_SUCCESS;
	void *ctx = NULL;

	COMPILE_TIME_ASSERT(sizeof(hwkey->data) <= sizeof(digest));

	res = sha256_start(&ctx);
	if (!res)
		res = crypto_hash_update(ctx, label, sizeof(label));
	if (!res)
		res = crypto_hash_update(ctx, (void *)chip_id, sizeof(chip_id));
	if (!res)
		res = crypto_hash_final(ctx, digest, sizeof(digest));
	crypto_hash_free_ctx(ctx);
	if (!res)
		memcpy(hwkey->data, digest, sizeof(hwkey->data));
	memzero_explicit(digest, sizeof(digest));

	return res;
}

static uint32_t read_ccnt(void)
{
	uint32_t val = 0;

	asm volatile("isb\n\t"
		     "mrc p15, 0, %0, c9, c13, 0" : "=r" (val));
	return val;
}

/*
 * The hardware RNG in the GEU is not used: its output repeats a lot. Time
 * uncached DDR reads with the cycle counter instead: they collide with the
 * refresh, which runs from another PLL. Knowing the
 * samples of two boots predicts about 3 in 4 of another, some 0.4 bit each.
 * Take far more than that needs.
 */
#define NOISE_BLOCKS	256
#define NOISE_WORDS	256

void plat_init_soft_prng(void)
{
	static uint32_t buf[NOISE_WORDS];
	uint8_t seed[TEE_SHA256_HASH_SIZE] = { };
	static struct io_pa_va ddr = { .pa = RAM_LOG_BASE };
	vaddr_t va = io_pa_or_va_nsec(&ddr, SMALL_PAGE_SIZE);
	uint32_t pmcr = 0;
	uint32_t cnten = 0;
	uint32_t start = 0;
	size_t changes = 0;
	size_t b = 0;
	size_t n = 0;
	void *ctx = NULL;

	asm volatile("mrc p15, 0, %0, c9, c12, 0" : "=r" (pmcr));
	asm volatile("mrc p15, 0, %0, c9, c12, 1" : "=r" (cnten));
	/* Enable, count every cycle, also where events may not be counted */
	asm volatile("mcr p15, 0, %0, c9, c12, 0"
		     : : "r" ((pmcr & ~(BIT32(3) | BIT32(5))) | BIT32(0)));
	asm volatile("mcr p15, 0, %0, c9, c12, 1" : : "r" (BIT32(31)));

	if (sha256_start(&ctx) ||
	    crypto_hash_update(ctx, (void *)chip_id, sizeof(chip_id)))
		panic();

	for (b = 0; b < NOISE_BLOCKS; b++) {
		for (n = 0; n < NOISE_WORDS; n++) {
			start = read_ccnt();
			io_read32(va);
			dsb();
			buf[n] = read_ccnt() - start;
			if (n && buf[n] != buf[n - 1])
				changes++;
		}
		if (crypto_hash_update(ctx, (void *)buf, sizeof(buf)))
			panic();
	}

	asm volatile("mcr p15, 0, %0, c9, c12, 2" : : "r" (~cnten & BIT32(31)));
	asm volatile("mcr p15, 0, %0, c9, c12, 0" : : "r" (pmcr));

	/* About half of them change. Nothing would work without a good seed. */
	if (changes < NOISE_BLOCKS * NOISE_WORDS / 16)
		panic("no timing noise");

	if (crypto_hash_final(ctx, seed, sizeof(seed)) ||
	    crypto_rng_init(seed, sizeof(seed)))
		panic();
	crypto_hash_free_ctx(ctx);
	DMSG("%zu of %u samples changed", changes,
	     NOISE_BLOCKS * NOISE_WORDS);

	memzero_explicit(seed, sizeof(seed));
	memzero_explicit(buf, sizeof(buf));
}

/*
 * The only counter that would outlive a reboot is the eMMC RPMB, which is off
 * limits. So this detects secure storage being rolled back while OP-TEE runs,
 * but not across a reboot.
 */
static uint32_t ree_fs_counter;

TEE_Result nv_counter_get_ree_fs(uint32_t *value)
{
	*value = ree_fs_counter;

	return TEE_SUCCESS;
}

TEE_Result nv_counter_incr_ree_fs_to(uint32_t value)
{
	if (value < ree_fs_counter)
		return TEE_ERROR_SECURITY;
	ree_fs_counter = value;

	return TEE_SUCCESS;
}
