/* port/runtime/save_known.c: the saves that the game has, and the one that goes while the game uses it.

   The list here tracks saves in the order the runtime registers them (port_save_known_place).
   Startup and new saves add entries. Later searches add entries only if startup reads every name.
   The game can skip a search result if it finds no file it recognizes.
   For each save it accepts, the game keeps the folder and display name in memory.

   The folder of the saves can be one that a service keeps the same on two PCs. When a save is deleted on the other PC it
   goes here too, perhaps while the player is in a level with it. The game would write the campaign into a folder that is
   not there as the player leaves the level, and it says nothing when that fails. So the list also keeps the display
   name
   and a copy of the profile or game type file when it can read and verify that file. Each file is less than a kilobyte.
   With both copies, port_save_known_mend tries to restore a missing save before the write. It checks again after a
   successful write. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_paths.h"
#include "save_folders.h"

/* what brings a save back */
struct port_kept_save
{
	WCHAR name[PORT_SAVE_NAME_LENGTH]; /* beside its file */
	FILETIME changed;                  /* folder time from the last search that kept a verified main file */
	struct port_save_own own;          /* the last whole one that was seen; the size 0 before that */
};

/* in the order in which the game was given them; under port_save_lock */
static struct port_known_save
{
	char folder_name[PORT_SAVE_DIRECTORY_KEPT + 1];
	struct port_kept_save *kept; /* NULL until the runtime reads the name and allocates this record */
} *port_known_saves;
static size_t port_known_saves_count;
/* the folder of all saves in which they were seen last (port_host_folder_identity) */
static uint64_t port_known_saves_root[2];

/* ---- which saves the game has ---- */

/* Returns the save's place in that order, or the number of all where the game does not have it. */
size_t port_save_known_place(const char *folder_name)
{
	size_t i;
	for (i = 0; i < port_known_saves_count && strcmp(port_known_saves[i].folder_name, folder_name) != 0; i++)
		;
	return i;
}

/* Whether the game has the save in the folder of this name. */
int port_save_known(const char *folder_name)
{
	return port_save_known_place(folder_name) < port_known_saves_count;
}

/* Puts a save at the end of the list, unless the game has it already.
   Without the memory for one more, the save stays one that the game does not have. */
void port_save_known_note(const char *folder_name)
{
	struct port_known_save *grown;
	if (port_save_known(folder_name))
		return;
	grown = (struct port_known_save *)realloc(port_known_saves, (port_known_saves_count + 1) * sizeof(*grown));
	if (!grown)
		return;
	port_known_saves = grown;
	grown += port_known_saves_count++;
	snprintf(grown->folder_name, sizeof(grown->folder_name), "%s", folder_name);
	grown->kept = NULL;
}

/* Takes a save off the list, as one that the player deletes. The order of the others stays. */
void port_save_known_forget(const char *folder_name)
{
	const size_t place = port_save_known_place(folder_name);
	if (place == port_known_saves_count)
		return;
	free(port_known_saves[place].kept);
	port_known_saves_count--;
	memmove(port_known_saves + place, port_known_saves + place + 1, (port_known_saves_count - place) * sizeof(*port_known_saves));
}

/* Empties the list, for the program's start. */
void port_save_known_forget_all(void)
{
	while (port_known_saves_count)
		free(port_known_saves[--port_known_saves_count].kept);
}

/* ---- a save that goes while the game uses it ---- */

/* What the folder of all saves is, by the path of a save's folder in it: zeros where the system does not tell. The path keeps
   its last separator, since "E:" without it is another folder on Windows than the whole disk "E:/". */
static void port_save_root_identity(const char *folder, uint64_t identity[2])
{
	char root[PORT_PATH_SIZE];
	snprintf(root, sizeof(root), "%.*s", (int)(strrchr(folder, '/') + 1 - folder), folder);
	if (port_host_folder_identity(root, identity) != 0)
		identity[0] = identity[1] = 0;
}

/* Keeps a copy of the display name and main file for a save the game knows.
   A search supplies the folder's modification time in CHANGED. If it matches
   the stored time, the function skips the read. NULL forces a fresh check.
   A new display name discards the previous main file. Otherwise the previous
   file stays until a nonempty file passes the signature check. */
void port_save_known_keep(const char *folder, const FILETIME *changed)
{
	const size_t place = port_save_known_place(strrchr(folder, '/') + 1);
	struct port_kept_save *kept;
	WCHAR name[PORT_SAVE_NAME_LENGTH];
	struct port_save_own own;
	if (place == port_known_saves_count)
		return;
	kept = port_known_saves[place].kept;
	if (kept && changed && memcmp(changed, &kept->changed, sizeof(*changed)) == 0)
		return;
	if (port_save_name(folder, name, PORT_SAVE_NAME_LENGTH) <= 0)
		return;
	if (!kept)
		kept = port_known_saves[place].kept = (struct port_kept_save *)calloc(1, sizeof(*kept));
	if (!kept)
		return;
	if (!port_save_same_name(name, kept->name))
		kept->own.size = 0;
	memcpy(kept->name, name, sizeof(name));
	port_save_root_identity(folder, port_known_saves_root);
	if (port_save_own_read(folder, &own) != 0 || !own.size || port_save_file_signed(own.path) <= 0)
		return;
	kept->own = own;
	if (changed)
		kept->changed = *changed;
}

/* Whether a file of the save is gone that has to be there: its name or its own file. Not while a delete or a new name of it
   is unfinished, which has put the name away (save_renames.c), and not where the folder cannot be read now. */
static int port_save_has_gaps(const struct port_kept_save *kept, const char *folder)
{
	const char *const own_name = strrchr(kept->own.path, '/') + 1;
	char *const names = port_folder_names(folder);
	const char *name;
	int named = 0, own = 0, put_away = 0;
	if (!names)
		return port_is_there(-1) == 0;
	for (name = names; *name; name = port_next_name(name))
	{
		named |= strcmp(name, PORT_SAVE_NAME_FILE) == 0;
		put_away |= strncmp(name, PORT_SAVE_OLD, sizeof(PORT_SAVE_OLD) - 1) == 0;
		own |= port_save_is_file(name, own_name);
	}
	free(names);
	return !put_away && (!named || !own);
}

/* Makes what is gone of the save: the folder, its own file and its name, in this order, since a save with a name and nothing
   in its file is none. Returns 1, or 0 where nothing can be written there, or where the folder of all saves is another one now:
   the disk of the saves may be away, with an empty folder in its place. */
static int port_save_make_again(const struct port_kept_save *kept, const char *folder)
{
	const char *const own_name = strrchr(kept->own.path, '/') + 1;
	char path[PORT_PATH_SIZE + 512];
	struct stat status;
	uint64_t root[2];
	port_save_root_identity(folder, root);
	if (memcmp(root, port_known_saves_root, sizeof(root)) != 0)
		return 0;
	if (mkdir(folder, 0777) != 0 && errno != EEXIST)
		return 0;
	snprintf(path, sizeof(path), "%s/%s", folder, own_name);
	if (port_is_there(stat(path, &status)) == 0 &&
		port_save_file_make(folder, own_name, kept->own.bytes, (size_t)kept->own.size) != 0)
		return 0;
	snprintf(path, sizeof(path), "%s/" PORT_SAVE_NAME_FILE, folder);
	return port_is_there(stat(path, &status)) != 0 || port_save_file_make(folder, PORT_SAVE_NAME_FILE, kept->name,
		port_save_name_length(kept->name) * sizeof(WCHAR)) == 0;
}

/* Restores missing parts of the save in FOLDER if the game knows the save
   and the runtime has kept its display name and main file. Returns 1 and
   requests a log entry after a successful repair. Otherwise returns 0. */
int port_save_known_mend(const char *folder)
{
	const size_t place = port_save_known_place(strrchr(folder, '/') + 1);
	const struct port_kept_save *const kept = place < port_known_saves_count ? port_known_saves[place].kept : NULL;
	if (!kept || !kept->own.size || !port_save_has_gaps(kept, folder) || !port_save_make_again(kept, folder))
		return 0;
	port_save_say(folder, "was taken away while the game used it, perhaps by a delete on another PC that has the same folder. "
		"The game goes on with it, so it is there again.");
	return 1;
}

/* Restores missing parts of the save that contains HOST_PATH.
   The caller does not hold the save lock. This function takes and releases
   it. Returns 1 if the repair succeeds or 0 if no repair takes place. */
int port_save_bring_back(const char *host_path)
{
	char folder[PORT_PATH_SIZE];
	int back;
	snprintf(folder, sizeof(folder), "%.*s", (int)(strrchr(host_path, '/') - host_path), host_path);
	port_save_begin("u:\\");
	back = port_save_known_mend(folder);
	port_save_end();
	return back;
}
