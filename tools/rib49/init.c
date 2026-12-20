/*
 * First program of the test image: says what works and restarts the phone.
 * Everything goes into the kernel log, which the next start can read.
 */
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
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

int main(void)
{
	volatile unsigned n;
	double at;
	char *p;
	int i;

	mount("proc", "/proc", "proc", 0, NULL);
	mount("sysfs", "/sys", "sysfs", 0, NULL);
	mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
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
	sync();
	say("done, restarting\n");
	reboot(RB_AUTOBOOT);
	for (;;)
		pause();
}
