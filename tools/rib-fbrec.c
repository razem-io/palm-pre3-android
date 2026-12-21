/*
 * Record the screen of the Pre 3 for a few seconds, for pictures of the
 * project page. Android's screenrecord needs a video encoder the port does not
 * have, and screencap takes 0.6 s a frame. This reads the visible buffer of
 * /dev/graphics/fb0 directly, keeps every second pixel of every second row in
 * memory and writes all frames at the end, so the copying takes as little of
 * the single processor core as it can. Start whatever should be recorded
 * first: Android's input command alone needs about two seconds to start.
 *
 *   rib-fbrec SECONDS FPS OUT
 *
 * OUT gets 16 bytes per frame (milliseconds since the start, then width,
 * height and 0 as 32-bit numbers) and the frame as RGBA.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <fcntl.h>
#include <linux/fb.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

static long long now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

int main(int argc, char **argv)
{
	if (argc != 4) {
		fprintf(stderr, "usage: rib-fbrec SECONDS FPS OUT\n");
		return 2;
	}
	int seconds = atoi(argv[1]), fps = atoi(argv[2]);
	int fd = open("/dev/graphics/fb0", O_RDONLY);
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f) || v.bits_per_pixel != 32) {
		perror("fb0");
		return 1;
	}
	unsigned w = v.xres / 2, h = v.yres / 2;
	size_t frame = (size_t)w * h * 4, total = (size_t)seconds * fps;
	const uint8_t *fb = mmap(NULL, f.smem_len, PROT_READ, MAP_SHARED, fd, 0);
	uint8_t *store = malloc(total * (frame + 16));
	if (fb == MAP_FAILED || !store) {
		perror("memory");
		return 1;
	}
	long long start = now_ms(), step = 1000 / fps;
	size_t n = 0;
	while (n < total) {
		long long t = now_ms() - start;
		if (t >= seconds * 1000LL)
			break;
		/* Which buffer is shown changes with every frame Android draws. */
		ioctl(fd, FBIOGET_VSCREENINFO, &v);
		const uint8_t *src = fb + (size_t)v.yoffset * f.line_length;
		uint8_t *dst = store + n * (frame + 16);
		uint32_t head[4] = { (uint32_t)t, w, h, 0 };
		memcpy(dst, head, 16);
		dst += 16;
		for (unsigned y = 0; y < h; y++) {
			const uint32_t *row = (const uint32_t *)(src + (size_t)y * 2 * f.line_length);
			uint32_t *out = (uint32_t *)(dst + (size_t)y * w * 4);
			for (unsigned x = 0; x < w; x++)
				out[x] = row[x * 2];
		}
		n++;
		long long next = start + (long long)n * step;
		long long wait = next - now_ms();
		if (wait > 0)
			usleep(wait * 1000);
	}
	FILE *out = fopen(argv[3], "wb");
	if (!out || fwrite(store, frame + 16, n, out) != n || fclose(out)) {
		perror(argv[3]);
		return 1;
	}
	printf("rib-fbrec %zu frames in %lld ms\n", n, now_ms() - start);
	return 0;
}
