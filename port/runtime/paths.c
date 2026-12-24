/* port/runtime/paths.c: console paths to host paths.

   The game names files by console paths: a drive letter, a colon and
   backslashes ("d:\maps\%s.map" in cache_copy_requests.cpp, "z:\preferences.dat"
   in saved_preferences.cpp, "t:\" for downloaded content in online_feedback.cpp,
   "n:\sgf" in saved_game_storage.cpp). The port puts each drive in its own
   folder under one host folder, chosen at run time:

   - the root: $HALO2_PORT_ROOT, else $XDG_DATA_HOME/halo2-port (a whole
     path: the desktops' convention has a relative one ignored), else
     $HOME/.local/share/halo2-port, with the home the system's list of
     users gives where the variable is missing, and the folder the program
     is in for a user with no home at all. On Windows
     %HALO2_PORT_ROOT%, else %LOCALAPPDATA%\halo2-port, with the folder
     Windows itself names where the variable is missing, and the one the
     program is in where Windows names none;
   - drive X: is <root>/x (the letter in lower case), or the folder
     $HALO2_PORT_DRIVE_X names (upper-case letter), so the game's disc
     (d:) can stay where it is;
   - a path without a drive is on d:, the title's own drive; an empty
     path names nothing, and fails as a path not found;
   - backslashes become slashes; "." is dropped and ".." goes up, never
     above the drive's folder;
   - each component is matched without regard to case when the exact name
     is missing (the console's file system ignores case and the game's
     paths mix it), so "d:\Maps\X.map" finds <root>/d/maps/x.map; when
     the host cannot list a folder for want of a descriptor or memory, or
     the disk fails, the mapping fails with that error, since a name not
     found then would tell the game a file is missing that is there;
   - a drive's folder is made the first time a path on it is mapped.

   port_host_path is also the port's C call for this mapping
   (host_paths.h): the compiler layer's fopen maps the game's C-library
   file names with it ("d:\launch.txt" in game_loop.cpp). */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_settings.h"

char port_path_drive(const char *path)
{
	if (path && ((path[0] >= 'a' && path[0] <= 'z') || (path[0] >= 'A' && path[0] <= 'Z')) && path[1] == ':')
		return (char)(path[0] | 0x20);
	return 'd';
}

#ifndef _WIN32
/* the player's home: $HOME, else what the system's list of users says (a
   program started by the system itself has no HOME), else the folder the
   program is in, which stays the same wherever it is started from. Asked
   for once. (linux/play.sh and linux/check-pc.sh have the same rule) */
static char port_home[512];
static pthread_once_t port_home_once = PTHREAD_ONCE_INIT;

static void port_home_ask(void)
{
	char words[1024];
	struct passwd user, *found = NULL;
	ssize_t length;
	if (getpwuid_r(getuid(), &user, words, sizeof(words), &found) == 0 && found && found->pw_dir && found->pw_dir[0] == '/')
	{
		snprintf(port_home, sizeof(port_home), "%s", found->pw_dir);
		return;
	}
	length = readlink("/proc/self/exe", port_home, sizeof(port_home) - 1);
	if (length == (ssize_t)sizeof(port_home) - 1)
		length = 0; /* cut off */
	while (length > 0 && port_home[length - 1] != '/')
		length--;
	if (length > 1)
		port_home[length - 1] = 0; /* the folder the program is in */
	else
		strcpy(port_home, ".");
	fprintf(stderr, "port runtime: this user has no home folder: the saved games and the settings are in "
		"%s/.local/share/halo2-port (HALO2_PORT_ROOT names another folder)\n", port_home);
}

static const char *port_home_folder(void)
{
	const char *home = getenv("HOME");
	if (home && *home)
		return home;
	pthread_once(&port_home_once, port_home_ask);
	return port_home;
}

int port_home_path(char *folder, size_t size)
{
	const int length = snprintf(folder, size, "%s", port_home_folder());
	return length < 0 || (size_t)length >= size ? -1 : 0;
}
#else
/* the folder for the user's own files of a program, where the environment
   does not name it (a service, a task, a start with an environment of its
   own): Windows's own answer, else the folder the program is in, which stays
   the same wherever it is started from. Asked for once */
static char port_local[1024];
static pthread_once_t port_local_once = PTHREAD_ONCE_INIT;

static void port_local_ask(void)
{
	if (port_host_user_folder(port_local, sizeof(port_local)) == 0)
		return;
	if (port_host_program_folder(port_local, sizeof(port_local)) != 0)
		strcpy(port_local, ".");
	fprintf(stderr, "port runtime: Windows names no folder for this user's files: the saved games and the settings are in "
		"%s\\halo2-port (HALO2_PORT_ROOT names another folder)\n", port_local);
}

static const char *port_local_folder(void)
{
	const char *local = getenv("LOCALAPPDATA");
	if (local && *local)
		return local;
	pthread_once(&port_local_once, port_local_ask);
	return port_local;
}
#endif

int port_root_folder(char *folder, size_t size)
{
	const char *value = port_setting("HALO2_PORT_ROOT");
	int length;
	if (value)
		length = snprintf(folder, size, "%s", value);
#ifdef _WIN32
	/* the user's local application data, as Windows programs keep theirs */
	else
		length = snprintf(folder, size, "%s/halo2-port", port_local_folder());
#else
	else if ((value = getenv("XDG_DATA_HOME")) != NULL && *value == '/')
		length = snprintf(folder, size, "%s/halo2-port", value);
	else
		length = snprintf(folder, size, "%s/.local/share/halo2-port", port_home_folder());
#endif
	return length < 0 || (size_t)length >= size ? -1 : 0;
}

/* the host folder for a drive letter (lower case), without a trailing slash */
int port_drive_folder(char letter, char *folder, size_t size)
{
	char name[32];
	const char *value;
	int length;
	snprintf(name, sizeof(name), "HALO2_PORT_DRIVE_%c", letter - 'a' + 'A');
	value = port_setting(name);
	if (value)
		length = snprintf(folder, size, "%s", value);
	else if (port_root_folder(folder, size) != 0)
		return -1;
	else
	{
		length = (int)strlen(folder);
		length += snprintf(folder + length, size - (size_t)length, "/%c", letter);
	}
	if (length < 0 || (size_t)length >= size)
		return -1;
#ifdef _WIN32
	{
		/* a folder named with backslashes takes slashes, which every
		   Windows call reads alike, so the rest of the mapping has one
		   separator */
		int i;
		for (i = 0; i < length; i++)
			if (folder[i] == '\\')
				folder[i] = '/';
	}
#endif
	while (length > 1 && folder[length - 1] == '/')
		folder[--length] = 0;
	return 0;
}

/* makes a folder and the folders above it */
void port_make_folders(const char *folder)
{
	char path[1024];
	size_t i;
	if (snprintf(path, sizeof(path), "%s", folder) >= (int)sizeof(path))
		return;
	for (i = 1; path[i]; i++)
	{
		if (path[i] == '/')
		{
			path[i] = 0;
			mkdir(path, 0777);
			path[i] = '/';
		}
	}
	mkdir(path, 0777);
}

/* the name in a folder that matches a component without regard to case: 1
   when there is one, 0 when there is none, -1 (errno set) when the host
   could not tell */
static int port_match_component(const char *folder, const char *component, char *match, size_t size)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int found = 0;
	if (!directory)
		return errno == EMFILE || errno == ENFILE || errno == ENOMEM || errno == EIO ? -1 : 0;
	while ((entry = readdir(directory)) != NULL)
	{
		if (strcasecmp(entry->d_name, component) == 0 && strlen(entry->d_name) < size)
		{
			strcpy(match, entry->d_name);
			found = 1;
			break;
		}
	}
	closedir(directory);
	return found;
}

/* a mapping that cannot be made: the console's last error for the
   runtime's own callers, errno for the C library's (fopen) */
static int port_path_fails(DWORD error, int host_error)
{
	port_set_error(error);
	errno = host_error;
	return -1;
}

int PORT_HOST_CALL port_host_path(const char *console_path, char *host_path, size_t size)
{
	char letter;
	const char *rest = console_path;
	size_t length, drive_length;
	if (!console_path || !host_path || size == 0)
		return port_path_fails(PORT_ERROR_INVALID_PARAMETER, EINVAL);
	if (!*console_path)
		return port_path_fails(ERROR_PATH_NOT_FOUND, ENOENT);
	letter = port_path_drive(rest);
	if ((rest[0] | 0x20) == letter && rest[1] == ':')
		rest += 2;
	if (port_drive_folder(letter, host_path, size) != 0)
		return port_path_fails(ERROR_INVALID_NAME, ENAMETOOLONG);
	port_drive_make(letter, host_path); /* the first time only (drives.c) */
	drive_length = length = strlen(host_path);
	while (*rest)
	{
		char component[256];
		size_t n = 0;
		struct stat status;
		while (*rest == '\\' || *rest == '/')
			rest++;
		while (*rest && *rest != '\\' && *rest != '/')
		{
			if (n + 1 >= sizeof(component))
				return port_path_fails(ERROR_INVALID_NAME, ENAMETOOLONG);
			component[n++] = *rest++;
		}
		component[n] = 0;
		if (n == 0 || strcmp(component, ".") == 0)
			continue;
		if (strcmp(component, "..") == 0)
		{
			while (length > drive_length && host_path[length - 1] != '/')
				length--;
			if (length > drive_length)
				length--;
			host_path[length] = 0;
			continue;
		}
		if (length + 1 + n + 1 > size)
			return port_path_fails(ERROR_INVALID_NAME, ENAMETOOLONG);
		host_path[length] = '/';
		strcpy(host_path + length + 1, component);
		if (lstat(host_path, &status) != 0)
		{
			char match[256];
			int found;
			host_path[length] = 0;
			found = port_match_component(host_path, component, match, sizeof(match));
			if (found < 0)
			{
				int e = errno;
				return port_path_fails(PORT_ERROR_HOST(e), e);
			}
			if (found)
				strcpy(component, match);
			host_path[length] = '/';
			strcpy(host_path + length + 1, component);
		}
		length += 1 + strlen(component);
	}
	return 0;
}

int port_parent_exists(const char *host_path)
{
	char folder[1024];
	char *slash;
	struct stat status;
	if (snprintf(folder, sizeof(folder), "%s", host_path) >= (int)sizeof(folder))
		return 0;
	slash = strrchr(folder, '/');
	if (!slash)
		return 1;
	if (slash == folder)
		slash[1] = 0;
	else
		*slash = 0;
	return stat(folder, &status) == 0 && S_ISDIR(status.st_mode);
}
