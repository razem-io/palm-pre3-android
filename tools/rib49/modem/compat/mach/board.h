/* The first I2C bus, i2c-msm.c and rib_power.c. */
#ifndef __RIB_MODEM_BOARD_H
#define __RIB_MODEM_BOARD_H
#include <linux/platform_device.h>

struct msm_i2c_platform_data {
	int clk_freq;
	uint32_t rmutex;
	const char *rsl_id;
	uint32_t pm_lat;
	int pri_clk;
	int pri_dat;
	int aux_clk;
	int aux_dat;
	void (*msm_i2c_config_gpio)(int iface, int config_type);
};
extern struct platform_device msm_device_i2c;

enum { GPIO_CFG_INPUT, GPIO_CFG_OUTPUT };
enum { GPIO_CFG_NO_PULL, GPIO_CFG_PULL_DOWN, GPIO_CFG_KEEPER, GPIO_CFG_PULL_UP };
enum { GPIO_CFG_2MA, GPIO_CFG_16MA = 7 };
#define GPIO_CFG(pin, func, dir, pull, ma) \
	((pin) << 4 | (func) | (dir) << 14 | (pull) << 15 | (ma) << 17)
#define GPIO_CFG_ENABLE	0
void rib_pins(const unsigned int *pins, int count);
static inline int gpio_tlmm_config(unsigned int pin, int off)
{
	rib_pins(&pin, 1);
	return 0;
}
#endif
