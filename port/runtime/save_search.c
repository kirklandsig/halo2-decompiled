/* port/runtime/save_search.c: the game's search for saved games.

   The first call collects all results and sorts them by folder name, byte
   by byte. The game lists profiles in search order (saved_game_compare_file_indices),
   so relying on the host's directory order would change the menu across systems.

   New saves get the lowest free folder number (save_folders.c). A new save
   can therefore take a deleted save's place in the list.

   Saves that are new to the game go through port_save_give at startup if
   the runtime can lock and list the root. They go through it in each later
   search if startup can also read the name of every save.
   It leaves out an unfinished copy that has the name of another save.
   Then save_names.c tries to give each save a name of its own.
   Finally a Windows copy such as "00000001 - Copy" can take a free
   folder number before the game learns its path.

   Start with port_XFindFirstSaveGame for a search by the game, and with
   port_save_search_start for the game's start. */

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
#include "lost_files.h"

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

/* Fill data for one save. Return 1 if listed, 0 if skipped or -1 if its
   display name cannot be read now. */
static int port_save_fill(const char *root, const char *host_root, const char *name, XGAME_FIND_DATA *data)
{
	char folder[PORT_PATH_SIZE + 256];
	struct stat status;
	int there, named;
	memset(data, 0, sizeof(*data));
	if (!port_save_is_listed(root, name, data->szSaveGameDirectory))
		return 0;
	snprintf(folder, sizeof(folder), "%s/%s", host_root, name);
	there = port_is_there(stat(folder, &status));
	if (!there || (there > 0 && !S_ISDIR(status.st_mode)))
		return 0;
	/* Check the name before recovery. Moving a file into place updates the
	   folder's timestamp and could make an abandoned save look active. */
	named = port_save_name(folder, data->szSaveGameName, PORT_SAVE_NAME_LENGTH);
	if (named < 0)
		port_save_say(folder, "is not in the game's list, since its name cannot be read now. The save itself stays as it is. The "
			"game looks again when it next lists the saves.");
	if (named <= 0)
		return named;
	strcpy(data->wfd.cFileName, name);
	data->wfd.dwFileAttributes = port_attributes_of(1);
	if (there > 0)
		port_file_time_store(&data->wfd.ftLastWriteTime,
			port_file_time_from_unix(status.st_mtim.tv_sec, status.st_mtim.tv_nsec));
	port_save_settle(folder); /* before the game looks which of its files are there */
	return 1;
}

static int port_save_order(const void *a, const void *b)
{
	return strcmp(((const XGAME_FIND_DATA *)a)->wfd.cFileName, ((const XGAME_FIND_DATA *)b)->wfd.cFileName);
}

/* Collects the saves of the root and sorts them by folder name. ALL_READ gets 0 if a save is missing from the list because
   its name cannot be read now, else 1. LACKING gets 1 if anything in the root was passed over or no save was found at all,
   else 0: so it looks on a lost disk of which the system remembers the folders alone. Returns 0, or errno's number where the
   root cannot be read or the memory is short. */
static int port_save_list(struct port_save_search *search, const char *root, const char *host_root, int *all_read, int *lacking)
{
	char *const names = port_folder_names(host_root);
	const char *name;
	size_t room = 0;
	*all_read = 1;
	*lacking = 0;
	if (!names)
		return errno;
	for (name = names; *name; name = port_next_name(name))
	{
		int filled;
		if (search->count == room)
		{
			const size_t more = room ? room * 2 : 16;
			XGAME_FIND_DATA *grown = (XGAME_FIND_DATA *)realloc(search->saves, more * sizeof(*grown));
			if (!grown)
			{
				free(names);
				return ENOMEM;
			}
			search->saves = grown;
			room = more;
		}
		filled = port_save_fill(root, host_root, name, &search->saves[search->count]);
		if (filled > 0)
			search->count++;
		else
			*lacking = 1;
		if (filled < 0)
			*all_read = 0;
	}
	free(names);
	if (!search->count)
		*lacking = 1;
	if (search->count > 1)
		qsort(search->saves, search->count, sizeof(*search->saves), port_save_order);
	return 0;
}

/* The start has read the names of all saves. If it could not, one that turns up later may have been there all the time and
   is no newcomer. */
static int port_saves_all_seen;

/* whether another save of the list has the name of the one at INDEX */
static int port_save_has_twin(const struct port_save_search *search, size_t index)
{
	size_t i;
	for (i = 0; i < search->count; i++)
		if (i != index && port_save_same_name(search->saves[i].szSaveGameName, search->saves[index].szSaveGameName))
			return 1;
	return 0;
}

/* Hide a new duplicate while its main file is missing, empty or full of zeros.
   The copy could otherwise take the original's name. Once all names are readable,
   save_names.c tries to add a number to the second name in savename.port and
   in a valid main file. It leaves a damaged main file unchanged. A file still
   on its way would miss the change. */
static void port_save_leave_unfinished(struct port_save_search *search, const char *host_root)
{
	size_t i = 0;
	while (i < search->count)
	{
		XGAME_FIND_DATA *save = &search->saves[i];
		char folder[PORT_PATH_SIZE + 256];
		int state = PORT_SAVE_MAIN_SIGNED;
		snprintf(folder, sizeof(folder), "%s/%s", host_root, save->wfd.cFileName);
		if (!port_save_known(save->wfd.cFileName) && port_save_has_twin(search, i))
			state = port_save_state(folder);
		if (state == PORT_SAVE_MAIN_MISSING || state == PORT_SAVE_MAIN_ZERO_FILLED)
		{
			port_save_say(folder, "has the name of another and nothing in its own file yet, so it is not in the game's list. If it is a "
				"copy, the rest may still be on its way. The game looks again when it next lists the saves.");
			search->count--;
			memmove(save, save + 1, (search->count - i) * sizeof(*save));
		}
		else
			i++;
	}
}

/* Gives those of the saves found that are new to the game their names (save_names.c). The runtime remembers each save
   left in the list if it can allocate space for it. LATE: the game runs already. */
static void port_save_give(struct port_save_search *search, int all_read, int late, const char *root,
	const char *host_root)
{
	size_t i;
	int moved = 0;
	port_save_leave_unfinished(search, host_root);
	search->count = port_save_names_apart(search->saves, search->count, all_read, late, host_root);
	/* Settle display names first. Moving a copy ahead of its original
	   while they still share a name could give it the original's place. */
	if (all_read)
		for (i = 0; i < search->count; i++)
		{
			XGAME_FIND_DATA *save = &search->saves[i];
			const char *suffix = port_save_number_end(save->wfd.cFileName);
			if (suffix && strcmp(suffix, " - Copy") == 0 && !port_save_has_twin(search, i))
				moved |= port_save_number_copy(root, host_root, save);
		}
	if (moved && search->count > 1)
		qsort(search->saves, search->count, sizeof(*search->saves), port_save_order);
	for (i = 0; i < search->count; i++)
	{
		char folder[PORT_PATH_SIZE + 256];
		port_save_known_note(search->saves[i].wfd.cFileName);
		snprintf(folder, sizeof(folder), "%s/%s", host_root, search->saves[i].wfd.cFileName);
		port_save_known_keep(folder, &search->saves[i].wfd.ftLastWriteTime);
	}
}

/* Has the names of all saves looked at, at the game's start. host_root is the folder of u: on the PC. */
void port_save_search_start(const char *host_root)
{
	struct port_save_search search = {NULL, 0, 0};
	int fault, all_read, lacking;
	port_save_known_forget_all();
	fault = port_save_list(&search, "u:\\", host_root, &all_read, &lacking);
	port_saves_all_seen = !fault && all_read;
	if (!fault)
		port_save_give(&search, all_read, 0, "u:\\", host_root);
	else
		port_drive_fault('u', fault, PORT_DRIVE_READ);
	free(search.saves);
}

/* Puts the first save in data and returns a handle for finding the rest.
   Returns INVALID_HANDLE_VALUE if the search fails or the root holds no
   saves. In the latter case saved_game_storage_count_directories counts zero. */
PORT_EXPORT(XFindFirstSaveGame, "_XFindFirstSaveGame@8");
HANDLE WINAPI port_XFindFirstSaveGame(const char *root, XGAME_FIND_DATA *data)
{
	char host_root[PORT_PATH_SIZE];
	HANDLE handle;
	struct port_save_search *search;
	int fault, all_read, lacking, tries = 0;
	port_name_waits(port_path_drive(root));
	port_save_not_made_forget();
	if (port_save_root(root, host_root, sizeof(host_root)) != 0 &&
		(!port_save_again(root, 0, &tries) || port_save_root(root, host_root, sizeof(host_root)) != 0))
		return INVALID_HANDLE_VALUE;
	search = (struct port_save_search *)calloc(1, sizeof(*search));
	if (!search || strlen(root) + 1 > PORT_SAVE_ROOT_SIZE)
	{
		free(search);
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	memset(data, 0, sizeof(*data));
	do
	{
		search->count = 0;
		port_save_begin(root);
		fault = port_save_list(search, root, host_root, &all_read, &lacking);
		if (!fault && port_saves_all_seen)
			port_save_give(search, all_read, 1, root, host_root);
		port_save_end();
	}
	while (port_save_again(root, !fault && lacking ? ENOENT : fault, &tries));
	if (fault) /* the game shows an unreadable folder as one with no saves */
		port_drive_fault(port_path_drive(root), fault, PORT_DRIVE_READ);
	if (fault || !search->count)
	{
		port_save_search_close(search);
		port_set_error(fault == ENOMEM ? PORT_ERROR_NOT_ENOUGH_MEMORY : ERROR_FILE_NOT_FOUND);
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
