/* Android 4.4 and later no longer have this function, but the Adreno libraries for 4.1
 * still call it. They already load libgenlock.so, so it lives there. */
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/fb.h>
#include <stdint.h>

namespace android {
/* As in Android 4.1, whatever the system looks like that this is built for. */
struct DisplayInfo {
    uint32_t w, h;
    struct {
        uint32_t version;
        int32_t format;
        uint32_t bytesPerPixel, bitsPerPixel;
        uint8_t channels[8], components, reserved0[3];
        uint32_t reserved1;
    } pixelFormatInfo;
    uint8_t orientation, reserved[3];
    float fps, density, xdpi, ydpi;
};
class SurfaceComposerClient {
public:
    static int getDisplayInfo(int display, DisplayInfo *info);
};
int SurfaceComposerClient::getDisplayInfo(int display, DisplayInfo *info)
{
    struct fb_var_screeninfo v;
    int fd = open("/dev/graphics/fb0", O_RDONLY);
    int bad = display || fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v);

    if (fd >= 0)
        close(fd);
    if (bad)
        return -1;
    memset(info, 0, sizeof *info);
    info->w = v.xres;
    info->h = v.yres;
    info->pixelFormatInfo.version = sizeof info->pixelFormatInfo;
    info->pixelFormatInfo.format = 1 /* RGBA 8888 */;
    info->pixelFormatInfo.bytesPerPixel = 4;
    info->pixelFormatInfo.bitsPerPixel = 32;
    info->fps = 60;
    info->density = 1.5f;
    info->xdpi = info->ydpi = 240;
    return 0;
}
}
