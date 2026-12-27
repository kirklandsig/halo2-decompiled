/* port/runtime/save_folders.c: the console's calls that make, find and delete
   a saved game, and what the game's start does about the saves. The files
   beside this one are named in save_folders.h.

   Values the game's code shows:
   - XCreateSaveGame: ERROR_SUCCESS (0) on success, anything else a failure
     (saved_game_file_allocate_disk_slot, saved_game_find_free_name); the game passes
     CREATE_NEW (1) for a new save and OPEN_EXISTING (3) for an old one. The
     directory it returns, and szSaveGameDirectory, get file names appended
     with no separator (saved_game_compose_file_path, file_copy_open), so they end in a
     backslash; the game keeps at most 19 characters of them
     (saved_game_storage_list_files). */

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
#include "host_player.h"
#include "monotonic.h"
#include "save_folders.h"

/* ---- one call at a time ---- */

/* two threads that make a save of one name at once would each find none and
   make one. The same goes for two copies of the game on one drive folder, so
   the call uses the program's drive lock or takes a lock of its own:
   on Linux the folder itself (drives.c), on Windows by a file in it
   that goes with the lock (host_windows_files.c). The system lets the lock of
   a program that ended go. A lock that another program keeps longer than a
   save call takes (it was stopped in the middle) is waited for this long, and
   then the call goes on without it, as it does on a drive that cannot be
   locked */
#define PORT_SAVE_PATIENCE_MS 2000

pthread_mutex_t port_save_lock = PTHREAD_MUTEX_INITIALIZER;
static intptr_t port_save_folder; /* the folder's lock, -1 for none; under the mutex */

/* Finds the host folder of a save root and checks that it exists. */
int port_save_root(const char *root, char *host_root, size_t size)
{
	struct stat status;
	if (!root || !*root)
	{
		port_set_error(ERROR_PATH_NOT_FOUND);
		return -1;
	}
	if (port_host_path(root, host_root, size) != 0)
		return -1;
	if (stat(host_root, &status) != 0 || !S_ISDIR(status.st_mode))
	{
		port_set_error(ERROR_PATH_NOT_FOUND);
		return -1;
	}
	return 0;
}

/* Takes the save mutex and tries to lock the root's folder for a save call.
   A missing folder needs no lock as the call itself reports its absence. */
void port_save_begin(const char *root)
{
	char host_root[PORT_PATH_SIZE];
	int64_t until;
	pthread_mutex_lock(&port_save_lock);
	port_save_folder = -1;
	if (port_save_root(root, host_root, sizeof(host_root)) != 0)
		return;
	until = port_monotonic_ms() + PORT_SAVE_PATIENCE_MS;
	while (port_host_folder_lock(host_root, &port_save_folder) == 0 && port_monotonic_ms() < until)
		port_writing_pause(1);
	port_save_put_right(host_root, port_save_folder != -1);
}

void port_save_end(void)
{
	if (port_save_folder != -1)
		port_host_folder_unlock(port_save_folder);
	pthread_mutex_unlock(&port_save_lock);
}

/* ---- a save by its name ---- */

/* Whether the game can list a save in a folder of this name under ROOT. It asks for no other. */
static int port_save_is_listed(const char *root, const char *folder_name)
{
	char directory[PORT_SAVE_DIRECTORY_KEPT + 1];
	return folder_name[0] != '.' && port_save_directory(root, folder_name, directory, sizeof(directory)) == 0;
}

/* Find a save by display name. On a match, put its folder name in
   folder_name and return 1, even if another name could not be read.
   Return 0 if no name matches. Return -1 with errno set if the root
   cannot be opened or if there is no match and a save folder's name
   file could not be read. Returning 0 in that case could let the game
   make a second save with the same name.

   A copied or unfinished save can leave two folders with the same display
   name. Choose the first by folder name, regardless of the host's order.
   The next start of the game tries to rename the second save (save_names.c). */
static int port_save_find(const char *root, const char *host_root, const WCHAR *name, char *folder_name, size_t size)
{
	DIR *directory = opendir(host_root);
	struct dirent *entry;
	int found = 0, unread = 0;
	if (!directory)
		return -1;
	while ((entry = readdir(directory)) != NULL)
	{
		char folder[PORT_PATH_SIZE + 256];
		WCHAR stored[PORT_SAVE_NAME_LENGTH];
		int named;
		if (!port_save_is_listed(root, entry->d_name) || strlen(entry->d_name) >= size ||
			(found && strcmp(entry->d_name, folder_name) >= 0))
			continue;
		snprintf(folder, sizeof(folder), "%s/%s", host_root, entry->d_name);
		named = port_save_name(folder, stored, PORT_SAVE_NAME_LENGTH);
		if (named > 0 && port_save_same_name(stored, name))
		{
			strcpy(folder_name, entry->d_name);
			found = 1;
		}
		else if (named < 0 && port_save_folder_named(entry->d_name))
			unread = errno;
	}
	closedir(directory);
	if (found || !unread)
		return found;
	errno = unread;
	return -1;
}

/* Whether another save has the name of the one in the folder FOLDER_NAME, or may have it: its own cannot be read now. */
static int port_save_has_twin(const char *root, const char *host_root, const WCHAR *name, const char *folder_name)
{
	DIR *directory = opendir(host_root);
	struct dirent *entry;
	int found = 0, fault;
	if (!directory)
		return 1;
	while (errno = 0, !found && (entry = readdir(directory)) != NULL)
	{
		char folder[PORT_PATH_SIZE + 256], path[PORT_PATH_SIZE + 288];
		WCHAR stored[PORT_SAVE_NAME_LENGTH];
		struct stat status;
		int named;
		if (!port_save_is_listed(root, entry->d_name) || strcmp(entry->d_name, folder_name) == 0)
			continue;
		snprintf(folder, sizeof(folder), "%s/%s", host_root, entry->d_name);
		snprintf(path, sizeof(path), "%s/%s", folder, PORT_SAVE_NAME_FILE);
		named = port_save_name(folder, stored, PORT_SAVE_NAME_LENGTH);
		found = named > 0 ? port_save_same_name(stored, name) :
			named < 0 && (port_save_folder_named(entry->d_name) || stat(path, &status) == 0);
	}
	fault = errno;
	closedir(directory);
	return found || fault;
}

/* Builds the save's console path from the root and folder name, with a trailing backslash. */
int port_save_directory(const char *root, const char *folder_name, char *path, size_t size)
{
	size_t length = strlen(root);
	int n = snprintf(path, size, "%s%s%s\\", root, (length && root[length - 1] != '\\') ? "\\" : "", folder_name);
	return n < 0 || (size_t)n >= size ? -1 : 0;
}

/* ---- a new save ---- */

/* a new save's folder, the first free number, with its name in it */
static DWORD port_save_make(const char *host_root, const WCHAR *name, char *folder_name, size_t folder_name_size)
{
	char folder[PORT_PATH_SIZE + 64];
	unsigned int number;
	for (number = 1; number != 0; number++)
	{
		snprintf(folder_name, folder_name_size, "%08X", number);
		snprintf(folder, sizeof(folder), "%s/%s", host_root, folder_name);
		if (mkdir(folder, 0777) == 0)
			break;
		if (errno != EEXIST)
			return port_error_from_errno(errno, 1);
	}
	port_save_made_note(folder_name);
	if (port_save_file_make(folder, PORT_SAVE_NAME_FILE, name, port_save_name_length(name) * sizeof(WCHAR)) != 0)
	{
		/* a save without its name is none: nothing of it stays */
		const int fault = errno;
		rmdir(folder);
		port_save_made_forget(folder_name);
		errno = fault;
		return port_error_from_errno(fault, 1);
	}
	/* (the file is on the disk; not every file system takes the folder's own
	   name along) */
	port_save_folder_flush(folder);
	port_save_folder_flush(host_root);
	port_save_pair_begin(folder);
	return ERROR_SUCCESS;
}

static DWORD port_save_create(const char *root, const WCHAR *name, DWORD creation_disposition, char *path, UINT path_size)
{
	char host_root[PORT_PATH_SIZE];
	char folder_name[64];
	int exists;
	if (!name || !*name || port_save_name_length(name) >= PORT_SAVE_NAME_LENGTH)
		return PORT_ERROR_INVALID_PARAMETER;
	if (port_save_root(root, host_root, sizeof(host_root)) != 0)
		return ERROR_PATH_NOT_FOUND;
	exists = port_save_find(root, host_root, name, folder_name, sizeof(folder_name));
	if (exists < 0)
		return port_error_from_errno(errno, 1);
	switch (creation_disposition)
	{
	case CREATE_NEW:
		if (exists)
			return PORT_ERROR_ALREADY_EXISTS;
		break;
	case OPEN_EXISTING:
		if (!exists)
			return ERROR_FILE_NOT_FOUND;
		break;
	case OPEN_ALWAYS:
	case CREATE_ALWAYS:
		break;
	default:
		return PORT_ERROR_INVALID_PARAMETER;
	}
	if (!exists)
	{
		DWORD result;
		/* what can be refused is refused before anything is made */
		if (path && port_save_directory(root, "00000000", path, path_size) != 0)
			return PORT_ERROR_INVALID_PARAMETER;
		result = port_save_make(host_root, name, folder_name, sizeof(folder_name));
		if (result != ERROR_SUCCESS)
			return result;
	}
	else if (port_save_folder_named(folder_name))
	{
		char folder[PORT_PATH_SIZE + 64];
		snprintf(folder, sizeof(folder), "%s/%s", host_root, folder_name);
		port_save_settle(folder);
	}
	if (path && port_save_directory(root, folder_name, path, path_size) != 0)
		return PORT_ERROR_INVALID_PARAMETER;
	return ERROR_SUCCESS;
}

/* The new save that this thread could not make a moment ago: its name, or an empty one. */
static __thread WCHAR port_save_not_made[PORT_SAVE_NAME_LENGTH];

void port_save_not_made_forget(void)
{
	port_save_not_made[0] = 0;
}

PORT_EXPORT(XCreateSaveGame, "_XCreateSaveGame@24");
DWORD WINAPI port_XCreateSaveGame(const char *root, const WCHAR *name, DWORD creation_disposition, DWORD flags,
	char *path, UINT path_size)
{
	DWORD result;
	(void)flags; /* the game passes 0 */
	port_writing_begin(1);
	port_save_begin(root);
	errno = 0;
	result = port_save_create(root, name, creation_disposition, path, path_size);
	if (result != ERROR_SUCCESS && result != PORT_ERROR_ALREADY_EXISTS && result != ERROR_FILE_NOT_FOUND && errno)
		port_drive_fault(port_path_drive(root), errno, PORT_DRIVE_WRITE); /* the game gives no reason, or a wrong one */
	port_save_end();
	port_writing_end(1); /* its files come next */
	port_save_not_made_forget();
	if (result != ERROR_SUCCESS && creation_disposition == CREATE_NEW && name && port_save_name_length(name) < PORT_SAVE_NAME_LENGTH)
		memcpy(port_save_not_made, name, (port_save_name_length(name) + 1) * sizeof(WCHAR));
	return result;
}

/* Whether a delete of the save in FOLDER_NAME, which has this name, may go on. The game names no folder, so two cases
   would cost the player another save than the one it means. It deletes a new save that it could not make, right after that
   (saved_game_file_copy_finish): the one that has the name is an older one. And of two saves of one name it may mean
   either. The player reads in the log why the save is still there. */
static int port_save_delete_is_sure(const char *root, const char *host_root, const WCHAR *name, const char *folder_name,
	int not_made)
{
	if (!not_made && !port_save_has_twin(root, host_root, name, folder_name))
		return 1;
	port_host_player_note("port runtime: saves: ", not_made ? "the game could not give a save its new name and asked to delete "
		"what has that name. That is another save, so it stays, and the change is not saved. The next start of the game puts "
		"the names right." : "the game asked to delete a save by its name, and another save has the same one, or one that "
		"cannot be read now. So both stay. The next start of the game gives the second a number behind its name.");
	return 0;
}

PORT_EXPORT(XDeleteSaveGame, "_XDeleteSaveGame@8");
void WINAPI port_XDeleteSaveGame(const char *root, const WCHAR *name)
{
	char host_root[PORT_PATH_SIZE], folder_name[64], folder[PORT_PATH_SIZE + 64];
	const int not_made = name && *name && port_save_same_name(name, port_save_not_made);
	int found, fault = 0;
	port_save_not_made_forget();
	if (!name || port_save_root(root, host_root, sizeof(host_root)) != 0)
		return;
	port_writing_begin(1);
	port_save_begin(root);
	found = port_save_find(root, host_root, name, folder_name, sizeof(folder_name));
	if (found > 0 && port_save_delete_is_sure(root, host_root, name, folder_name, not_made))
	{
		snprintf(folder, sizeof(folder), "%s/%s", host_root, folder_name);
		fault = port_save_put_away(folder);
	}
	else if (found < 0)
		fault = errno;
	if (fault)
		port_drive_fault(port_path_drive(root), fault, PORT_DRIVE_WRITE); /* the game does not ask, and the save comes back */
	port_save_end();
	port_writing_end(1);
}

/* ---- all saves of a root ---- */

/* At startup, sets aside room for a campaign when possible, removes bare save folders after a day and gives each save a
   name of its own.
   An interrupted save can leave a named folder that the game never lists, so the player cannot delete it.
   Only folders named with eight uppercase hex digits and without player data qualify (port_save_is_bare). */
void port_saves_start(void)
{
	char host_root[PORT_PATH_SIZE];
	DIR *directory;
	struct dirent *entry;
	port_save_begin("u:\\");
	if (port_save_folder != -1 && port_save_root("u:\\", host_root, sizeof(host_root)) == 0 &&
		(directory = opendir(host_root)) != NULL)
	{
		port_save_room_keep(host_root);
		while ((entry = readdir(directory)) != NULL)
		{
			char folder[PORT_PATH_SIZE + 64];
			if (!port_save_folder_named(entry->d_name))
				continue;
			snprintf(folder, sizeof(folder), "%s/%.8s", host_root, entry->d_name);
			if (port_save_is_bare(folder))
				port_save_remove(folder, PORT_SAVE_NAME_FILE);
		}
		closedir(directory);
		port_save_search_start(host_root);
	}
	port_save_end();
}

unsigned long port_saves_count(const char *folder, uint64_t *bytes)
{
	DIR *directory = opendir(folder), *save;
	struct dirent *entry, *file;
	unsigned long count = 0;
	*bytes = 0;
	while (directory && (entry = readdir(directory)) != NULL)
	{
		char path[PORT_PATH_SIZE + 64], file_path[PORT_PATH_SIZE + 64 + 256];
		struct stat status;
		if (!port_save_folder_named(entry->d_name))
			continue;
		snprintf(path, sizeof(path), "%s/%.8s", folder, entry->d_name);
		if ((save = opendir(path)) == NULL)
			continue;
		count++;
		while ((file = readdir(save)) != NULL)
		{
			snprintf(file_path, sizeof(file_path), "%s/%s", path, file->d_name);
			if (stat(file_path, &status) == 0 && S_ISREG(status.st_mode))
				*bytes += (uint64_t)status.st_size;
		}
		closedir(save);
	}
	if (directory)
		closedir(directory);
	return count;
}
