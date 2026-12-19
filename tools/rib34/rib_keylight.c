/*
 * Keyboard light of the Palm Pre 3: two LEDs on an LM8502, set up as in Palm's
 * driver. Its flash and vibrator outputs are not used here.
 *
 * /sys/class/leds/keypad/brightness holds the wanted level in percent. The
 * light only burns while somebody types: from opening the slider or pressing a
 * key until "seconds" after the last one. Closing the slider ends it at once.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/input.h>
#include <linux/leds.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/workqueue.h>
#include "rib_keylight.h"

#define LM8502_EN	124
enum { ENGINE_CNTRL1 = 0, D4_CONTROL = 9, D5_CONTROL = 10, MISC = 0x36,
       GROUP_FADER1 = 0x48 };

static struct i2c_client *chip;
static unsigned seconds = 10;
module_param(seconds, uint, 0600);
static int level;		/* what the chip shows now, or an error */
module_param(level, int, 0400);
static int wanted;
static unsigned long until;	/* jiffies */
static bool typing;

static void light(struct work_struct *work);
static DECLARE_DELAYED_WORK(light_work, light);

static int change(u8 reg, u8 clear, u8 set)
{
	int value = i2c_smbus_read_byte_data(chip, reg);

	if (value < 0)
		return value;
	return i2c_smbus_write_byte_data(chip, reg, (value & ~clear) | set);
}

static void show(int percent)
{
	int rc;

	if (percent == level)
		return;
	rc = i2c_smbus_write_byte_data(chip, GROUP_FADER1, percent * 255 / 100);
	level = rc ? rc : percent;
}

static void light(struct work_struct *work)
{
	long left = typing ? (long)(until - jiffies) : 0;

	show(left > 0 ? wanted : 0);
	if (left > 0)
		schedule_delayed_work(&light_work, left);
}

static void light_now(void)
{
	cancel_delayed_work(&light_work);
	schedule_delayed_work(&light_work, 0);
}

static void key_event(struct input_handle *handle, unsigned type,
		      unsigned code, int value)
{
	if (type != EV_KEY || value != 1)
		return;
	switch (code) {
	case KEY_END: case KEY_VOLUMEUP: case KEY_VOLUMEDOWN:
		return;
	}
	until = jiffies + seconds * HZ;
	typing = code != RIB_KEY_SLIDER_CLOSE;
	light_now();
}

static int key_connect(struct input_handler *handler, struct input_dev *dev,
		       const struct input_device_id *id)
{
	struct input_handle *handle;
	int rc;

	if (!dev->name || (strcmp(dev->name, "rib-keypad") &&
			   strcmp(dev->name, "gpio-keys")))
		return -ENODEV;
	handle = kzalloc(sizeof(*handle), GFP_KERNEL);
	if (!handle)
		return -ENOMEM;
	handle->dev = dev;
	handle->handler = handler;
	handle->name = "rib-keylight";
	rc = input_register_handle(handle);
	if (!rc) {
		rc = input_open_device(handle);
		if (rc)
			input_unregister_handle(handle);
	}
	if (rc)
		kfree(handle);
	return rc;
}

static void key_disconnect(struct input_handle *handle)
{
	input_close_device(handle);
	input_unregister_handle(handle);
	kfree(handle);
}

static const struct input_device_id key_ids[] = {
	{ .flags = INPUT_DEVICE_ID_MATCH_EVBIT, .evbit = { BIT_MASK(EV_KEY) } },
	{ },
};

static struct input_handler key_handler = {
	.event		= key_event,
	.connect	= key_connect,
	.disconnect	= key_disconnect,
	.name		= "rib-keylight",
	.id_table	= key_ids,
};

static void set_wanted(struct led_classdev *led, enum led_brightness value)
{
	wanted = value;
	light_now();
}

static struct led_classdev keypad = {
	.name		= "keypad",
	.max_brightness	= 100,
	.brightness_set	= set_wanted,
};

static int __devinit keylight_probe(struct i2c_client *client,
				    const struct i2c_device_id *id)
{
	int rc = gpio_request_one(LM8502_EN, GPIOF_OUT_INIT_HIGH, "lm8502");

	if (rc)
		return rc;
	chip = client;
	/* Chip on, power saving on, both LEDs in group 1 with 25.5 mA at most. */
	rc = change(ENGINE_CNTRL1, 0, 0x40);
	if (!rc)
		rc = change(MISC, 0, 0x20);
	if (!rc)
		rc = i2c_smbus_write_byte_data(client, GROUP_FADER1, 0);
	if (!rc)
		rc = i2c_smbus_write_byte_data(client, D4_CONTROL, 0x58);
	if (!rc)
		rc = i2c_smbus_write_byte_data(client, D5_CONTROL, 0x58);
	if (!rc)
		rc = led_classdev_register(&client->dev, &keypad);
	if (rc) {
		gpio_free(LM8502_EN);
		pr_err("rib: no keyboard light, error %d\n", rc);
		return rc;
	}
	return input_register_handler(&key_handler);
}

static int keylight_suspend(struct device *dev)
{
	cancel_delayed_work_sync(&light_work);
	typing = false;
	show(0);
	return 0;
}

static SIMPLE_DEV_PM_OPS(keylight_pm, keylight_suspend, NULL);

static const struct i2c_device_id keylight_ids[] = { { "rib-keylight" }, { } };

static struct i2c_driver keylight_driver = {
	.driver		= { .name = "rib-keylight", .pm = &keylight_pm },
	.id_table	= keylight_ids,
	.probe		= keylight_probe,
};

static int __init keylight_init(void)
{
	return i2c_add_driver(&keylight_driver);
}
late_initcall(keylight_init);
