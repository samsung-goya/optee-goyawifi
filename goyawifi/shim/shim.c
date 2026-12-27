// SPDX-License-Identifier: GPL-2.0-only
/*
 * S-Boot to OP-TEE shim for PXA988/PXA986: C part.
 *
 * No globals and no string literals: the code runs at an unknown address.
 */
typedef unsigned int u32;

struct shim_params {
	u32 flags;
	u32 tee_off, tee_size, tee_dst;
	u32 kernel_off;
	u32 dtb_off;		/* DTB appended to the zImage */
	u32 alt_dtb_off;	/* DTB for booting without OP-TEE */
	u32 dtb_size;		/* both DTBs are padded to this size */
};

#define F_TEE		(1u << 0)	/* boot through OP-TEE */
#define F_WATCHDOG	(1u << 1)	/* bring-up: reset on hang, then fall back */

#define LOG_BASE	0x08080000u
#define LOG_MAGIC	0x4d494853u	/* "SHIM" */
#define LOG_REGS	32

/* Two records: 0 for normal attempts, 1 for fallback boots. */
struct shim_log {
	u32 magic;
	u32 attempt;		/* 1 while a TEE boot is not known to be good */
	u32 boots;
	u32 fallbacks;
	u32 regs[2][LOG_REGS];
};

u32 probe_read(u32 addr);
u32 read_sctlr(void);
u32 read_actlr(void);
u32 read_scr(void);
u32 read_nsacr(void);
u32 read_pcr(void);
u32 read_diag(void);
u32 read_mpidr(void);

static inline void wr(u32 addr, u32 val)
{
	*(volatile u32 *)addr = val;
	asm volatile("dsb");
}

static void delay(u32 loops)
{
	while (loops--)
		asm volatile("nop");
}

static void copy_words(u32 dst, u32 src, u32 size)
{
	u32 i;

	for (i = 0; i < size; i += 4)
		*(volatile u32 *)(dst + i) = *(volatile u32 *)(src + i);
	asm volatile("dsb");
}

/* Same sequence as drivers/watchdog/pxa988_wdt.c, 256 ticks per second. */
#define WDT	0xd4080000u
#define MPMU	0xd4050000u

static void wdt_write(u32 off, u32 val)
{
	wr(WDT + 0x9c, 0xbaba);
	wr(WDT + 0xa0, 0xeb10);
	wr(WDT + off, val);
}

static void wdt_start(u32 seconds)
{
	wr(MPMU + 0x200, 0x7);
	delay(100000);
	wr(MPMU + 0x200, 0x3);
	delay(100000);
	wdt_write(0x98, 1);
	wdt_write(0x70, 0);
	wdt_write(0x68, seconds * 256);
	wdt_write(0x64, 3);
	wr(MPMU + 0x1020, probe_read(MPMU + 0x1020) | (1u << 4));
}

static void log_state(volatile u32 *r, u32 base, u32 r1, u32 r2, u32 flags)
{
	u32 cpsr;

	asm volatile("mrs %0, cpsr" : "=r"(cpsr));
	r[0] = base;
	r[1] = r1;
	r[2] = r2;
	r[3] = flags;
	r[4] = cpsr;
	r[5] = read_mpidr();
	r[6] = read_sctlr();
	r[7] = read_actlr();
	r[8] = read_scr();
	r[9] = read_nsacr();
	r[10] = read_pcr();
	r[11] = read_diag();
	r[12] = probe_read(0xd1dfe000);		/* SCU control */
	r[13] = probe_read(0xd1dfe008);		/* SCU power status */
	r[14] = probe_read(0xd1dfe054);		/* SCU NS access */
	r[15] = probe_read(0xd1dfb100);		/* PL310 control */
	r[16] = probe_read(0xd1dfb104);		/* PL310 aux control */
	r[17] = probe_read(0xd1dff000);		/* GICD_CTLR */
	r[18] = probe_read(0xd4282900);		/* APMU_CC2_AP */
	r[19] = probe_read(0xd4282890);		/* APMU_CORE_STATUS */
	r[20] = probe_read(0xd4282cd8);		/* CIU warm reset vector */
	r[21] = probe_read(0xd4282c5c);		/* CIU_SYSSEC_CTRL */
	r[22] = probe_read(0xc0100120);		/* DMCU_TRUSTZONE_SEL */
	r[23] = probe_read(0xc0100124);		/* DMCU_TRUSTZONE_RANGE0 */
	r[24] = probe_read(0xc0100128);		/* DMCU_TRUSTZONE_RANGE1 */
	r[25] = probe_read(0xc010012c);		/* DMCU_TRUSTZONE_PERMISSION */
}

/*
 * Power-off requests can survive a watchdog reset. The first WFI would then
 * power the core off with nobody ready to bring it back.
 */
static u32 clear_bits(u32 addr, u32 bits)
{
	u32 val = probe_read(addr);

	if (val & bits)
		wr(addr, val & ~bits);
	return val;
}

static void clear_votes(volatile u32 *x)
{
	x[0] = clear_bits(0xd4282924, 0x0000001f);	/* APMU_CORE0_IDLE */
	x[1] = clear_bits(0xd4282928, 0x0000001f);	/* APMU_CORE1_IDLE */
	x[2] = clear_bits(0xd4282920, 0x0000080f);	/* APMU_MP_CFG0 */
	x[3] = clear_bits(0xd42828e4, 0x0000080f);	/* APMU_MP_CFG1 */
	x[4] = clear_bits(0xd4051000, 0xac082000);	/* MPMU_APCR */
	x[5] = probe_read(0xd1dfbc00);		/* PL310 filter start */
	x[6] = probe_read(0xd1dfbc04);		/* PL310 filter end */
	x[7] = probe_read(0xd4282cb0);		/* CIU address filter */
	x[8] = probe_read(0xd4282cb4);		/* CIU L2C config */
	x[9] = probe_read(0xd4010018);		/* RTC BR1 */
	x[10] = probe_read(0xd401001c);		/* RTC BR2 */
	x[11] = probe_read(0xd4282cd8);		/* CIU warm reset vector */
}

/*
 * The RTC keeps running through a reset, and an alarm can still be pending. Its
 * registers read as zero until its clock is on.
 */
#define RTC		0xd4010000u
#define APBC_RTC	0xd4015028u
#define LOG_RTC		(LOG_BASE + 0x300)	/* the last 8 boots, 4 words each */

static void log_rtc(u32 boot, u32 clear_alarm)
{
	volatile u32 *r = (volatile u32 *)(LOG_RTC + (boot & 7) * 16);
	u32 clk = probe_read(APBC_RTC);

	wr(APBC_RTC, 0x83);
	delay(100000);
	r[0] = boot | clk << 16;
	r[1] = probe_read(RTC + 0x0);		/* RCNR */
	r[2] = probe_read(RTC + 0x4);		/* RTAR */
	r[3] = probe_read(RTC + 0x8);		/* RTSR */
	if (clear_alarm) {
		wr(RTC + 0x8, 0x3);		/* AL and HZ; no enables */
		delay(100000);
	}
	wr(APBC_RTC, clk);
}

/* Returns the address to jump to; the NS entry for OP-TEE goes out in r1. */
unsigned long long shim_main(u32 base, u32 r1, u32 r2)
{
	const struct shim_params *p = (const void *)(base + 0x30);
	volatile struct shim_log *l = (volatile void *)LOG_BASE;
	u32 kernel = base + p->kernel_off;
	u32 tee = p->flags & F_TEE;
	u32 i;

	if (l->magic != LOG_MAGIC) {
		for (i = 0; i < sizeof(*l) / 4; i++)
			((volatile u32 *)l)[i] = 0;
		l->magic = LOG_MAGIC;
	}
	l->boots++;
	clear_votes((volatile u32 *)(LOG_BASE + 0x200));
	log_rtc(l->boots, 0);

	if (tee && (p->flags & F_WATCHDOG) && l->attempt) {
		tee = 0;
		l->attempt = 0;
		l->fallbacks++;
		log_rtc(l->boots, 1);
		copy_words(base + p->dtb_off, base + p->alt_dtb_off,
			   p->dtb_size);
		log_state(l->regs[1], base, r1, r2, p->flags);
	} else {
		log_state(l->regs[0], base, r1, r2, p->flags);
	}

	if (!tee) {
		if (p->flags & F_WATCHDOG)
			wdt_start(45);
		return kernel;
	}

	if (p->flags & F_WATCHDOG) {
		l->attempt = 1;
		wr(0x080a0000, 0);	/* early kernel output, if built in */
		wdt_start(60);
	}
	copy_words(p->tee_dst, base + p->tee_off, p->tee_size);

	return ((unsigned long long)kernel << 32) | p->tee_dst;
}
