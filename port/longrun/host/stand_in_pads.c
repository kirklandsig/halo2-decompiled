/* port/longrun/host/stand_in_pads.c: gamepads that can be pulled out and put back with nobody there.

   The runtime's Linux backend (port/runtime/gamepad_evdev.c) reads the kernel's event devices. A test cannot make one
   without the right to, but it can make a terminal pair, whose far end is a character device too and ends its stream
   when the near end is closed, as a gamepad's does when its cable is pulled. What a terminal cannot do is answer the
   backend's questions about buttons and axes. This library, loaded ahead of the C library's (LD_PRELOAD), answers them
   for terminals alone; every other call goes on to the C library.

   pads.py makes the terminals, links them into the folder the backend searches (HALO2_PORT_INPUT_DIR) and writes the
   events. A file there called "who-N" holds the address of the pad on terminal N, so that a pad put back is known. */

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

/* a terminal's far end; the host gives these device numbers 136 to 143 */
static int terminal(int fd, unsigned *number)
{
	struct stat status;
	if (fstat(fd, &status) != 0 || !S_ISCHR(status.st_mode))
		return 0;
	*number = minor(status.st_rdev);
	return major(status.st_rdev) >= 136 && major(status.st_rdev) <= 143;
}

static void set(unsigned char *bits, unsigned size, unsigned bit)
{
	if (bit / 8 < size)
		bits[bit / 8] |= (unsigned char)(1u << bit % 8);
}

/* the answer to one of the backend's questions: a byte count or 0, or -1 for one a pad does not know */
static int answer(unsigned number, unsigned long request, void *out)
{
	static const unsigned short keys[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_SELECT, BTN_START, BTN_THUMBL, BTN_THUMBR};
	static const unsigned short axes[] = {ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_HAT0X, ABS_HAT0Y};
	unsigned kind = _IOC_NR(request), size = _IOC_SIZE(request), i;
	if (_IOC_TYPE(request) != 'E' || _IOC_DIR(request) != _IOC_READ)
		return -1;
	if (kind >= 0x40 && kind < 0x80)
	{
		struct input_absinfo *info = out;
		unsigned axis = kind - 0x40;
		memset(info, 0, sizeof(*info));
		info->minimum = axis == ABS_HAT0X || axis == ABS_HAT0Y ? -1 : axis == ABS_Z || axis == ABS_RZ ? 0 : -32768;
		info->maximum = axis == ABS_HAT0X || axis == ABS_HAT0Y ? 1 : axis == ABS_Z || axis == ABS_RZ ? 255 : 32767;
		return 0;
	}
	memset(out, 0, size);
	if (kind == _IOC_NR(EVIOCGID))
	{
		struct input_id *id = out;
		id->bustype = BUS_USB;
		id->vendor = 0x1209; /* the number the USB list keeps for tests */
		id->product = 1;
		return 0;
	}
	if (kind == _IOC_NR(EVIOCGNAME(0)))
		return snprintf(out, size, "stand-in pad");
	if (kind == _IOC_NR(EVIOCGUNIQ(0)))
	{
		char path[1024];
		const char *folder = getenv("HALO2_PORT_INPUT_DIR");
		FILE *file;
		snprintf(path, sizeof(path), "%s/who-%u", folder ? folder : ".", number);
		file = fopen(path, "r");
		if (!file)
			return -1;
		if (!fgets(out, (int)size, file))
			*(char *)out = 0;
		fclose(file);
		return (int)strlen(out);
	}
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
	/* nothing held, no motors */
	return kind == _IOC_NR(EVIOCGKEY(0)) || (kind >= 0x20 && kind < 0x40) ? (int)size : -1;
}

typedef int (*ioctl_call)(int fd, unsigned long request, ...);

static int asked(const char *name, int fd, unsigned long request, void *argument)
{
	unsigned number;
	int own;
	if (_IOC_TYPE(request) == 'E' && terminal(fd, &number))
	{
		own = answer(number, request, argument);
		return own;
	}
	return ((ioctl_call)dlsym(RTLD_NEXT, name))(fd, request, argument);
}

int ioctl(int fd, unsigned long request, ...)
{
	va_list list;
	void *argument;
	va_start(list, request);
	argument = va_arg(list, void *);
	va_end(list);
	return asked("ioctl", fd, request, argument);
}

/* the name the C library's header gives the call with 64-bit times */
int __ioctl_time64(int fd, unsigned long request, ...)
{
	va_list list;
	void *argument;
	va_start(list, request);
	argument = va_arg(list, void *);
	va_end(list);
	return asked("__ioctl_time64", fd, request, argument);
}

/* a program with no terminal of its own takes the first it opens, and would be ended when that one goes */
__attribute__((constructor)) static void keep_going(void)
{
	signal(SIGHUP, SIG_IGN);
}
