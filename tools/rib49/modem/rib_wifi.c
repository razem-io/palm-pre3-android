/*
 * Wi-Fi chip AR6003 of the Palm Pre 3 on card slot 3. It has no supply before
 * somebody asks for it through /sys/kernel/rib_wifi, because its driver needs
 * files from /system.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/dma-mapping.h>
#include <linux/gpio.h>
#include <linux/kobject.h>
#include <linux/mmc/host.h>
#include <linux/platform_data/mmc-msm_sdcc.h>
#include <linux/platform_device.h>
#include <asm/unaligned.h>
#include <mach/msm_rpcrouter.h>
#include "rib.h"

#define WIFI_RESET	162
#define WIFI_EN		164
#define SDC3_DMA	8

/* Power service of the modem. */
#define PMAPP_PROG	0x30000060
#define PMAPP_SMPS_MODE	28
#define PMAPP_S4	24
#define PMAPP_PWM	1
#define PMAPP_DONT_CARE	0

static const unsigned int wifi_pins[] = {
	RIB_PIN(WIFI_RESET, 0, OUTPUT, PULL_UP, 4),
	RIB_PIN(WIFI_EN, 0, OUTPUT, NO_PULL, 2),
	RIB_PIN(142, 0, INPUT, PULL_UP, 4),
	RIB_PIN(110, 1, INPUT, NO_PULL, 16), RIB_PIN(111, 1, INPUT, NO_PULL, 8),
	RIB_PIN(116, 1, INPUT, NO_PULL, 8), RIB_PIN(117, 1, INPUT, NO_PULL, 8),
	RIB_PIN(118, 1, INPUT, NO_PULL, 8), RIB_PIN(119, 1, INPUT, NO_PULL, 8),
};

static void (*wifi_changed)(int present, void *host);
static void *wifi_host;
static int wifi_on;
static DEFINE_MUTEX(wifi_lock);

/* The shared supply S4 must not enter its saving mode meanwhile. */
static int wifi_supply(u32 mode)
{
	static struct msm_rpc_endpoint *modem;
	static const u32 versions[] = {
		0x00070001, 0x00060001, 0x00050001, 0x00030001, 0x00020001,
	};
	struct {
		struct rpc_request_hdr hdr;
		__be32 voter, supply, mode;
	} *request;
	struct {
		struct rpc_reply_hdr hdr;
		__be32 result;
	} *reply;
	int i, rc;

	for (i = 0; !modem && i < ARRAY_SIZE(versions); i++) {
		modem = msm_rpc_connect_compatible(PMAPP_PROG, versions[i], 0);
		if (IS_ERR(modem))
			modem = NULL;
	}
	if (!modem)
		return -ENODEV;
	request = kzalloc(sizeof(*request) + 256, GFP_KERNEL);
	if (!request)
		return -ENOMEM;
	reply = (void *)(request + 1);
	/* The four letters as a number of this processor. */
	request->voter = cpu_to_be32(get_unaligned_le32("WIFI"));
	request->supply = cpu_to_be32(PMAPP_S4);
	request->mode = cpu_to_be32(mode);
	rc = msm_rpc_call_reply(modem, PMAPP_SMPS_MODE, request,
				sizeof(*request), reply, 256, 5 * HZ);
	if (rc >= (int)sizeof(*reply))
		rc = reply->result ? -EIO : 0;
	else if (rc >= 0)
		rc = -EPROTO;
	kfree(request);
	return rc;
}

static int wifi_register(void (*callback)(int, void *), void *host)
{
	wifi_changed = callback;
	wifi_host = host;
	return 0;
}

static ssize_t wifi_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	return sprintf(buf, "%d\n", wifi_on);
}

static ssize_t wifi_store(struct kobject *k, struct kobj_attribute *a,
			  const char *buf, size_t size)
{
	int on = buf[0] == '1', rc = 0;

	mutex_lock(&wifi_lock);
	if (on != wifi_on) {
		rc = wifi_supply(on ? PMAPP_PWM : PMAPP_DONT_CARE);
		if (rc) {
			pr_err("rib: no supply for Wi-Fi, error %d\n", rc);
			goto out;
		}
		rib_pins(wifi_pins, ARRAY_SIZE(wifi_pins));
		gpio_set_value(WIFI_RESET, on);
		gpio_set_value(WIFI_EN, on);
		wifi_on = on;
		msleep(250);
		if (wifi_changed)
			wifi_changed(on, wifi_host);
	}
out:
	mutex_unlock(&wifi_lock);
	return rc ? rc : size;
}

static struct kobj_attribute wifi_attr =
	__ATTR(rib_wifi, 0600, wifi_show, wifi_store);

static struct msm_mmc_platform_data wifi_slot = {
	.ocr_mask	= MMC_VDD_20_21,
	.caps		= MMC_CAP_4_BIT_DATA | MMC_CAP_SDIO_IRQ,
	.register_status_notify = wifi_register,
};

static struct resource wifi_resources[] = {
	DEFINE_RES_MEM(0xA3000000, SZ_4K),
	DEFINE_RES_NAMED(INT_SDC3_0, 1, "cmd_irq", IORESOURCE_IRQ),
	DEFINE_RES_DMA(SDC3_DMA),
};

static u64 wifi_dma = DMA_BIT_MASK(32);

static struct platform_device wifi_device = {
	.name		= "msm_sdcc",
	.id		= 3,
	.resource	= wifi_resources,
	.num_resources	= ARRAY_SIZE(wifi_resources),
	.dev		= {
		.platform_data		= &wifi_slot,
		.dma_mask		= &wifi_dma,
		.coherent_dma_mask	= DMA_BIT_MASK(32),
	},
};

/* After the internal storage, which must stay the first one. */
static int __init wifi_init(void)
{
	int rc = gpio_request_one(WIFI_RESET, GPIOF_OUT_INIT_LOW, "wifi reset");

	if (!rc)
		rc = gpio_request_one(WIFI_EN, GPIOF_OUT_INIT_LOW, "wifi on");
	if (!rc)
		rc = sysfs_create_file(kernel_kobj, &wifi_attr.attr);
	if (!rc)
		rc = platform_device_register(&wifi_device);
	if (rc)
		pr_err("rib: no Wi-Fi, error %d\n", rc);
	return rc;
}
late_initcall(wifi_init);
