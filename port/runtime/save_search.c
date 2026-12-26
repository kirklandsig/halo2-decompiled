/* port/runtime/save_search.c: the game's search for saved games.

   Each save's find data is made at the first call, then handed out in the
   order of their folders' names (byte by byte). The host's own order of a
   folder's entries is not the same on every host (a Linux file system's,
   Wine's), and the game lists a drive's profiles in the order the search
   gives them (saved_game_compare_file_indices sorts them by that place), so
   one drive would list its profiles in one order on Linux and in another on
   Windows. A new save's folder gets the first free number (save_folders.c),
   so this is the order the saves were made in, except that a number a delete
   freed is taken by the next save made. */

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

/* the longest root a search takes ("u:\" is three characters) */
#define PORT_SAVE_ROOT_SIZE 16

static void port_save_search_close(void *object)
{
	struct port_save_search *search = (struct port_save_search *)object;
	free(search->saves);
	free(search);
}

/* the folder search's current entry as a save of the root: its display
   name and console directory filled in; 0 when the entry is not a save */
static int port_save_fill(void *find, const char *root, XGAME_FIND_DATA *data)
{
	char folder[PORT_PATH_SIZE + 256];
	const char *name = data->wfd.cFileName;
	if (name[0] == '.' || !(data->wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
		return 0;
	snprintf(folder, sizeof(folder), "%s/%s", port_find_folder(find), name);
	/* (the name first: a file put in its place makes the folder's time new,
	   and a half made save would look like one being made just now) */
	if (port_save_name(folder, data->szSaveGameName, PORT_SAVE_NAME_LENGTH) <= 0)
		return 0;
	if (port_save_folder_named(name))
		port_save_settle(folder); /* before the game looks which of its files are there */
	return port_save_directory(root, name, data->szSaveGameDirectory, sizeof(data->szSaveGameDirectory)) == 0;
}

static int port_save_order(const void *a, const void *b)
{
	return strcmp(((const XGAME_FIND_DATA *)a)->wfd.cFileName, ((const XGAME_FIND_DATA *)b)->wfd.cFileName);
}

/* every save of the root (the folder search's pattern), in the search,
   sorted: 1, 0 when there is none, -1 when out of memory */
static int port_save_list(struct port_save_search *search, const char *root, const char *pattern)
{
	XGAME_FIND_DATA entry;
	size_t room = 0;
	void *find;
	memset(&entry, 0, sizeof(entry));
	find = port_find_open(pattern, &entry.wfd);
	if (!find)
		return 0;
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

/* INVALID_HANDLE_VALUE when the root holds no save (saved_game_storage_count_directories counts
   none then) */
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
	/* each field is written again for the next save; at the end the data
	   is left as it was */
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
