/* Test pads.py by opening the device named by the last argument.
   Check that each axis has the ends listed in axes. Then print whether it has an A button,
   its address and STICK_MOST, and after them the input events except EV_SYN until ten
   seconds pass without input or a read fails. Return 1 and print nothing if the device
   cannot be opened, leaves a question unanswered or has an axis with other ends. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* The ends of each axis that pads.py gives its gamepads: the sticks, the triggers and the direction pad. */
enum { STICK_LEAST = -32768, STICK_MOST = 32767, TRIGGER_MOST = 255 };
static const struct { unsigned axis; int least, most; } axes[] = {
	{ABS_X, STICK_LEAST, STICK_MOST}, {ABS_Y, STICK_LEAST, STICK_MOST},
	{ABS_RX, STICK_LEAST, STICK_MOST}, {ABS_RY, STICK_LEAST, STICK_MOST},
	{ABS_Z, 0, TRIGGER_MOST}, {ABS_RZ, 0, TRIGGER_MOST}, {ABS_HAT0X, -1, 1}, {ABS_HAT0Y, -1, 1}
};

/* Returns 1 if the device has each axis with these ends. */
static int axes_are_right(int fd)
{
	for (unsigned i = 0; i < sizeof(axes) / sizeof(axes[0]); i++)
	{
		struct input_absinfo info = {0};
		if (ioctl(fd, EVIOCGABS(axes[i].axis), &info) < 0 || info.minimum != axes[i].least || info.maximum != axes[i].most)
			return 0;
	}
	return 1;
}

int main(int count, char **words)
{
	unsigned char keys[(KEY_CNT + 7) / 8] = {0};
	char where[64] = {0};
	struct input_event event;
	int fd = open(words[count - 1], O_RDWR | O_NONBLOCK);
	struct pollfd wait = {fd, POLLIN, 0};
	long got;
	if (fd < 0 || ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 || ioctl(fd, EVIOCGUNIQ(sizeof(where) - 1), where) < 0 ||
		!axes_are_right(fd))
		return 1;
	printf("a %d address %s stick %d\n", keys[BTN_A / 8] >> BTN_A % 8 & 1, where, STICK_MOST);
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
