/* This file repairs duplicate and inconsistent save names.
   Start with port_save_names_apart for the list of saves and
   port_save_name_change for the two places that hold a name.
   The game finds and deletes saves by display name alone.
   On the console no two saves of a kind have
   one name. On a PC a player can copy a save beside itself, or one from another
   PC beside the ones there, and the name the game offers for a first profile is
   the same on every PC. A request to delete the second then leaves both saves in place.

   A profile and a game type have their name in their own file too, and that is
   the one the game shows and saves under. Where the two differ, the game takes
   its next write of the save for a new name (saved_game_file_write_async). If
   another save has that name, the game asks to delete that other save
   (saved_game_file_copy_update). The runtime refuses the request.

   So the program's start gives the second of two saves of one name a name of
   its own, in both places, and mends a save whose two names differ. Later the
   game has the names in its memory too, and would ask for a changed save by the
   name it had before. So a search changes only a save that the game does not
   have yet: a copy that came while the game runs. The save that the game has
   keeps its name then, whichever folder comes first. At startup, a duplicate
   that cannot get a new name stays in the list until the next startup tries
   again. If startup reads every save name, a later search leaves a new
   duplicate out until it can rename it. */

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
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "monotonic.h"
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

/* Writes a small file of a save's folder and flushes it. A full disk may show only at the flush, and then not again at
   the close, or only at the close. */
int port_save_file_make(const char *folder, const char *file_name, const void *bytes, size_t size)
{
	char path[PORT_PATH_SIZE + 288];
	ssize_t written;
	int file, fault;
	snprintf(path, sizeof(path), "%s/%s", folder, file_name);
	file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (file < 0)
		return -1;
	written = write(file, bytes, size);
	if (written != (ssize_t)size)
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

/* ---- the part of a name that a player sees ---- */

/* The game keeps this many letters of the name that a player sees.
   It writes the save's kind and ": " before that name when a language is specified
   and the type label is available.
   It skips the prefix when reading only if it recognizes it (saved_game_format_display_name
   and saved_game_parse_display_name, saved_game_file_names.cpp). */
#define PORT_SAVE_NAME_SEEN 16

/* where the part that a player sees begins */
static size_t port_save_name_seen(const WCHAR *name)
{
	size_t i;
	for (i = 0; name[i]; i++)
		if (name[i] == ':' && name[i + 1] == ' ')
			return i + 2;
	return 0;
}

int port_save_comes_first(const char *folder_a, const char *folder_b)
{
	const size_t a = port_save_known_place(folder_a), b = port_save_known_place(folder_b);
	return a != b ? a < b : strcmp(folder_a, folder_b) < 0;
}

/* Returns 1 if another save has the same display name and takes precedence
   over the save at INDEX. Otherwise returns 0. */
static int port_save_is_second(const XGAME_FIND_DATA *saves, size_t count, size_t index)
{
	size_t i;
	for (i = 0; i < count; i++)
		if (i != index && port_save_same_name(saves[i].szSaveGameName, saves[index].szSaveGameName) &&
			port_save_comes_first(saves[i].wfd.cFileName, saves[index].wfd.cFileName))
			return 1;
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

/* ---- the name inside a save's own file ---- */

/* the files with a name inside, in the order in which the game looks for them
   (saved_game_type_get_storage_name), and where the name begins
   (s_player_profile::name, s_game_variant::name). It has room for this many
   letters. saves_test_names.h makes both by the game's own records */
#define PORT_SAVE_NAME_INSIDE 32
static const struct { const char *name; size_t name_at; } port_save_named_files[] = {
	{"profile", 8}, {"slayer", 4}, {"koth", 4}, {"race", 4}, {"oddball", 4}, {"juggernaut", 4}, {"headhunter", 4},
	{"ctf", 4}, {"assault", 4}, {"territories", 4}};
enum { PORT_SAVE_NAMED_FILES = sizeof(port_save_named_files) / sizeof(port_save_named_files[0]) };

int port_save_is_file(const char *name, const char *file)
{
	const size_t length = strlen(file);
	return strncasecmp(name, file, length) == 0 && (!name[length] || strncmp(name + length, ".port-", 6) == 0);
}

int port_save_is_own_file(const char *name)
{
	int i;
	for (i = 0; i < PORT_SAVE_NAMED_FILES; i++)
		if (port_save_is_file(name, port_save_named_files[i].name))
			return 1;
	return port_save_is_file(name, "playlist"); /* (the runtime changes no name in one) */
}

/* Finds the file with the name inside, the one that the game would open: names in capitals count too. If two names differ
   only in that, the one spelled as in the table counts. Returns 1, 0 for a save without such a file, or -1 when the folder
   cannot be read to its end. */
static int port_save_own_find(const char *folder, struct port_save_own *own)
{
	char *const names = port_folder_names(folder);
	const char *there;
	int best = PORT_SAVE_NAMED_FILES, i;
	if (!names)
		return -1;
	for (there = names; *there; there = port_next_name(there))
		for (i = 0; i <= best && i < PORT_SAVE_NAMED_FILES; i++)
		{
			const char *name = port_save_named_files[i].name;
			if (strcasecmp(there, name) != 0 || (i == best && strcmp(there, name) != 0))
				continue;
			best = i;
			own->name_at = port_save_named_files[i].name_at;
			snprintf(own->path, sizeof(own->path), "%s/%s", folder, there);
		}
	free(names);
	return best < PORT_SAVE_NAMED_FILES;
}

/* Reads that file: 0, or -1 when it cannot be read just now, or is a link, which a change would replace.
   A save without such a file, as a copy whose campaign came before its profile, has the size 0. */
int port_save_own_read(const char *folder, struct port_save_own *own)
{
	struct stat status;
	int file, found;
	own->name_at = 0;
	own->size = 0;
	found = port_save_own_find(folder, own);
	if (found <= 0)
		return found;
	if (lstat(own->path, &status) != 0 || !S_ISREG(status.st_mode))
		return -1;
	file = open(own->path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
		return -1;
	own->size = read(file, own->bytes, sizeof(own->bytes));
	close(file);
	return own->size < 0 ? -1 : 0;
}

/* Copies the file's bytes to CHANGED with the seen part of NAME inside, signed anew: 1. 0 where it has that name already,
   or is damaged: the game shows such a save by the name beside its file. */
static int port_save_own_change(const struct port_save_own *own, const WCHAR *name, unsigned char changed[])
{
	const WCHAR *seen = name + port_save_name_seen(name);
	WCHAR now[PORT_SAVE_NAME_INSIDE + 1] = {0}, next[PORT_SAVE_NAME_INSIDE + 1] = {0};
	const size_t room = PORT_SAVE_NAME_INSIDE * sizeof(WCHAR);
	size_t i;
	if (own->size < (ssize_t)(own->name_at + room + PORT_SAVE_SIGNATURE))
		return 0;
	memcpy(now, own->bytes + own->name_at, room);
	for (i = 0; i < PORT_SAVE_NAME_SEEN && seen[i]; i++)
		next[i] = seen[i];
	if (port_save_same_name(now, next))
		return 0;
	memcpy(changed, own->bytes, (size_t)own->size);
	memcpy(changed + own->name_at, next, room);
	return port_save_sign_change(own->bytes, changed, (size_t)own->size);
}

/* ---- both names changed ---- */

/* The changed files until they take the places of the old ones. No name that begins so is ever taken for a file of the
   save, so one that an ended program leaves here can replace nothing later. */
#define PORT_SAVE_NEW_NAME "savename.new"
#define PORT_SAVE_NEW_FILE "savename.new-file"
/* So long, for all saves together, the start tries again while another program is in the way of a rename. Less than
   another copy of the game waits for the folder (PORT_SAVE_PATIENCE_MS) */
#define PORT_SAVE_NAMES_MS 1000

/* Replace the file at the path TO with the file named FROM in the save's
   folder. On success, ask the system to flush the folder and return 0. If the
   rename fails, try to remove FROM and return -1. On Windows a failed
   restore can leave the old file under a temporary name. */
static int port_save_put(const char *folder, const char *from, const char *to, int64_t until)
{
	char path[PORT_PATH_SIZE + 288];
	snprintf(path, sizeof(path), "%s/%s", folder, from);
	port_make_writable(to);
	if (port_rename_until(path, to, until) != 0)
	{
		unlink(path);
		return -1;
	}
	port_save_folder_flush(folder);
	return 0;
}

/* Updates the display name from OLD to NAME and changes the name inside
   the save when possible. Returns 1 for a change, 0 if neither file changes
   or -1 on failure. After recovery of waiting files, the name change
   leaves a damaged main file untouched.
   If the display name cannot be replaced, the function tries to restore
   the original save file. If that fails or the program stops between
   replacements, the next startup can check the two names again if the
   old display name is still in place. It changes only what still differs.
   On Windows the display name file can remain under a temporary name. */
static int port_save_name_change(const char *folder, const WCHAR *old, const WCHAR *name, int64_t until)
{
	struct port_save_own own;
	unsigned char changed[sizeof(own.bytes)];
	char beside[PORT_PATH_SIZE + 288];
	const int renamed = !port_save_same_name(old, name);
	int inside;
	/* (a newer file that still waits there would bring the old name back) */
	if (port_save_settle(folder) != 0 || port_save_own_read(folder, &own) != 0)
		return -1;
	inside = port_save_own_change(&own, name, changed);
	/* Write both files before replacing either one. A full disk can still prevent a rename or a restore. */
	if (renamed && port_save_file_make(folder, PORT_SAVE_NEW_NAME, name, port_save_name_length(name) * sizeof(WCHAR)) != 0)
		return -1;
	if (inside && (port_save_file_make(folder, PORT_SAVE_NEW_FILE, changed, (size_t)own.size) != 0 ||
		port_save_put(folder, PORT_SAVE_NEW_FILE, own.path, until) != 0))
	{
		snprintf(beside, sizeof(beside), "%s/%s", folder, PORT_SAVE_NEW_NAME);
		unlink(beside);
		return -1;
	}
	snprintf(beside, sizeof(beside), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	if (!renamed || port_save_put(folder, PORT_SAVE_NEW_NAME, beside, until) == 0)
		return renamed || inside;
	if (inside && port_save_file_make(folder, PORT_SAVE_NEW_FILE, own.bytes, (size_t)own.size) == 0)
		port_save_put(folder, PORT_SAVE_NEW_FILE, own.path, until);
	return -1;
}

/* What became of a save's name, for the log. TWIN: the name stands for another one. CHANGED: port_save_name_change's answer,
   but 0 for a twin that got no number because not all names could be read. LATE: the save came while the game runs. */
static const char *port_save_name_news(int twin, int changed, int all_read, int late)
{
	if (!twin)
		return changed > 0 ? "had another name inside its file. The file has the name now that the game lists it by." :
			"has a file that cannot be read or changed now, so the game did not look whether its two names agree. It stays as it is "
			"until the next start of the game.";
	if (changed > 0)
		return "had the name of another, and the game would take one for the other. It has a number behind its name now.";
	if (late)
		return "came while the game runs, under the name of another save, and cannot have a name of its own now: another program "
			"holds a file of the saves, or nothing can be written there. It is not in the game's list until it can.";
	if (!all_read)
		return "has the name of another, and gets a number behind it at the next start of the game. The name of a third save "
			"cannot be read now, and that one may have the same number.";
	return "has the name of another, and cannot be changed now: another program holds it, or nothing can be written there. "
		"The next start of the game tries again.";
}

/* Takes the newcomers whose name stands for another save out of the list. Returns how many saves are left. */
static size_t port_save_leave_twins_out(XGAME_FIND_DATA *saves, size_t count)
{
	size_t i = 0;
	while (i < count)
	{
		if (port_save_known(saves[i].wfd.cFileName) || !port_save_is_second(saves, count, i))
		{
			i++;
			continue;
		}
		count--;
		memmove(saves + i, saves + i + 1, (count - i) * sizeof(*saves));
	}
	return count;
}

/* Tries to give each new save whose name stands for another one a name of its own, and each whose two names differ the one
   beside its file. Where not all names can be read none gets a new one, which could be one of those. The start waits a little
   for other programs. A late search skips the extra rename retries here. Windows can still retry a rename.
   A late search leaves out a new save if another save with the same name takes precedence.
   Saves the runtime already knows stay in the list. Returns the number of saves in the list. */
size_t port_save_names_apart(XGAME_FIND_DATA *saves, size_t count, int all_read, int late, const char *host_root)
{
	const int64_t until = late ? 0 : port_monotonic_ms() + PORT_SAVE_NAMES_MS;
	size_t i;
	for (i = 0; i < count; i++)
	{
		WCHAR name[PORT_SAVE_NAME_LENGTH];
		char folder[PORT_PATH_SIZE + 256];
		int twin, changed;
		if (port_save_known(saves[i].wfd.cFileName))
			continue;
		twin = port_save_is_second(saves, count, i);
		memcpy(name, saves[i].szSaveGameName, sizeof(name));
		if (twin && all_read)
			port_save_name_numbered(saves, count, saves[i].szSaveGameName, name);
		snprintf(folder, sizeof(folder), "%s/%s", host_root, saves[i].wfd.cFileName);
		changed = port_save_name_change(folder, saves[i].szSaveGameName, name, until);
		if (changed > 0)
			memcpy(saves[i].szSaveGameName, name, sizeof(name));
		if (changed || (twin && !all_read))
			port_save_say(folder, port_save_name_news(twin, twin && !all_read ? 0 : changed, all_read, late));
	}
	return late ? port_save_leave_twins_out(saves, count) : count;
}
