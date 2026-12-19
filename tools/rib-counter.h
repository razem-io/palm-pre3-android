
/* Appended to drivers/mfd/pmic8058.c. Seconds counter of the power chip, read
 * only. Prints its control register and the value. */
#include <linux/moduleparam.h>
static int rib_counter_get(char *buf, struct kernel_param *kp)
{
	u8 ctrl, v[4], again[4];
	int i, n;

	if (!pmic_chip)
		return -ENODEV;
	if (ssbi_read(pmic_chip->dev, 0x1E8, &ctrl, 1) < 0)
		return -EIO;
	for (n = 0; n < 5; n++) {
		for (i = 0; i < 4; i++)
			if (ssbi_read(pmic_chip->dev, 0x1EE + i, &v[i], 1) < 0)
				return -EIO;
		for (i = 0; i < 4; i++)
			if (ssbi_read(pmic_chip->dev, 0x1EE + i, &again[i], 1) < 0)
				return -EIO;
		if (!memcmp(v, again, 4))
			return sprintf(buf, "%u %u", ctrl,
				v[0] | v[1] << 8 | v[2] << 16 | (u32)v[3] << 24);
	}
	return -EAGAIN;
}
module_param_call(counter, NULL, rib_counter_get, NULL, 0444);
