// Front camera of the Pre 3 for Android. The kernel (tools/rib34/rib_camera.c)
// delivers finished 640x480 pictures as U Y V Y with values from 0 to 255, so
// this only turns them into what Android wants: a preview, NV21 for apps that
// look at the picture themselves, and JPEG. There is no video recording.
#define LOG_TAG "rib-camera"
#include <arm_neon.h>
#include <CameraParameters.h>
#include <cutils/properties.h>
#include <errno.h>
#include <fcntl.h>
#include <hardware/camera.h>
#include <hardware/gralloc.h>
#include <log/log.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <system/camera.h>
#include <unistd.h>
extern "C" {
#include <jpeglib.h>
}

using android::String8;
using android::hardware::camera::common::V1_0::helper::CameraParameters;

namespace {

constexpr int W = 640, H = 480, FRAME = W * H * 2;

struct Camera {
    camera_device_t device;  // must stay first
    CameraParameters params;
    preview_stream_ops *window;
    camera_notify_callback notify;
    camera_data_callback data;
    camera_request_memory memory;
    void *user;
    volatile int32_t messages;
    volatile bool stop, shoot;
    bool running, joinable;
    pthread_t thread;
    pthread_mutex_t lock;
    int fd, w, h;
    const gralloc_module_t *gralloc;
    uint8_t *frame;
};

Camera *of(camera_device *d) { return reinterpret_cast<Camera *>(d); }

// One line of U Y V Y to R G B X. step 2 leaves out every second pixel.
void line_to_rgb(const uint8_t *in, uint8_t *out, int n, int step) {
    int x = 0;
    for (; step == 1 && x + 16 <= n; x += 16, in += 32, out += 64) {
        const uint8x8x4_t p = vld4_u8(in);  // U Y0 V Y1, 8 times
        const int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(p.val[0], vdup_n_u8(128)));
        const int16x8_t v = vreinterpretq_s16_u16(vsubl_u8(p.val[2], vdup_n_u8(128)));
        // 1.402, 0.344, 0.714 and 1.772 in 64ths
        const int16x8_t r = vrshrq_n_s16(vmulq_n_s16(v, 90), 6);
        const int16x8_t g = vrshrq_n_s16(vmlaq_n_s16(vmulq_n_s16(u, 22), v, 46), 6);
        const int16x8_t b = vrshrq_n_s16(vmulq_n_s16(u, 113), 6);
        const int16x8_t y0 = vreinterpretq_s16_u16(vmovl_u8(p.val[1]));
        const int16x8_t y1 = vreinterpretq_s16_u16(vmovl_u8(p.val[3]));
        const uint8x8x2_t rr = vzip_u8(vqmovun_s16(vaddq_s16(y0, r)), vqmovun_s16(vaddq_s16(y1, r)));
        const uint8x8x2_t gg = vzip_u8(vqmovun_s16(vsubq_s16(y0, g)), vqmovun_s16(vsubq_s16(y1, g)));
        const uint8x8x2_t bb = vzip_u8(vqmovun_s16(vaddq_s16(y0, b)), vqmovun_s16(vaddq_s16(y1, b)));
        uint8x8x4_t q;
        q.val[3] = vdup_n_u8(255);
        q.val[0] = rr.val[0]; q.val[1] = gg.val[0]; q.val[2] = bb.val[0];
        vst4_u8(out, q);
        q.val[0] = rr.val[1]; q.val[1] = gg.val[1]; q.val[2] = bb.val[1];
        vst4_u8(out + 32, q);
    }
    auto fit = [](int c) -> uint8_t { return c < 0 ? 0 : c > 255 ? 255 : c; };
    const uint8_t *start = in;
    for (int i = 0; x < n; x++, i += step, out += 4) {
        const uint8_t *p = start + (i / 2) * 4;
        const int y = p[i & 1 ? 3 : 1], u = p[0] - 128, v = p[2] - 128;
        out[0] = fit(y + ((v * 90) >> 6));
        out[1] = fit(y - ((u * 22 + v * 46) >> 6));
        out[2] = fit(y + ((u * 113) >> 6));
        out[3] = 255;
    }
}

void show(Camera *c) {
    buffer_handle_t *buffer;
    int stride, rc;
    void *to;
    if (c->window->dequeue_buffer(c->window, &buffer, &stride) || !buffer) return;
    c->window->lock_buffer(c->window, buffer);
    rc = c->gralloc->lock(c->gralloc, *buffer, GRALLOC_USAGE_SW_WRITE_OFTEN, 0, 0, c->w, c->h, &to);
    if (rc) {
        ALOGE("no access to the preview: %d", rc);
        c->window->cancel_buffer(c->window, buffer);
        return;
    }
    const int step = W / c->w;
    for (int y = 0; y < c->h; y++)
        line_to_rgb(c->frame + y * step * W * 2, static_cast<uint8_t *>(to) + y * stride * 4, c->w, step);
    c->gralloc->unlock(c->gralloc, *buffer);
    c->window->enqueue_buffer(c->window, buffer);
}

// NV21: brightness, then V and U for every two by two pixels. YV12: V, then U.
void to_yuv(const Camera *c, uint8_t *out, bool yv12) {
    const int step = W / c->w, cw = c->w / 2, ch = c->h / 2;
    uint8_t *color = out + c->w * c->h;
    for (int y = 0; y < c->h; y++) {
        const uint8_t *p = c->frame + y * step * W * 2;
        int x = 0;
        if (step == 1)
            for (; x + 16 <= c->w; x += 16) vst1q_u8(out + x, vld2q_u8(p + x * 2).val[1]);
        for (; x < c->w; x++) out[x] = p[x * step * 2 + 1];
        out += c->w;
        if (y & 1) continue;
        uint8_t *v = color + (y / 2) * cw, *u = v + cw * ch, *vu = color + (y / 2) * c->w;
        for (x = 0; x < cw; x++) {
            const uint8_t *q = p + x * step * 4;
            if (yv12) { v[x] = q[2]; u[x] = q[0]; }
            else { vu[2 * x] = q[2]; vu[2 * x + 1] = q[0]; }
        }
    }
}

void preview_frame(Camera *c) {
    camera_memory_t *m = c->memory(-1, c->w * c->h * 3 / 2, 1, c->user);
    if (!m) return;
    const char *f = c->params.getPreviewFormat();
    to_yuv(c, static_cast<uint8_t *>(m->data), f && !strcmp(f, CameraParameters::PIXEL_FORMAT_YUV420P));
    c->data(CAMERA_MSG_PREVIEW_FRAME, m, 0, nullptr, c->user);
    m->release(m);
}

camera_memory_t *jpeg(Camera *c) {
    jpeg_compress_struct j;
    jpeg_error_mgr e;
    unsigned char *out = nullptr;
    unsigned long size = 0;
    int w, h, quality = c->params.getInt(CameraParameters::KEY_JPEG_QUALITY);
    c->params.getPictureSize(&w, &h);
    const int step = W / w;
    j.err = jpeg_std_error(&e);
    jpeg_create_compress(&j);
    jpeg_mem_dest(&j, &out, &size);
    j.image_width = w;
    j.image_height = h;
    j.input_components = 4;
    j.in_color_space = JCS_EXT_RGBX;
    jpeg_set_defaults(&j);
    jpeg_set_quality(&j, quality > 0 && quality <= 100 ? quality : 90, TRUE);
    jpeg_start_compress(&j, TRUE);
    // Which way is up, as the smallest possible Exif part.
    int turn = c->params.getInt(CameraParameters::KEY_ROTATION);
    uint8_t exif[] = {'E', 'x', 'i', 'f', 0, 0, 'I', 'I', 42, 0, 8, 0, 0, 0, 1, 0,
                      0x12, 1, 3, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0};
    exif[24] = turn == 90 ? 6 : turn == 180 ? 3 : turn == 270 ? 8 : 1;
    jpeg_write_marker(&j, JPEG_APP0 + 1, exif, sizeof exif);
    uint8_t line[W * 4], *row = line;
    for (int y = 0; y < h; y++) {
        line_to_rgb(c->frame + y * step * W * 2, line, w, step);
        jpeg_write_scanlines(&j, &row, 1);
    }
    jpeg_finish_compress(&j);
    jpeg_destroy_compress(&j);
    camera_memory_t *m = c->memory(-1, size, 1, c->user);
    if (m) memcpy(m->data, out, size);
    free(out);
    return m;
}

void picture(Camera *c) {
    if (c->messages & CAMERA_MSG_SHUTTER) c->notify(CAMERA_MSG_SHUTTER, 0, 0, c->user);
    if (c->messages & CAMERA_MSG_RAW_IMAGE_NOTIFY) c->notify(CAMERA_MSG_RAW_IMAGE_NOTIFY, 0, 0, c->user);
    if (!(c->messages & CAMERA_MSG_COMPRESSED_IMAGE)) return;
    camera_memory_t *m = jpeg(c);
    if (!m) return;
    c->data(CAMERA_MSG_COMPRESSED_IMAGE, m, 0, nullptr, c->user);
    m->release(m);
}

void *work(void *arg) {
    Camera *c = static_cast<Camera *>(arg);
    // Without a preview before it the sensor still has to find the brightness.
    for (int n = c->shoot ? -15 : 0; !c->stop; n++) {
        if (TEMP_FAILURE_RETRY(read(c->fd, c->frame, FRAME)) != FRAME) {
            ALOGE("no picture: %s", strerror(errno));
            if (!c->stop) c->notify(CAMERA_MSG_ERROR, CAMERA_ERROR_UNKNOWN, 0, c->user);
            break;
        }
        if (n < 0) continue;
        if (c->shoot) {
            c->shoot = false;
            c->running = false;  // taking a picture ends the preview
            picture(c);
            break;
        }
        if (c->window) show(c);
        if (c->messages & CAMERA_MSG_PREVIEW_FRAME) preview_frame(c);
    }
    c->running = false;
    return nullptr;
}

void finish(Camera *c) {
    if (!c->joinable) return;
    c->stop = true;
    pthread_join(c->thread, nullptr);
    c->joinable = c->running = c->shoot = false;
}

int begin(Camera *c, bool shoot) {
    finish(c);
    if (c->fd < 0) c->fd = open("/dev/rib-camera", O_RDONLY | O_CLOEXEC);
    if (c->fd < 0) {
        const int rc = -errno;
        ALOGE("camera does not start: %s", strerror(-rc));
        return rc;
    }
    c->stop = false;
    c->shoot = shoot;
    c->running = true;
    if (pthread_create(&c->thread, nullptr, work, c)) return c->running = false, -ENOMEM;
    c->joinable = true;
    return 0;
}

int prepare_window(Camera *c) {
    int spare = 2;
    preview_stream_ops *w = c->window;
    if (!w) return 0;
    w->get_min_undequeued_buffer_count(w, &spare);
    int rc = w->set_usage(w, GRALLOC_USAGE_SW_WRITE_OFTEN);
    if (!rc) rc = w->set_buffer_count(w, spare + 2);
    if (!rc) rc = w->set_buffers_geometry(w, c->w, c->h, HAL_PIXEL_FORMAT_RGBX_8888);
    if (rc) ALOGE("preview refused: %d", rc);
    return rc;
}

int set_preview_window(camera_device *d, preview_stream_ops *window) {
    Camera *c = of(d);
    pthread_mutex_lock(&c->lock);
    const bool again = c->running;
    finish(c);
    c->window = window;
    int rc = prepare_window(c);
    if (!rc && again) rc = begin(c, false);
    pthread_mutex_unlock(&c->lock);
    return rc;
}

void set_callbacks(camera_device *d, camera_notify_callback notify, camera_data_callback data,
                   camera_data_timestamp_callback, camera_request_memory memory, void *user) {
    Camera *c = of(d);
    c->notify = notify;
    c->data = data;
    c->memory = memory;
    c->user = user;
}

void enable_msg_type(camera_device *d, int32_t t) { __sync_fetch_and_or(&of(d)->messages, t); }
void disable_msg_type(camera_device *d, int32_t t) { __sync_fetch_and_and(&of(d)->messages, ~t); }
int msg_type_enabled(camera_device *d, int32_t t) { return (of(d)->messages & t) == t; }

int start_preview(camera_device *d) {
    Camera *c = of(d);
    pthread_mutex_lock(&c->lock);
    int rc = c->running ? 0 : prepare_window(c);
    if (!rc && !c->running) rc = begin(c, false);
    pthread_mutex_unlock(&c->lock);
    return rc;
}

void stop_preview(camera_device *d) {
    Camera *c = of(d);
    pthread_mutex_lock(&c->lock);
    finish(c);
    pthread_mutex_unlock(&c->lock);
}

int preview_enabled(camera_device *d) { return of(d)->running; }
int no(camera_device *) { return -EINVAL; }
int none(camera_device *) { return 0; }
void nothing(camera_device *) {}
int no_meta_data(camera_device *, int) { return -EINVAL; }
void release_recording_frame(camera_device *, const void *) {}

int auto_focus(camera_device *d) {
    Camera *c = of(d);
    if (c->messages & CAMERA_MSG_FOCUS) c->notify(CAMERA_MSG_FOCUS, 1, 0, c->user);
    return 0;
}

int take_picture(camera_device *d) {
    Camera *c = of(d);
    int rc = 0;
    pthread_mutex_lock(&c->lock);
    if (c->running) c->shoot = true;
    else rc = begin(c, true);
    pthread_mutex_unlock(&c->lock);
    return rc;
}

int cancel_picture(camera_device *d) { of(d)->shoot = false; return 0; }

bool known(int w, int h) { return (w == W && h == H) || (w == W / 2 && h == H / 2); }

int set_parameters(camera_device *d, const char *text) {
    Camera *c = of(d);
    CameraParameters p;
    int w, h, pw, ph, low = -1, high = -1;
    p.unflatten(String8(text));
    p.getPreviewSize(&w, &h);
    p.getPictureSize(&pw, &ph);
    p.getPreviewFpsRange(&low, &high);
    const char *f = p.getPreviewFormat();
    if (!known(w, h) || !known(pw, ph) || low < 0 || low > high || !f ||
        (strcmp(f, CameraParameters::PIXEL_FORMAT_YUV420SP) && strcmp(f, CameraParameters::PIXEL_FORMAT_YUV420P))) {
        ALOGE("not possible: preview %dx%d %s, picture %dx%d, %d to %d", w, h, f, pw, ph, low, high);
        return -EINVAL;
    }
    pthread_mutex_lock(&c->lock);
    if ((w != c->w || h != c->h) && c->running) {
        pthread_mutex_unlock(&c->lock);
        return -EINVAL;
    }
    c->params = p;
    c->w = w;
    c->h = h;
    pthread_mutex_unlock(&c->lock);
    return 0;
}

char *get_parameters(camera_device *d) { return strdup(of(d)->params.flatten().string()); }
void put_parameters(camera_device *, char *p) { free(p); }
int send_command(camera_device *, int32_t, int32_t, int32_t) { return -EINVAL; }

void release(camera_device *d) {
    Camera *c = of(d);
    pthread_mutex_lock(&c->lock);
    finish(c);
    if (c->fd >= 0) close(c->fd);
    c->fd = -1;
    c->window = nullptr;
    pthread_mutex_unlock(&c->lock);
}

int dump(camera_device *d, int fd) {
    dprintf(fd, "rib-camera: %s, %dx%d\n", of(d)->running ? "on" : "off", of(d)->w, of(d)->h);
    return 0;
}

camera_device_ops_t ops = {
    set_preview_window, set_callbacks, enable_msg_type, disable_msg_type, msg_type_enabled,
    start_preview, stop_preview, preview_enabled, no_meta_data, no, nothing, none,
    release_recording_frame, auto_focus, none, take_picture, cancel_picture, set_parameters,
    get_parameters, put_parameters, send_command, release, dump,
};

int close_camera(hw_device_t *h) {
    Camera *c = reinterpret_cast<Camera *>(h);
    release(&c->device);
    free(c->frame);
    delete c;
    return 0;
}

int open_camera(const hw_module_t *module, const char *id, hw_device_t **device) {
    const hw_module_t *g;
    if (strcmp(id, "0")) return -EINVAL;
    if (hw_get_module(GRALLOC_HARDWARE_MODULE_ID, &g)) return -ENODEV;
    Camera *c = new Camera();
    c->device.common.tag = HARDWARE_DEVICE_TAG;
    c->device.common.version = CAMERA_DEVICE_API_VERSION_1_0;
    c->device.common.module = const_cast<hw_module_t *>(module);
    c->device.common.close = close_camera;
    c->device.ops = &ops;
    c->gralloc = reinterpret_cast<const gralloc_module_t *>(g);
    c->fd = -1;
    c->w = W;
    c->h = H;
    c->frame = static_cast<uint8_t *>(malloc(FRAME));
    pthread_mutex_init(&c->lock, nullptr);
    static const struct { const char *key, *value; } defaults[] = {
        {CameraParameters::KEY_PREVIEW_SIZE, "640x480"},
        {CameraParameters::KEY_SUPPORTED_PREVIEW_SIZES, "640x480,320x240"},
        {CameraParameters::KEY_PREVIEW_FORMAT, CameraParameters::PIXEL_FORMAT_YUV420SP},
        {CameraParameters::KEY_SUPPORTED_PREVIEW_FORMATS, "yuv420sp,yuv420p"},
        {CameraParameters::KEY_PREVIEW_FRAME_RATE, "30"},
        {CameraParameters::KEY_SUPPORTED_PREVIEW_FRAME_RATES, "30"},
        {CameraParameters::KEY_PREVIEW_FPS_RANGE, "5000,30000"},
        {CameraParameters::KEY_SUPPORTED_PREVIEW_FPS_RANGE, "(5000,30000)"},
        {CameraParameters::KEY_PICTURE_SIZE, "640x480"},
        {CameraParameters::KEY_SUPPORTED_PICTURE_SIZES, "640x480,320x240"},
        {CameraParameters::KEY_PICTURE_FORMAT, CameraParameters::PIXEL_FORMAT_JPEG},
        {CameraParameters::KEY_SUPPORTED_PICTURE_FORMATS, CameraParameters::PIXEL_FORMAT_JPEG},
        {CameraParameters::KEY_JPEG_QUALITY, "92"},
        {CameraParameters::KEY_JPEG_THUMBNAIL_WIDTH, "0"},
        {CameraParameters::KEY_JPEG_THUMBNAIL_HEIGHT, "0"},
        {CameraParameters::KEY_JPEG_THUMBNAIL_QUALITY, "80"},
        {CameraParameters::KEY_SUPPORTED_JPEG_THUMBNAIL_SIZES, "160x120,0x0"},
        {CameraParameters::KEY_FOCUS_MODE, CameraParameters::FOCUS_MODE_FIXED},
        {CameraParameters::KEY_SUPPORTED_FOCUS_MODES, CameraParameters::FOCUS_MODE_FIXED},
        {CameraParameters::KEY_FOCUS_DISTANCES, "0.3,0.6,Infinity"},
        {CameraParameters::KEY_MAX_NUM_FOCUS_AREAS, "0"},
        {CameraParameters::KEY_MAX_NUM_METERING_AREAS, "0"},
        {CameraParameters::KEY_WHITE_BALANCE, CameraParameters::WHITE_BALANCE_AUTO},
        {CameraParameters::KEY_SUPPORTED_WHITE_BALANCE, CameraParameters::WHITE_BALANCE_AUTO},
        {CameraParameters::KEY_EXPOSURE_COMPENSATION, "0"},
        {CameraParameters::KEY_MAX_EXPOSURE_COMPENSATION, "0"},
        {CameraParameters::KEY_MIN_EXPOSURE_COMPENSATION, "0"},
        {CameraParameters::KEY_EXPOSURE_COMPENSATION_STEP, "0"},
        {CameraParameters::KEY_FOCAL_LENGTH, "1.8"},
        {CameraParameters::KEY_HORIZONTAL_VIEW_ANGLE, "54"},
        {CameraParameters::KEY_VERTICAL_VIEW_ANGLE, "42"},
        {CameraParameters::KEY_ZOOM, "0"},
        {CameraParameters::KEY_MAX_ZOOM, "0"},
        {CameraParameters::KEY_ZOOM_RATIOS, "100"},
        {CameraParameters::KEY_ZOOM_SUPPORTED, "false"},
        {CameraParameters::KEY_SMOOTH_ZOOM_SUPPORTED, "false"},
        {CameraParameters::KEY_VIDEO_STABILIZATION_SUPPORTED, "false"},
        {CameraParameters::KEY_VIDEO_SNAPSHOT_SUPPORTED, "false"},
    };
    for (const auto &p : defaults) c->params.set(p.key, p.value);
    *device = &c->device.common;
    return 0;
}

int number() { return 1; }

int info(int id, camera_info *i) {
    if (id) return -EINVAL;
    memset(i, 0, sizeof *i);
    i->facing = CAMERA_FACING_FRONT;
    i->orientation = property_get_int32("persist.rib.camera.angle", 270);
    i->device_version = CAMERA_DEVICE_API_VERSION_1_0;
    return 0;
}

int set_module_callbacks(const camera_module_callbacks_t *) { return 0; }

hw_module_methods_t methods = {open_camera};

}  // namespace

camera_module_t HAL_MODULE_INFO_SYM __attribute__((visibility("default"))) = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = CAMERA_MODULE_API_VERSION_2_3,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = CAMERA_HARDWARE_MODULE_ID,
        .name = "Pre 3 front camera",
        .author = "rib",
        .methods = &methods,
    },
    .get_number_of_cameras = number,
    .get_camera_info = info,
    .set_callbacks = set_module_callbacks,
};
