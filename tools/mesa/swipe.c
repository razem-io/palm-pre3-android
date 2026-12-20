/* swipe DEVICE COUNT MS: move a finger up and down on the touchscreen. Unlike
 * "input swipe" this takes next to no time of the processor. */
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fd;

static void put(int type, int code, int value)
{
	struct input_event e;

	memset(&e, 0, sizeof(e));
	e.type = type;
	e.code = code;
	e.value = value;
	if (write(fd, &e, sizeof(e)) != sizeof(e))
		perror("write");
}

static void rest(int ms)
{
	struct timespec t = { ms / 1000, ms % 1000 * 1000000L };

	nanosleep(&t, NULL);
}

int main(int argc, char **argv)
{
	int i, j, n, ms;

	if (argc < 4 || (fd = open(argv[1], O_WRONLY)) < 0)
		return 1;
	n = atoi(argv[2]);
	ms = atoi(argv[3]);
	for (i = 0; i < n; i++) {
		for (j = 0; j <= ms / 12; j++) {
			int y = 500 * j / (ms / 12);

			put(EV_ABS, ABS_X, 240);
			put(EV_ABS, ABS_Y, i & 1 ? 150 + y : 650 - y);
			if (!j)
				put(EV_KEY, BTN_TOUCH, 1);
			put(EV_SYN, SYN_REPORT, 0);
			rest(12);
		}
		put(EV_KEY, BTN_TOUCH, 0);
		put(EV_SYN, SYN_REPORT, 0);
		rest(400);
	}
	return 0;
}
