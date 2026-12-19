/*
 * Test images only: presses the keys of the Palm Pre 3 without a finger.
 *
 * /sys/kernel/debug/rib_test takes "pin <gpio> <0|1>" for the buttons and
 * "column <0-6> <0|1>" for the keyboard. 1 turns the pull-up of that line into
 * a pull-down, so the line really goes low and everything behind it works as
 * with a pressed key. Nothing is driven, a real key still wins.
 * "alive <1-600>" sets when the phone restarts by itself, 0 stops that.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/debugfs.h>
#include <linux/gpio.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/mfd/pm8xxx/gpio.h>
#include <linux/module.h>
#include <linux/uaccess.h>
#include <mach/irqs.h>

void rib_test_alive(unsigned seconds);

static const u8 pins[] = { 43, 37, 180, 40, 20, 44 };

static int press_pin(unsigned pin, int down)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(pins); i++)
		if (pins[i] == pin)
			return gpio_tlmm_config(GPIO_CFG(pin, 0, GPIO_CFG_INPUT,
				down ? GPIO_CFG_PULL_DOWN : GPIO_CFG_PULL_UP,
				GPIO_CFG_2MA), GPIO_CFG_ENABLE);
	return -EINVAL;
}

/* Settings as in pmic8xxx-keypad.c, only the pull differs. */
static int press_column(unsigned column, int down)
{
	struct pm_gpio sense = {
		.direction	= PM_GPIO_DIR_IN,
		.pull		= down ? PM_GPIO_PULL_DN : PM_GPIO_PULL_UP_31P5,
		.vin_sel	= PM_GPIO_VIN_S4,
		.out_strength	= PM_GPIO_STRENGTH_NO,
		.function	= PM_GPIO_FUNC_NORMAL,
		.inv_int_pol	= 1,
	};

	if (column > 6)
		return -EINVAL;
	return pm8xxx_gpio_config(NR_GPIO_IRQS + column, &sense);
}

static ssize_t test_write(struct file *file, const char __user *from,
			  size_t size, loff_t *unused)
{
	char text[32] = "";
	unsigned n;
	int down, rc = -EINVAL;

	if (size >= sizeof(text) || copy_from_user(text, from, size))
		return -EINVAL;
	if (sscanf(text, "pin %u %d", &n, &down) == 2)
		rc = press_pin(n, down);
	else if (sscanf(text, "column %u %d", &n, &down) == 2)
		rc = press_column(n, down);
	else if (sscanf(text, "alive %u", &n) == 1 && n <= 600) {
		rib_test_alive(n);
		rc = 0;
	}
	return rc ? rc : size;
}

static ssize_t test_read(struct file *file, char __user *to, size_t size,
			 loff_t *at)
{
	char text[128];
	int i, n = 0;

	for (i = 0; i < ARRAY_SIZE(pins); i++)
		n += scnprintf(text + n, sizeof(text) - n, "%u=%d ", pins[i],
			       !!gpio_get_value(pins[i]));
	return simple_read_from_buffer(to, size, at, text, n);
}

static const struct file_operations test_fops = {
	.owner	= THIS_MODULE,
	.read	= test_read,
	.write	= test_write,
};

static int __init rib_test_init(void)
{
	debugfs_create_file("rib_test", 0600, NULL, NULL, &test_fops);
	return 0;
}
late_initcall(rib_test_init);
