/* Included in Palm's a6.c on the single-A6 Rib board only.
 * Read the same register descriptors as webOS. Never configure charging. */
#include <linux/power_supply.h>
int rib_serial_online;
static struct device *rib_a6;
static DEFINE_MUTEX(rib_lock);
static struct rib_sample { int percent, uv, ua, temp, usb; } rib_last;
static int rib_registered, rib_usb_registered;
static enum power_supply_property rib_props[] = {
    POWER_SUPPLY_PROP_STATUS, POWER_SUPPLY_PROP_PRESENT, POWER_SUPPLY_PROP_CAPACITY,
    POWER_SUPPLY_PROP_VOLTAGE_NOW, POWER_SUPPLY_PROP_CURRENT_NOW,
    POWER_SUPPLY_PROP_TEMP, POWER_SUPPLY_PROP_HEALTH, POWER_SUPPLY_PROP_TECHNOLOGY
};
static enum power_supply_property rib_usb_props[] = { POWER_SUPPLY_PROP_ONLINE };
static int rib_get(struct power_supply *s, enum power_supply_property p,
                   union power_supply_propval *v)
{
    struct rib_sample a;
    mutex_lock(&rib_lock);
    a = rib_last;
    mutex_unlock(&rib_lock);
    switch (p) {
    case POWER_SUPPLY_PROP_ONLINE: v->intval = a.usb; break;
    case POWER_SUPPLY_PROP_PRESENT: v->intval = 1; break;
    case POWER_SUPPLY_PROP_CAPACITY: v->intval = a.percent; break;
    case POWER_SUPPLY_PROP_TEMP: v->intval = a.temp * 10; break;
    case POWER_SUPPLY_PROP_CURRENT_NOW: v->intval = a.ua; break;
    case POWER_SUPPLY_PROP_VOLTAGE_NOW: v->intval = a.uv; break;
    case POWER_SUPPLY_PROP_HEALTH: v->intval = POWER_SUPPLY_HEALTH_UNKNOWN; break;
    case POWER_SUPPLY_PROP_TECHNOLOGY: v->intval = POWER_SUPPLY_TECHNOLOGY_LION; break;
    case POWER_SUPPLY_PROP_STATUS:
        v->intval = a.ua < 0 ? POWER_SUPPLY_STATUS_DISCHARGING :
            a.usb && a.percent == 100 ? POWER_SUPPLY_STATUS_FULL :
            a.ua > 0 ? POWER_SUPPLY_STATUS_CHARGING : POWER_SUPPLY_STATUS_NOT_CHARGING;
        break;
    default: return -EINVAL;
    }
    return 0;
}
static struct power_supply rib_bat = {
    .name="battery", .type=POWER_SUPPLY_TYPE_BATTERY,
    .properties=rib_props, .num_properties=ARRAY_SIZE(rib_props), .get_property=rib_get
};
static struct power_supply rib_usb = {
    .name="usb", .type=POWER_SUPPLY_TYPE_USB,
    .properties=rib_usb_props, .num_properties=1, .get_property=rib_get
};
static int rib_measure(int idx, char *buf, int *out)
{
    return a6_generic_show(rib_a6, &a6_register_desc_arr[idx].dev_attr, buf)>0 &&
           sscanf(buf, "%d", out)==1;
}
static void rib_sample_work(struct work_struct *work);
static DECLARE_DELAYED_WORK(rib_poll, rib_sample_work);
static void rib_sample_work(struct work_struct *work)
{
    struct rib_sample a;
    char *buf = kmalloc(PAGE_SIZE, GFP_KERNEL);
    int ok = buf && rib_measure(9,buf,&a.percent) && rib_measure(13,buf,&a.uv) &&
             rib_measure(12,buf,&a.temp) && rib_measure(14,buf,&a.ua);
    kfree(buf);
    if (ok && a.percent>=0 && a.percent<=100 && a.uv>0) {
        a.usb = ACCESS_ONCE(rib_serial_online);
        mutex_lock(&rib_lock);
        rib_last = a;
        mutex_unlock(&rib_lock);
        if (!rib_usb_registered) rib_usb_registered = !power_supply_register(rib_a6,&rib_usb);
        if (!rib_registered) rib_registered = !power_supply_register(rib_a6,&rib_bat);
        if (rib_registered) power_supply_changed(&rib_bat);
        if (rib_usb_registered) power_supply_changed(&rib_usb);
    }
    schedule_delayed_work(&rib_poll, 5*HZ);
}
static void rib_stop(struct device *dev)
{
    if (dev != rib_a6) return;
    cancel_delayed_work_sync(&rib_poll);
    if (rib_registered) power_supply_unregister(&rib_bat);
    if (rib_usb_registered) power_supply_unregister(&rib_usb);
    rib_registered = rib_usb_registered = 0;
    rib_a6 = NULL;
}
