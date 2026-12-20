/* Sensors of the Palm Pre 3, read directly from the second I2C bus as webOS
 * does: LSM303DLH (acceleration and compass) and ISL29040 (light, proximity).
 * Addresses and axes are from Palm's usd_mantaray_pvt.xml. No gyroscope. */
#define LOG_TAG "RibSensors"
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <hardware/sensors.h>
#include <log/log.h>

#define BUS "/dev/i2c-4"
enum { ACCEL, COMPASS, LIGHT, PROXIMITY, COUNT };
enum { ACCEL_CHIP = 0x19, COMPASS_CHIP = 0x1e, LIGHT_CHIP = 0x44 };
/* ISL29040: register 1 */
enum { PROX_ON = 0x80, PROX_SLEEP_200MS = 0x20, LIGHT_ON = 4, LIGHT_2000LUX = 2 };
#define NEAR 35		/* Palm's thresholds */
#define FAR 34

#define MS 1000000LL
static const int64_t fastest[COUNT] = { 10 * MS, 20 * MS, 200 * MS, 100 * MS };

static int64_t now(clockid_t clock)
{
	struct timespec t;
	clock_gettime(clock, &t);
	return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static int get(int fd, int chip, uint8_t reg, uint8_t *to, int n)
{
	struct i2c_msg m[2] = {
		{ .addr = chip, .len = 1, .buf = &reg },
		{ .addr = chip, .flags = I2C_M_RD, .len = n, .buf = to },
	};
	struct i2c_rdwr_ioctl_data d = { m, 2 };
	return ioctl(fd, I2C_RDWR, &d) == 2 ? 0 : -EIO;
}

static int put(int fd, int chip, uint8_t reg, uint8_t value)
{
	uint8_t b[2] = { reg, value };
	struct i2c_msg m = { .addr = chip, .len = 2, .buf = b };
	struct i2c_rdwr_ioctl_data d = { &m, 1 };
	return ioctl(fd, I2C_RDWR, &d) == 1 ? 0 : -EIO;
}

struct context {
	struct sensors_poll_device_1 device;
	pthread_mutex_t lock;
	pthread_cond_t change;
	int fd, on[COUNT], flushes[COUNT], near, light;
	int64_t period[COUNT], next[COUNT];
	float low[3], high[3];	/* of the compass, see correct() */
};

static int power(struct context *c, int s)
{
	int r = 0;
	switch (s) {
	case ACCEL:
		/* 2 g, complete values only; 50 or 100 values per second */
		if (c->on[s])
			r = put(c->fd, ACCEL_CHIP, 0x23, 0x80);
		r |= put(c->fd, ACCEL_CHIP, 0x20, !c->on[s] ? 0x07 :
			 c->period[s] < 20 * MS ? 0x2f : 0x27);
		break;
	case COMPASS:
		/* 30 per second, 1.3 gauss */
		if (c->on[s]) {
			r = put(c->fd, COMPASS_CHIP, 0x00, 0x14);
			r |= put(c->fd, COMPASS_CHIP, 0x01, 0x20);
		}
		r |= put(c->fd, COMPASS_CHIP, 0x02, c->on[s] ? 0 : 3);
		break;
	default:
		r = put(c->fd, LIGHT_CHIP, 0x01,
			(c->on[LIGHT] ? LIGHT_ON | LIGHT_2000LUX : 0) |
			(c->on[PROXIMITY] ? PROX_ON | PROX_SLEEP_200MS : 0));
	}
	if (r)
		ALOGE("sensor %d does not answer", s);
	return r ? -EIO : 0;
}

/* The case and the speaker are magnetic. The middle between the smallest and
 * the largest value is their part, once the phone has been turned around. */
static void correct(struct context *c, float *v)
{
	for (int i = 0; i < 3; i++) {
		if (v[i] < c->low[i]) c->low[i] = v[i];
		if (v[i] > c->high[i]) c->high[i] = v[i];
	}
	for (int i = 0; i < 3; i++)
		if (c->high[i] - c->low[i] > 50)
			v[i] -= (c->high[i] + c->low[i]) / 2;
}

static int turned(struct context *c)
{
	int n = 0;
	for (int i = 0; i < 3; i++)
		n += c->high[i] - c->low[i] > 50;
	return n;
}

/* 1 for a new value, 0 for none */
static int measure(struct context *c, int s, sensors_event_t *e)
{
	uint8_t b[6];

	memset(e, 0, sizeof(*e));
	e->version = sizeof(*e);
	e->sensor = s + 1;
	e->timestamp = now(CLOCK_BOOTTIME);
	switch (s) {
	case ACCEL: {
		const float unit = GRAVITY_EARTH / 16384;
		e->type = SENSOR_TYPE_ACCELEROMETER;
		if (get(c->fd, ACCEL_CHIP, 0x28 | 0x80, b, 6))
			return 0;
		e->acceleration.x = -(int16_t)(b[2] | b[3] << 8) * unit;
		e->acceleration.y = -(int16_t)(b[0] | b[1] << 8) * unit;
		e->acceleration.z = -(int16_t)(b[4] | b[5] << 8) * unit;
		e->acceleration.status = SENSOR_STATUS_ACCURACY_HIGH;
		return 1;
	}
	case COMPASS:
		e->type = SENSOR_TYPE_MAGNETIC_FIELD;
		if (get(c->fd, COMPASS_CHIP, 0x03, b, 6))
			return 0;
		for (int i = 0; i < 6; i += 2)
			if ((int16_t)(b[i] << 8 | b[i + 1]) == -4096)
				return 0;	/* out of range */
		e->magnetic.x = -(int16_t)(b[2] << 8 | b[3]) * 100.f / 1055;
		e->magnetic.y = -(int16_t)(b[0] << 8 | b[1]) * 100.f / 1055;
		e->magnetic.z = -(int16_t)(b[4] << 8 | b[5]) * 100.f / 950;
		correct(c, e->magnetic.v);
		e->magnetic.status = turned(c) == 3 ? SENSOR_STATUS_ACCURACY_HIGH :
			turned(c) ? SENSOR_STATUS_ACCURACY_MEDIUM : SENSOR_STATUS_ACCURACY_LOW;
		return 1;
	case LIGHT:
		e->type = SENSOR_TYPE_LIGHT;
		if (get(c->fd, LIGHT_CHIP, 0x09, b, 2))
			return 0;
		{
			int light = (b[1] & 15) << 8 | b[0];
			if (light == c->light)
				return 0;
			c->light = light;
		}
		e->light = c->light * 0.522f;
		return 1;
	default:
		e->type = SENSOR_TYPE_PROXIMITY;
		if (get(c->fd, LIGHT_CHIP, 0x08, b, 1))
			return 0;
		{
			int near = b[0] >= NEAR ? 1 : b[0] < FAR ? 0 : c->near;
			if (near == c->near)
				return 0;
			c->near = near < 0 ? 0 : near;
		}
		e->distance = c->near ? 0 : 5;
		return 1;
	}
}

static int activate(struct sensors_poll_device_t *d, int handle, int on)
{
	struct context *c = (void *)d;
	int s = handle - 1, r = 0;

	if (s < 0 || s >= COUNT)
		return -EINVAL;
	pthread_mutex_lock(&c->lock);
	if (c->on[s] != !!on) {
		c->on[s] = !!on;
		if (s == PROXIMITY)
			c->near = -1;
		if (s == LIGHT)
			c->light = -1;
		r = power(c, s);
		if (r)
			c->on[s] = 0;
		/* The first value needs a moment. */
		c->next[s] = now(CLOCK_MONOTONIC) + (s < LIGHT ? 40 : 250) * MS;
		pthread_cond_signal(&c->change);
	}
	pthread_mutex_unlock(&c->lock);
	return r;
}

static int batch(struct sensors_poll_device_1 *d, int handle, int flags,
		 int64_t period, int64_t latency)
{
	struct context *c = (void *)d;
	int s = handle - 1, r = 0;

	if (s < 0 || s >= COUNT)
		return -EINVAL;
	pthread_mutex_lock(&c->lock);
	c->period[s] = period < fastest[s] ? fastest[s] : period;
	if (c->on[s] && s == ACCEL)
		r = power(c, s);
	c->next[s] = 0;
	pthread_cond_signal(&c->change);
	pthread_mutex_unlock(&c->lock);
	return r;
}

static int set_delay(struct sensors_poll_device_t *d, int handle, int64_t period)
{
	return batch((void *)d, handle, 0, period, 0);
}

static int flush(struct sensors_poll_device_1 *d, int handle)
{
	struct context *c = (void *)d;
	int s = handle - 1, r = -EINVAL;

	if (s < 0 || s >= COUNT)
		return r;
	pthread_mutex_lock(&c->lock);
	if (c->on[s]) {
		c->flushes[s]++;
		pthread_cond_signal(&c->change);
		r = 0;
	}
	pthread_mutex_unlock(&c->lock);
	return r;
}

static int poll_events(struct sensors_poll_device_t *d, sensors_event_t *e, int count)
{
	struct context *c = (void *)d;
	int n = 0;

	pthread_mutex_lock(&c->lock);
	while (!n) {
		int64_t t = now(CLOCK_MONOTONIC), wake = 0;

		for (int s = 0; s < COUNT; s++) {
			while (c->flushes[s] && n < count) {
				c->flushes[s]--;
				memset(&e[n], 0, sizeof(*e));
				e[n].version = META_DATA_VERSION;
				e[n].type = SENSOR_TYPE_META_DATA;
				e[n].meta_data.what = META_DATA_FLUSH_COMPLETE;
				e[n++].meta_data.sensor = s + 1;
			}
			if (!c->on[s])
				continue;
			if (c->next[s] <= t && n < count) {
				n += measure(c, s, &e[n]);
				c->next[s] += c->period[s];
				if (c->next[s] <= t)
					c->next[s] = t + c->period[s];
			}
			if (!wake || c->next[s] < wake)
				wake = c->next[s];
		}
		if (n)
			break;
		if (wake) {
			struct timespec until = { wake / 1000000000, wake % 1000000000 };
			pthread_cond_timedwait(&c->change, &c->lock, &until);
		} else {
			pthread_cond_wait(&c->change, &c->lock);
		}
	}
	pthread_mutex_unlock(&c->lock);
	return n;
}

static int close_sensors(struct hw_device_t *d)
{
	struct context *c = (void *)d;
	for (int s = 0; s < COUNT; s++)
		activate((void *)d, s + 1, 0);
	close(c->fd);
	free(c);
	return 0;
}

static int open_sensors(const struct hw_module_t *m, const char *name, struct hw_device_t **to)
{
	struct context *c = calloc(1, sizeof(*c));
	pthread_condattr_t a;

	if (!c)
		return -ENOMEM;
	c->fd = open(BUS, O_RDWR | O_CLOEXEC);
	if (c->fd < 0) {
		ALOGE("%s: %s", BUS, strerror(errno));
		free(c);
		return -ENODEV;
	}
	pthread_mutex_init(&c->lock, NULL);
	pthread_condattr_init(&a);
	pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
	pthread_cond_init(&c->change, &a);
	for (int s = 0; s < COUNT; s++)
		c->period[s] = 200 * MS;
	for (int i = 0; i < 3; i++) {
		c->low[i] = 1e6;
		c->high[i] = -1e6;
	}
	c->device.common.tag = HARDWARE_DEVICE_TAG;
	c->device.common.version = SENSORS_DEVICE_API_VERSION_1_3;
	c->device.common.module = (struct hw_module_t *)m;
	c->device.common.close = close_sensors;
	c->device.activate = activate;
	c->device.setDelay = set_delay;
	c->device.poll = poll_events;
	c->device.batch = batch;
	c->device.flush = flush;
	/* All off, whatever ran before. */
	for (int s = 0; s < PROXIMITY; s++)
		power(c, s);
	*to = &c->device.common;
	return 0;
}

#define SENSOR(h, n, v, t, st, range, step, ma, fast, slow, fl) { \
	.name = n, .vendor = v, .version = 1, .handle = h + 1, .type = t, \
	.maxRange = range, .resolution = step, .power = ma, .minDelay = fast, \
	.maxDelay = slow, .stringType = st, .requiredPermission = "", .flags = fl }
static const struct sensor_t sensors[COUNT] = {
	SENSOR(ACCEL, "LSM303DLH Accelerometer", "STMicroelectronics", SENSOR_TYPE_ACCELEROMETER,
	       SENSOR_STRING_TYPE_ACCELEROMETER, 2 * GRAVITY_EARTH, GRAVITY_EARTH / 1024, .25f,
	       10000, 500000, SENSOR_FLAG_CONTINUOUS_MODE),
	SENSOR(COMPASS, "LSM303DLH Magnetometer", "STMicroelectronics", SENSOR_TYPE_MAGNETIC_FIELD,
	       SENSOR_STRING_TYPE_MAGNETIC_FIELD, 130, .1f, .6f,
	       20000, 500000, SENSOR_FLAG_CONTINUOUS_MODE),
	SENSOR(LIGHT, "ISL29040 Light", "Intersil", SENSOR_TYPE_LIGHT,
	       SENSOR_STRING_TYPE_LIGHT, 2138, .522f, .1f,
	       200000, 1000000, SENSOR_FLAG_ON_CHANGE_MODE),
	SENSOR(PROXIMITY, "ISL29040 Proximity", "Intersil", SENSOR_TYPE_PROXIMITY,
	       SENSOR_STRING_TYPE_PROXIMITY, 5, 5, .5f,
	       100000, 1000000, SENSOR_FLAG_ON_CHANGE_MODE),
};

static int list(struct sensors_module_t *m, struct sensor_t const **to)
{
	*to = sensors;
	return COUNT;
}

static struct hw_module_methods_t methods = { .open = open_sensors };
struct sensors_module_t HAL_MODULE_INFO_SYM = {
	.common = {
		.tag = HARDWARE_MODULE_TAG,
		.version_major = 1,
		.id = SENSORS_HARDWARE_MODULE_ID,
		.name = "Pre 3 sensors",
		.author = "Pre3 RAM project",
		.methods = &methods,
	},
	.get_sensors_list = list,
};

#ifdef RIB_TOOL
int main(void)
{
	/* Only these addresses: where the known chips and Invensense's and
	 * ST's gyroscopes would be. Reading their identity changes nothing. */
	static const uint8_t look[][2] = { { 0x18, 0x0f }, { 0x19, 0x0f }, { 0x1e, 0x0a },
		{ 0x44, 0x00 }, { 0x68, 0x00 }, { 0x69, 0x00 }, { 0x6a, 0x0f }, { 0x6b, 0x0f } };
	struct hw_device_t *d;
	int fd = open(BUS, O_RDWR);

	for (unsigned i = 0; i < sizeof(look) / 2; i++) {
		uint8_t id;
		if (get(fd, look[i][0], look[i][1], &id, 1))
			printf("chip 0x%02x: no answer\n", look[i][0]);
		else
			printf("chip 0x%02x: id 0x%02x\n", look[i][0], id);
	}
	close(fd);
	if (open_sensors(&HAL_MODULE_INFO_SYM.common, "", &d))
		return 1;
	for (int s = 0; s < COUNT; s++)
		printf("on %d: %d\n", s, activate((void *)d, s + 1, 1));
	for (int i = 0; i < 12;) {
		sensors_event_t e[8];
		int n = poll_events((void *)d, e, 8);
		for (int k = 0; k < n; k++, i++)
			printf("%d: %.2f %.2f %.2f\n", e[k].sensor, e[k].data[0], e[k].data[1], e[k].data[2]);
	}
	close_sensors(d);
	return 0;
}
#endif
