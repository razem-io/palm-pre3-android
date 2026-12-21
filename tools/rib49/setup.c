/* First program of the setup image: Linux 4.9 from RAM, started by bootie.
 * It does only what the host asks, one line at a time over USB:
 *
 *   who                    size of the storage and where p14 and p15 lie
 *   hash AT COUNT STEP     SHA-256 of every STEP sectors from AT on
 *   area START END         allow writing there and in /boot (mmc-lock.h)
 *   write AT COUNT SHA     COUNT sectors follow; written and read back
 *   sink COUNT SHA         COUNT sectors follow and are only checked
 *   zero AT COUNT          write zeros where the storage is not zero yet
 *   read AT COUNT          COUNT sectors to the host
 *   log                    kernel messages, also those of earlier starts
 *   restart | bootie       start again, normally or into bootie
 *
 * Numbers count sectors of 512 bytes. Every answer starts with SETUP_. The
 * kernel refuses writes anywhere else, whatever this program does.
 *
 * Built with -DHOST_TEST it runs on a computer instead: the line is
 * stdin/stdout, the storage a file, and the lock is checked here. */
#define _GNU_SOURCE
/* The storage is larger than 2 GiB. */
#define _FILE_OFFSET_BITS 64
#define SHA_ONLY
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <linux/fs.h>
#include <linux/reboot.h>
#include <sys/reboot.h>
#include <sys/syscall.h>
#include "storage-check.h"

#define MOST 8192		/* sectors per write, 4 MiB */
#define IDLE 300		/* seconds without the host, then restart */
#define PARAM "/sys/module/msm_sdcc/parameters/"

static int in = -1, out = -1, disk = -1;
static unsigned char data[MOST * 512] __attribute__((aligned(4096)));
static unsigned char back[MOST * 512] __attribute__((aligned(4096)));

#ifdef HOST_TEST
#include "mmc-lock.h"
#endif

/* The kernel restarts a phone started from RAM after a while (rib_test.c),
 * unless told again and again that all is well. */
static void alive(void)
{
#ifndef HOST_TEST
	static time_t last;
	if (time(NULL) - last < 20)
		return;
	last = time(NULL);
	int f = open("/sys/kernel/debug/rib_test", O_WRONLY | O_CLOEXEC);
	if (f >= 0) {
		if (write(f, "alive 600", 9)) {}
		close(f);
	}
#endif
}

static int put(const char *p, size_t n)
{
	while (n) {
		struct pollfd f = { out, POLLOUT, 0 };
		if (poll(&f, 1, 10000) < 1)
			return -1;
		ssize_t k = write(out, p, n);
		if (k < 1)
			return -1;
		p += k;
		n -= k;
	}
	return 0;
}

static void say(const char *form, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *form, ...)
{
	char s[256];
	va_list a;
	va_start(a, form);
	vsnprintf(s, sizeof s, form, a);
	va_end(a);
	put(s, strlen(s));
}

/* Exactly n bytes, or -1 after a pause of `wait` seconds. */
static int take(unsigned char *p, size_t n, int wait)
{
	while (n) {
		struct pollfd f = { in, POLLIN, 0 };
		if (poll(&f, 1, wait * 1000) < 1)
			return -1;
		ssize_t k = read(in, p, n);
		if (k < 1) {
			if (k < 0 && errno == EAGAIN)
				continue;
			return -1;
		}
		p += k;
		n -= k;
	}
	return 0;
}

/* After a failed transfer: drop what still comes, until it is quiet. */
static void drain(void)
{
	unsigned char b[4096];
	struct pollfd f = { in, POLLIN, 0 };
	while (poll(&f, 1, 2000) > 0 && read(in, b, sizeof b) > 0)
		;
}

static unsigned long long __attribute__((unused)) number(const char *path)
{
	unsigned long long n = 0;
	FILE *f = fopen(path, "r");
	if (f) {
		if (fscanf(f, "%llu", &n) != 1)
			n = 0;
		fclose(f);
	}
	return n;
}

static int hash(unsigned long long at, unsigned long long n, char *hex)
{
	struct sha s;
	sha_init(&s);
	while (n) {
		size_t k = n < MOST ? n : MOST;
		if (pread(disk, data, k * 512, at * 512) != (ssize_t)(k * 512)) {
			strcpy(hex, "unreadable");
			return -1;
		}
		sha_add(&s, data, k * 512);
		at += k;
		n -= k;
		alive();
	}
	sha_hex(&s, hex);
	return 0;
}

#ifdef HOST_TEST
static void who(void)
{
	struct stat s;
	fstat(disk, &s);
	say("SETUP_WHO sectors=%llu p14=1067648+65536 p15=1133184+%llu\n",
	    (unsigned long long)s.st_size / 512,
	    (unsigned long long)s.st_size / 512 - 1133184 - 64);
}
static int area(unsigned long long start, unsigned long long end)
{
	rib_mmc_area_start = start;
	rib_mmc_area_end = end;
	rib_mmc_write = 2;
	return 1;
}
static int may_write(unsigned long long at, unsigned long long n)
{
	return rib_mmc_allowed(25, at, n);
}
static void restart(const char *how)
{
	(void)how;
	exit(0);
}
#else
static void who(void)
{
	say("SETUP_WHO sectors=%llu p14=%llu+%llu p15=%llu+%llu\n",
	    number(MMC "size"),
	    number(MMC "mmcblk0p14/start"), number(MMC "mmcblk0p14/size"),
	    number(MMC "mmcblk0p15/start"), number(MMC "mmcblk0p15/size"));
}
static int set(const char *name, unsigned long long v)
{
	char s[32];
	int f = open(name, O_WRONLY | O_CLOEXEC), n = snprintf(s, sizeof s, "%llu", v);
	int ok = f >= 0 && write(f, s, n) == n;
	if (f >= 0)
		close(f);
	return ok && number(name) == v;
}
static int area(unsigned long long start, unsigned long long end)
{
	return set(PARAM "rib_mmc_write", 0) &&
	       set(PARAM "rib_mmc_area_start", start) &&
	       set(PARAM "rib_mmc_area_end", end) &&
	       set(PARAM "rib_mmc_write", 2);
}
static int may_write(unsigned long long at, unsigned long long n)
{
	(void)at;
	(void)n;
	return 1;	/* the kernel decides */
}
static void restart(const char *how)
{
	sync();
	sleep(1);
	if (how)
		syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
			LINUX_REBOOT_CMD_RESTART2, how);
	reboot(RB_AUTOBOOT);
	for (;;)
		pause();
}
#endif

/* at < 0: only receive and check, as a test of the line. */
static void write_part(long long at, unsigned long long n, const char *want)
{
	char hex[65];
	struct sha s;
	if (!n || n > MOST || strlen(want) != 64) {
		say("SETUP_WRITE %lld ok=0 size\n", at);
		return;
	}
	say("SETUP_SEND %lld\n", at);
	if (take(data, n * 512, 20)) {
		drain();
		say("SETUP_WRITE %lld ok=0 timeout\n", at);
		return;
	}
	sha_init(&s);
	sha_add(&s, data, n * 512);
	sha_hex(&s, hex);
	if (strcmp(hex, want)) {
		drain();
		say("SETUP_WRITE %lld ok=0 transfer\n", at);
		return;
	}
	if (at < 0) {
		say("SETUP_WRITE %lld ok=1\n", at);
		return;
	}
	if (!may_write(at, n) ||
	    pwrite(disk, data, n * 512, at * 512) != (ssize_t)(n * 512) ||
	    fsync(disk)) {
		say("SETUP_WRITE %lld ok=0 refused errno=%d\n", at, errno);
		return;
	}
	/* Read it from the chip, not from memory. */
	ioctl(disk, BLKFLSBUF, 0);
	if (pread(disk, back, n * 512, at * 512) != (ssize_t)(n * 512) ||
	    memcmp(data, back, n * 512)) {
		say("SETUP_WRITE %lld ok=0 verify\n", at);
		return;
	}
	say("SETUP_WRITE %lld ok=1\n", at);
}

static int zero(unsigned long long at, unsigned long long n, unsigned long long *done)
{
	static const unsigned char none[MOST * 512] __attribute__((aligned(4096)));
	*done = 0;
	while (n) {
		size_t k = n < MOST ? n : MOST;
		if (pread(disk, back, k * 512, at * 512) != (ssize_t)(k * 512))
			return -1;
		if (memcmp(back, none, k * 512)) {
			if (!may_write(at, k) ||
			    pwrite(disk, none, k * 512, at * 512) != (ssize_t)(k * 512))
				return -1;
			*done += k;
		}
		at += k;
		n -= k;
		alive();
	}
	return fsync(disk);
}

static void command(char *s)
{
	unsigned long long a, b, c;
	char want[80], hex[65];
	if (!strcmp(s, "who"))
		who();
	else if (sscanf(s, "hash %llu %llu %llu", &a, &b, &c) == 3 && c) {
		ioctl(disk, BLKFLSBUF, 0);
		for (unsigned long long at = a; at < a + b; at += c) {
			unsigned long long n = a + b - at < c ? a + b - at : c;
			hash(at, n, hex);
			say("SETUP_HASH %llu %s\n", at, hex);
		}
		say("SETUP_DONE hash\n");
	} else if (sscanf(s, "area %llu %llu", &a, &b) == 2)
		say("SETUP_AREA ok=%d\n", area(a, b));
	else if (sscanf(s, "write %llu %llu %79s", &a, &b, want) == 3)
		write_part(a, b, want);
	else if (sscanf(s, "sink %llu %79s", &b, want) == 2)
		write_part(-1, b, want);
	else if (sscanf(s, "zero %llu %llu", &a, &b) == 2) {
		int bad = zero(a, b, &c);
		say("SETUP_ZERO %llu ok=%d written=%llu errno=%d\n", a, !bad, c, bad ? errno : 0);
	} else if (sscanf(s, "read %llu %llu", &a, &b) == 2 && b && b <= MOST) {
		if (pread(disk, data, b * 512, a * 512) != (ssize_t)(b * 512))
			say("SETUP_DATA %llu 0\n", a);
		else {
			say("SETUP_DATA %llu %llu\n", a, b * 512);
			put((char *)data, b * 512);
		}
	}
	else if (!strcmp(s, "log")) {
		int f = open("/sys/kernel/debug/rib_klog", O_RDONLY | O_CLOEXEC);
		ssize_t n = f < 0 ? 0 : read(f, data, sizeof data);
		if (f >= 0)
			close(f);
		if (n < 0)
			n = 0;
		say("SETUP_DATA 0 %lld\n", (long long)n);
		put((char *)data, n);
	} else if (!strcmp(s, "restart") || !strcmp(s, "bootie")) {
		say("SETUP_BYE\n");
		restart(s[0] == 'b' ? "oem-11" : NULL);
	} else
		say("SETUP_UNKNOWN\n");
}

static void serve(void)
{
	char s[200];
	size_t n = 0;
	time_t last = time(NULL);
	say("SETUP_READY\n");
	while (time(NULL) - last < IDLE) {
		unsigned char c;
		if (take(&c, 1, 5)) {
#ifdef HOST_TEST
			struct pollfd f = { in, POLLIN, 0 };
			if (poll(&f, 1, 0) > 0)
				return;	/* closed */
#endif
			continue;
		}
		last = time(NULL);
		alive();
		if (c == '\n') {
			s[n] = 0;
			if (n)
				command(s);
			n = 0;
			last = time(NULL);	/* a command may take minutes */
		} else if (n < sizeof s - 1)
			s[n++] = c;
	}
}

#ifdef HOST_TEST
int main(int argc, char **argv)
{
	if (argc != 2)
		return 2;
	disk = open(argv[1], O_RDWR);
	if (disk < 0)
		return 1;
	in = 0;
	out = 1;
	serve();
	return 0;
}
#else
static int node(const char *from, const char *to, mode_t type)
{
	unsigned a, b;
	FILE *f = fopen(from, "r");
	int ok = f && fscanf(f, "%u:%u", &a, &b) == 2;
	if (f)
		fclose(f);
	unlink(to);
	return ok ? mknod(to, type | 0600, makedev(a, b)) : -1;
}
int main(void)
{
	if (getpid() != 1)
		return 1;
	mount("proc", "/proc", "proc", 0, NULL);
	mount("sysfs", "/sys", "sysfs", 0, NULL);
	mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
	mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
	alive();
	for (int i = 0; i < 100 && (in < 0 || disk < 0); i++) {
		if (disk < 0 && !node(MMC "dev", "/dev/rib-mmc", S_IFBLK))
			disk = open("/dev/rib-mmc", O_RDWR | O_CLOEXEC | O_LARGEFILE);
		if (in < 0 && !node("/sys/class/tty/ttyGS0/dev", "/dev/ttyGS0", S_IFCHR)) {
			in = open("/dev/ttyGS0", O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
			struct termios t;
			if (in >= 0 && !tcgetattr(in, &t)) {
				cfmakeraw(&t);
				tcsetattr(in, TCSANOW, &t);
			}
		}
		if (in < 0 || disk < 0)
			usleep(200000);
	}
	out = in;
	if (in >= 0 && disk >= 0)
		serve();
	restart(NULL);
}
#endif
