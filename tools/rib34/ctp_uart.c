/*
 * Receiver for the touch screen of the Palm Pre 3: /dev/ctp_uart.
 *
 * The touch chip only sends, at 3 Mbit/s, and Palm's touch program reads the
 * raw data. Palm's own driver (hsuart, msm_hsuart, msm_uart_dm) changes clocks
 * while holding a spinlock and uses DMA calls that Linux 3.4 no longer has.
 * Here the interrupt empties the 256 byte FIFO itself.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/clk.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/fs.h>
#include <linux/gpio.h>
#include <linux/hsuart.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/poll.h>
#include <linux/sched.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>
#include <linux/wait.h>
#include "../../tty/serial/msm_serial_hs_hwreg.h"

#define CTP_WAKE	48
#define CLOCK_RATE	48000000	/* 16 x 3 Mbit/s */
#define WATERMARK	32		/* words, half of the FIFO */
/* Idle time that ends a packet: 750 us, in bytes. */
#define STALE		(3000000 / 13333)
#define RX_IRQS		(UARTDM_ISR_RXLEV_BMSK | UARTDM_ISR_RXSTALE_BMSK)
#define RING		16384		/* power of two */

static void __iomem *regs;
static struct clk *core_clk, *bus_clk;
static int ctp_irq;
static unsigned long in_use;
static DEFINE_SPINLOCK(ctp_lock);
static DEFINE_MUTEX(read_lock);
static DEFINE_MUTEX(open_lock);		/* clocks stay on while held and in use */
static DECLARE_WAIT_QUEUE_HEAD(ctp_wait);
static u8 ring[RING];
static unsigned head, tail;		/* run freely, protected by ctp_lock */
/*
 * Readers see data up to here. Palm's touch program forgets the beginning of a
 * packet when the rest is not there yet, so wait until the line is quiet.
 */
static unsigned ready;
static int counted;			/* bytes already taken from this packet */
static unsigned long total, dropped, overruns, frame_errors;

static inline void put(u32 value, unsigned reg)
{
	writel_relaxed(value, regs + reg);
}

static inline u32 get(unsigned reg)
{
	return readl_relaxed(regs + reg);
}

static void expect_packet(void)
{
	put(RESET_STALE_INT, UARTDM_CR_ADDR);
	put(0xFFFFFF, UARTDM_DMRX_ADDR);
	put(STALE_EVENT_ENABLE, UARTDM_CR_ADDR);
}

static irqreturn_t ctp_interrupt(int irq, void *unused)
{
	u32 why;
	int count;

	spin_lock(&ctp_lock);
	why = get(UARTDM_MISR_ADDR);
	if (!(why & RX_IRQS)) {
		spin_unlock(&ctp_lock);
		return IRQ_NONE;
	}
	put(0, UARTDM_IMR_ADDR);
	if (get(UARTDM_SR_ADDR) & UARTDM_SR_OVERRUN_BMSK) {
		overruns++;
		put(RESET_ERROR_STATUS, UARTDM_CR_ADDR);
	}
	if (why & UARTDM_ISR_RXSTALE_BMSK) {
		count = get(UARTDM_RX_TOTAL_SNAP_ADDR) - counted;
		counted = 0;
	} else {
		count = 4 * WATERMARK;
		counted += count;
	}
	while (count > 0) {
		u32 state = get(UARTDM_SR_ADDR), word;
		int i;

		if (!(state & UARTDM_SR_RXRDY_BMSK)) {
			counted -= count;
			break;
		}
		if (state & UARTDM_SR_PAR_FRAME_BMSK)
			frame_errors++;
		word = get(UARTDM_RF_ADDR);
		for (i = 0; i < 4 && count > 0; i++, count--, word >>= 8) {
			if (head - tail >= RING) {
				dropped++;
				continue;
			}
			ring[head++ % RING] = word;
			total++;
		}
	}
	if (why & UARTDM_ISR_RXSTALE_BMSK || head - tail > RING / 2)
		ready = head;
	expect_packet();
	put(RX_IRQS, UARTDM_IMR_ADDR);
	mb();
	spin_unlock(&ctp_lock);
	wake_up_interruptible(&ctp_wait);
	return IRQ_HANDLED;
}

static int ctp_open(struct inode *inode, struct file *file)
{
	int rc;

	mutex_lock(&open_lock);
	if (test_and_set_bit(0, &in_use)) {
		mutex_unlock(&open_lock);
		return -EBUSY;
	}
	rc = clk_set_rate(core_clk, CLOCK_RATE);
	if (rc)
		goto busy;
	rc = clk_prepare_enable(bus_clk);
	if (rc)
		goto busy;
	rc = clk_prepare_enable(core_clk);
	if (rc)
		goto bus;
	put(0, UARTDM_IMR_ADDR);
	put(0, UARTDM_DMEN_ADDR);
	put(RESET_RX, UARTDM_CR_ADDR);
	put(RESET_TX, UARTDM_CR_ADDR);
	put(RESET_ERROR_STATUS, UARTDM_CR_ADDR);
	put(RESET_BREAK_INT, UARTDM_CR_ADDR);
	put(RESET_CTS, UARTDM_CR_ADDR);
	put(0, UARTDM_MR1_ADDR);	/* no flow control */
	put(EIGHT_BPC | STOP_BIT_ONE | NO_PARITY, UARTDM_MR2_ADDR);
	put(0xFF, UARTDM_CSR_ADDR);
	put((STALE & 0x1f) | (STALE >> 5 << 7), UARTDM_IPR_ADDR);
	put(WATERMARK, UARTDM_RFWR_ADDR);
	head = tail = ready = 0;
	counted = 0;
	total = dropped = overruns = frame_errors = 0;
	mb();
	rc = request_irq(ctp_irq, ctp_interrupt, IRQF_TRIGGER_HIGH, "ctp_uart",
			 &ctp_lock);
	if (rc)
		goto core;
	spin_lock_irq(&ctp_lock);
	expect_packet();
	put(UARTDM_CR_RX_EN_BMSK, UARTDM_CR_ADDR);
	put(RX_IRQS, UARTDM_IMR_ADDR);
	mb();
	spin_unlock_irq(&ctp_lock);
	mutex_unlock(&open_lock);
	return nonseekable_open(inode, file);
core:
	clk_disable_unprepare(core_clk);
bus:
	clk_disable_unprepare(bus_clk);
busy:
	clear_bit(0, &in_use);
	mutex_unlock(&open_lock);
	pr_err("ctp_uart: open failed %d\n", rc);
	return rc;
}

static int ctp_release(struct inode *inode, struct file *file)
{
	mutex_lock(&open_lock);
	spin_lock_irq(&ctp_lock);
	put(0, UARTDM_IMR_ADDR);
	put(UARTDM_CR_RX_DISABLE_BMSK, UARTDM_CR_ADDR);
	mb();
	spin_unlock_irq(&ctp_lock);
	free_irq(ctp_irq, &ctp_lock);
	clk_disable_unprepare(core_clk);
	clk_disable_unprepare(bus_clk);
	clear_bit(0, &in_use);
	mutex_unlock(&open_lock);
	return 0;
}

/* Like Palm's driver: without O_NONBLOCK wait until all bytes are there. */
static ssize_t ctp_read(struct file *file, char __user *to, size_t size,
			loff_t *unused)
{
	size_t done = 0;
	ssize_t rc = 0;

	if (mutex_lock_interruptible(&read_lock))
		return -ERESTARTSYS;
	while (done < size) {
		u8 part[256];
		size_t n = 0;

		spin_lock_irq(&ctp_lock);
		while (n < sizeof(part) && n < size - done && tail != ready)
			part[n++] = ring[tail++ % RING];
		spin_unlock_irq(&ctp_lock);
		if (n) {
			if (copy_to_user(to + done, part, n)) {
				rc = -EFAULT;
				break;
			}
			done += n;
			continue;
		}
		if (file->f_flags & O_NONBLOCK) {
			rc = -EAGAIN;
			break;
		}
		rc = wait_event_interruptible(ctp_wait, ready != tail);
		if (rc)
			break;
	}
	mutex_unlock(&read_lock);
	return done ? done : rc;
}

static unsigned int ctp_poll(struct file *file, struct poll_table_struct *wait)
{
	poll_wait(file, &ctp_wait, wait);
	return ready != tail ? POLLIN | POLLRDNORM : 0;
}

/* Palm's touch program only ever asks to forget what has arrived. */
static long ctp_ioctl(struct file *file, unsigned int cmd, unsigned long what)
{
	if (cmd != HSUART_IOCTL_FLUSH && cmd != HSUART_IOCTL_CLEAR_FIFO)
		return -ENOTTY;
	spin_lock_irq(&ctp_lock);
	if (what & HSUART_RX_FIFO) {
		put(RESET_RX, UARTDM_CR_ADDR);
		counted = 0;
		expect_packet();
		put(UARTDM_CR_RX_EN_BMSK, UARTDM_CR_ADDR);
		mb();
	}
	if (what & HSUART_RX_QUEUE)
		tail = ready = head;
	spin_unlock_irq(&ctp_lock);
	return 0;
}

static const struct file_operations ctp_fops = {
	.owner		= THIS_MODULE,
	.llseek		= no_llseek,
	.open		= ctp_open,
	.release	= ctp_release,
	.read		= ctp_read,
	.poll		= ctp_poll,
	.unlocked_ioctl	= ctp_ioctl,
};

static struct miscdevice ctp_device = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "ctp_uart",
	.fops	= &ctp_fops,
};

/* Palm's touch program wakes the chip through /sys/user_hw/pins/ctp/wake. */
static ssize_t level_show(struct kobject *k, struct kobj_attribute *a, char *b)
{
	return sprintf(b, "%d\n", !!gpio_get_value(CTP_WAKE));
}

static ssize_t level_store(struct kobject *k, struct kobj_attribute *a,
			   const char *b, size_t n)
{
	gpio_set_value(CTP_WAKE, !!simple_strtoul(b, NULL, 10));
	return n;
}

static struct kobj_attribute level = __ATTR(level, 0600, level_show,
					    level_store);

static ssize_t counters_show(struct device *dev, struct device_attribute *a,
			     char *b)
{
	return sprintf(b, "bytes=%lu dropped=%lu overruns=%lu frame_errors=%lu\n",
		       total, dropped, overruns, frame_errors);
}
static DEVICE_ATTR(counters, 0444, counters_show, NULL);

static int __init wake_node(void)
{
	static const char * const path[] = { "user_hw", "pins", "ctp", "wake" };
	struct kobject *k = NULL;
	int i, rc;

	rc = gpio_request(CTP_WAKE, "CTP_WAKE");
	if (rc)
		return rc;
	gpio_direction_output(CTP_WAKE, 1);
	for (i = 0; i < ARRAY_SIZE(path); i++) {
		k = kobject_create_and_add(path[i], k);
		if (!k)
			return -ENOMEM;
	}
	return sysfs_create_file(k, &level.attr);
}

#ifdef CONFIG_RIB_TEST
/* Test images only: what is written to /sys/kernel/debug/ctp_replay leaves the
 * transmitter and comes back through the receiver, inside the chip. Whoever
 * has /dev/ctp_uart open gets it as if the touch chip had sent it. */
static ssize_t replay_write(struct file *file, const char __user *from,
			    size_t size, loff_t *unused)
{
	static DEFINE_MUTEX(lock);
	static u8 data[4096];
	size_t i;
	int rc = 0, wait;

	if (!size || size > sizeof(data))
		return -EINVAL;
	mutex_lock(&lock);
	mutex_lock(&open_lock);
	if (!in_use) {
		rc = -ENODEV;
		goto out;
	}
	if (copy_from_user(data, from, size)) {
		rc = -EFAULT;
		goto out;
	}
	spin_lock_irq(&ctp_lock);
	put(UARTDM_MR2_LOOP_MODE_BMSK | EIGHT_BPC | STOP_BIT_ONE | NO_PARITY,
	    UARTDM_MR2_ADDR);
	put(RESET_TX, UARTDM_CR_ADDR);
	put(UARTDM_CR_TX_EN_BMSK, UARTDM_CR_ADDR);
	put(CLEAR_TX_READY, UARTDM_CR_ADDR);
	put(size, UARTDM_NCF_TX_ADDR);
	mb();
	spin_unlock_irq(&ctp_lock);
	for (i = 0; i < size && !rc; i += 4) {
		u32 word = 0;

		memcpy(&word, data + i, min_t(size_t, 4, size - i));
		for (wait = 0; !(get(UARTDM_SR_ADDR) & UARTDM_SR_TXRDY_BMSK);
		     wait++) {
			if (wait > 2000) {
				rc = -EIO;
				break;
			}
			udelay(5);
		}
		if (!rc)
			put(word, UARTDM_TF_ADDR);
	}
	mb();
	for (wait = 0; wait < 20 && !(get(UARTDM_SR_ADDR) &
				      UARTDM_SR_TXEMT_BMSK); wait++)
		usleep_range(100, 200);
	usleep_range(1500, 2000);	/* the packet ends after 750 us */
	spin_lock_irq(&ctp_lock);
	put(UARTDM_CR_TX_DISABLE_BMSK, UARTDM_CR_ADDR);
	put(EIGHT_BPC | STOP_BIT_ONE | NO_PARITY, UARTDM_MR2_ADDR);
	mb();
	spin_unlock_irq(&ctp_lock);
out:
	mutex_unlock(&open_lock);
	mutex_unlock(&lock);
	return rc ? rc : size;
}

static const struct file_operations replay_fops = {
	.owner	= THIS_MODULE,
	.write	= replay_write,
};
#endif

static int __init ctp_probe(struct platform_device *pdev)
{
	struct resource *mem = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	int rc;

	if (pdev->id != 1 || !mem)
		return -ENODEV;
	ctp_irq = platform_get_irq(pdev, 0);
	if (ctp_irq < 0)
		return ctp_irq;
	core_clk = clk_get(&pdev->dev, "core_clk");
	bus_clk = clk_get(&pdev->dev, "iface_clk");
	if (IS_ERR(core_clk) || IS_ERR(bus_clk)) {
		dev_err(&pdev->dev, "ctp_uart: no clock\n");
		return -ENODEV;
	}
	regs = ioremap(mem->start, resource_size(mem));
	if (!regs)
		return -ENOMEM;
	rc = wake_node();
	if (rc)
		dev_err(&pdev->dev, "ctp_uart: no wake pin %d\n", rc);
	if (device_create_file(&pdev->dev, &dev_attr_counters))
		dev_err(&pdev->dev, "ctp_uart: no counters\n");
#ifdef CONFIG_RIB_TEST
	debugfs_create_file("ctp_replay", 0200, NULL, NULL, &replay_fops);
#endif
	return misc_register(&ctp_device);
}

static struct platform_driver ctp_driver = {
	.driver = { .name = "msm_serial_hs", .owner = THIS_MODULE },
};

static int __init ctp_init(void)
{
	return platform_driver_probe(&ctp_driver, ctp_probe);
}
module_init(ctp_init);
MODULE_LICENSE("GPL v2");
