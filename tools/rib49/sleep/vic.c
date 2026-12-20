/*
 * Interrupts around sleep, included by irq-vic.c: that of Linux 3.16 lost
 * this part, here it is as in Linux 3.4.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <mach/rib_sleep.h>

/* The interrupts the modem shall wake the processor for, in its numbering. */
u32 msm_irq_sleep_mask(void)
{
	return msm_irq_smsm_wake_enable[1];
}

/* From here on only the modem can wake the processor. */
int msm_irq_enter_sleep(void)
{
	struct irq_data *wake = irq_get_irq_data(INT_A9_M2A_6);
	int i, limit = 10;

	for (i = 0; i < VIC_NUM_REGS; i++) {
		u32 pending = readl(VIC_IRQ_STATUS0 + i * 4) &
			      msm_irq_shadow_reg[i].int_en[1];

		/* Asking for sleep triggers this one itself. */
		if (i == INT_A9_M2A_5 / 32)
			pending &= ~(1U << INT_A9_M2A_5 % 32);
		if (pending) {
			pr_info("rib: no sleep, interrupts %d: %x\n",
				i * 32, pending);
			return -EAGAIN;
		}
	}
	msm_irq_write_all_regs(VIC_INT_EN0, 0);
	while (limit-- > 0 && readl(VIC_IRQ_VEC_RD) != -1)
		readl(VIC_IRQ_VEC_PEND_RD);
	msm_irq_set_type(wake, IRQF_TRIGGER_RISING);
	writel(1U << INT_A9_M2A_6 % 32,
	       VIC_INT_TO_REG_ADDR(VIC_INT_ENSET0, INT_A9_M2A_6));
	mb();
	return 0;
}

void msm_irq_exit_sleep(void)
{
	int i;

	msm_irq_ack(irq_get_irq_data(INT_A9_M2A_6));
	for (i = 0; i < VIC_NUM_REGS; i++) {
		writel(msm_irq_shadow_reg[i].int_type, VIC_INT_TYPE0 + i * 4);
		writel(msm_irq_shadow_reg[i].int_polarity,
		       VIC_INT_POLARITY0 + i * 4);
		writel(msm_irq_shadow_reg[i].int_en[0], VIC_INT_EN0 + i * 4);
		writel(msm_irq_shadow_reg[i].int_select,
		       VIC_INT_SELECT0 + i * 4);
	}
	writel(3, VIC_INT_MASTEREN);
	mb();
}

/* The modem saw these while the processor was off; trigger them again. */
void msm_irq_replay(u32 pending)
{
	int i;

	for (i = 0; pending && i < ARRAY_SIZE(msm_irq_to_smsm); i++) {
		int bit = msm_irq_to_smsm[i] - 1;
		u32 mask = 1U << (i & 31);

		if (bit < 0 || bit > 31 || !(pending & 1U << bit))
			continue;
		pending &= ~(1U << bit);
		if (!(readl(VIC_INT_TO_REG_ADDR(VIC_IRQ_STATUS0, i)) & mask))
			writel(mask, VIC_INT_TO_REG_ADDR(VIC_SOFTINT0, i));
	}
	mb();
}
