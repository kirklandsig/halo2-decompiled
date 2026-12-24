/* Linux calls made by game objects in the tests alone. The last argument
   points to the values the caller would have put in registers on Linux. */
#include <fcntl.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/ioctl.h>

int _vsnprintf(char *buffer, size_t count, const char *format, unsigned values);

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
