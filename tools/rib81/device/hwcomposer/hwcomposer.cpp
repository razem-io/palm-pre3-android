/* Android 8.1 cannot run without a composer. This one leaves all drawing to
 * OpenGL and only shows the finished picture through the framebuffer part of
 * gralloc, as Android 4 did by itself. Version 1.1, HWC2On1Adapter does the
 * rest. The screen refresh is a timer, the panel gives no signal. */
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#include <hardware/fb.h>
#include <hardware/gralloc.h>
#include <hardware/hwcomposer.h>
#include <log/log.h>
#include <sync/sync.h>

namespace {

struct Composer {
    hwc_composer_device_1_t device;
    framebuffer_device_t *fb;
    const hwc_procs_t *procs;
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t changed;
    bool vsync;
    int period;
};

Composer *self(hwc_composer_device_1 *d) { return reinterpret_cast<Composer *>(d); }

void *ticker(void *arg)
{
    Composer *c = static_cast<Composer *>(arg);
    timespec next;

    prctl(PR_SET_NAME, "rib-vsync");
    setpriority(PRIO_PROCESS, 0, -8);
    clock_gettime(CLOCK_MONOTONIC, &next);
    for (;;) {
        pthread_mutex_lock(&c->lock);
        while (!c->vsync || !c->procs) {
            pthread_cond_wait(&c->changed, &c->lock);
            clock_gettime(CLOCK_MONOTONIC, &next);
        }
        const hwc_procs_t *p = c->procs;
        pthread_mutex_unlock(&c->lock);

        timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        int64_t at = next.tv_sec * 1000000000LL + next.tv_nsec + c->period;
        int64_t is = now.tv_sec * 1000000000LL + now.tv_nsec;
        if (at <= is)
            at += ((is - at) / c->period + 1) * c->period;
        next.tv_sec = at / 1000000000LL;
        next.tv_nsec = at % 1000000000LL;
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, nullptr) == EINTR) {}
        p->vsync(p, HWC_DISPLAY_PRIMARY, at);
    }
    return nullptr;
}

int prepare(hwc_composer_device_1 *, size_t count, hwc_display_contents_1_t **displays)
{
    if (!count || !displays || !displays[0])
        return 0;
    for (size_t i = 0; i < displays[0]->numHwLayers; i++) {
        hwc_layer_1_t &l = displays[0]->hwLayers[i];
        if (l.compositionType != HWC_FRAMEBUFFER_TARGET)
            l.compositionType = HWC_FRAMEBUFFER;
    }
    return 0;
}

int set(hwc_composer_device_1 *d, size_t count, hwc_display_contents_1_t **displays)
{
    Composer *c = self(d);
    int error = 0;

    if (!count || !displays || !displays[0])
        return 0;
    hwc_display_contents_1_t *list = displays[0];
    for (size_t i = 0; i < list->numHwLayers; i++) {
        hwc_layer_1_t &l = list->hwLayers[i];
        l.releaseFenceFd = -1;
        if (l.acquireFenceFd >= 0) {
            sync_wait(l.acquireFenceFd, 1000);
            close(l.acquireFenceFd);
            l.acquireFenceFd = -1;
        }
        if (l.compositionType == HWC_FRAMEBUFFER_TARGET && l.handle)
            error = c->fb->post(c->fb, l.handle);
    }
    list->retireFenceFd = -1;
    return error;
}

int eventControl(hwc_composer_device_1 *d, int display, int event, int on)
{
    Composer *c = self(d);
    if (display != HWC_DISPLAY_PRIMARY || event != HWC_EVENT_VSYNC)
        return -EINVAL;
    pthread_mutex_lock(&c->lock);
    c->vsync = on;
    pthread_cond_signal(&c->changed);
    pthread_mutex_unlock(&c->lock);
    return 0;
}

int blank(hwc_composer_device_1 *d, int display, int off)
{
    Composer *c = self(d);
    if (display != HWC_DISPLAY_PRIMARY)
        return -EINVAL;
    return c->fb->enableScreen ? c->fb->enableScreen(c->fb, !off) : 0;
}

int query(hwc_composer_device_1 *d, int what, int *value)
{
    switch (what) {
    case HWC_VSYNC_PERIOD: *value = self(d)->period; return 0;
    case HWC_DISPLAY_TYPES_SUPPORTED: *value = HWC_DISPLAY_PRIMARY_BIT; return 0;
    case HWC_BACKGROUND_LAYER_SUPPORTED: *value = 0; return 0;
    }
    return -EINVAL;
}

void registerProcs(hwc_composer_device_1 *d, hwc_procs_t const *p)
{
    Composer *c = self(d);
    pthread_mutex_lock(&c->lock);
    c->procs = p;
    pthread_cond_signal(&c->changed);
    pthread_mutex_unlock(&c->lock);
}

int getConfigs(hwc_composer_device_1 *, int display, uint32_t *configs, size_t *n)
{
    if (display != HWC_DISPLAY_PRIMARY)
        return -EINVAL;
    if (*n)
        configs[0] = 0;
    *n = 1;
    return 0;
}

int getAttributes(hwc_composer_device_1 *d, int display, uint32_t config,
                  const uint32_t *attributes, int32_t *values)
{
    Composer *c = self(d);
    if (display != HWC_DISPLAY_PRIMARY || config)
        return -EINVAL;
    for (; *attributes != HWC_DISPLAY_NO_ATTRIBUTE; attributes++, values++) {
        switch (*attributes) {
        case HWC_DISPLAY_VSYNC_PERIOD: *values = c->period; break;
        case HWC_DISPLAY_WIDTH: *values = c->fb->width; break;
        case HWC_DISPLAY_HEIGHT: *values = c->fb->height; break;
        case HWC_DISPLAY_DPI_X: *values = int(c->fb->xdpi * 1000); break;
        case HWC_DISPLAY_DPI_Y: *values = int(c->fb->ydpi * 1000); break;
        default: *values = 0;
        }
    }
    return 0;
}

int closeDevice(hw_device_t *) { return 0; }

int openDevice(const hw_module_t *module, const char *name, hw_device_t **out)
{
    const hw_module_t *gralloc;
    if (strcmp(name, HWC_HARDWARE_COMPOSER))
        return -EINVAL;
    Composer *c = static_cast<Composer *>(calloc(1, sizeof *c));
    if (!c)
        return -ENOMEM;
    int error = hw_get_module(GRALLOC_HARDWARE_MODULE_ID, &gralloc);
    if (!error)
        error = framebuffer_open(gralloc, &c->fb);
    if (error) {
        ALOGE("no framebuffer: %d", error);
        free(c);
        return error;
    }
    /* The driver does not know its rate, gralloc then makes up a huge one. */
    float fps = c->fb->fps;
    c->period = int(1000000000.0 / (fps >= 30 && fps <= 120 ? fps : 60));
    pthread_mutex_init(&c->lock, nullptr);
    pthread_cond_init(&c->changed, nullptr);
    c->device.common.tag = HARDWARE_DEVICE_TAG;
    c->device.common.version = HWC_DEVICE_API_VERSION_1_1;
    c->device.common.module = const_cast<hw_module_t *>(module);
    c->device.common.close = closeDevice;
    c->device.prepare = prepare;
    c->device.set = set;
    c->device.eventControl = eventControl;
    c->device.blank = blank;
    c->device.query = query;
    c->device.registerProcs = registerProcs;
    c->device.getDisplayConfigs = getConfigs;
    c->device.getDisplayAttributes = getAttributes;
    pthread_create(&c->thread, nullptr, ticker, c);
    ALOGI("%dx%d, one picture every %d ns", c->fb->width, c->fb->height, c->period);
    *out = &c->device.common;
    return 0;
}

hw_module_methods_t methods = { openDevice };

} // namespace

hwc_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = HWC_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = HWC_HARDWARE_MODULE_ID,
        .name = "Palm Pre 3 display",
        .author = "rib",
        .methods = &methods,
    },
};
