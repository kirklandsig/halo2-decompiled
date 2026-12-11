/* port: the host side of the system link test (system_link_test.cpp): a
   pause, a steady clock, whole-file writes and reads, which the two
   copies of the game use to hand each other the host's session summary
   and to say they are done, and an end without exit-time destructors. Host code, built for the host's own 32-bit ABI
   with the online folder's RUNTIME_CC (build_test.py); every function is a
   plain C call with the cdecl convention written out, since the test is
   built as a game file is, with the fastcall default.

   Built only when PORT_ONLINE_NATIVE is defined, as the test is. */

#ifdef PORT_ONLINE_NATIVE

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define PORT_LINK_TEST_CALL __attribute__((cdecl))

void PORT_LINK_TEST_CALL port_link_test_sleep(int milliseconds)
{
	struct timespec pause;
	pause.tv_sec = milliseconds / 1000;
	pause.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	while (nanosleep(&pause, &pause) && errno == EINTR)
		;
}

unsigned int PORT_LINK_TEST_CALL port_link_test_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned int)now.tv_sec * 1000u + (unsigned int)(now.tv_nsec / 1000000);
}

/* writes size bytes to path whole: to a file beside it first, then
   renamed, so a reader never sees part of it; 0, or -1 */
int PORT_LINK_TEST_CALL port_link_test_write(const char *path, const void *data, int size)
{
	char temporary[4096];
	const char *bytes = (const char *)data;
	int file;
	if (snprintf(temporary, sizeof(temporary), "%s.part", path) >= (int)sizeof(temporary))
		return -1;
	file = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (file < 0)
		return -1;
	while (size > 0)
	{
		ssize_t written = write(file, bytes, (size_t)size);
		if (written < 0 && errno == EINTR)
			continue;
		if (written <= 0)
		{
			close(file);
			unlink(temporary);
			return -1;
		}
		bytes += written;
		size -= (int)written;
	}
	if (close(file) || rename(temporary, path))
	{
		unlink(temporary);
		return -1;
	}
	return 0;
}

/* reads up to size bytes of path: the count read, or -1 when there is no
   such file */
int PORT_LINK_TEST_CALL port_link_test_read(const char *path, void *data, int size)
{
	char *bytes = (char *)data;
	int total = 0;
	int file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
		return -1;
	while (total < size)
	{
		ssize_t count = read(file, bytes + total, (size_t)(size - total));
		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			break;
		total += (int)count;
	}
	close(file);
	return total;
}

/* ends the process with the status once the output is out, without the
   exit-time destructors (the game's never run on the console) */
void PORT_LINK_TEST_CALL port_link_test_exit(int status)
{
	fflush(NULL);
	_exit(status);
}

#else

/* an empty file is not valid C; the test needs the native families */
typedef int port_link_test_host_offline;

#endif
