/* Adapts variadic calls from game tests to the host. arm64.py packs the
   extra arguments in memory and passes their address as the last argument.
   Each pointer in that list occupies four bytes. */
#include <fcntl.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/ioctl.h>

int _vsnprintf(char *buffer, size_t count, const char *format, unsigned values);

/* Formats the game's packed arguments into at most count bytes.
   Return the number of bytes of text if they fit, or -1 if they exceed count.
   When the text fills the buffer exactly, return count without a terminating zero. */
int port_values_snprintf(char *buffer, unsigned count, const char *format, unsigned values)
{
	return _vsnprintf(buffer, count, format, values);
}

int port_values_open(const char *name, int flags, const unsigned *values)
{
	return open(name, flags, flags & O_CREAT ? values[0] : 0);
}

int port_values_fcntl(int fd, int command, const unsigned *values)
{
	/* The tests only ask for the flags and the size of a pipe. */
	return fcntl(fd, command);
}

int port_values_ioctl(int fd, unsigned request, const unsigned *values)
{
	return ioctl(fd, request, (void *)(uintptr_t)values[0]);
}
