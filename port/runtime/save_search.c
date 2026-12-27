/* port/runtime/save_search.c: the game's search for saved games.

   The first call collects all results and sorts them by folder name, byte
   by byte. The game lists profiles in search order (saved_game_compare_file_indices),
   so relying on the host's directory order would change the menu across systems.

   New saves get the lowest free folder number (save_folders.c). A new save
   can therefore take a deleted save's place in the list. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "save_folders.h"

struct port_save_search
{
	XGAME_FIND_DATA *saves;
	size_t count, next;
};

/* Maximum root size including the terminating zero. "u:\" takes four bytes. */
#define PORT_SAVE_ROOT_SIZE 16

static void port_save_search_close(void *object)
{
	struct port_save_search *search = (struct port_save_search *)object;
	free(search->saves);
	free(search);
}

/* the game keeps this many characters of a save's directory
   (k_saved_game_directory_capacity) and finds no file by a part of a longer one. A
   copy that a file manager made beside its original is a save for the game
   where that fits ("00000001 - Copy"), and else none ("00000001 - Kopie") */
#define PORT_SAVE_DIRECTORY_KEPT 19

/* the folder search's current entry as a save of the root: its display
   name and console directory filled in; 0 when the entry is not a save */
static int port_save_fill(void *find, const char *root, XGAME_FIND_DATA *data)
{
	char folder[PORT_PATH_SIZE + 256];
	const char *name = data->wfd.cFileName;
	if (name[0] == '.' || !(data->wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
		return 0;
	snprintf(folder, sizeof(folder), "%s/%s", port_find_folder(find), name);
	/* Check the name before recovery. Moving a file into place updates the
	   folder's timestamp and could make an abandoned save look active. */
	if (port_save_name(folder, data->szSaveGameName, PORT_SAVE_NAME_LENGTH) <= 0)
		return 0;
	if (port_save_folder_named(name))
		port_save_settle(folder); /* before the game looks which of its files are there */
	return port_save_directory(root, name, data->szSaveGameDirectory, PORT_SAVE_DIRECTORY_KEPT + 1) == 0;
}

static int port_save_order(const void *a, const void *b)
{
	return strcmp(((const XGAME_FIND_DATA *)a)->wfd.cFileName, ((const XGAME_FIND_DATA *)b)->wfd.cFileName);
}

/* Collects the saves matching pattern under root and sorts them by folder name.
   Returns 1 for a nonempty list, 0 for no results or a failed search open, and -1 if the array cannot grow.
   Reports a failed open here because the game shows an unreadable folder as one with no saves. */
static int port_save_list(struct port_save_search *search, const char *root, const char *pattern)
{
	XGAME_FIND_DATA entry;
	size_t room = 0;
	void *find;
	memset(&entry, 0, sizeof(entry));
	errno = 0;
	find = port_find_open(pattern, &entry.wfd);
	if (!find)
	{
		port_drive_fault(port_path_drive(root), errno, PORT_DRIVE_READ);
		return 0;
	}
	do
	{
		if (!port_save_fill(find, root, &entry))
			continue;
		if (search->count == room)
		{
			size_t more = room ? room * 2 : 16;
			XGAME_FIND_DATA *grown = (XGAME_FIND_DATA *)realloc(search->saves, more * sizeof(*grown));
			if (!grown)
			{
				port_find_free(find);
				return -1;
			}
			search->saves = grown;
			room = more;
		}
		search->saves[search->count++] = entry;
		memset(&entry, 0, sizeof(entry));
	} while (port_find_continue(find, &entry.wfd));
	port_find_free(find);
	if (search->count > 1)
		qsort(search->saves, search->count, sizeof(*search->saves), port_save_order);
	return search->count > 0;
}

/* Has the names of all saves looked at, at the game's start (save_names.c). host_root is the folder of u: on the PC. */
void port_save_search_start(const char *host_root)
{
	struct port_save_search search = {NULL, 0, 0};
	if (port_save_list(&search, "u:\\", "u:\\*") > 0)
		port_save_names_start(search.saves, search.count, host_root);
	free(search.saves);
}

/* Puts the first save in data and returns a handle for finding the rest.
   Returns INVALID_HANDLE_VALUE if the search fails or the root holds no
   saves. In the latter case saved_game_storage_count_directories counts zero. */
PORT_EXPORT(XFindFirstSaveGame, "_XFindFirstSaveGame@8");
HANDLE WINAPI port_XFindFirstSaveGame(const char *root, XGAME_FIND_DATA *data)
{
	char host_root[PORT_PATH_SIZE];
	char pattern[32];
	HANDLE handle;
	struct port_save_search *search;
	int listed;
	if (port_save_root(root, host_root, sizeof(host_root)) != 0)
		return INVALID_HANDLE_VALUE;
	search = (struct port_save_search *)calloc(1, sizeof(*search));
	if (!search || strlen(root) + 1 > PORT_SAVE_ROOT_SIZE)
	{
		free(search);
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	snprintf(pattern, sizeof(pattern), "%s%s*", root, root[strlen(root) - 1] == '\\' ? "" : "\\");
	memset(data, 0, sizeof(*data));
	port_save_begin(root);
	listed = port_save_list(search, root, pattern);
	port_save_end();
	if (listed <= 0)
	{
		port_save_search_close(search);
		port_set_error(listed < 0 ? PORT_ERROR_NOT_ENOUGH_MEMORY : ERROR_FILE_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}
	*data = search->saves[0];
	search->next = 1;
	handle = port_handle_new(PORT_HANDLE_SAVE_FIND, search, port_save_search_close);
	if (!handle)
	{
		port_save_search_close(search);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

PORT_EXPORT(XFindNextSaveGame, "_XFindNextSaveGame@8");
BOOL WINAPI port_XFindNextSaveGame(HANDLE handle, XGAME_FIND_DATA *data)
{
	struct port_save_search *search = (struct port_save_search *)port_handle_hold(handle, PORT_HANDLE_SAVE_FIND);
	size_t index;
	BOOL more;
	if (!search)
		return FALSE;
	/* Claim one result at a time, even when callers share a handle.
	   Leave data untouched when there are no more results. */
	index = __atomic_load_n(&search->next, __ATOMIC_RELAXED);
	while (index < search->count && !__atomic_compare_exchange_n(&search->next, &index, index + 1,
		0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
	more = index < search->count;
	if (more)
		*data = search->saves[index];
	else
		port_set_error(ERROR_NO_MORE_FILES);
	port_handle_drop(handle);
	return more;
}

/* closes a saved-game or content search (saved_game_storage_count_directories, content_find_next) */
PORT_EXPORT(XFindClose, "_XFindClose@4");
void WINAPI port_XFindClose(HANDLE handle)
{
	if (!port_handle_close_kind(handle, PORT_HANDLE_SAVE_FIND))
		port_handle_close_kind(handle, PORT_HANDLE_CONTENT_FIND);
}
