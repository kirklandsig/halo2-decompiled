/* port/runtime/save_names.c: the display names of the saves, by which alone the
   game asks for one and deletes it. On the console no two saves of a kind have
   one name. On a PC a player can copy a save beside itself, or one from another
   PC beside the ones there, and the name the game offers for a first profile is
   the same on every PC. A delete of the second would then take the first. So
   the search (save_search.c) gives the second a name of its own before the game
   sees it. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_player.h"
#include "save_folders.h"

/* Whether two names are the same, letter for letter. */
int port_save_same_name(const WCHAR *a, const WCHAR *b)
{
	while (*a && *a == *b)
	{
		a++;
		b++;
	}
	return *a == *b;
}

/* The number of a name's characters. */
size_t port_save_name_length(const WCHAR *text)
{
	size_t length = 0;
	while (text[length])
		length++;
	return length;
}

/* Writes a name to a file of a save's folder and flushes it. A full disk may
   show only at the flush, and then not again at the close, or only at the
   close. */
int port_save_name_write(const char *folder, const char *file_name, const WCHAR *name)
{
	const ssize_t bytes = (ssize_t)(port_save_name_length(name) * sizeof(WCHAR));
	char path[PORT_PATH_SIZE + 96];
	ssize_t written;
	int file, fault = 0;
	snprintf(path, sizeof(path), "%s/%s", folder, file_name);
	file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (file < 0)
		return -1;
	written = write(file, name, (size_t)bytes);
	if (written != bytes)
		fault = written < 0 ? errno : ENOSPC; /* room for a part of it alone */
	else
		fault = port_file_flush(file);
	if (close(file) != 0 && !fault)
		fault = errno;
	if (!fault)
		return 0;
	unlink(path);
	errno = fault;
	return -1;
}

/* ---- two saves of one name ---- */

/* the game writes a save's kind and ": " before the name that a player sees, and
   keeps this many letters of that (saved_game_format_display_name and
   saved_game_parse_display_name, saved_game_file_names.cpp) */
#define PORT_SAVE_NAME_SEEN 16
/* the changed name, until it takes the place of the old one */
#define PORT_SAVE_NAME_NEW "savename.new"

/* where the part that a player sees begins */
static size_t port_save_name_seen(const WCHAR *name)
{
	size_t i;
	for (i = 0; name[i]; i++)
		if (name[i] == ':' && name[i + 1] == ' ')
			return i + 2;
	return 0;
}

/* whether one of these saves has the name */
static int port_save_name_taken(const XGAME_FIND_DATA *saves, size_t count, const WCHAR *name)
{
	size_t i;
	for (i = 0; i < count; i++)
		if (port_save_same_name(saves[i].szSaveGameName, name))
			return 1;
	return 0;
}

/* NAME with the first free number behind it, its end cut off where the game
   would not keep the number, or where NUMBERED ends */
static void port_save_name_numbered(const XGAME_FIND_DATA *saves, size_t count, const WCHAR *name,
	WCHAR numbered[PORT_SAVE_NAME_LENGTH])
{
	const size_t seen = port_save_name_seen(name), length = port_save_name_length(name);
	unsigned int number = 2;
	memcpy(numbered, name, (length + 1) * sizeof(WCHAR));
	do
	{
		char digits[16];
		const size_t size = (size_t)snprintf(digits, sizeof(digits), " %u", number++);
		size_t i, end = length;
		if (end > seen + PORT_SAVE_NAME_SEEN - size)
			end = seen + PORT_SAVE_NAME_SEEN - size;
		if (end > PORT_SAVE_NAME_LENGTH - 1 - size) /* a name that no game wrote */
			end = PORT_SAVE_NAME_LENGTH - 1 - size;
		for (i = 0; i <= size; i++)
			numbered[end + i] = (WCHAR)digits[i];
	} while (port_save_name_taken(saves, count, numbered));
}

/* changes a save's name, which is whole at every moment: 0, or -1 */
static int port_save_name_change(const char *folder, const WCHAR *name)
{
	char from[PORT_PATH_SIZE + 96], to[PORT_PATH_SIZE + 96];
	snprintf(from, sizeof(from), "%s/%s", folder, PORT_SAVE_NAME_NEW);
	snprintf(to, sizeof(to), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	if (port_save_name_write(folder, PORT_SAVE_NAME_NEW, name) != 0)
		return -1;
	if (rename(from, to) != 0)
	{
		unlink(from);
		return -1;
	}
	port_save_folder_flush(folder);
	return 0;
}

/* Gives each save whose name one before it has another one, and tells the player in the log. */
void port_save_names_apart(XGAME_FIND_DATA *saves, size_t count, const char *host_root)
{
	size_t i;
	for (i = 1; i < count; i++)
	{
		WCHAR name[PORT_SAVE_NAME_LENGTH];
		char folder[PORT_PATH_SIZE + 256], line[PORT_PATH_SIZE + 512];
		if (!port_save_name_taken(saves, i, saves[i].szSaveGameName))
			continue;
		port_save_name_numbered(saves, count, saves[i].szSaveGameName, name);
		snprintf(folder, sizeof(folder), "%s/%s", host_root, saves[i].wfd.cFileName);
		if (port_save_name_change(folder, name) != 0)
			continue; /* (nothing can be written there: the save keeps its name) */
		memcpy(saves[i].szSaveGameName, name, (port_save_name_length(name) + 1) * sizeof(WCHAR));
		snprintf(line, sizeof(line), "two saves had the same name, and the game would take one for the other. The one in the "
			"folder %s has a number behind its name now.", saves[i].wfd.cFileName);
		port_host_player_note("port runtime: saves: ", line);
	}
}
