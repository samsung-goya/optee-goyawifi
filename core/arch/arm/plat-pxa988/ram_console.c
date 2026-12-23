// SPDX-License-Identifier: BSD-2-Clause
/*
 * Console in reserved DDR. No UART is accessible on these tablets; the log
 * is read from Linux and survives a warm reset.
 */

#include <drivers/serial.h>
#include <io.h>
#include <mm/core_memprot.h>
#include <platform.h>
#include <platform_config.h>
#include <util.h>

#define LOG_MAGIC	0x474f4c54
#define LOG_TEXT_SIZE	(RAM_LOG_SIZE - offsetof(struct ram_log, text))

struct ram_log {
	uint32_t magic;
	uint32_t pos;		/* total bytes written */
	uint32_t size;		/* bytes in text[], a ring buffer */
	uint8_t text[];
};

static struct io_pa_va log_base = { .pa = RAM_LOG_BASE };

static void ram_console_putc(struct serial_chip *chip __unused, int ch)
{
	struct ram_log *log = (void *)io_pa_or_va(&log_base, RAM_LOG_SIZE);
	uint32_t pos = io_read32((vaddr_t)&log->pos);

	io_write8((vaddr_t)&log->text[pos % LOG_TEXT_SIZE], ch);
	io_write32((vaddr_t)&log->pos, pos + 1);
}

static const struct serial_ops ram_console_ops = {
	.putc = ram_console_putc,
};

static struct serial_chip ram_console = { .ops = &ram_console_ops };

struct serial_chip *ram_console_init(void)
{
	struct ram_log *log = (void *)io_pa_or_va(&log_base, RAM_LOG_SIZE);
	static bool started;

	if (!started) {
		io_write32((vaddr_t)&log->pos, 0);
		io_write32((vaddr_t)&log->size, LOG_TEXT_SIZE);
		io_write32((vaddr_t)&log->magic, LOG_MAGIC);
		started = true;
	}

	return &ram_console;
}
