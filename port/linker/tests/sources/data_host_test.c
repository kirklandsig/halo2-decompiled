/* This program stands in for the host runtime and the game in the data folder tests
   (../data_folder.py). It is linked with port/link/data_folder.c, which looks at the
   game's data before main and calls the functions here. main prints "main ran", so a
   test sees that the program went on after the look.
   port_host_path accepts only the console path d:\\maps. It looks for maps in the folder
   that HALO2_PORT_DRIVE_D names or in $PORT_TEST_ROOT/d, ignoring case in the host
   folder name. Even a path cut short counts as a success.
   Outside Windows, PORT_TEST_WAIT keeps main waiting for 3 seconds, so a test can see
   that the lines on the data come while the program still runs.
   Outside Windows, PORT_TEST_SLOW sets how many seconds the clock advances
   between readings. */
#ifdef _WIN32
#include "port/runtime/host_windows.h"
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
/* This takes the place of the clock that data_folder.c reads, by the linker's --wrap option.
   With 64-bit times, clock_gettime has this name. */
int __real___clock_gettime64(clockid_t clock, struct timespec *now);
int __wrap___clock_gettime64(clockid_t clock, struct timespec *now)
{
	static int readings;
	int status = __real___clock_gettime64(clock, now);
	if (getenv("PORT_TEST_SLOW"))
		now->tv_sec = 1000 + readings++ * atoi(getenv("PORT_TEST_SLOW"));
	return status;
}
#endif
#include "port/runtime/host_paths.h"
int PORT_HOST_CALL port_host_path(const char *console_path, char *host_path, size_t size)
{
	const char *folder = getenv("HALO2_PORT_DRIVE_D");
	const char *root = getenv("PORT_TEST_ROOT");
	char drive[4096];
	struct dirent *entry;
	DIR *directory;
	if (strcmp(console_path, "d:\\maps") != 0)
		return -1;
	if (folder && *folder)
		snprintf(drive, sizeof(drive), "%s", folder);
	else
		snprintf(drive, sizeof(drive), "%s/d", root ? root : "");
	snprintf(host_path, size, "%s/maps", drive);
	if ((directory = opendir(drive)) != NULL)
	{
		while ((entry = readdir(directory)) != NULL)
			if (strcasecmp(entry->d_name, "maps") == 0)
				snprintf(host_path, size, "%s/%s", drive, entry->d_name);
		closedir(directory);
	}
	return 0;
}
/* Return the library's reason for missing startup values from PORT_TEST_VALUES.
   If the setting is absent, return 0 to report no missing values. */
int port_startup_values_missing(void);
int port_startup_values_missing(void)
{
	const char *why = getenv("PORT_TEST_VALUES");
	return why ? atoi(why) : 0;
}
int main(void)
{
	printf("main ran\n");
#ifndef _WIN32
	fflush(stdout);
	if (getenv("PORT_TEST_WAIT"))
		sleep(3);
#endif
	return 0;
}
