/* Test pads.py by opening the device named by the last argument.
   Report its A button, address and left stick's X maximum, then print input events
   except EV_SYN until ten seconds pass without input or a read fails. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* Return whether the device reports both expected limits for this axis. */
static int axis_range(int fd, unsigned axis, int minimum, int maximum)
{
	struct input_absinfo info = {0};
	return ioctl(fd, EVIOCGABS(axis), &info) == 0 && info.minimum == minimum && info.maximum == maximum;
}

int main(int count, char **words)
{
	unsigned char keys[(KEY_CNT + 7) / 8] = {0};
	char where[64] = {0};
	struct input_absinfo stick = {0};
	struct input_event event;
	int fd = open(words[count - 1], O_RDWR | O_NONBLOCK);
	struct pollfd wait = {fd, POLLIN, 0};
	long got;
	if (fd < 0 || ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 || ioctl(fd, EVIOCGUNIQ(sizeof(where) - 1), where) < 0 ||
		ioctl(fd, EVIOCGABS(ABS_X), &stick) < 0 || stick.minimum != -32768 || stick.maximum != 32767 ||
		!axis_range(fd, ABS_Y, -32768, 32767) || !axis_range(fd, ABS_RX, -32768, 32767) ||
		!axis_range(fd, ABS_RY, -32768, 32767) || !axis_range(fd, ABS_Z, 0, 255) ||
		!axis_range(fd, ABS_RZ, 0, 255) || !axis_range(fd, ABS_HAT0X, -1, 1) || !axis_range(fd, ABS_HAT0Y, -1, 1))
		return 1;
	printf("a %d address %s stick %d\n", keys[BTN_A / 8] >> BTN_A % 8 & 1, where, stick.maximum);
	fflush(stdout);
	while (poll(&wait, 1, 10000) > 0 && (got = read(fd, &event, sizeof(event))) == sizeof(event))
	{
		if (event.type != EV_SYN)
			printf("event %d %d %d\n", event.type, event.code, event.value);
		fflush(stdout);
	}
	printf("ended\n");
	return 0;
}
