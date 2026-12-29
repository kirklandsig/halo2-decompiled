/* port/runtime/test_event.h: Linux input events for the gamepad tests, and the two stand-ins for a device that the
   tests hand to the runtime's gamepad reader (gamepad_evdev.c, "the backend" here). open_event_stream makes a socket
   pair. open_test_terminal makes a pseudo-terminal, which has a path of its own. */
#ifndef PORT_TEST_EVENT_H
#define PORT_TEST_EVENT_H

#include "test.h"

extern "C" int __cdecl socketpair(int domain, int type, int protocol, int fds[2]);
extern "C" int __cdecl write(int fd, const void *data, unsigned int size);
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl close(int fd);
extern "C" int __cdecl unlockpt(int fd);
extern "C" int __cdecl ptsname_r(int fd, char *buffer, unsigned long size);
enum { HOST_O_RDWR = 02, HOST_O_NOCTTY = 0400 }; /* Linux open flags */
#define HOST_AF_UNIX 1
#define HOST_SOCK_STREAM 1

/* What the backend asks a device by ioctl: the numbers from linux/input.h
   without their direction and size. Each axis has a number of its own, from
   HOST_IOCTL_GET_ABS on. */
enum
{
	HOST_IOCTL_GET_ID = 0x4502, HOST_IOCTL_GET_NAME = 0x4506, HOST_IOCTL_GET_PLACE = 0x4507, HOST_IOCTL_GET_UNIQUE_ID = 0x4508,
	HOST_IOCTL_GET_KEYS_DOWN = 0x4518, HOST_IOCTL_GET_KEY_BITS = 0x4521, HOST_IOCTL_GET_ABS_BITS = 0x4523, HOST_IOCTL_GET_FF_BITS = 0x4535,
	HOST_IOCTL_GET_ABS = 0x4540, HOST_IOCTL_SET_FF = 0x4580, HOST_IOCTL_SET_CLOCK = 0x45a0
};

/* A test answers these calls for its stand-ins. test.py puts the name of the
   call that the backend uses into HOST_IOCTL (ioctl, or the C library's one
   for 64-bit times) and links with --wrap, which sends the backend's calls to
   the test's HOST_IOCTL_ANSWER. HOST_IOCTL_REAL is the host's own call. */
#ifdef HOST_IOCTL
#define TEST_PASTE2(a, b) a##b
#define TEST_PASTE(a, b) TEST_PASTE2(a, b)
#define HOST_IOCTL_ANSWER TEST_PASTE(__wrap_, HOST_IOCTL)
#define HOST_IOCTL_REAL TEST_PASTE(__real_, HOST_IOCTL)
extern "C" int __cdecl HOST_IOCTL_REAL(int fd, unsigned long request, void *argument);
#endif

/* Device identity and axis information from linux/input.h. */
enum { HOST_BUS_USB = 3 };

struct host_input_id
{
	unsigned short bustype, vendor, product, version;
};

struct host_absinfo
{
	long value, minimum, maximum, fuzz, flat, resolution;
};

/* One input event as the kernel writes it. Its two time words have the size they have on the host, even when the test
   itself has four-byte longs. */
struct host_input_event
{
#ifdef PORT_ARM64_32
	unsigned long long seconds, microseconds;
#else
	unsigned long seconds, microseconds;
#endif
	unsigned short type, code;
	long value;
};

/* Make a pseudo-terminal, a file with a path of its own that stands in for a device. Put the path in SLAVE and return the
   other end, which has to stay open, or -1. */
static inline int open_test_terminal(char *slave, unsigned long size)
{
	const int master = open("/dev/ptmx", HOST_O_RDWR | HOST_O_NOCTTY);
	if (master < 0)
		return -1;
	if (unlockpt(master) == 0 && ptsname_r(master, slave, size) == 0)
		return master;
	close(master);
	return -1;
}

/* Return the backend's end of a stream and give the test the other end.
   On failure both descriptors are -1. */
static inline int open_event_stream(int *other)
{
	int pair[2];
	if (socketpair(HOST_AF_UNIX, HOST_SOCK_STREAM, 0, pair) < 0)
	{
		*other = -1;
		return -1;
	}
	*other = pair[1];
	return pair[0];
}

/* Write one event. The caller sends SYN_REPORT when the report is complete. */
static inline void send_event(int fd, unsigned short type, unsigned short code, long value)
{
	host_input_event event;
	test_fill(&event, 0, sizeof(event));
	event.type = type;
	event.code = code;
	event.value = value;
	write(fd, &event, sizeof(event));
}

#endif
