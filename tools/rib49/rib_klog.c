/*
 * Kernel messages that survive a restart of the Palm Pre 3.
 *
 * Palm's boot loader keeps a few logs in memory that no kernel uses and moves
 * on to the next one at every start (klog= on the command line). This writes
 * all kernel messages into the current one, also while the phone goes to sleep.
 * /sys/kernel/debug/rib_klog returns all logs, the newest last.
 *
 * Runs before anything else in the kernel, so even a start that hangs early
 * leaves its messages behind. "hung" is what rib_fiq.S noted last time.
 *
 * "woke" tells whether the processor ever came back from being switched off
 * before this start, see patch-klog.
 *
 * Format as in Palm's drivers/misc/klog.c.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/console.h>
#include <linux/debugfs.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/printk.h>
#include <linux/string.h>
#include <linux/seq_file.h>
#include "rib.h"

struct klog {
	u32 magic, version, len, count, current_buf, offset[];
};

struct ring {
	u32 magic, len, head, tail;
	u8 data[];
};

static struct klog *klog;
static struct ring *ring;
static u32 __iomem *mark;
static bool woke;
static u32 hung[3];
static const unsigned long size = RIB_KLOG_SIZE;

static struct ring *get_ring(unsigned i)
{
	u32 at = klog->offset[i];
	struct ring *r = (void *)klog + at;

	if (at & 3 || at > size - sizeof(*r) || r->magic != 0x6b627566 ||
	    !r->len || r->len > size - sizeof(*r) - at ||
	    r->head >= r->len || r->tail >= r->len)
		return NULL;
	return r;
}

static void klog_write(struct console *c, const char *s, unsigned n)
{
	u32 head = ring->head, tail = ring->tail;

	while (n--) {
		ring->data[head] = *s++;
		if (++head == ring->len)
			head = 0;
		if (head == tail && ++tail == ring->len)
			tail = 0;
	}
	ring->tail = tail;
	ring->head = head;
	wmb();
}

static struct console klog_console = {
	.name	= "klog",
	.write	= klog_write,
	.flags	= CON_PRINTBUFFER | CON_ENABLED,
	.index	= -1,
};

static int klog_show(struct seq_file *m, void *unused)
{
	unsigned i, n;

	seq_printf(m, "hung %d at %08x, cpsr %08x\n", hung[0] == 0x21514946,
		   hung[1], hung[2]);
	seq_printf(m, "woke %d, now %d\n", woke, readl(mark) == 0x656b6177);
	for (i = 1; i <= klog->count; i++) {
		unsigned nr = (klog->current_buf + i) % klog->count;
		struct ring *r = get_ring(nr);

		seq_printf(m, "\n== log %u of %u\n", nr, klog->count);
		for (n = r ? r->tail : 0; r && n != r->head;
		     n = n + 1 == r->len ? 0 : n + 1)
			seq_putc(m, r->data[n]);
	}
	return 0;
}

static int klog_open(struct inode *inode, struct file *file)
{
	return single_open(file, klog_show, NULL);
}

static const struct file_operations klog_fops = {
	.open		= klog_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= single_release,
};

void __init rib_klog_early(const char *cmdline)
{
	u32 *note = (void __force *)RIB_KLOG_BASE + RIB_HUNG;
	int i;

	if (!strstr(cmdline, "klog=0x4ff00000"))
		return;
	klog = (void __force *)RIB_KLOG_BASE;
	if (klog->magic != 0x6b6c6f67 || klog->version != 1 ||
	    !klog->count || klog->count > 64 ||
	    klog->current_buf >= klog->count)
		goto bad;
	ring = get_ring(klog->current_buf);
	if (!ring)
		goto bad;
	mark = (void *)klog + size - 8;
	woke = readl(mark) == 0x656b6177;
	writel(0, mark);
	for (i = 0; i < ARRAY_SIZE(hung); i++)
		hung[i] = note[i];
	note[0] = 0;
	console_suspend_enabled = 0;
	register_console(&klog_console);
	pr_info("rib: log %u of %u, %u bytes\n", klog->current_buf, klog->count,
		ring->len);
	return;
bad:
	klog = NULL;
	pr_err("rib: no lasting log\n");
}

static int __init klog_init(void)
{
	if (klog)
		debugfs_create_file("rib_klog", 0400, NULL, NULL, &klog_fops);
	return 0;
}
late_initcall(klog_init);
