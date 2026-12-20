/*
 * First program of the test image: says what works and restarts the phone.
 * Everything goes into the kernel log, which the next start can read.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static FILE *log_;
#define say(...) (fprintf(log_, "<4>RIB49: " __VA_ARGS__), fflush(log_))

static void show(const char *name)
{
	char line[300];
	FILE *f = fopen(name, "r");

	if (!f) {
		say("%s is missing\n", name);
		return;
	}
	while (fgets(line, sizeof(line), f))
		if (!strstr(line, "nduid"))
			say("%s", line);
	fclose(f);
}

static double now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

/*
 * Takes commands from the computer over USB:
 *   log                      the kernel log so far
 *   run SIZE ARGUMENTS...    followed by SIZE bytes of a program, which is run
 *   hang                     hang with interrupts off, for the watchdog
 *   end                      restart the phone
 * Every answer ends with a line "RIB49_DONE code".
 */
static void serve(void)
{
	char line[512], *arg[40];
	static char data[65536];
	struct termios t;
	struct stat st;
	FILE *in, *out;
	int fd, i, n, code;
	double from = now();

	/* The watchdog ends this when nobody calls. */
	while (stat("/dev/ttyGS0", &st) && now() - from < 20)
		usleep(100000);
	fd = open("/dev/ttyGS0", O_RDWR | O_NOCTTY);
	if (fd < 0) {
		say("no USB\n");
		return;
	}
	tcgetattr(fd, &t);
	cfmakeraw(&t);
	tcsetattr(fd, TCSANOW, &t);
	say("a computer is there\n");
	in = fdopen(fd, "r");
	out = fdopen(dup(fd), "w");
	fprintf(out, "RIB49_HELLO\n");
	fflush(out);
	while (fgets(line, sizeof(line), in)) {
		code = 0;
		line[strcspn(line, "\r\n")] = 0;
		if (!strcmp(line, "end"))
			break;
		if (!*line) {
			fprintf(out, "RIB49_HELLO\n");
			fflush(out);
			continue;
		}
		if (!strcmp(line, "hang")) {
			int h = open("/sys/kernel/debug/rib_hang", O_WRONLY);

			code = write(h, "1", 1);
		} else if (!strcmp(line, "log")) {
			int k = open("/kmsg", O_RDONLY | O_NONBLOCK);
			char rec[8192];

			/* EPIPE: older messages are gone already. */
			while ((n = read(k, rec, sizeof(rec) - 1)) > 0 ||
			       (n < 0 && errno == EPIPE)) {
				rec[n < 0 ? n = 0 : n] = 0;
				if (!strstr(rec, "nduid"))
					fwrite(rec, 1, n, out);
			}
			close(k);
		} else if (!strncmp(line, "run ", 4)) {
			size_t size = atoi(strtok(line, " ") ? strtok(NULL, " ") : "0");
			int x = open("/x", O_CREAT | O_TRUNC | O_WRONLY, 0700);

			while (size && (n = fread(data, 1, size < sizeof(data) ?
						  size : sizeof(data), in)) > 0) {
				write(x, data, n);
				size -= n;
			}
			close(x);
			arg[0] = "/x";
			for (i = 1; i < 39 && (arg[i] = strtok(NULL, " ")); i++)
				;
			arg[i] = NULL;
			fflush(out);
			if (!(n = fork())) {
				dup2(fd, 1);
				dup2(fd, 2);
				execv("/x", arg);
				_exit(127);
			}
			waitpid(n, &code, 0);
		} else {
			code = -1;
		}
		fprintf(out, "\nRIB49_DONE %d\n", code);
		fflush(out);
	}
}

int main(void)
{
	volatile unsigned n;
	double at;
	char *p;
	int i;

	mount("proc", "/proc", "proc", 0, NULL);
	mount("sysfs", "/sys", "sysfs", 0, NULL);
	mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
	mount("dev", "/dev", "devtmpfs", 0, NULL);
	/* Otherwise the kernel drops most of these lines. */
	if ((log_ = fopen("/proc/sys/kernel/printk_devkmsg", "w"))) {
		fputs("on\n", log_);
		fclose(log_);
	}
	mknod("/kmsg", S_IFCHR | 0600, 1 << 8 | 11);
	log_ = fopen("/kmsg", "w");
	if (!log_)
		log_ = stdout;
	say("first program runs\n");
	show("/proc/version");
	show("/proc/cpuinfo");
	show("/proc/meminfo");
	show("/proc/iomem");
	at = now();
	for (n = 0; n < 50000000; n++)
		;
	say("50 million loops took %.3f s\n", now() - at);
	/* All memory must really be there, high memory too. */
	p = mmap(NULL, 350 << 20, PROT_READ | PROT_WRITE,
		 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (p == MAP_FAILED) {
		say("no 350 MB\n");
	} else {
		unsigned *w = (unsigned *)p, bad = 0;

		at = now();
		for (i = 0; i < 350 << 18; i++)
			w[i] = i * 2654435761u;
		for (i = 0; i < 350 << 18; i++)
			bad += w[i] != i * 2654435761u;
		say("350 MB written and read in %.2f s, %u wrong\n", now() - at, bad);
		munmap(p, 350 << 20);
	}
	at = now();
	sleep(5);
	say("slept 5 s, took %.3f s\n", now() - at);
	show("/proc/interrupts");
	show("/sys/kernel/debug/clk/clk_summary");
	serve();
	say("done, restarting\n");
	reboot(RB_AUTOBOOT);
	for (;;)
		pause();
}
