/* When to charge the battery of the Pre 3. The limits are those webOS used for
 * this phone (powerd of webOS 2.2.4). No kernel calls in here, so that
 * tools/test-rib-charge.c can try every case without a battery. */

struct rib_sample {
	int percent, uv, ua, avg_ua, temp;	/* temp in degrees Celsius */
	int charge, full;			/* counted and possible, uAh */
	unsigned char flags, status;
};

enum rib_charge_state {
	RIB_IDLE, RIB_CHARGING, RIB_FULL, RIB_HOT, RIB_FAULT
};

struct rib_charge {
	enum rib_charge_state state;
	long low_since;		/* seconds, 0: current is not low */
	int stop_percent;	/* level at which it got too hot */
	int stop_temp;		/* and the limit that was reached */
	int over, missing;
};

#define RIB_TEMP_MIN	0
#define RIB_TEMP_WARM	45	/* ends earlier, at a higher current */
#define RIB_TEMP_HOT	50	/* only up to RIB_HOT_UV */
#define RIB_TEMP_MAX	57
#define RIB_START_UV	4230000
#define RIB_FULL_UV	4141000
#define RIB_FULL_UA	40000
#define RIB_WARM_UV	4140000
#define RIB_WARM_UA	80000
#define RIB_HOT_UV	3970000
#define RIB_AGAIN	95	/* a full battery is charged again below */

static int rib_charge_hot(struct rib_charge *c, const struct rib_sample *s,
			  int limit)
{
	c->state = RIB_HOT;
	c->stop_percent = s->percent;
	c->stop_temp = limit;
	return 0;
}

/* One step for every measurement, s is NULL if it failed. "now" counts
 * seconds and is never 0. Returns whether to charge until the next one. */
static int rib_charge_step(struct rib_charge *c, const struct rib_sample *s,
			   int source, long now)
{
	int warm;

	if (!s) {
		if (c->missing < 3)
			c->missing++;
		if (c->missing == 3 && c->state == RIB_CHARGING)
			c->state = RIB_IDLE;
		return c->state == RIB_CHARGING;
	}
	c->missing = 0;
	if (!source) {
		c->state = RIB_IDLE;
		c->over = c->low_since = 0;
		return 0;
	}
	if (c->state == RIB_FULL && s->percent < RIB_AGAIN)
		c->state = RIB_IDLE;
	if (c->state == RIB_HOT && (s->percent < c->stop_percent - 5 ||
				    s->temp < c->stop_temp - 1))
		c->state = RIB_IDLE;
	if (c->state == RIB_IDLE && s->temp > RIB_TEMP_MIN + 1 &&
	    s->temp < RIB_TEMP_MAX - 1 && s->uv < RIB_START_UV) {
		c->state = RIB_CHARGING;
		c->over = c->low_since = 0;
	}
	if (c->state != RIB_CHARGING)
		return 0;

	if (s->temp <= RIB_TEMP_MIN || s->temp >= RIB_TEMP_MAX) {
		c->state = RIB_IDLE;
		return 0;
	}
	if (s->temp >= RIB_TEMP_HOT && s->uv > RIB_HOT_UV)
		return rib_charge_hot(c, s, RIB_TEMP_HOT);
	/* More than the battery can hold went in: something is wrong. */
	c->over = s->full > 0 && s->charge / 6 > s->full / 5 ? c->over + 1 : 0;
	if (c->over > 3) {
		c->state = RIB_FAULT;
		return 0;
	}
	warm = s->temp >= RIB_TEMP_WARM;
	if (s->uv <= (warm ? RIB_WARM_UV : RIB_FULL_UV) || s->avg_ua < 0 ||
	    s->avg_ua >= (warm ? RIB_WARM_UA : RIB_FULL_UA)) {
		c->low_since = 0;
	} else if (!c->low_since) {
		c->low_since = now;
	} else if (now - c->low_since > 27) {
		if (warm)
			return rib_charge_hot(c, s, RIB_TEMP_WARM);
		c->state = RIB_FULL;
		return 0;
	}
	return 1;
}
