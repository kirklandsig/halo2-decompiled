/* The search only tries to open character devices. Give the two
   unreadable files of gamepad_test.cpp distinct device numbers. */
#define _LARGEFILE64_SOURCE
#include <string.h>
#include <sys/stat.h>

int __real_stat64(const char *, struct stat64 *);

int __wrap_stat64(const char *path, struct stat64 *status)
{
	const char *name = strrchr(path, '/');
	int result = __real_stat64(path, status);
	if (!result && name && (!strcmp(name, "/event7") || !strcmp(name, "/event8")) && S_ISREG(status->st_mode))
	{
		status->st_mode = S_IFCHR;
		status->st_rdev = name[6] - '0';
	}
	return result;
}
