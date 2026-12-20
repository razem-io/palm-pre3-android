/*
 * GPS of the Pre 3 for Android. The receiver is part of the modem, which offers
 * it to the main processor as the remote service LOC_API 5.2. This speaks that
 * protocol directly, as described in Qualcomm's loc_api.xdr.
 *
 * Only a search for the position is started and stopped. Nothing the modem
 * keeps, such as server addresses or its own settings, is ever written.
 */
#define _GNU_SOURCE
#define LOG_TAG "rib-gps"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <hardware/gps.h>
#include <log/log.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define PROG		0x3000008c
#define VERS		0x00050001	/* what the calls below belong to */
#define CB_PROG		0x3100008c
#define DEVICE		"/dev/oncrpc/3000008c:00050000"

enum { OPEN = 2, CLOSE, START, STOP, IOCTL };
#define EV_POSITION	0x001
#define EV_SATELLITES	0x002
#define EV_IOCTL	0x080
#define EV_STATUS	0x100

/* Messages are big endian words. */
struct msg {
	uint32_t w[2400];
	unsigned n, end;
	bool bad;
};

#ifdef RIB_TOOL
#define trace(...) printf(__VA_ARGS__)
#else
#define trace(...) do { } while (0)
#endif

static int modem = -1, handle = -1;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t thread;
static int wake[2] = { -1, -1 };
static GpsCallbacks cb;
static uint32_t interval = 1000;
static bool running;

/* The call that waits for its answer, if there is one. */
static struct {
	pthread_mutex_t lock;
	pthread_cond_t done;
	uint32_t id;
	int rc, result;
} waiting = { .lock = PTHREAD_MUTEX_INITIALIZER, .done = PTHREAD_COND_INITIALIZER };

static void put(struct msg *m, uint32_t v)
{
	m->w[m->n++] = htonl(v);
}

static void put64(struct msg *m, uint64_t v)
{
	put(m, v >> 32);
	put(m, v);
}

static uint32_t get(struct msg *m)
{
	if (m->n >= m->end) {
		m->bad = true;
		return 0;
	}
	return ntohl(m->w[m->n++]);
}

static uint64_t get64(struct msg *m)
{
	uint64_t high = get(m);

	return high << 32 | get(m);
}

static float getf(struct msg *m)
{
	union { uint32_t i; float f; } u = { get(m) };

	return u.f;
}

static double getd(struct msg *m)
{
	union { uint64_t i; double d; } u = { get64(m) };

	return u.d;
}

static void call(struct msg *m, int proc)
{
	static uint32_t id = 0x81000000;

	m->n = 0;
	put(m, ++id);
	put(m, 0);		/* a call */
	put(m, 2);
	put(m, PROG);
	put(m, VERS);
	put(m, proc);
	for (int i = 0; i < 4; i++)
		put(m, 0);	/* nobody asks who we are */
}

/* Send the call and return the number the modem answers. The thread that reads
 * everything from the modem finds it. */
static int answer(struct msg *m, int *result)
{
	struct timespec end;
	int rc = 0;

	clock_gettime(CLOCK_REALTIME, &end);
	end.tv_sec += 5;
	pthread_mutex_lock(&waiting.lock);
	waiting.id = ntohl(m->w[0]);
	waiting.rc = -ETIMEDOUT;
	if (TEMP_FAILURE_RETRY(write(modem, m->w, m->n * 4)) < 0) {
		waiting.rc = -errno;
		waiting.id = 0;
	}
	while (waiting.id && !rc)
		rc = pthread_cond_timedwait(&waiting.done, &waiting.lock, &end);
	waiting.id = 0;
	rc = waiting.rc;
	*result = waiting.result;
	pthread_mutex_unlock(&waiting.lock);
	return rc;
}

static void answered(uint32_t id, struct msg *m)
{
	const uint32_t denied = get(m);
	uint32_t failed;

	get(m);
	get(m);
	failed = get(m);
	pthread_mutex_lock(&waiting.lock);
	if (id == waiting.id) {
		waiting.result = get(m);
		waiting.rc = denied || failed || m->bad ? -EPROTO : 0;
		waiting.id = 0;
		pthread_cond_signal(&waiting.done);
	}
	pthread_mutex_unlock(&waiting.lock);
}

static int simple(int proc)
{
	struct msg m;
	int result = -1, rc;

	call(&m, proc);
	put(&m, handle);
	rc = answer(&m, &result);
	if (rc || result)
		ALOGE("call %d: %d, modem says %d", proc, rc, result);
	return rc ? rc : result ? -EIO : 0;
}

/* Every second, with the satellites only and without help from a network. */
static int set_criteria(void)
{
	struct msg m;
	int result = -1, rc;

	call(&m, IOCTL);
	put(&m, handle);
	put(&m, 2);			/* SET_FIX_CRITERIA */
	put(&m, 1);
	put(&m, 2);
	put(&m, 1 | 2 | 4 | 8 | 0x10 | 0x20 | 0x40);
	put(&m, 1);			/* periodic */
	put(&m, 4);			/* standalone */
	put(&m, 50);			/* metres */
	put(&m, 60000);			/* ms */
	put(&m, 0);			/* no half finished positions */
	put(&m, 1);			/* by time */
	put(&m, interval);
	put(&m, 0);
	put(&m, 0);
	rc = answer(&m, &result);
	if (rc || result)
		ALOGE("criteria: %d, modem says %d", rc, result);
	return rc ? rc : result ? -EIO : 0;
}

static void status(int s)
{
	GpsStatus g = { .size = sizeof g, .status = s };

	if (cb.status_cb)
		cb.status_cb(&g);
}

static void position(struct msg *m)
{
	GpsLocation l = { .size = sizeof l };
	const uint64_t valid = get64(m);
	const uint32_t state = get(m);

	for (int i = 0; i < 9; i++)	/* calendar, the same time again */
		get(m);
	l.timestamp = get64(m);
	get(m);				/* leap seconds */
	getf(m);
	l.latitude = getd(m);
	l.longitude = getd(m);
	l.altitude = getf(m);
	getf(m);
	l.speed = getf(m);
	getf(m);
	l.bearing = getf(m);
	l.accuracy = getf(m);
	if (m->bad) {
		ALOGE("position is too short");
		return;
	}
	if (state > 1)			/* 1: still searching */
		ALOGI("no position, state %u", state);
	if (state || (valid & 0x60) != 0x60)
		return;
	l.flags = GPS_LOCATION_HAS_LAT_LONG;
	if (valid & 0x80)
		l.flags |= GPS_LOCATION_HAS_ALTITUDE;
	if (valid & 0x200)
		l.flags |= GPS_LOCATION_HAS_SPEED;
	if (valid & 0x800)
		l.flags |= GPS_LOCATION_HAS_BEARING;
	if (valid & 0x1000)
		l.flags |= GPS_LOCATION_HAS_ACCURACY;
	if (cb.location_cb)
		cb.location_cb(&l);
}

static void satellites(struct msg *m)
{
	GnssSvStatus s = { .size = sizeof s };
	const uint32_t valid = get(m);
	uint32_t n;

	for (int i = 0; i < 5; i++)	/* precision, number of satellites */
		get(m);
	n = get(m);
	if (!(valid & 0x20))
		n = 0;
	for (; n && !m->bad && s.num_svs < GNSS_MAX_SVS; n--) {
		GnssSvInfo *v = &s.gnss_sv_list[s.num_svs];
		const uint32_t has = get(m), system = get(m);

		v->size = sizeof *v;
		v->svid = get(m);
		get(m);
		v->flags = get(m) == 3 && (has & 8) ? GNSS_SV_FLAGS_USED_IN_FIX : 0;
		if (get(m))
			v->flags |= GNSS_SV_FLAGS_HAS_EPHEMERIS_DATA;
		if (get(m))
			v->flags |= GNSS_SV_FLAGS_HAS_ALMANAC_DATA;
		v->elevation = getf(m);
		v->azimuth = getf(m);
		v->c_n0_dbhz = getf(m);
		if (!(has & 0x100))
			v->c_n0_dbhz = 0;
		v->constellation = system == 1 ? GNSS_CONSTELLATION_GPS :
			system == 3 ? GNSS_CONSTELLATION_SBAS :
			system == 5 ? GNSS_CONSTELLATION_GLONASS :
			GNSS_CONSTELLATION_UNKNOWN;
		if (!m->bad && (has & 2))
			s.num_svs++;
	}
	if (cb.gnss_sv_status_cb)
		cb.gnss_sv_status_cb(&s);
}

static void event(struct msg *m)
{
	uint32_t what;

	get(m);				/* our own number from OPEN */
	get(m);
	get64(m);
	if (!get(m))
		return;
	what = get64(m);
	trace("event 0x%x\n", what);
	if (what == EV_POSITION) {
		position(m);
	} else if (what == EV_SATELLITES) {
		satellites(m);
	} else if (what == EV_STATUS) {
		uint32_t kind = get(m), state;

		get(m);
		state = get(m);
		ALOGI("modem: %s %s", kind == 1 ? "receiver" : "search",
		      state == 1 ? "on" : "off");
		if (kind == 1)
			status(state == 1 ? GPS_STATUS_ENGINE_ON : GPS_STATUS_ENGINE_OFF);
	} else if (what == EV_IOCTL) {
		uint32_t type = get(m), result = get(m);

		if (result)
			ALOGE("modem refuses setting %u: %u", type, result);
	}
}

/* For every event the modem calls us in turn, on the same connection, and
 * waits for the answer. */
static void work(void *unused)
{
	struct pollfd p[2] = { { .fd = modem, .events = POLLIN },
			       { .fd = wake[0], .events = POLLIN } };
	static struct msg m;

	while (TEMP_FAILURE_RETRY(poll(p, 2, -1)) > 0 && !p[1].revents) {
		struct msg out = { .n = 0 };
		const ssize_t n = TEMP_FAILURE_RETRY(read(modem, m.w, sizeof m.w));
		uint32_t id, prog, proc;

		if (n < 0) {
			ALOGE("connection to the modem lost: %s", strerror(errno));
			break;
		}
		m.n = 0;
		m.bad = false;
		m.end = n / 4;
		id = get(&m);
		if (get(&m)) {
			answered(id, &m);
			continue;
		}
		get(&m);
		prog = get(&m);
		get(&m);
		proc = get(&m);
		for (int i = 0; i < 2; i++) {	/* who is calling */
			get(&m);
			for (uint32_t k = (get(&m) + 3) / 4; k && !m.bad; k--)
				get(&m);
		}
		put(&out, id);
		put(&out, 1);
		for (int i = 0; i < 3; i++)
			put(&out, 0);
		put(&out, prog == CB_PROG ? 0 : 1);
		if (prog == CB_PROG && proc)
			put(&out, 1);
		if (TEMP_FAILURE_RETRY(write(modem, out.w, out.n * 4)) < 0)
			ALOGE("no answer to the modem: %s", strerror(errno));
		if (prog == CB_PROG && proc == 1 && !m.bad)
			event(&m);
	}
}

static void gps_cleanup(void)
{
	pthread_mutex_lock(&lock);
	if (handle >= 0) {
		if (running)
			simple(STOP);
		simple(CLOSE);
	}
	handle = -1;
	running = false;
	if (thread) {
		TEMP_FAILURE_RETRY(write(wake[1], "", 1));
		pthread_join(thread, NULL);
		thread = 0;
	}
	for (int i = 0; i < 2; i++) {
		if (wake[i] >= 0)
			close(wake[i]);
		wake[i] = -1;
	}
	if (modem >= 0)
		close(modem);
	modem = -1;
	pthread_mutex_unlock(&lock);
}

static int gps_init(GpsCallbacks *callbacks)
{
	struct msg m;
	int rc;

	memset(&cb, 0, sizeof cb);
	memcpy(&cb, callbacks, callbacks->size < sizeof cb ? callbacks->size : sizeof cb);
	pthread_mutex_lock(&lock);
	modem = open(DEVICE, O_RDWR | O_CLOEXEC);
	if (modem < 0 || pipe2(wake, O_CLOEXEC)) {
		ALOGE("no way to the modem: %s", strerror(errno));
		pthread_mutex_unlock(&lock);
		gps_cleanup();
		return -1;
	}
	thread = cb.create_thread_cb("rib-gps", work, NULL);
	call(&m, OPEN);
	put64(&m, EV_POSITION | EV_SATELLITES | EV_IOCTL | EV_STATUS);
	put(&m, 1);
	rc = answer(&m, &handle);
	pthread_mutex_unlock(&lock);
	if (rc || handle < 0) {
		ALOGE("modem does not open its receiver: %d, %d", rc, handle);
		gps_cleanup();
		return -1;
	}
	if (cb.set_capabilities_cb)
		cb.set_capabilities_cb(GPS_CAPABILITY_SCHEDULING);
	ALOGI("receiver ready, handle %d", handle);
	return 0;
}

static int gps_start(void)
{
	int rc;

	pthread_mutex_lock(&lock);
	rc = handle < 0 ? -ENODEV : set_criteria();
	if (!rc)
		rc = simple(START);
	running = !rc;
	pthread_mutex_unlock(&lock);
	if (!rc)
		status(GPS_STATUS_SESSION_BEGIN);
	return rc;
}

static int gps_stop(void)
{
	int rc = 0;

	pthread_mutex_lock(&lock);
	if (running)
		rc = simple(STOP);
	running = false;
	pthread_mutex_unlock(&lock);
	status(GPS_STATUS_SESSION_END);
	return rc;
}

static int gps_mode(GpsPositionMode mode, GpsPositionRecurrence recurrence,
		    uint32_t min_interval, uint32_t accuracy, uint32_t time)
{
	int rc = 0;

	pthread_mutex_lock(&lock);
	interval = min_interval < 1000 ? 1000 : min_interval;
	if (running)
		rc = set_criteria();
	pthread_mutex_unlock(&lock);
	return rc;
}

static int gps_time(GpsUtcTime time, int64_t reference, int uncertainty) { return 0; }
static int gps_place(double latitude, double longitude, float accuracy) { return 0; }
static void gps_forget(GpsAidingData what) { }
static const void *gps_extension(const char *name) { return NULL; }

static const GpsInterface interface = {
	.size = sizeof interface,
	.init = gps_init,
	.start = gps_start,
	.stop = gps_stop,
	.cleanup = gps_cleanup,
	.inject_time = gps_time,
	.inject_location = gps_place,
	.delete_aiding_data = gps_forget,
	.set_position_mode = gps_mode,
	.get_extension = gps_extension,
};

static const GpsInterface *get_interface(struct gps_device_t *d) { return &interface; }

static int close_gps(struct hw_device_t *d)
{
	free(d);
	return 0;
}

static int open_gps(const struct hw_module_t *module, const char *id, struct hw_device_t **out)
{
	struct gps_device_t *d = calloc(1, sizeof *d);

	if (!d)
		return -ENOMEM;
	d->common.tag = HARDWARE_DEVICE_TAG;
	d->common.module = (struct hw_module_t *)module;
	d->common.close = close_gps;
	d->get_gps_interface = get_interface;
	*out = &d->common;
	return 0;
}

static struct hw_module_methods_t methods = { .open = open_gps };

struct hw_module_t HAL_MODULE_INFO_SYM = {
	.tag = HARDWARE_MODULE_TAG,
	.module_api_version = 1,
	.hal_api_version = 0,
	.id = GPS_HARDWARE_MODULE_ID,
	.name = "Pre 3 GPS",
	.author = "rib",
	.methods = &methods,
};

#ifdef RIB_TOOL
/* "rib-gps SECONDS" searches without Android. It never shows where the phone
 * is, only whether it knows. */
static void show_place(GpsLocation *l) { printf("position found, within %.0f m\n", l->accuracy); }
static void show_status(GpsStatus *s) { printf("status %d\n", s->status); }
static void show_satellites(GnssSvStatus *s)
{
	printf("%d satellites:", s->num_svs);
	for (int i = 0; i < s->num_svs; i++)
		printf(" %d(%.0f)", s->gnss_sv_list[i].svid, s->gnss_sv_list[i].c_n0_dbhz);
	printf("\n");
}
static pthread_t start_thread(const char *name, void (*f)(void *), void *arg)
{
	pthread_t t;

	return pthread_create(&t, NULL, (void *(*)(void *))f, arg) ? 0 : t;
}

int main(int argc, char **argv)
{
	GpsCallbacks c = {
		.size = sizeof c,
		.location_cb = show_place,
		.status_cb = show_status,
		.gnss_sv_status_cb = show_satellites,
		.create_thread_cb = start_thread,
	};
	int rc;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (gps_init(&c))
		return 1;
	rc = gps_start();
	printf("start: %d\n", rc);
	if (!rc)
		sleep(argc > 1 ? atoi(argv[1]) : 20);
	printf("stop: %d\n", gps_stop());
	gps_cleanup();
	return rc != 0;
}
#endif
