/* Android 4.4 no longer has this function, but the Adreno libraries for 4.1
 * still call it. They already load libgenlock.so, so it lives there. */
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/fb.h>
#include <ui/DisplayInfo.h>

namespace android {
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
    info->pixelFormatInfo.format = PIXEL_FORMAT_RGBA_8888;
    info->pixelFormatInfo.bytesPerPixel = 4;
    info->pixelFormatInfo.bitsPerPixel = 32;
    info->fps = 60;
    info->density = 1.5f;
    info->xdpi = info->ydpi = 240;
    return 0;
}
}
