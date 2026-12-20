/*
 * USB device port of the Palm Pre 3: power, clocks and the transceiver. The
 * controller itself is an ordinary ChipIdea one, its driver does the rest.
 *
 * The order of the resets is that of msm72k_otg.c in Linux 3.4.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>
#include <linux/usb/chipidea.h>
#include <linux/usb/msm_hsusb_hw.h>
#include <linux/usb/otg.h>
#include <linux/usb/phy.h>
#include <linux/usb/ulpi.h>
#include <mach/clk.h>
#include <mach/irqs.h>
#include <mach/msm_iomap.h>

#define MSM_USB_BASE	regs

static void __iomem *regs;
static struct usb_phy phy;
static struct usb_otg otg;
static struct clk *link_clk, *phy_clk;

static int ulpi_run(u32 command)
{
	int i;

	writel(ULPI_RUN | command, USB_ULPI_VIEWPORT);
	for (i = 0; i < 10000; i++) {
		u32 view = readl(USB_ULPI_VIEWPORT);

		if (!(view & ULPI_RUN))
			return ULPI_DATA_READ(view);
		udelay(1);
	}
	return -ETIMEDOUT;
}

static int rib_ulpi_read(struct usb_phy *x, u32 reg)
{
	return ulpi_run(ULPI_READ | ULPI_ADDR(reg));
}

static int rib_ulpi_write(struct usb_phy *x, u32 value, u32 reg)
{
	int rc = ulpi_run(ULPI_WRITE | ULPI_ADDR(reg) | ULPI_DATA(value));

	return rc < 0 ? rc : 0;
}

static struct usb_phy_io_ops ulpi_ops = {
	.read	= rib_ulpi_read,
	.write	= rib_ulpi_write,
};

static void reset_phy(void)
{
	clk_reset(phy_clk, CLK_RESET_ASSERT);
	usleep_range(10000, 12000);
	clk_reset(phy_clk, CLK_RESET_DEASSERT);
	usleep_range(10000, 12000);
}

/* The controller forgets these with every reset. */
static int rib_phy_init(struct usb_phy *x)
{
	writel(PORTSC_PTS_ULPI, USB_PORTSC);
	writel(0, USB_AHBBURST);
	writel(0, USB_AHBMODE);
	rib_ulpi_write(x, 0x30, 0x32);	/* 20 % pre-emphasis */
	rib_ulpi_write(x, 0x02, 0x36);	/* no automatic CDR reset */
	/* Tell the controller when the cable comes and goes. */
	rib_ulpi_write(x, ULPI_INT_SESS_VALID, ULPI_SET(ULPI_USB_INT_EN_RISE));
	rib_ulpi_write(x, ULPI_INT_SESS_VALID, ULPI_SET(ULPI_USB_INT_EN_FALL));
	return 0;
}

static void rib_usb_event(struct ci_hdrc *ci, unsigned int event)
{
	if (event == CI_HDRC_CONTROLLER_RESET_EVENT)
		rib_phy_init(&phy);
}

static struct ci_hdrc_platform_data rib_ci = {
	.name		= "rib_usb",
	.capoffset	= DEF_CAPOFFSET,
	.flags		= CI_HDRC_REGS_SHARED | CI_HDRC_DISABLE_STREAMING,
	.phy_mode	= USBPHY_INTERFACE_MODE_ULPI,
	.dr_mode	= USB_DR_MODE_PERIPHERAL,
	.usb_phy	= &phy,
	.notify_event	= rib_usb_event,
};

static struct clk *get_clk(struct device *dev, const char *name,
			   unsigned long rate)
{
	struct clk *clk = devm_clk_get(dev, name);
	int rc;

	if (IS_ERR(clk)) {
		dev_err(dev, "no clock %s\n", name);
		return clk;
	}
	if (rate)
		clk_set_rate(clk, rate);
	rc = clk_prepare_enable(clk);
	if (rc)
		dev_err(dev, "clock %s: %d\n", name, rc);
	return clk;
}

static int rib_usb_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct regulator *power = devm_regulator_get(dev, "usb");
	struct platform_device *ci;
	int rc, tries;

	if (IS_ERR(power))
		return PTR_ERR(power);
	rc = regulator_set_voltage(power, 3400000, 3400000);
	if (!rc)
		rc = regulator_enable(power);
	if (rc)
		dev_err(dev, "no power: %d\n", rc);

	get_clk(dev, "usb_hs_pclk", 0);
	get_clk(dev, "usb_hs_core_clk", 0);
	link_clk = get_clk(dev, "usb_hs_clk", 60000000);
	phy_clk = devm_clk_get(dev, "usb_phy_clk");
	if (IS_ERR(link_clk) || IS_ERR(phy_clk))
		return -ENODEV;
	regs = devm_ioremap(dev, pdev->resource[0].start,
			    resource_size(&pdev->resource[0]));
	if (!regs)
		return -ENOMEM;

	clk_reset(link_clk, CLK_RESET_ASSERT);
	reset_phy();
	clk_reset(link_clk, CLK_RESET_DEASSERT);
	writel(PORTSC_PTS_ULPI, USB_PORTSC);
	for (tries = 3; tries; tries--) {
		rc = rib_ulpi_write(&phy, ULPI_FUNC_CTRL_SUSPENDM,
				    ULPI_CLR(ULPI_FUNC_CTRL));
		reset_phy();
		if (!rc)
			break;
	}
	dev_info(dev, "transceiver %02x%02x, rc %d\n",
		 rib_ulpi_read(&phy, ULPI_PRODUCT_ID_HIGH),
		 rib_ulpi_read(&phy, ULPI_PRODUCT_ID_LOW), rc);
	if (rc)
		return rc;
	/* Without interrupts of its own until rib_phy_init. */
	rib_ulpi_write(&phy, 0xFF, ULPI_CLR(ULPI_USB_INT_EN_RISE));
	rib_ulpi_write(&phy, 0xFF, ULPI_CLR(ULPI_USB_INT_EN_FALL));

	phy.dev = dev;
	phy.label = "rib";
	phy.otg = &otg;
	phy.type = USB_PHY_TYPE_USB2;
	phy.init = rib_phy_init;
	phy.io_ops = &ulpi_ops;
	otg.usb_phy = &phy;
	rc = usb_add_phy_dev(&phy);
	if (rc)
		return rc;
	ci = ci_hdrc_add_device(dev, pdev->resource, pdev->num_resources,
				&rib_ci);
	return PTR_ERR_OR_ZERO(ci);
}

static struct platform_driver rib_usb_driver = {
	.probe	= rib_usb_probe,
	.driver	= {
		.name = "rib_usb",
		.suppress_bind_attrs = true,
	},
};

static u64 dma_mask = DMA_BIT_MASK(32);

static struct resource rib_usb_resources[] = {
	{
		.start	= MSM_HSUSB_PHYS,
		.end	= MSM_HSUSB_PHYS + MSM_HSUSB_SIZE - 1,
		.flags	= IORESOURCE_MEM,
	}, {
		.start	= INT_USB_HS,
		.end	= INT_USB_HS,
		.flags	= IORESOURCE_IRQ,
	},
};

static struct platform_device rib_usb = {
	.name		= "rib_usb",
	.id		= -1,
	.resource	= rib_usb_resources,
	.num_resources	= ARRAY_SIZE(rib_usb_resources),
	.dev		= {
		.dma_mask		= &dma_mask,
		.coherent_dma_mask	= DMA_BIT_MASK(32),
	},
};

static int __init rib_usb_init(void)
{
	platform_device_register(&rib_usb);
	return platform_driver_register(&rib_usb_driver);
}
device_initcall(rib_usb_init);
