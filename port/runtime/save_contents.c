/* Inspect a save's folder to decide whether to list it or remove it.
   Start at port_save_name for the display name and the test that hides
   unfinished saves. port_save_has_files checks for player data.
   port_save_is_bare decides whether cleanup can remove a folder left
   by a program that stopped while making a save.
   All files about the saves read a folder by port_folder_names. */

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
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_player.h"
#include "monotonic.h"
#include "save_folders.h"

/* ---- a folder's names, and what the log says of a save ---- */

/* Reads all of a folder's names, or gives none. */
char *port_folder_names(const char *folder)
{
	DIR *directory = opendir(folder);
	size_t length = 0, room = 1024;
	char *names = directory ? (char *)malloc(room) : NULL;
	struct dirent *entry = NULL;
	int fault;
	if (!directory)
		return NULL;
	while (errno = 0, names && (entry = readdir(directory)) != NULL)
	{
		/* (a name that Windows cannot give in this program's letters is there all the same) */
		const char *name = *entry->d_name ? entry->d_name : "?";
		const size_t size = strlen(name) + 1;
		if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
			continue;
		if (length + size + 1 > room)
		{
			char *grown = (char *)realloc(names, room = room * 2 + size);
			if (!grown)
				free(names);
			names = grown;
		}
		if (names)
			memcpy(names + length, name, size);
		length += size;
	}
	fault = names ? errno : ENOMEM;
	closedir(directory);
	if (fault)
	{
		free(names);
		errno = fault;
		return NULL;
	}
	names[length] = 0;
	return names;
}

/* Log each folder and message pair once, up to 64 pairs in all.
   Compare the first 31 bytes of the folder name and the message pointer.
   The game asks for its saves repeatedly. */
void port_save_say(const char *folder, const char *what)
{
	enum { MOST = 64 };
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static struct { char folder[32]; const char *what; } said[MOST];
	static int count;
	const char *name = strrchr(folder, '/') + 1;
	char line[1024];
	int i, is_new;
	pthread_mutex_lock(&lock);
	for (i = 0; i < count && (said[i].what != what || strncmp(said[i].folder, name, sizeof(said[i].folder) - 1) != 0);)
		i++;
	is_new = i == count && count < MOST;
	if (is_new)
	{
		snprintf(said[count].folder, sizeof(said[count].folder), "%s", name);
		said[count++].what = what;
	}
	pthread_mutex_unlock(&lock);
	if (!is_new)
		return;
	snprintf(line, sizeof(line), "the save in the folder %s %s", name, what);
	port_host_player_note("port runtime: saves: ", line);
}

/* ---- the files ---- */

/* what a file in a save's folder is. A profile's folder has the campaign too,
   in a file of its own, and the console's menu has a picture of each variant,
   which the game writes before the main data (saved_game_storage.cpp). What
   is left is the save's own file: the profile, the game type, the playlist */
#define PORT_SAVE_PICTURE_FILE "SaveImage.xbx"

enum port_save_entry { PORT_SAVE_ENTRY_NONE, PORT_SAVE_ENTRY_CAMPAIGN, PORT_SAVE_ENTRY_OWN };

/* Whether a file's name begins with these words, in capitals too: an old disk or program may have made it so, and the
   game opens it all the same. */
static int port_name_begins(const char *name, const char *with)
{
	return strncasecmp(name, with, strlen(with)) == 0;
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

/* Read the campaign's size and stored signature without verifying the
   signature. Return 1 if both are available, 0 if the file is missing,
   too short or lacks a full signature, or -1 on a read or open error
   other than a missing file. */
int port_save_campaign_mark(const char *folder, long long *size, unsigned char mark[PORT_SAVE_SIGNATURE])
{
	/* (its second name first: a whole file that is still to take its own) */
	static const char *const files[] = {PORT_SAVE_CAMPAIGN_FILE PORT_SAVE_WHOLE, PORT_SAVE_CAMPAIGN_FILE};
	char path[PORT_PATH_SIZE + 288];
	struct stat status;
	int i, file = -1, there = 0;
	ssize_t got;
	for (i = 0; i < 2 && !there; i++)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, files[i]);
		file = open(path, O_RDONLY | O_CLOEXEC);
		there = port_is_there(file);
	}
	if (there <= 0)
		return there;
	if (fstat(file, &status) != 0)
		got = -1;
	else if (status.st_size <= PORT_SAVE_SIGNATURE)
		got = 0;
	else
		got = lseek(file, status.st_size - PORT_SAVE_SIGNATURE, SEEK_SET) < 0 ? -1 : read(file, mark, PORT_SAVE_SIGNATURE);
	*size = status.st_size;
	close(file);
	return got < 0 ? -1 : got == PORT_SAVE_SIGNATURE;
}

/* Return 1 if another save has a campaign of the same size with the same
   signature. A rename starts by copying the campaign. If either campaign
   cannot be read, we cannot establish a match between them. */
static int port_save_campaign_is_a_copy(const char *folder)
{
	const char *const own = strrchr(folder, '/') + 1, *name;
	unsigned char mark[PORT_SAVE_SIGNATURE], other_mark[PORT_SAVE_SIGNATURE];
	char other[PORT_PATH_SIZE + 256], *names;
	long long size, other_size;
	int found = 0;
	if (port_save_campaign_mark(folder, &size, mark) <= 0)
		return 0;
	snprintf(other, sizeof(other), "%.*s", (int)(own - 1 - folder), folder);
	names = port_folder_names(other);
	for (name = names; names && *name && !found; name = port_next_name(name))
	{
		if (name[0] == '.' || strcmp(name, own) == 0)
			continue;
		snprintf(other, sizeof(other), "%.*s%s", (int)(own - folder), folder, name);
		found = port_save_campaign_mark(other, &other_size, other_mark) > 0 &&
			other_size == size && memcmp(mark, other_mark, sizeof(mark)) == 0;
	}
	free(names);
	return found;
}

/* Checks whether the save's folder holds player data, apart from its name and picture.
   A nonempty campaign outside a .port-new- file counts even on its own. Beside an empty or zero-filled main file,
   it counts unless another save has a campaign of the same size with the same last 20 bytes.
   What cannot be read just now counts as player data. */
int port_save_has_files(const char *folder)
{
	char path[PORT_PATH_SIZE + 256];
	struct stat status;
	char *const names = port_folder_names(folder);
	const char *name;
	int found = !names, own = 0, campaign = 0;
	for (name = names; !found && *name; name = port_next_name(name))
	{
		const enum port_save_entry kind = port_save_entry_of(name);
		if (kind == PORT_SAVE_ENTRY_NONE)
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, name);
		/* A first profile may still be waiting beside its empty file.
		   A campaign alone can be a copy made during a rename. */
		if (strstr(name, PORT_SAVE_SIDE))
			found = kind == PORT_SAVE_ENTRY_OWN && port_save_file_signed(path) != 0;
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
	free(names);
	return found || (campaign && (!own || !port_save_campaign_is_a_copy(folder)));
}

/* Returns what the save's main file is (enum port_save_main in save_folders.h). Of several such files a signed one counts
   first, then one that cannot be read just now, then a file of zeros, which awaits the final write of a rename or the rest
   of a copy, and then a damaged one. */
int port_save_state(const char *folder)
{
	char *const names = port_folder_names(folder);
	const char *name;
	int state = PORT_SAVE_MAIN_MISSING, unread = 0;
	if (!names)
		return port_is_there(-1) < 0 ? PORT_SAVE_MAIN_UNREAD : PORT_SAVE_MAIN_MISSING;
	for (name = names; state != PORT_SAVE_MAIN_SIGNED && *name; name = port_next_name(name))
	{
		char path[PORT_PATH_SIZE + 320];
		struct stat status;
		int is_signed, there;
		if (port_save_entry_of(name) != PORT_SAVE_ENTRY_OWN || strstr(name, PORT_SAVE_SIDE))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, name);
		is_signed = port_save_file_signed(path);
		there = port_is_there(stat(path, &status));
		if (is_signed > 0)
			state = PORT_SAVE_MAIN_SIGNED;
		else if (!there || (there > 0 && !S_ISREG(status.st_mode)))
			continue;
		else if (is_signed < 0 || there < 0)
			unread = 1;
		else if (status.st_size > 0 && !port_file_may_have_nonzero_bytes(path))
			state = PORT_SAVE_MAIN_ZERO_FILLED;
		else if (status.st_size > 0 && state == PORT_SAVE_MAIN_MISSING)
			state = PORT_SAVE_MAIN_DAMAGED;
	}
	free(names);
	return state != PORT_SAVE_MAIN_SIGNED && unread ? PORT_SAVE_MAIN_UNREAD : state;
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
	char *names;
	const char *name;
	struct stat status;
	int bare = 1;
	if (lstat(folder, &status) != 0 || !S_ISDIR(status.st_mode) ||
		port_wall_time().tv_sec - status.st_mtim.tv_sec < PORT_SAVE_BARE_SECONDS)
		return 0;
	names = port_folder_names(folder);
	if (!names)
		return 0;
	for (name = names; bare && *name; name = port_next_name(name))
		bare = port_save_entry_is_bare(folder, name);
	free(names);
	return bare && !port_save_has_files(folder);
}

/* ---- the saves that the game has ---- */

/* the names of their folders, in the order in which the game was given them */
static char (*port_known_saves)[PORT_SAVE_DIRECTORY_KEPT + 1];
static size_t port_known_saves_count;

/* Returns the save's place in that order, or the number of all where the game does not have it. */
size_t port_save_known_place(const char *folder_name)
{
	size_t i;
	for (i = 0; i < port_known_saves_count && strcmp(port_known_saves[i], folder_name) != 0; i++)
		;
	return i;
}

int port_save_known(const char *folder_name)
{
	return port_save_known_place(folder_name) < port_known_saves_count;
}

/* Puts a save at the end of the list, unless the game has it already.
   Without the memory for one more, the save stays one that the game does not have. */
void port_save_known_note(const char *folder_name)
{
	void *grown;
	if (port_save_known(folder_name))
		return;
	grown = realloc(port_known_saves, (port_known_saves_count + 1) * sizeof(*port_known_saves));
	if (!grown)
		return;
	port_known_saves = (char (*)[PORT_SAVE_DIRECTORY_KEPT + 1])grown;
	snprintf(port_known_saves[port_known_saves_count++], sizeof(*port_known_saves), "%s", folder_name);
}

/* Takes a save off the list, and the order of the others stays. */
void port_save_known_forget(const char *folder_name)
{
	const size_t place = port_save_known_place(folder_name);
	if (place == port_known_saves_count)
		return;
	port_known_saves_count--;
	memmove(port_known_saves + place, port_known_saves + place + 1, (port_known_saves_count - place) * sizeof(*port_known_saves));
}

void port_save_known_forget_all(void)
{
	port_known_saves_count = 0;
}

/* ---- a save that was being made ---- */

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
   Always allow a save that the game has. Cleanup has a separate, much
   longer delay (PORT_SAVE_BARE_SECONDS). */
#define PORT_SAVE_MAKING_MS 200

static int port_save_half_made(const char *folder)
{
	const char *own = strrchr(folder, '/') + 1;
	struct stat status;
	if (!port_save_folder_named(own) || port_save_known(own))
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
	int file, there, e;
	ssize_t got;
	snprintf(path, sizeof(path), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
	{
		if (!port_is_there(file))
			return 0;
		e = errno;
		there = port_is_there(stat(path, &status));
		/* (Windows opens no folder, with the word it has for a held file) */
		if (!there || (there > 0 && S_ISDIR(status.st_mode)))
			return 0;
		/* a folder that nobody may look into and that has no save's name is the disk's own ("lost+found") */
		if (there < 0 && !port_save_folder_named(strrchr(folder, '/') + 1))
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
