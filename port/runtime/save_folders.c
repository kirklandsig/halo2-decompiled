/* This file creates, opens and deletes saves by display name. It also
   prepares the saves at startup and counts their folders and bytes.
   Start with port_XCreateSaveGame and port_XDeleteSaveGame for the game's
   calls, or port_saves_start for startup. port_save_find looks up one name.
   save_search.c lists saves. save_folders.h lists the related files.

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
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <sys/syscall.h>
#endif
#endif

#include "runtime.h"
#include "host_player.h"
#include "monotonic.h"
#include "save_folders.h"
#include "lost_files.h"

/* ---- one call at a time ---- */

/* A mutex and a lock on the root's folder let one call at a time make, find or
   delete a save. Without the mutex two threads that make a save of one name at
   once would each find none and make one. The folder's lock does the same for
   two copies of the game on one drive folder. The call uses the program's drive
   lock or takes a lock of its own: on Linux the folder itself (drives.c), on
   Windows a file in it that goes with the lock (host_windows_folders.c). The
   system releases the lock of a program that ended.

   PORT_SAVE_PATIENCE_MS is how long a call waits for a lock that another
   program holds. A program that was stopped in the middle can keep it longer
   than a save call takes. Then the call goes on without the lock, as it does on
   a drive that cannot be locked. */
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

/* Waits for the disk if it was lost in the middle of a call for a save, and returns whether to make the call once more.
   If the folder of all saves is gone, no answer of the call counts: it finds saves without names and files then, and
   takes them for deleted. The folder may still seem to be there, so port_name_again asks the disk itself where a save
   was not found. */
int port_save_again(const char *root, int fault, int *tries)
{
	char host_root[PORT_PATH_SIZE];
	struct stat status;
	if (port_host_path(root, host_root, sizeof(host_root)) == 0 && stat(host_root, &status) != 0)
		fault = errno;
	return fault && port_name_again(port_path_drive(root), fault, tries);
}

/* ---- a save by its name ---- */

int port_save_is_listed(const char *root, const char *folder_name, char directory[PORT_SAVE_DIRECTORY_KEPT + 1])
{
	return folder_name[0] != '.' && port_save_directory(root, folder_name, directory, PORT_SAVE_DIRECTORY_KEPT + 1) == 0;
}

/* Finds a save by its display name: 1 with its folder in FOLDER_NAME, even if another name cannot be read; 0 where none has
   it; or -1 with errno set where that cannot be told now, since the root or the name of the save in FOLDER_NAME (empty for
   the root) cannot be read. With 0 in that case the game could make a second save of one name.
   SKIP: a folder to pass over, or NULL.

   A copied or unfinished save can leave two folders with the same display
   name. port_save_comes_first says which of them is meant, regardless of the
   host's order. Startup tries to rename the other one if it reads every
   name. A later search tries only for a new save and only if both
   startup and that search read every name (save_names.c). */
static int port_save_find(const char *root, const char *host_root, const WCHAR *name, const char *skip, char *folder_name,
	size_t size)
{
	char *const names = port_folder_names(host_root), unread[PORT_SAVE_DIRECTORY_KEPT + 1];
	const char *entry;
	int found = 0, fault = 0;
	folder_name[0] = 0;
	if (!names)
		return -1;
	for (entry = names; *entry; entry = port_next_name(entry))
	{
		char folder[PORT_PATH_SIZE + 256], directory[PORT_SAVE_DIRECTORY_KEPT + 1];
		WCHAR stored[PORT_SAVE_NAME_LENGTH];
		int named;
		if (!port_save_is_listed(root, entry, directory) || (skip && strcmp(entry, skip) == 0) ||
			(found && !port_save_comes_first(entry, folder_name)))
			continue;
		snprintf(folder, sizeof(folder), "%s/%s", host_root, entry);
		named = port_save_name(folder, stored, PORT_SAVE_NAME_LENGTH);
		if (named > 0 && port_save_same_name(stored, name))
		{
			snprintf(folder_name, size, "%s", entry);
			found = 1;
		}
		else if (named < 0)
		{
			fault = errno;
			snprintf(unread, sizeof(unread), "%s", entry);
		}
	}
	free(names);
	if (found || !fault)
		return found;
	snprintf(folder_name, size, "%s", unread);
	errno = fault;
	return -1;
}

/* Builds the save's console path from the root and folder name, with a trailing backslash. */
int port_save_directory(const char *root, const char *folder_name, char *path, size_t size)
{
	size_t length = strlen(root);
	int n = snprintf(path, size, "%s%s%s\\", root, (length && root[length - 1] != '\\') ? "\\" : "", folder_name);
	return n < 0 || (size_t)n >= size ? -1 : 0;
}

/* ---- a new save ---- */

/* Move a copy only if the destination is free. Another program can
   claim even an empty folder between the lookup and the move. */
#ifdef _WIN32
static int port_save_move_copy(const char *from, const char *to)
{
	return port_host_move_folder(from, to);
}
#elif defined(__APPLE__)
static int port_save_move_copy(const char *from, const char *to)
{
	return renamex_np(from, to, RENAME_EXCL);
}
#elif defined(__ANDROID__)
static int port_save_move_copy(const char *from, const char *to)
{
	enum { no_replace = 1 }; /* RENAME_NOREPLACE */
	return (int)syscall(SYS_renameat2, AT_FDCWD, from, AT_FDCWD, to, no_replace);
}
#else
static int port_save_move_copy(const char *from, const char *to)
{
	return renameat2(AT_FDCWD, from, AT_FDCWD, to, RENAME_NOREPLACE);
}
#endif

/* Make a new folder or move COPY to the first free number that no old save waits for. Neither
   operation may replace a name claimed by another program in the meantime. */
static int port_save_take_number(const char *host_root, const char *copy, char *folder_name, size_t size,
	char folder[PORT_PATH_SIZE + 64])
{
	char *const saves = port_folder_names(host_root);
	unsigned int number;
	int made = -1, fault = saves ? EEXIST : errno;
	for (number = 1; saves && made != 0 && fault == EEXIST && number != 0; number++)
	{
		struct stat status;
		int waited;
		snprintf(folder_name, size, "%08X", number);
		if (port_save_known(folder_name)) /* The game may still write to a save that disappeared. */
			continue;
		snprintf(folder, PORT_PATH_SIZE + 64, "%s/%s", host_root, folder_name);
		if (lstat(folder, &status) == 0 || (waited = port_save_is_waited_for(host_root, saves, folder_name)) > 0)
			continue;
		if (!waited)
			made = copy ? port_save_move_copy(copy, folder) : mkdir(folder, 0777);
		fault = errno;
	}
	free(saves);
	errno = fault;
	return made;
}

/* Move a newly found copy with a signed main file under the root lock.
   Keep any path the game already knows, since it can still write there. */
int port_save_number_copy(const char *root, const char *host_root, XGAME_FIND_DATA *save)
{
	char number[9], copy[PORT_PATH_SIZE + 64], folder[PORT_PATH_SIZE + 64];
	const char *name = save->wfd.cFileName;
	struct stat status;
	if (port_save_folder == -1 || port_save_known(name))
		return 0;
	snprintf(copy, sizeof(copy), "%s/%s", host_root, name);
	if (lstat(copy, &status) != 0 || !S_ISDIR(status.st_mode) || port_save_state(copy) != PORT_SAVE_MAIN_SIGNED ||
		port_save_take_number(host_root, copy, number, sizeof(number), folder) != 0)
		return 0;
	port_save_folder_flush(host_root);
	strcpy(save->wfd.cFileName, number);
	port_save_directory(root, number, save->szSaveGameDirectory, sizeof(save->szSaveGameDirectory));
	return 1;
}

/* Makes the folder of a new save, named by the first free number, and writes the display name into it. The folder's name goes
   to FOLDER_NAME. If the display name cannot be written and the folder cannot be removed either, UNFINISHED gets the folder's
   path. Returns ERROR_SUCCESS or the error for the game. */
static DWORD port_save_make(const char *host_root, const WCHAR *name, char *folder_name, size_t folder_name_size,
	char unfinished[PORT_PATH_SIZE + 64])
{
	char folder[PORT_PATH_SIZE + 64];
	if (port_save_take_number(host_root, NULL, folder_name, folder_name_size, folder) != 0)
		return port_error_from_errno(errno, 1);
	port_save_known_note(folder_name);
	if (port_save_file_make(folder, PORT_SAVE_NAME_FILE, name, port_save_name_length(name) * sizeof(WCHAR)) != 0)
	{
		/* Remove the folder because a save needs its display name.
		   If removal fails, keep the path for the next attempt. */
		const int fault = errno;
		if (rmdir(folder) != 0)
			snprintf(unfinished, sizeof(folder), "%s", folder);
		port_save_known_forget(folder_name);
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

/* Opens or makes the save with this display name, as CREATION_DISPOSITION asks. Puts the console's path of its folder in PATH,
   unless that is NULL. UNFINISHED is empty, or the folder that the try before this one had to leave behind: it goes first,
   since it may have the name already. Returns ERROR_SUCCESS or the error for the game. */
static DWORD port_save_create(const char *root, const WCHAR *name, DWORD creation_disposition, char *path, UINT path_size,
	char unfinished[PORT_PATH_SIZE + 64])
{
	char host_root[PORT_PATH_SIZE];
	char folder_name[64];
	int exists;
	if (!name || !*name || port_save_name_length(name) >= PORT_SAVE_NAME_LENGTH)
		return PORT_ERROR_INVALID_PARAMETER;
	if (port_save_root(root, host_root, sizeof(host_root)) != 0)
		return ERROR_PATH_NOT_FOUND;
	if (*unfinished && !port_save_has_files(unfinished)) /* (another disk can have a save there) */
		port_save_delete(unfinished);
	*unfinished = 0;
	exists = port_save_find(root, host_root, name, NULL, folder_name, sizeof(folder_name));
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
		{
			errno = ENOENT;
			return ERROR_FILE_NOT_FOUND;
		}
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
		result = port_save_make(host_root, name, folder_name, sizeof(folder_name), unfinished);
		if (result != ERROR_SUCCESS)
			return result;
	}
	else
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
	char unfinished[PORT_PATH_SIZE + 64] = "";
	int fault, tries = 0;
	(void)flags; /* the game passes 0 */
	do
	{
		port_name_waits(port_path_drive(root));
		port_writing_begin(1);
		port_save_begin(root);
		errno = 0;
		result = port_save_create(root, name, creation_disposition, path, path_size, unfinished);
		fault = result == ERROR_SUCCESS || result == PORT_ERROR_ALREADY_EXISTS ? 0 : errno;
		port_save_end();
		port_writing_end(1); /* its files come next */
	}
	while (result != ERROR_SUCCESS && port_save_again(root, fault, &tries));
	if (fault)
		port_drive_fault(port_path_drive(root), fault, PORT_DRIVE_WRITE); /* the game gives no reason, or a wrong one */
	port_save_not_made_forget();
	if (result != ERROR_SUCCESS && creation_disposition == CREATE_NEW && name && port_save_name_length(name) < PORT_SAVE_NAME_LENGTH)
		memcpy(port_save_not_made, name, (port_save_name_length(name) + 1) * sizeof(WCHAR));
	return result;
}

/* Whether the game means the save in FOLDER_NAME, which has this name, with its delete. The game names no folder, so two cases
   would cost the player another save than the one it means. It deletes a new save that it could not make, right after that
   (saved_game_file_copy_finish): the one that has the name is an older one. And of two saves of one name it may mean
   either. The player reads in the log why the save is still there. */
static int port_save_is_the_one_meant(const char *root, const char *host_root, const WCHAR *name, const char *folder_name,
	int not_made, int *fault)
{
	char other[64], line[512];
	const int twin = not_made ? 0 : port_save_find(root, host_root, name, folder_name, other, sizeof(other));
	if (!not_made && !twin)
		return 1;
	if (twin < 0 && port_drive_lost(port_path_drive(root), errno))
	{
		*fault = errno; /* Ask for the names again after the disk returns. */
		return 0;
	}
	if (twin < 0)
		snprintf(line, sizeof(line), "the game asked to delete a save by its name, and the name of the save in the folder %s "
			"cannot be read now. It could be the same one, so nothing is deleted. Try it again when no other program uses that "
			"folder.", *other ? other : "of all saves");
	else
		snprintf(line, sizeof(line), "%s", not_made ? "the game could not give a save its new name and asked to delete what has "
			"that name. That is another save, so it stays, and the change is not saved. The next start of the game puts the "
			"names right." : "the game asked to delete a save by its name, and another save has the same one. So both stay. The "
			"game will try to add a number to the second save's name at the next start.");
	port_host_player_note("port runtime: saves: ", line);
	return 0;
}

PORT_EXPORT(XDeleteSaveGame, "_XDeleteSaveGame@8");
void WINAPI port_XDeleteSaveGame(const char *root, const WCHAR *name)
{
	char host_root[PORT_PATH_SIZE], folder_name[64], folder[PORT_PATH_SIZE + 64];
	const int not_made = name && *name && port_save_same_name(name, port_save_not_made);
	int found, fault, tries = 0;
	port_save_not_made_forget();
	if (!root || !*root || !name)
		return;
	do
	{
		fault = 0;
		port_name_waits(port_path_drive(root));
		errno = 0;
		if (port_save_root(root, host_root, sizeof(host_root)) != 0)
		{
			fault = errno;
			if (!fault)
				return;
			continue;
		}
		port_writing_begin(1);
		port_save_begin(root);
		found = port_save_find(root, host_root, name, NULL, folder_name, sizeof(folder_name));
		if (found > 0 && port_save_is_the_one_meant(root, host_root, name, folder_name, not_made, &fault))
		{
			snprintf(folder, sizeof(folder), "%s/%s", host_root, folder_name);
			fault = port_save_put_away(folder);
		}
		else if (found < 0)
			fault = errno;
		port_save_end();
		port_writing_end(1);
	}
	/* A failed lookup of the root or a lost drive can give ENOENT.
	   Retry even if the drive is already back at the next check.
	   Keep the actual error for the player. With no error, a name that is not found passes for one that is gone. */
	while (port_save_again(root, fault == ENOENT ? EIO : fault ? fault : ENOENT, &tries));
	if (fault)
		port_drive_fault(port_path_drive(root), fault, PORT_DRIVE_WRITE); /* the game does not ask, and the save comes back */
}

/* ---- all saves of a root ---- */

/* At startup, sets aside room for a campaign when possible, removes bare save folders after a day and gives each save a
   name of its own.
   An interrupted save can leave a named folder that the game never lists, so the player cannot delete it.
   Only folders named with eight uppercase hex digits and without player data qualify (port_save_is_bare).
   Does none of this if the root's folder cannot be locked. */
static void port_saves_prepare(void)
{
	char host_root[PORT_PATH_SIZE], *names;
	const char *name;
	port_save_begin("u:\\");
	if (port_save_folder != -1 && port_save_root("u:\\", host_root, sizeof(host_root)) == 0)
	{
		port_save_room_keep(host_root);
		names = port_folder_names(host_root);
		for (name = names; names && *name; name = port_next_name(name))
		{
			char folder[PORT_PATH_SIZE + 64];
			if (!port_save_folder_named(name))
				continue;
			snprintf(folder, sizeof(folder), "%s/%.8s", host_root, name);
			if (port_save_is_bare(folder))
				port_save_delete(folder);
		}
		free(names);
		port_save_search_start(host_root);
	}
	port_save_end();
}

/* If the disk went away as the game started, even a successful scan
   may have missed every marker. Wait outside the save lock. */
void port_saves_start(void)
{
	int tries = 0;
	port_saves_prepare();
	while (port_name_again('u', ENOENT, &tries))
	{
		pthread_mutex_lock(&port_save_lock);
		port_save_scan_again();
		pthread_mutex_unlock(&port_save_lock);
		port_saves_prepare();
	}
}

long port_saves_count(const char *folder, uint64_t *bytes)
{
	char *const names = port_folder_names(folder);
	const char *name, *file;
	long count = 0;
	*bytes = 0;
	if (!names)
		return port_is_there(-1);
	for (name = names; *name; name = port_next_name(name))
	{
		char path[PORT_PATH_SIZE + 64], file_path[PORT_PATH_SIZE + 64 + 256], *files;
		struct stat status;
		if (!port_save_folder_named(name))
			continue;
		snprintf(path, sizeof(path), "%s/%.8s", folder, name);
		files = port_folder_names(path);
		if (!files)
			continue;
		count++;
		for (file = files; *file; file = port_next_name(file))
		{
			snprintf(file_path, sizeof(file_path), "%s/%s", path, file);
			if (stat(file_path, &status) == 0 && S_ISREG(status.st_mode))
				*bytes += (uint64_t)status.st_size;
		}
		free(files);
	}
	free(names);
	return count;
}
