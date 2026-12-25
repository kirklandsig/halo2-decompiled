/* port/runtime/map_packs.c: the map packs that a player already owns, for the
   game's own search for downloaded content.

   The game does all of it itself. Each time its main menu is loaded it asks
   for the packages on its drive t: (level_load_content_maps,
   src/level_catalog.cpp). From each it reads patch.lvl, holds it to its sum and
   puts the map it tells of into a free place of the menu's list
   (src/multiplayer_map_packages.cpp). The map is opened from the package's
   folder. Without a good patch.lvl the main menu says that something is wrong.

   This file answers the search. A pack is a folder with a patch.lvl in it. It
   lies in a folder "content", beside the maps folder of the player's copy of
   the game or on the port's drive t:, or one folder deeper, where the packs
   were unpacked into a folder of their own.

   The game gets a name of the port's own for each folder, made of its map's
   number: "t:\content\0001117d". A folder's own name would not do:

   - the game ends a map's name at the first dot of the whole path
     (map_name_from_path, src/cache_copy_requests.cpp), so nothing in a folder
     "Pack 1.0" could be opened;
   - in a system link match the host sends the map's path to all the others,
     cut at 127 letters. On a console a package has the same folder name
     everywhere. Here each player names it as they like.

   paths.c asks port_map_pack_path for the folder behind such a name.

   One line in the log says how many packs there are and what is wrong with
   which. The folders' names stand at its end alone, since a report for a
   helper leaves out what follows a folder (windows/report.c, linux/check-pc.sh,
   android/app/java/Report.java). */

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

#define PORT_PATH_SIZE 1024
#define PORT_PATCH_NAME "patch.lvl"
/* what stands before a pack's name in the paths the game has of it */
#define PORT_PACKS_PLACE "t:\\content\\"

enum
{
	/* patch.lvl (s_map_package, src/multiplayer_map_packages.cpp) */
	PATCH_BYTES = 0x2d3fc,
	PATCH_SUM = 0x4,
	PATCH_KIND = 0x8,
	PATCH_MAP_PATH = 0xc,
	PATCH_MAP_PATH_BYTES = 0x100,
	PATCH_MAP_ID = 0x10c,
	PATCH_FLAGS = 0xc58,
	PATCH_TYPE = 2,   /* the type of file that the game takes for one */
	PATCH_NEW_MAP = 1, /* the one kind of package it knows */
	PATCH_HIDDEN = 1, /* the flag of a map that the menu hides (level_build_multiplayer_list, src/level_catalog.cpp) */
	/* a map's header (include/map_tags_and_load_progress.h and s_copy_header_view, include/cache_copy_globals.h) */
	MAP_HEADER_BYTES = 0x800,
	MAP_VERSION = 0x4,
	MAP_LENGTH = 0x8,
	MAP_BUILD = 0x120,
	MAP_BUILD_BYTES = 0x20,
	MAP_NEEDS = 0x174, /* a byte for each shared file: whether the map goes with it */
	MAP_MADE = 0x178,  /* when the map was made */
	MAP_NEEDED = 0x180, /* when each of the shared files was made that it goes with */
	MAP_TIME_BYTES = 8,
	MAP_FOOTER = 0x7fc,
	MAP_THIS_VERSION = 8,
	/* the largest multiplayer map (cache_file_get_maximum_size, src/cache_file_size_limits.cpp) */
	MAP_LARGEST = 0x5000000,
	/* the menu's list has 50 places, and the disc's own maps take 12 */
	PACK_PLACES = 38,
	PACKS_NAMED = 12 /* the most packs with a word of their own in the log's line */
};

/* the build whose maps the game loads (version_is_compatible, src/version_compatibility.cpp) */
static const char port_game_build[] = "02.09.27.09809";

/* the shared files, in the order of a header's bytes for them
   (cache_file_slot_from_type, src/cache_file_slots.cpp) */
static const char *const port_shared_maps[] = {"mainmenu.map", "shared.map", "single_player_shared.map"};
#define SHARED_MAPS (sizeof(port_shared_maps) / sizeof(port_shared_maps[0]))

struct port_map_pack
{
	char name[16];               /* its folder's name for the game */
	char folder[PORT_PATH_SIZE]; /* its folder on the host */
	const char *fault;           /* what is wrong with it, or NULL */
	int same_as;                 /* the number of the pack that has the same map, which the game gets alone; 0: none */
	int hidden;                  /* the menu hides its map until the campaign's last level */
};

struct port_map_packs
{
	struct port_map_pack *packs;
	int count, room;
};

/* the packs of the last search. The game opens files on a thread of its own */
static struct port_map_packs port_packs;
static int port_packs_searched;
static pthread_mutex_t port_packs_lock = PTHREAD_MUTEX_INITIALIZER;

static unsigned long port_word_at(const unsigned char *bytes)
{
	return bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 | (unsigned long)bytes[3] << 24;
}

/* ---- folders ---- */

/* the names in a folder, in the order of their letters */
struct port_names
{
	char **names;
	int count;
};

static int port_name_compare(const void *a, const void *b)
{
	const int order = strcasecmp(*(char *const *)a, *(char *const *)b);
	return order ? order : strcmp(*(char *const *)a, *(char *const *)b);
}

static void port_names_free(struct port_names *names)
{
	while (names->count)
		free(names->names[--names->count]);
	free(names->names);
	names->names = NULL;
}

/* no names where the folder is missing or does not open. Hidden ones are left out */
static struct port_names port_names_in(const char *folder)
{
	struct port_names names = {NULL, 0};
	DIR *directory = opendir(folder);
	struct dirent *entry;
	while (directory && (entry = readdir(directory)) != NULL)
	{
		char **more;
		const size_t size = strlen(entry->d_name) + 1;
		if (entry->d_name[0] == '.')
			continue;
		more = (char **)realloc(names.names, (size_t)(names.count + 1) * sizeof(*more));
		if (!more)
			break;
		names.names = more;
		if ((names.names[names.count] = (char *)malloc(size)) == NULL)
			break;
		memcpy(names.names[names.count++], entry->d_name, size);
	}
	if (directory)
		closedir(directory);
	if (names.count)
		qsort(names.names, (size_t)names.count, sizeof(*names.names), port_name_compare);
	return names;
}

/* puts "FOLDER/NAME" into PATH; 0 when it does not fit */
static int port_join(char *path, const char *folder, const char *name)
{
	const int length = snprintf(path, PORT_PATH_SIZE, "%s/%s", folder, name);
	return length > 0 && length < PORT_PATH_SIZE;
}

static int port_is_folder(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

/* the path of a file in a folder, in whatever case its name has there; 0 when it is not there */
static int port_file_in(const char *folder, const char *name, char *path)
{
	struct port_names names = port_names_in(folder);
	int i;
	for (i = 0; i < names.count && strcasecmp(names.names[i], name) != 0; i++)
		;
	i = i < names.count && port_join(path, folder, names.names[i]) && !port_is_folder(path);
	port_names_free(&names);
	return i;
}

/* the first SIZE bytes of a file, and its whole length; how many were read, -1 when it does not open */
static long port_read_start(const char *path, unsigned char *bytes, size_t size, unsigned long long *length)
{
	struct stat status;
	size_t used = 0;
	const int file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
		return -1;
	while (used < size)
	{
		const long got = (long)read(file, bytes + used, size - used);
		if (got <= 0)
			break;
		used += (size_t)got;
	}
	if (length)
		*length = fstat(file, &status) == 0 ? (unsigned long long)status.st_size : 0;
	close(file);
	return (long)used;
}

/* ---- what is wrong with a pack ---- */

/* the game's sum of a patch.lvl, which counts the sum's own place as 0
   (map_file_checksum_valid; crc32_add_bytes, src/crc.cpp) */
static unsigned long port_patch_sum(const unsigned char *patch)
{
	uint32_t sum = 0xffffffffu;
	int i, bit;
	for (i = 0; i < PATCH_BYTES; i++)
	{
		sum ^= i >= PATCH_SUM && i < PATCH_SUM + 4 ? 0 : patch[i];
		for (bit = 0; bit < 8; bit++)
			sum = sum & 1 ? sum >> 1 ^ 0xedb88320u : sum >> 1;
	}
	return sum;
}

/* whether the game takes this patch.lvl, by its own rules; else why not */
static const char *port_patch_fault(const unsigned char *patch, long length)
{
	if (length < 0)
		return "its " PORT_PATCH_NAME " cannot be opened";
	if (length < PATCH_BYTES)
		return "its " PORT_PATCH_NAME " is cut short";
	if (port_word_at(patch) != PATCH_TYPE)
		return "its " PORT_PATCH_NAME " is of another version than this game reads";
	if (port_word_at(patch + PATCH_KIND) != PATCH_NEW_MAP)
		return "its " PORT_PATCH_NAME " is of another kind than a new map";
	if (port_word_at(patch + PATCH_SUM) != port_patch_sum(patch))
		return "its " PORT_PATCH_NAME " is damaged, by the sum in it";
	return NULL;
}

/* whether the map was made for the shared files of the player's own copy: the
   header names the time each was made (cache_copy_advance, step 4) */
static int port_map_fits_shared(const unsigned char *header)
{
	unsigned char shared[MAP_HEADER_BYTES];
	char console_path[64], path[PORT_PATH_SIZE];
	size_t i;
	for (i = 0; i < SHARED_MAPS; i++)
	{
		if (!header[MAP_NEEDS + i])
			continue;
		snprintf(console_path, sizeof(console_path), "d:\\maps\\%s", port_shared_maps[i]);
		if (port_host_path(console_path, path, sizeof(path)) == 0 &&
			port_read_start(path, shared, sizeof(shared), NULL) == MAP_HEADER_BYTES &&
			memcmp(header + MAP_NEEDED + i * MAP_TIME_BYTES, shared + MAP_MADE, MAP_TIME_BYTES) != 0)
			return 0;
	}
	return 1;
}

/* what would keep the game from playing the map, by its header alone. The menu
   lists the map all the same, as on the console */
static const char *port_map_fault(const char *path)
{
	unsigned char header[MAP_HEADER_BYTES];
	unsigned long long length;
	const long got = port_read_start(path, header, sizeof(header), &length);
	if (got < 0)
		return "its map cannot be opened";
	if (got < MAP_HEADER_BYTES)
		return "its map is cut short";
	if (memcmp(header, "daeh", 4) != 0 || memcmp(header + MAP_FOOTER, "toof", 4) != 0)
		return "its map is no map file";
	if (port_word_at(header + MAP_VERSION) != MAP_THIS_VERSION)
		return "its map is of another version of the map files";
	if (strncmp((const char *)header + MAP_BUILD, port_game_build, MAP_BUILD_BYTES) != 0)
		return "its map is of another build of the game";
	if (port_word_at(header + MAP_LENGTH) > MAP_LARGEST)
		return "its map is larger than this game takes";
	if (length < port_word_at(header + MAP_LENGTH))
		return "its map is cut short";
	if (!port_map_fits_shared(header))
		return "its map was made for other shared map files than the ones in the maps folder";
	return NULL;
}

/* the name of the map's file, as the game makes it of the path in patch.lvl: the last part, up to its first dot */
static void port_map_file_name(const unsigned char *patch, char *name, size_t size)
{
	char path[PATCH_MAP_PATH_BYTES];
	const char *last;
	memcpy(path, patch + PATCH_MAP_PATH, sizeof(path));
	path[sizeof(path) - 1] = 0;
	last = strrchr(path, '\\');
	last = last ? last + 1 : path;
	snprintf(name, size, "%.*s.map", (int)strcspn(last, "."), last);
}

/* ---- the search ---- */

/* a pack whose folder is known: its name for the game, and what is wrong with it */
static void port_pack_look(struct port_map_packs *found, struct port_map_pack *pack, unsigned char *patch)
{
	const int number = (int)(pack - found->packs) + 1;
	char path[PORT_PATH_SIZE], file_name[PATCH_MAP_PATH_BYTES + 8];
	int i;
	/* the game reads its patch.lvl, and refuses it */
	snprintf(pack->name, sizeof(pack->name), "refused%d", number);
	if (!port_file_in(pack->folder, PORT_PATCH_NAME, path))
	{
		pack->fault = "there is no " PORT_PATCH_NAME " in it";
		return;
	}
	pack->fault = port_patch_fault(patch, port_read_start(path, patch, PATCH_BYTES, NULL));
	if (pack->fault)
		return;
	snprintf(pack->name, sizeof(pack->name), "%08lx", port_word_at(patch + PATCH_MAP_ID));
	for (i = 0; i < number - 1 && !pack->same_as; i++)
		if (!found->packs[i].same_as && strcmp(found->packs[i].name, pack->name) == 0)
			pack->same_as = i + 1;
	pack->hidden = (patch[PATCH_FLAGS] & PATCH_HIDDEN) != 0;
	port_map_file_name(patch, file_name, sizeof(file_name));
	pack->fault = port_file_in(pack->folder, file_name, path) ? port_map_fault(path) : "its map is missing";
}

static void port_packs_add(struct port_map_packs *found, const char *folder, unsigned char *patch)
{
	if (found->count == found->room)
	{
		const int room = found->room * 2 + 16;
		struct port_map_pack *more = (struct port_map_pack *)realloc(found->packs, (size_t)room * sizeof(*more));
		if (!more)
			return;
		found->packs = more;
		found->room = room;
	}
	memset(&found->packs[found->count], 0, sizeof(*found->packs));
	snprintf(found->packs[found->count].folder, PORT_PATH_SIZE, "%s", folder);
	port_pack_look(found, &found->packs[found->count++], patch);
}

/* the packs in one folder: each folder in it, or, where that has no patch.lvl, those in it that have one */
static void port_packs_in(struct port_map_packs *found, const char *content, unsigned char *patch)
{
	struct port_names names = port_names_in(content);
	char folder[PORT_PATH_SIZE], deeper[PORT_PATH_SIZE], path[PORT_PATH_SIZE];
	int i, j;
	for (i = 0; i < names.count; i++)
	{
		const int before = found->count;
		if (!port_join(folder, content, names.names[i]) || !port_is_folder(folder))
			continue;
		if (!port_file_in(folder, PORT_PATCH_NAME, path))
		{
			struct port_names inner = port_names_in(folder);
			for (j = 0; j < inner.count; j++)
				if (port_join(deeper, folder, inner.names[j]) && port_is_folder(deeper) &&
					port_file_in(deeper, PORT_PATCH_NAME, path))
					port_packs_add(found, deeper, patch);
			port_names_free(&inner);
		}
		if (found->count == before)
			port_packs_add(found, folder, patch);
	}
	port_names_free(&names);
}

/* looks through both places anew. Whether there is a folder for packs at all */
static int port_packs_search(void)
{
	static const char *const places[] = {"d:\\content", "t:\\content"};
	struct port_map_packs found = {NULL, 0, 0};
	unsigned char *patch = (unsigned char *)malloc(PATCH_BYTES);
	char content[PORT_PATH_SIZE];
	int there = 0;
	size_t i;
	for (i = 0; patch && i < sizeof(places) / sizeof(places[0]); i++)
		if (port_host_path(places[i], content, sizeof(content)) == 0 && port_is_folder(content))
		{
			there = 1;
			port_packs_in(&found, content, patch);
		}
	free(patch);
	pthread_mutex_lock(&port_packs_lock);
	free(port_packs.packs);
	port_packs = found;
	port_packs_searched = 1;
	pthread_mutex_unlock(&port_packs_lock);
	return there;
}

size_t port_map_pack_path(const char *console_path, char *folder, size_t size)
{
	const size_t place = sizeof(PORT_PACKS_PLACE) - 1;
	size_t length, taken = 0;
	int i, searched;
	if (strncmp(console_path, PORT_PACKS_PLACE, place) != 0)
		return 0;
	pthread_mutex_lock(&port_packs_lock);
	searched = port_packs_searched;
	pthread_mutex_unlock(&port_packs_lock);
	/* the start asks for the pack of a kept copy before the game has searched (port_copies_compare, drives.c) */
	if (!searched)
		port_packs_search();
	length = strcspn(console_path + place, "\\");
	pthread_mutex_lock(&port_packs_lock);
	for (i = 0; i < port_packs.count && !taken; i++)
	{
		const struct port_map_pack *pack = &port_packs.packs[i];
		if (!pack->same_as && strlen(pack->name) == length && memcmp(pack->name, console_path + place, length) == 0 &&
			snprintf(folder, size, "%s", pack->folder) < (int)size)
			taken = place + length;
	}
	pthread_mutex_unlock(&port_packs_lock);
	return taken;
}

/* ---- the log's line ---- */

struct port_line
{
	char text[4096];
	size_t length;
};

/* adds words to a line, as far as they fit */
#define LINE_ADD(line, ...) \
	port_line_grown(&(line), snprintf((line).text + (line).length, sizeof((line).text) - (line).length, __VA_ARGS__))
static void port_line_grown(struct port_line *line, int length)
{
	const size_t room = sizeof(line->text) - line->length;
	line->length += length < 0 ? 0 : (size_t)length < room ? (size_t)length : room - 1;
}

/* how many packs there are, and each one's fault with its folder. Said again only when it has changed: the game
   searches each time it comes back to its menu */
static void port_packs_say(void)
{
	static uint32_t said;
	struct port_line line = {"", 0};
	uint32_t number = 2166136261u;
	int i, good = 0, hidden = 0, faulty = 0, for_game = 0;
	size_t at;
	for (i = 0; i < port_packs.count; i++)
	{
		const struct port_map_pack *pack = &port_packs.packs[i];
		good += !pack->fault && !pack->same_as;
		hidden += !pack->fault && !pack->same_as && pack->hidden;
		for_game += pack->name[0] != 'r' && !pack->same_as;
	}
	if (port_packs.count)
		LINE_ADD(line, "port runtime: map packs: %d found, %d of them good.", port_packs.count, good);
	else
		LINE_ADD(line, "port runtime: map packs: none found. Each needs a folder of its own in the folder content, with its "
			PORT_PATCH_NAME " and its map in it.");
	if (hidden)
		LINE_ADD(line, " The menu shows %d of them only to a player who has reached the campaign's last level.", hidden);
	if (for_game > PACK_PLACES)
		LINE_ADD(line, " The menu's list has room for %d.", PACK_PLACES);
	for (i = 0; i < port_packs.count; i++)
	{
		const struct port_map_pack *pack = &port_packs.packs[i];
		if ((!pack->fault && !pack->same_as) || ++faulty > PACKS_NAMED)
			continue;
		if (pack->same_as)
			LINE_ADD(line, " Pack %d: it has the same map as pack %d.", i + 1, pack->same_as);
		else
			LINE_ADD(line, " Pack %d: %s.", i + 1, pack->fault);
	}
	if (faulty > PACKS_NAMED)
		LINE_ADD(line, " And %d more like these.", faulty - PACKS_NAMED);
	/* the names of folders last: a report leaves out the rest of a line behind the first */
	at = line.length;
	for (i = 0, faulty = 0; i < port_packs.count && faulty < PACKS_NAMED; i++)
		if (port_packs.packs[i].fault || port_packs.packs[i].same_as)
			LINE_ADD(line, "%s %d is %s", faulty++ ? "," : " The folders:", i + 1, port_packs.packs[i].folder);
#ifdef _WIN32
	for (; at < line.length; at++)
		if (line.text[at] == '/')
			line.text[at] = '\\';
#endif
	for (at = 0; at < line.length; at++)
		number = (number ^ (unsigned char)line.text[at]) * 16777619u;
	if (number == said)
		return;
	said = number;
	/* whole, in one call: fprintf cuts a line at 1 KB on Windows */
	if (line.length + 1 < sizeof(line.text))
		strcpy(line.text + line.length, "\n");
	else
		line.text[line.length - 1] = '\n';
	fputs(line.text, stderr);
}

/* ---- the game's calls ---- */

/* a search the game has begun: the place of the next pack in the list */
struct port_content_search
{
	int next;
};

/* the next pack of a search; 0 at the end. content_find_first copies the display name, which the game shows nowhere:
   the folder's own, letter by letter */
static int port_content_next(struct port_content_search *search, XCONTENT_FIND_DATA *data)
{
	int found = 0;
	pthread_mutex_lock(&port_packs_lock);
	while (!found && search->next < port_packs.count)
	{
		const struct port_map_pack *pack = &port_packs.packs[search->next++];
		const char *shown = strrchr(pack->folder, '/');
		size_t i;
		if (pack->same_as)
			continue;
		memset(data, 0, sizeof(*data));
		snprintf(data->szContentDirectory, sizeof(data->szContentDirectory), PORT_PACKS_PLACE "%s", pack->name);
		for (i = 0, shown++; shown[i] && i + 1 < MAX_CONTENT_DISPLAY_NAME; i++)
			data->szDisplayName[i] = (unsigned char)shown[i];
		found = 1;
	}
	pthread_mutex_unlock(&port_packs_lock);
	return found;
}

/* "None" must fail with ERROR_FILE_NOT_FOUND and the end of the list with
   ERROR_NO_MORE_FILES: content_find_first and content_find_next
   (src/online_feedback.cpp) take any other error as a failed read, and the main
   menu then says so. The game asks for t: alone, and passes 0 as flags. */
PORT_EXPORT(XFindFirstContent, "_XFindFirstContent@12");
HANDLE WINAPI port_XFindFirstContent(const char *root, DWORD flags, XCONTENT_FIND_DATA *data)
{
	struct port_content_search *search;
	HANDLE handle;
	(void)flags;
	if (!root || port_path_drive(root) != 't')
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	if (port_packs_search())
		port_packs_say();
	search = (struct port_content_search *)calloc(1, sizeof(*search));
	if (!search || !port_content_next(search, data))
	{
		free(search);
		port_set_error(ERROR_FILE_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}
	handle = port_handle_new(PORT_HANDLE_CONTENT_FIND, search, free);
	if (!handle)
	{
		free(search);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

PORT_EXPORT(XFindNextContent, "_XFindNextContent@8");
BOOL WINAPI port_XFindNextContent(HANDLE handle, XCONTENT_FIND_DATA *data)
{
	struct port_content_search *search = (struct port_content_search *)port_handle_hold(handle, PORT_HANDLE_CONTENT_FIND);
	BOOL more;
	if (!search)
		return FALSE;
	more = port_content_next(search, data);
	port_handle_drop(handle);
	if (!more)
		port_set_error(ERROR_NO_MORE_FILES);
	return more;
}
