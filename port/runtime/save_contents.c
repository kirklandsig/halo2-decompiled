/* Inspect a save's folder to decide whether to list it or remove it.
   Start at port_save_name for the display name and the test that hides
   unfinished saves. port_save_has_files checks for player data.
   port_save_is_bare decides whether cleanup can remove a folder left
   by a program that stopped while making a save. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "monotonic.h"
#include "save_folders.h"

/* ---- the files ---- */

/* what a file in a save's folder is. A profile's folder has the campaign too,
   in a file of its own, and the console's menu has a picture of each variant,
   which the game writes before the main data (saved_game_storage.cpp). What
   is left is the save's own file: the profile, the game type, the playlist */
#define PORT_SAVE_PICTURE_FILE "SaveImage.xbx"

enum port_save_entry { PORT_SAVE_ENTRY_NONE, PORT_SAVE_ENTRY_CAMPAIGN, PORT_SAVE_ENTRY_OWN };

static int port_name_begins(const char *name, const char *with)
{
	return strncmp(name, with, strlen(with)) == 0;
}

static enum port_save_entry port_save_entry_of(const char *name)
{
	if (name[0] == '.' || port_name_begins(name, "savename.") || port_name_begins(name, PORT_SAVE_PICTURE_FILE))
		return PORT_SAVE_ENTRY_NONE;
	return port_name_begins(name, PORT_SAVE_CAMPAIGN_FILE) ? PORT_SAVE_ENTRY_CAMPAIGN : PORT_SAVE_ENTRY_OWN;
}

/* Return 1 if the file may contain a nonzero byte. Treat an unreadable
   file as data. Return 0 only if the file is empty or every byte is zero.
   A rename starts with a full-length file of zeros. */
static int port_file_may_have_nonzero_bytes(const char *path)
{
	char bytes[0x1000];
	ssize_t got, i;
	int found = 0, file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
		return 1;
	while (!found && (got = read(file, bytes, sizeof(bytes))) != 0)
	{
		found = got < 0;
		for (i = 0; i < got && !found; i++)
			found = bytes[i] != 0;
	}
	close(file);
	return found;
}

/* the size and the last bytes of a save's campaign, which are the signature
   of the rest: 1, or 0 when it has none */
static int port_save_campaign_mark(const char *folder, long long *size, unsigned char mark[20])
{
	char path[PORT_PATH_SIZE + 128];
	struct stat status;
	int file, good;
	/* (its second name first: a whole file that is still to take its own) */
	snprintf(path, sizeof(path), "%s/%s" PORT_SAVE_WHOLE, folder, PORT_SAVE_CAMPAIGN_FILE);
	file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, PORT_SAVE_CAMPAIGN_FILE);
		file = open(path, O_RDONLY | O_CLOEXEC);
	}
	if (file < 0)
		return 0;
	good = fstat(file, &status) == 0 && status.st_size > 20 && lseek(file, status.st_size - 20, SEEK_SET) >= 0 &&
		read(file, mark, 20) == 20;
	if (good)
		*size = status.st_size;
	close(file);
	return good;
}

/* whether another save has the same campaign: a new name for a save begins
   with a copy of it */
static int port_save_campaign_is_a_copy(const char *folder)
{
	char other[PORT_PATH_SIZE + 64];
	const char *own = strrchr(folder, '/') + 1;
	unsigned char mark[20], other_mark[20];
	long long size, other_size;
	struct dirent *entry;
	DIR *directory;
	int found = 0;
	if (!port_save_campaign_mark(folder, &size, mark))
		return 0;
	snprintf(other, sizeof(other), "%.*s", (int)(own - 1 - folder), folder);
	directory = opendir(other);
	while (directory && !found && (entry = readdir(directory)) != NULL)
	{
		if (!port_save_folder_named(entry->d_name) || strcmp(entry->d_name, own) == 0)
			continue;
		snprintf(other, sizeof(other), "%.*s%.8s", (int)(own - folder), folder, entry->d_name);
		found = port_save_campaign_mark(other, &other_size, other_mark) &&
			other_size == size && memcmp(mark, other_mark, 20) == 0;
	}
	if (directory)
		closedir(directory);
	return found;
}

/* Checks whether the save's folder holds player data, apart from its name and picture.
   A nonempty campaign outside a .port-new- file counts even on its own. Beside an empty or zero-filled main file,
   it counts unless another save has a campaign of the same size with the same last 20 bytes. */
int port_save_has_files(const char *folder)
{
	char path[PORT_PATH_SIZE + 256];
	struct stat status;
	struct dirent *entry;
	DIR *directory = opendir(folder);
	int found = 0, own = 0, campaign = 0;
	if (!directory)
		return 1;
	while (!found && (entry = readdir(directory)) != NULL)
	{
		const enum port_save_entry kind = port_save_entry_of(entry->d_name);
		if (kind == PORT_SAVE_ENTRY_NONE)
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		/* A first profile may still be waiting beside its empty file.
		   A campaign alone can be a copy made during a rename. */
		if (strstr(entry->d_name, PORT_SAVE_SIDE))
			found = kind == PORT_SAVE_ENTRY_OWN && port_save_file_whole(path);
		else if (stat(path, &status) != 0)
			found = 1;
		else if (!S_ISREG(status.st_mode))
			continue;
		else if (kind == PORT_SAVE_ENTRY_CAMPAIGN)
			campaign |= status.st_size > 0;
		else
		{
			own = 1;
			found = status.st_size > 0 && port_file_may_have_nonzero_bytes(path);
		}
	}
	closedir(directory);
	return found || (campaign && (!own || !port_save_campaign_is_a_copy(folder)));
}

/* Checks the save's main file for a valid signature or a file of zeros awaiting the final write of a rename. */
int port_save_state(const char *folder)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int state = 0;
	while (directory && state != 2 && (entry = readdir(directory)) != NULL)
	{
		char path[PORT_PATH_SIZE + 320];
		struct stat status;
		if (port_save_entry_of(entry->d_name) != PORT_SAVE_ENTRY_OWN || strstr(entry->d_name, PORT_SAVE_SIDE))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		if (port_save_file_whole(path))
			state = 2;
		else if (stat(path, &status) == 0 && S_ISREG(status.st_mode) && status.st_size > 0 &&
			!port_file_may_have_nonzero_bytes(path))
			state = 1;
	}
	if (directory)
		closedir(directory);
	return state;
}

/* Finds the save's own file by its signature, among whatever else lies in the folder. A new file of the game's that still
   waits for its last name counts as newer than the one that has it. */
int port_save_own_file(const char *folder, char *path, size_t size)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int found = 0;
	while (directory && found >= 0 && (entry = readdir(directory)) != NULL)
	{
		char one[PORT_PATH_SIZE + 320];
		struct stat status;
		int is_signed;
		if (port_save_entry_of(entry->d_name) != PORT_SAVE_ENTRY_OWN || strstr(entry->d_name, PORT_SAVE_SIDE))
			continue;
		snprintf(one, sizeof(one), "%s/%s", folder, entry->d_name);
		if (stat(one, &status) == 0 && !S_ISREG(status.st_mode))
			continue;
		is_signed = port_save_file_signed(one);
		if (is_signed < 0 || strstr(entry->d_name, PORT_SAVE_WHOLE))
			found = -1;
		else if (is_signed && !found && snprintf(path, size, "%s", one) < (int)size)
			found = 1;
	}
	if (directory)
		closedir(directory);
	return found;
}

/* Return 0 if this entry alone rules out cleanup. Keep the folder for
   hidden entries, nonregular files and entries we cannot inspect.
   port_save_has_files checks the main files separately. */
static int port_save_entry_is_bare(const char *folder, const char *name)
{
	char path[PORT_PATH_SIZE + 256];
	struct stat status;
	snprintf(path, sizeof(path), "%s/%s", folder, name);
	if (name[0] == '.' || lstat(path, &status) != 0 || !S_ISREG(status.st_mode))
		return 0;
	/* A scanner may prevent a signature check. Discard a main file's side
	   file only if we can establish that it is empty or all zeros. */
	return port_save_entry_of(name) != PORT_SAVE_ENTRY_OWN || !strstr(name, PORT_SAVE_SIDE) ||
		!port_file_may_have_nonzero_bytes(path);
}

/* a save with nothing in its files is left alone for this long. Another
   program with the same saves may be about to write them; and in a folder
   that a service keeps the same on two PCs a save comes file by file, its
   name perhaps long before the rest: taken away here, it would go from the
   other PC too */
#define PORT_SAVE_BARE_SECONDS (24 * 60 * 60)

/* Checks whether the folder is old enough to remove and holds nothing that needs to be kept. */
int port_save_is_bare(const char *folder)
{
	DIR *directory;
	struct dirent *entry;
	struct stat status;
	int bare = 1;
	if (lstat(folder, &status) != 0 || !S_ISDIR(status.st_mode) ||
		port_wall_time().tv_sec - status.st_mtim.tv_sec < PORT_SAVE_BARE_SECONDS)
		return 0;
	directory = opendir(folder);
	if (!directory)
		return 0;
	errno = 0;
	while (bare && (entry = readdir(directory)) != NULL)
	{
		if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0)
			bare = port_save_entry_is_bare(folder, entry->d_name);
		errno = 0;
	}
	if (errno)
		bare = 0; /* the list may have ended early */
	closedir(directory);
	return bare && !port_save_has_files(folder);
}

/* ---- a save that was being made ---- */

#define PORT_SAVES_MADE 16
static char port_save_made[PORT_SAVES_MADE][9];

void port_save_made_note(const char *folder_name)
{
	static unsigned int next_to_replace;
	int i;
	for (i = 0; i < PORT_SAVES_MADE && port_save_made[i][0]; i++)
		;
	strcpy(port_save_made[i < PORT_SAVES_MADE ? (unsigned int)i : next_to_replace++ % PORT_SAVES_MADE], folder_name);
}

void port_save_made_forget(const char *folder_name)
{
	int i;
	for (i = 0; i < PORT_SAVES_MADE; i++)
		if (strcmp(port_save_made[i], folder_name) == 0)
			port_save_made[i][0] = 0;
}

/* Returns how far the folder's last change is from now, in milliseconds.
   Its time may lie ahead of the PC's clock because a server has a clock
   of its own and the PC's may have been set back. */
int64_t port_save_change_apart(const struct stat *status)
{
	const struct timespec now = port_wall_time();
	const int64_t apart = ((int64_t)now.tv_sec - status->st_mtim.tv_sec) * 1000 +
		(now.tv_nsec - status->st_mtim.tv_nsec) / 1000000;
	return apart < 0 ? -apart : apart;
}

/* The game creates an empty or zero-filled file before writing the save.
   Hide an unfinished save once the folder's timestamp is at least 200 ms
   from the current time. Until then another program may still be writing it.
   Always allow folders this process remembers creating. Cleanup has a
   separate, much longer delay (PORT_SAVE_BARE_SECONDS). */
#define PORT_SAVE_MAKING_MS 200

static int port_save_half_made(const char *folder)
{
	const char *own = strrchr(folder, '/') + 1;
	struct stat status;
	int i;
	if (!port_save_folder_named(own))
		return 0;
	for (i = 0; i < PORT_SAVES_MADE; i++)
		if (strcmp(port_save_made[i], own) == 0)
			return 0;
	return stat(folder, &status) == 0 && port_save_change_apart(&status) >= PORT_SAVE_MAKING_MS &&
		!port_save_has_files(folder);
}

/* ---- the name ---- */

/* Reads the save's display name and says whether the save can be listed under it.
   It never invents a missing name because the game expects its own word for the kind
   of save in one of its languages, or it treats the save as unreadable and offers to delete it. */
int port_save_name(const char *folder, WCHAR *name, size_t count)
{
	char path[PORT_PATH_SIZE + 32];
	struct stat status;
	int file, e;
	ssize_t got;
	snprintf(path, sizeof(path), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
	{
		e = errno;
		/* (Windows opens no folder, with the word it has for a held file) */
		if (e == ENOENT || e == ENOTDIR || (stat(path, &status) == 0 && S_ISDIR(status.st_mode)))
			return 0;
		errno = e;
		return -1;
	}
	got = read(file, name, (count - 1) * sizeof(WCHAR));
	e = errno;
	close(file);
	name[got > 0 ? (size_t)got / sizeof(WCHAR) : 0] = 0;
	if (got < 0 && e != EISDIR)
	{
		errno = e;
		return -1;
	}
	return *name != 0 && !port_save_half_made(folder);
}
