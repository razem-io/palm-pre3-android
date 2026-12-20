/*
 * Pins around sleep, included by gpio-msm-v1.c; from Linux 3.4.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <mach/rib_sleep.h>

static struct rib_pins_asleep *pins_asleep;

static void msm_gpio_replay(unsigned long unused)
{
	int i, j;

	local_irq_disable();
	for (i = 0; i < ARRAY_SIZE(pins_asleep->num_fired); i++)
		for (j = 0; j < pins_asleep->num_fired[i] &&
			    j < ARRAY_SIZE(pins_asleep->fired[i]); j++)
			if (pins_asleep->fired[i][j] < NR_GPIO_IRQS)
				generic_handle_irq(FIRST_GPIO_IRQ +
						   pins_asleep->fired[i][j]);
	local_irq_enable();
}

static DECLARE_TASKLET(msm_gpio_replay_tasklet, msm_gpio_replay, 0);

static void spread(u32 *to, int first, u32 bits)
{
	u64 wide = (u64)bits << first % 32;

	to[first / 32] |= wide;
	if (wide >> 32)
		to[first / 32 + 1] |= wide >> 32;
}

void msm_gpio_enter_sleep(struct rib_pins_asleep *pins)
{
	int i;

	for (i = 0; i < msm_gpio_count; i++)
		msm_gpio_writel(&msm_gpio_chips[i],
				msm_gpio_chips[i].int_enable[1],
				MSM_GPIO_INT_EN);
	if (!pins)
		return;
	memset(pins->enabled, 0, sizeof(pins->enabled));
	memset(pins->detection, 0, sizeof(pins->detection));
	memset(pins->polarity, 0, sizeof(pins->polarity));
	for (i = 0; i < msm_gpio_count; i++) {
		struct msm_gpio_chip *chip = &msm_gpio_chips[i];
		int first = chip->chip.base;

		spread(pins->enabled, first, chip->int_enable[1]);
		spread(pins->detection, first,
		       msm_gpio_readl(chip, MSM_GPIO_INT_EDGE));
		spread(pins->polarity, first,
		       msm_gpio_readl(chip, MSM_GPIO_INT_POS));
	}
	pins->num_fired[0] = pins->num_fired[1] = 0;
}

void msm_gpio_exit_sleep(struct rib_pins_asleep *pins)
{
	int i;

	for (i = 0; i < msm_gpio_count; i++)
		msm_gpio_writel(&msm_gpio_chips[i],
				msm_gpio_chips[i].int_enable[0],
				MSM_GPIO_INT_EN);
	if (!pins)
		return;
	if (pins->num_fired[0] || pins->num_fired[1]) {
		pr_info("rib: woken by pin %d\n",
			pins->fired[!pins->num_fired[0]][0]);
		pins_asleep = pins;
		tasklet_schedule(&msm_gpio_replay_tasklet);
	}
}
