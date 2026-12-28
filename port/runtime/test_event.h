/* Linux input records and the stream that carries them in gamepad tests. */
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

/* The kernel's two time words follow the host, even when the test itself has four-byte longs. */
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
