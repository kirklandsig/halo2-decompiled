/* port/longrun/host/stand_in_pads.c: gamepads that can be pulled out and put back with nobody there.

   The runtime's Linux backend (port/runtime/gamepad_evdev.c) reads the kernel's event devices. A test may not make one,
   but it can make a terminal pair, whose far end is a character device too and ends its stream when the near end is
   closed, as a gamepad's does when its cable is pulled. What a terminal cannot do is answer the backend's questions
   about buttons and axes. This library, loaded ahead of the C library (LD_PRELOAD), answers them for terminals alone;
   every other call goes on to the C library.

   pads.py makes the terminals, links them into the folder the backend searches (HALO2_PORT_INPUT_DIR) and writes the
   events. A file there called "who-N" holds the address of the pad on terminal N, so that a pad put back is known, and
   when the terminal was made. The host gives a terminal's number again once it is closed, to another program's pad or to
   somebody's text window: a terminal made at another time is not ours, and no question of it is answered, so the
   backend leaves it alone. (Two readers of one terminal would each get a part of what is written.) */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <linux/input.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

/* Returns 1 if fd is a terminal's far end, 0 if not, and fills status with what the host says of it.
   The host gives these ends the major device numbers 136 to 143. */
static int terminal(int fd, struct stat *status)
{
	return fstat(fd, status) == 0 && S_ISCHR(status->st_mode) && major(status->st_rdev) >= 136 && major(status->st_rdev) <= 143;
}

/* reads the address of the pad on a terminal from its file, into line; 0 when there is no file, or when it was written
   for a terminal made at another time */
static int read_address(const struct stat *status, char *line, int size)
{
	char path[1024];
	const char *folder = getenv("HALO2_PORT_INPUT_DIR");
	long long second = 0;
	long part = 0;
	FILE *file;
	int known;
	snprintf(path, sizeof(path), "%s/who-%u", folder ? folder : ".", minor(status->st_rdev));
	file = fopen(path, "r");
	if (!file)
		return 0;
	known = fgets(line, size, file) != NULL && fscanf(file, "%lld %ld", &second, &part) == 2 &&
		second == (long long)status->st_ctim.tv_sec && part == (long)status->st_ctim.tv_nsec;
	fclose(file);
	line[strcspn(line, "\n")] = 0;
	return known;
}

static void set(unsigned char *bits, unsigned size, unsigned bit)
{
	if (bit / 8 < size)
		bits[bit / 8] |= (unsigned char)(1u << bit % 8);
}

/* the questions' numbers: what a device has, one for each kind of event; then an axis's range, one for each axis */
#define INPUT_REQUEST_TYPE _IOC_TYPE(EVIOCGID)
#define FIRST_KIND_QUESTION _IOC_NR(EVIOCGBIT(0, 0))
#define FIRST_AXIS_QUESTION _IOC_NR(EVIOCGABS(0))

/* the answer to one of the backend's questions: a byte count or 0, or -1 for one a pad does not know */
static int answer(const char *who, unsigned long request, void *out)
{
	static const unsigned short keys[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_SELECT, BTN_START, BTN_THUMBL, BTN_THUMBR};
	static const unsigned short axes[] = {ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_HAT0X, ABS_HAT0Y};
	unsigned kind = _IOC_NR(request), size = _IOC_SIZE(request), i;
	if (_IOC_TYPE(request) != INPUT_REQUEST_TYPE || _IOC_DIR(request) != _IOC_READ)
		return -1;

	/* an axis's range: the directional pad's, a trigger's, a stick's */
	if (kind >= FIRST_AXIS_QUESTION && kind < FIRST_AXIS_QUESTION + ABS_CNT)
	{
		struct input_absinfo *info = out;
		unsigned axis = kind - FIRST_AXIS_QUESTION;
		memset(info, 0, sizeof(*info));
		if (axis == ABS_HAT0X || axis == ABS_HAT0Y)
		{
			info->minimum = -1;
			info->maximum = 1;
		}
		else if (axis == ABS_Z || axis == ABS_RZ)
		{
			info->minimum = 0;
			info->maximum = 255;
		}
		else
		{
			info->minimum = -32768;
			info->maximum = 32767;
		}
		return 0;
	}

	/* who it is */
	memset(out, 0, size);
	if (kind == _IOC_NR(EVIOCGID))
	{
		struct input_id *id = out;
		id->bustype = BUS_USB;
		id->vendor = 0x1209; /* pid.codes assigns product 1 under this vendor number for tests */
		id->product = 1;
		return 0;
	}
	if (kind == _IOC_NR(EVIOCGNAME(0)))
		return snprintf(out, size, "stand-in pad");
	if (kind == _IOC_NR(EVIOCGUNIQ(0)))
		return snprintf(out, size, "%s", who);

	/* what it has: a bit for each button and each axis */
	if (kind == _IOC_NR(EVIOCGBIT(EV_KEY, 0)))
	{
		for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
			set(out, size, keys[i]);
		return (int)size;
	}
	if (kind == _IOC_NR(EVIOCGBIT(EV_ABS, 0)))
	{
		for (i = 0; i < sizeof(axes) / sizeof(axes[0]); i++)
			set(out, size, axes[i]);
		return (int)size;
	}

	/* nothing is held, and of the other kinds of events (motors among them) it has none */
	return kind == _IOC_NR(EVIOCGKEY(0)) || (kind >= FIRST_KIND_QUESTION && kind < FIRST_AXIS_QUESTION) ? (int)size : -1;
}

typedef int (*ioctl_call)(int fd, unsigned long request, ...);

/* Answers an event device's question that is asked of a terminal, with -1 if the terminal is not one of pads.py's.
   Every other call goes on to the C library's function named by own_call_name. */
static int answer_or_pass_on(const char *own_call_name, int fd, unsigned long request, void *argument)
{
	struct stat status;
	char who[64] = "";
	if (_IOC_TYPE(request) == INPUT_REQUEST_TYPE && terminal(fd, &status))
		return read_address(&status, who, sizeof(who)) ? answer(who, request, argument) : -1;
	return ((ioctl_call)dlsym(RTLD_NEXT, own_call_name))(fd, request, argument);
}

int ioctl(int fd, unsigned long request, ...)
{
	va_list list;
	void *argument;
	va_start(list, request);
	argument = va_arg(list, void *);
	va_end(list);
	return answer_or_pass_on("ioctl", fd, request, argument);
}

/* the name the C library's header gives the call with 64-bit times */
int __ioctl_time64(int fd, unsigned long request, ...)
{
	va_list list;
	void *argument;
	va_start(list, request);
	argument = va_arg(list, void *);
	va_end(list);
	return answer_or_pass_on("__ioctl_time64", fd, request, argument);
}

/* Ignore SIGHUP so unplugging a gamepad does not end the program.
   A program without a controlling terminal can acquire the first terminal
   it opens. Closing that terminal can then send the program SIGHUP. */
__attribute__((constructor)) static void keep_going(void)
{
	signal(SIGHUP, SIG_IGN);
}
