
/* Pre 3: seconds counter of the power chip, read only. Prints its control
 * register and the value, for rib-clock.h. */
static int rib_counter_get(char *buf, const struct kernel_param *kp)
{
	struct pm8058_chip *pmic = pm8058_drvdata.pm_chip_data;
	u8 ctrl, v[4], again[4];
	int n;

	if (!pmic)
		return -ENODEV;
	if (msm_ssbi_read(pmic->dev->parent, 0x1E8, &ctrl, 1) < 0)
		return -EIO;
	for (n = 0; n < 5; n++) {
		int i, bad = 0;

		for (i = 0; i < 4; i++)
			bad |= msm_ssbi_read(pmic->dev->parent, 0x1EE + i, &v[i], 1);
		for (i = 0; i < 4; i++)
			bad |= msm_ssbi_read(pmic->dev->parent, 0x1EE + i, &again[i], 1);
		if (bad)
			return -EIO;
		if (!memcmp(v, again, 4))
			return sprintf(buf, "%u %u", ctrl,
				v[0] | v[1] << 8 | v[2] << 16 | (u32)v[3] << 24);
	}
	return -EAGAIN;
}
static const struct kernel_param_ops rib_counter_ops = { .get = rib_counter_get };
module_param_cb(counter, &rib_counter_ops, NULL, 0444);
