/* port/runtime/paths.c: console paths to host paths.

   The game names files by console paths: a drive letter, a colon and
   backslashes ("d:\maps\%s.map" in cache_copy_requests.cpp, "z:\preferences.dat"
   in saved_preferences.cpp, "t:\" for downloaded content in online_content.cpp,
   "n:\sgf" in saved_game_storage.cpp). The port puts each drive in its own
   folder under one host folder, chosen at run time:

   - the root: $HALO2_PORT_ROOT, else $XDG_DATA_HOME/halo2-port (a whole
     path: the desktops' convention has a relative one ignored), else
     $HOME/.local/share/halo2-port, with the home the system's list of
     users gives where the variable is missing, and the folder the program
     is in for a user with no home at all. On Windows
     %HALO2_PORT_ROOT%, else %LOCALAPPDATA%\halo2-port, with the folder
     Windows itself names where the variable is missing, and the one the
     program is in where Windows names none. On either system, if the
     program's folder cannot be found, the current folder takes its place;
   - drive X: is <root>/x (the letter in lower case), or the folder
     $HALO2_PORT_DRIVE_X names (upper-case letter), so the game's disc
     (d:) can stay where it is. d: can also be the image of the disc: then
     the path goes on behind the image's name, "/games/disc.iso/maps/x.map",
     and disc_files.c finds the place in it;
   - a path without a drive is on d:, the title's own drive; an empty
     path names nothing, and fails as a path not found;
   - backslashes become slashes; "." is dropped and ".." goes up, never
     above the drive's folder;
   - each component is matched without regard to case when the exact name
     is missing (the console's file system ignores case and the game's
     paths mix it), so "d:\Maps\X.map" finds <root>/d/maps/x.map. Windows
     does that itself; elsewhere, when the host cannot list a folder for
     want of a descriptor or memory, or the disk fails, the mapping fails
     with that error, since a name not found then would tell the game a
     file is missing that is there;
   - the port tries to create a drive's folder on first use. It skips
     this for a d: named by HALO2_PORT_DRIVE_D and during the data check.
     The path can still be mapped if the folder cannot be created;
   - a map pack's files on t: are where the player has put them (map_packs.c).

   Start at port_host_path, near the end, which maps one path with the
   functions above it. It is also the port's C call for this mapping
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
#include "disc_files.h"
#include "host_settings.h"
#include "monotonic.h"

/* null in a test's program without map_packs.c */
#pragma weak port_map_pack_path

char port_path_drive(const char *path)
{
	if (path && ((path[0] >= 'a' && path[0] <= 'z') || (path[0] >= 'A' && path[0] <= 'Z')) && path[1] == ':')
		return (char)(path[0] | 0x20);
	return 'd';
}

#ifndef _WIN32
int port_host_program_folder(char *folder, size_t size)
{
	char *slash;
	const ssize_t length = readlink("/proc/self/exe", folder, size);
	if (length <= 0 || (size_t)length >= size)
		return -1; /* (or cut off) */
	folder[length] = 0;
	slash = strrchr(folder, '/');
	if (!slash || slash == folder)
		return -1;
	*slash = 0;
	return 0;
}

/* the player's home: $HOME, else what the system's list of users says (a
   program started by the system itself has no HOME), else the folder the
   program is in (linux/play.sh has the same rule). This keeps the saves
   in the same place regardless of where the program starts. If that folder
   cannot be found, use the current folder. Ask for the fallback once. */
static char port_home[512];
static pthread_once_t port_home_once = PTHREAD_ONCE_INIT;

static void port_home_ask(void)
{
	char words[1024];
	struct passwd user, *found = NULL;
	if (getpwuid_r(getuid(), &user, words, sizeof(words), &found) == 0 && found && found->pw_dir && found->pw_dir[0] == '/')
	{
		snprintf(port_home, sizeof(port_home), "%s", found->pw_dir);
		return;
	}
	if (port_host_program_folder(port_home, sizeof(port_home)) != 0)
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
   own): Windows's own answer, else the folder the program is in. This keeps
   the saves in the same place regardless of where the program starts.
   If that folder cannot be found, use the current folder. Ask for the fallback once */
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

/* Changes a folder's backslashes to slashes on Windows. Elsewhere it does
   nothing. The drive and the settings file can both be given with
   backslashes. */
static void port_folder_slashes(char *folder)
{
#ifdef _WIN32
	for (; *folder; folder += port_host_letter_size(folder))
		if (*folder == '\\')
			*folder = '/';
#endif
}

/* Returns 1 if SLASH is the first character of FOLDER or the slash
   after a Windows drive letter and colon. Keep that slash because
   E: alone means the current folder on that drive. */
static int port_root_slash(const char *folder, const char *slash)
{
#ifdef _WIN32
	if (slash - folder == 2 && folder[1] == ':')
		return 1;
#endif
	return slash == folder;
}

/* the host folder for a drive letter (lower case) */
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
	port_folder_slashes(folder);
	while (length && folder[length - 1] == '/' && !port_root_slash(folder, folder + length - 1))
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
	port_folder_slashes(path);
	for (i = 1; path[i]; i++)
	{
		if (path[i] == '/' && !port_root_slash(path, path + i))
		{
			path[i] = 0;
			mkdir(path, 0777);
			path[i] = '/';
		}
	}
	mkdir(path, 0777);
}

/* ---- names in another case ---- */

/* Looks for another spelling of the last name in PATH when the exact
   name is missing. NAME points to the start of that name in PATH,
   right after a slash. Windows handles case itself. Elsewhere a match
   in the cached folder list supplies the spelling. The list also keeps
   names from unsuccessful lookups because the caller may create them.
   Returns 0 even when no name matches. Returns -1 with errno set when
   the host cannot tell. */
#ifdef _WIN32
static int port_match_case(char *path, char *name)
{
	(void)path;
	(void)name;
	return 0; /* Windows finds a name in any case itself */
}
#else
/* Keep two folder listings for up to a second each. Replace them in turn
   when a folder needs a fresh listing. At each start the game deletes the
   copies of maps that another version may have left. It looks for 28 missing
   names in a row, alternating between z: and n:. Listing the folder for
   each name takes four disk calls each time. That is slow when the disk
   is on another PC.

   A name that was missing joins the list, since the caller may make that file
   next. A file that another program puts there is found at once by its own
   name, and in another case a second later. */
#define PORT_LISTED_MS 1000
struct port_listed_folder
{
	char path[1024];
	int64_t when; /* 0: no folder */
	char *names;  /* each with its closing 0 */
	size_t length, room;
};
static struct port_listed_folder port_listed[2];
static int port_listed_next; /* the one that is read anew next */
static pthread_mutex_t port_listed_lock = PTHREAD_MUTEX_INITIALIZER;

static int port_listed_add(struct port_listed_folder *listed, const char *name)
{
	const size_t size = strlen(name) + 1;
	if (listed->length + size > listed->room)
	{
		const size_t room = listed->room * 2 + 4096;
		char *names = (char *)realloc(listed->names, room);
		if (!names)
			return -1;
		listed->names = names;
		listed->room = room;
	}
	memcpy(listed->names + listed->length, name, size);
	listed->length += size;
	return 0;
}

/* under the lock: the folder's list, from a moment ago or read now; NULL
   (errno set) when the host cannot list it */
static struct port_listed_folder *port_list_folder(const char *path)
{
	const int64_t now = port_monotonic_ms();
	struct port_listed_folder *listed;
	struct dirent *entry;
	DIR *directory;
	int i, e;
	for (i = 0; i < 2; i++)
		if (port_listed[i].when && now - port_listed[i].when < PORT_LISTED_MS && strcmp(port_listed[i].path, path) == 0)
			return &port_listed[i];
	listed = &port_listed[port_listed_next];
	port_listed_next = !port_listed_next;
	listed->when = 0;
	listed->length = 0;
	directory = opendir(path);
	if (!directory)
		return NULL;
	do
	{
		errno = 0;
		entry = readdir(directory);
	} while (entry && port_listed_add(listed, entry->d_name) == 0);
	e = entry ? ENOMEM : errno;
	closedir(directory);
	if (e)
	{
		errno = e;
		return NULL;
	}
	if (snprintf(listed->path, sizeof(listed->path), "%s", path) < (int)sizeof(listed->path))
		listed->when = now;
	return listed;
}

static int port_match_case(char *path, char *name)
{
	struct port_listed_folder *listed;
	struct stat status;
	int result = 0;
	if (port_disc_in_image(path)) /* (disc_files.c takes a name in any case) */
		return 0;
	if (lstat(path, &status) == 0)
		return 0;
	name[-1] = 0; /* the folder alone */
	pthread_mutex_lock(&port_listed_lock);
	listed = port_list_folder(path);
	if (listed)
	{
		size_t at = 0;
		while (at < listed->length && strcasecmp(listed->names + at, name) != 0)
			at += strlen(listed->names + at) + 1;
		if (at < listed->length)
			strcpy(name, listed->names + at);
		else if (port_listed_add(listed, name) != 0)
			listed->when = 0;
	}
	else if (errno != ENOENT && errno != ENOTDIR)
		result = -1;
	pthread_mutex_unlock(&port_listed_lock);
	name[-1] = '/';
	return result;
}
#endif

/* a mapping that cannot be made: the console's last error for the
   runtime's own callers, errno for the C library's (fopen) */
static int port_path_fails(DWORD error, int host_error)
{
	port_set_error(error);
	errno = host_error;
	return -1;
}

/* reads the next part of a console path, what stands before the next slash,
   and moves *REST past it: its length, 0 at the end of the path, -1 when it
   is too long for COMPONENT */
static int port_next_component(const char **rest, char *component, size_t size)
{
	size_t n = 0;
	while (**rest == '\\' || **rest == '/')
		++*rest;
	while (**rest && **rest != '\\' && **rest != '/')
	{
		if (n + 1 >= size)
			return -1;
		component[n++] = *(*rest)++;
	}
	component[n] = 0;
	return (int)n;
}

/* the length of a host path without its last part; the first DRIVE_LENGTH
   letters, the drive's own folder, stay */
static size_t port_length_above(const char *host_path, size_t length, size_t drive_length)
{
	while (length > drive_length && host_path[length - 1] != '/')
		length--;
	return length > drive_length ? length - 1 : length;
}

/* puts COMPONENT behind the LENGTH letters of a host path. On Linux, if the
   exact name is missing, use the spelling of a matching name in the folder
   listing. The list can also hold names from earlier unsuccessful lookups.
   With no match, keep the game's spelling. 0, or -1 with both errors set */
static int port_add_component(char *host_path, size_t length, size_t size, const char *component)
{
	if (length + 1 + strlen(component) + 1 > size)
		return port_path_fails(ERROR_INVALID_NAME, ENAMETOOLONG);
	if (length > 1 && host_path[length - 1] == '/')
		length--; /* (a whole disk's, C:/) */
	host_path[length] = '/';
	strcpy(host_path + length + 1, component);
	if (port_match_case(host_path, host_path + length + 1) != 0)
	{
		const int e = errno;
		return port_path_fails(PORT_ERROR_HOST(e), e);
	}
	return 0;
}

int PORT_HOST_CALL port_host_path(const char *console_path, char *host_path, size_t size)
{
	char letter, component[256];
	const char *rest = console_path;
	size_t length, drive_length, pack_length;
	int n;
	if (!console_path || !host_path || size == 0)
		return port_path_fails(PORT_ERROR_INVALID_PARAMETER, EINVAL);
	if (!*console_path)
		return port_path_fails(ERROR_PATH_NOT_FOUND, ENOENT);
	letter = port_path_drive(rest);
	pack_length = port_map_pack_path ? port_map_pack_path(rest, host_path, size) : 0;
	if (pack_length)
		rest += pack_length;
	else
	{
		if ((rest[0] | 0x20) == letter && rest[1] == ':')
			rest += 2;
		if (port_drive_folder(letter, host_path, size) != 0)
			return port_path_fails(ERROR_INVALID_NAME, ENAMETOOLONG);
		port_drive_make(letter, host_path); /* Skip creation for the last folder found on this drive (drives.c).
		                                      Map the path even if creation fails. */
	}
	drive_length = length = strlen(host_path);
	while ((n = port_next_component(&rest, component, sizeof(component))) != 0)
	{
		if (n < 0)
			return port_path_fails(ERROR_INVALID_NAME, ENAMETOOLONG);
		if (strcmp(component, ".") == 0)
			continue;
		if (strcmp(component, "..") == 0)
		{
			length = port_length_above(host_path, length, drive_length);
			host_path[length] = 0;
			continue;
		}
		if (port_add_component(host_path, length, size, component) != 0)
			return -1;
		length += strlen(host_path + length);
	}
	return 0;
}

int port_folder_above(char *folder)
{
	char *slash = strrchr(folder, '/');
	if (!slash)
		return 0;
	if (port_root_slash(folder, slash))
		slash++;
	if (!*slash)
		return 0;
	*slash = 0;
	return 1;
}

int port_parent_exists(const char *host_path)
{
	char folder[1024];
	struct port_disc_status status;
	if (snprintf(folder, sizeof(folder), "%s", host_path) >= (int)sizeof(folder))
		return 0;
	if (!port_folder_above(folder))
		return 1;
	return port_disc_look(folder, &status) == 0 && status.is_folder;
}
