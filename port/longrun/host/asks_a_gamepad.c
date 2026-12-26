/* For the test of pads.py: opens the gamepad its last word names as the
   runtime's Linux backend does, and says what it hears of it until its end. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

int main(int count, char **words)
{
	unsigned char keys[96] = {0};
	char where[64] = {0};
	struct input_absinfo stick = {0};
	struct input_event event;
	int fd = open(words[count - 1], O_RDWR | O_NONBLOCK);
	struct pollfd wait = {fd, POLLIN, 0};
	long got;
	if (fd < 0 || ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 || ioctl(fd, EVIOCGUNIQ(63), where) < 0 ||
		ioctl(fd, EVIOCGABS(ABS_X), &stick) < 0)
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
