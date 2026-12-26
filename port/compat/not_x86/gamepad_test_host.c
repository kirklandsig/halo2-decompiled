/* Makes the unreadable event files in gamepad_test.cpp appear to be
   distinct character devices. The gamepad search opens only character
   devices and tracks unreadable devices by device number and inode. */
#define _LARGEFILE64_SOURCE
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

int __real_stat64(const char *, struct stat64 *);

int __wrap_stat64(const char *path, struct stat64 *status)
{
	const char *name = strrchr(path, '/');
	int result = __real_stat64(path, status);
	if (!result && name && !strncmp(name, "/event", 6) && S_ISREG(status->st_mode))
	{
		status->st_mode = S_IFCHR;
		status->st_rdev = atoi(name + 6);
	}
	return result;
}
