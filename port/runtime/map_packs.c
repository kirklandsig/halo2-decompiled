/* port/runtime/map_packs.c: the map packs that a player already owns, for the
   game's own search for downloaded content (port/docs/map_packs.md).

   The game takes a package for one map: a folder with patch.lvl, which has the
   map's number, its words and its picture, and with the map's own file. A
   player's pack may bring several maps. Then its patch_v3.lvl holds a record
   like a patch.lvl for each. So this file finds the packs in the folders named
   "content", or some folders deeper, as a copy of a whole drive has them, and
   gives the game a package for each record in them.

   Start at port_packs_search. It searches both content folders.
   port_pack_look reads one pack and finds its records. port_pack_record
   decides which records become packages for the game.

   The log says what was found. After a line on all the packs comes a line
   "fault: pack 3: ..." for each one with a map that cannot be played: what is
   wrong and what to do. A player sees these after the game (launch_windows.c,
   linux/play.sh), and before it from the check of the PC, which has the program
   look at the packs too (HALO2_PORT_DATA_CHECK). */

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
#include "host_settings.h"

#define PORT_PATH_SIZE 1024
#define PORT_PATCH_NAME "patch.lvl"
#define PORT_PATCHES_NAME "patch_v3.lvl"
/* what stands before a package's name in the paths the game has of it */
#define PORT_PACKS_PLACE "t:\\content\\"

enum
{
	/* a record: patch.lvl (s_map_package, src/multiplayer_map_packages.cpp) */
	PATCH_BYTES = 0x2d3fc,
	PATCH_SUM = 0x4,
	PATCH_KIND = 0x8,
	PATCH_MAP_PATH = 0xc,
	PATCH_MAP_PATH_BYTES = 0x100,
	PATCH_MAP_ID = 0x10c,
	PATCH_FLAGS = 0xc58,
	PATCH_TYPE = 2,    /* the type of file that the game takes for one */
	PATCH_NEW_MAP = 1, /* the one kind of package it knows */
	PATCH_HIDDEN = 1,  /* the flag of a map that the menu can hide (c_custom_game_maps_list, src/profile_and_variant_screens.cpp) */
	PATCH_MOST = 64,   /* of a longer file only so many records are looked at */
	/* a map's header (include/map_tags_and_load_progress.h and s_copy_header_view, include/cache_copy_globals.h) */
	MAP_HEADER_BYTES = 0x800,
	MAP_VERSION = 0x4,
	MAP_LENGTH = 0x8,
	MAP_BUILD = 0x120,
	MAP_BUILD_BYTES = 0x20,
	MAP_NEEDS = 0x174,  /* a byte for each shared file: whether the map goes with it */
	MAP_MADE = 0x178,   /* when the map was made */
	MAP_NEEDED = 0x180, /* when each of the shared files was made that it goes with */
	MAP_TIME_BYTES = 8,
	MAP_FOOTER = 0x7fc,
	MAP_THIS_VERSION = 8,
	/* the largest multiplayer map (cache_file_get_maximum_size, src/cache_file_size_limits.cpp) */
	MAP_LARGEST = 0x5000000,
	/* the menu's list has 50 places, and the disc's own maps take 12 */
	PACK_PLACES = 38,
	/* so many folders below the folder content a pack is still found (the app has the same number: packDepth,
	   android/app/java/GameFiles.java) */
	PACK_DEPTH = 4,
	/* and so many further ones are looked through for one that lies too deep, to tell the player */
	PACK_DEPTH_TOLD = 4
};

/* the build whose maps the game loads (version_is_compatible, src/version_compatibility.cpp) */
static const char port_game_build[] = "02.09.27.09809";

/* the shared files, in the order of a header's bytes for them
   (cache_file_slot_from_type, src/cache_file_slots.cpp) */
static const char *const port_shared_maps[] = {"mainmenu.map", "shared.map", "single_player_shared.map"};
#define SHARED_MAPS (sizeof(port_shared_maps) / sizeof(port_shared_maps[0]))

/* what can be wrong with a pack. Of several faults the player hears of the first in this list */
enum port_pack_fault
{
	PACK_IS_TOO_DEEP,
	PACK_IS_PACKED,
	PACK_LACKS_LIST,
	PACK_IS_SHUT,
	PACK_LIST_IS_BAD,
	PACK_LACKS_MAP,
	PACK_MAP_IS_BAD,
	PACK_IS_OF_OTHER_VERSION,
	PACK_IS_OF_OTHER_DISC,
	PACK_HAS_NO_PLACE,
	PACK_IS_GOOD
};

static const char *const port_fault_words[] = {
	[PACK_IS_TOO_DEEP] = "it lies too many folders deep. Move the folder that has " PORT_PATCH_NAME " straight into the folder "
		"content.",
	[PACK_IS_PACKED] = "it is still packed into one file, such as a ZIP. Unpack that file, so that " PORT_PATCH_NAME " and the maps "
		"lie in this folder.",
	[PACK_LACKS_LIST] = "there is no " PORT_PATCH_NAME " in it. Copy the pack again, with all its files, or take the folder out if it "
		"is none.",
	[PACK_IS_SHUT] = "a file of it may not be opened. Give your account the right to read it, or copy the pack again.",
	[PACK_LIST_IS_BAD] = "its " PORT_PATCH_NAME " or " PORT_PATCHES_NAME " is damaged, or of a kind that this version of the "
		"game does not know. Copy the pack again, with all its files.",
	[PACK_LACKS_MAP] = "the file of one of its maps is missing. Copy the pack again, with all its files.",
	[PACK_MAP_IS_BAD] = "the file of one of its maps is not whole. Copy the pack again.",
	[PACK_IS_OF_OTHER_VERSION] = "one of its maps is for another version of the game than your disc's, and no match on it can "
		"begin. Take the pack out, or play its other maps.",
	[PACK_IS_OF_OTHER_DISC] = "one of its maps goes with other shared map files than the ones in your maps folder, and no "
		"match on it can begin. Take the pack out, or play its other maps.",
	[PACK_HAS_NO_PLACE] = "the menu has no place left for all its maps. Take out a pack that you do not play."
};

/* What the game gets for one map. Its name is made of the map's number, as in
   "t:\content\0001117d", and behind it lie the record, as patch.lvl, and the
   files of the pack's folder. That folder's own name would not do: the game ends
   a map's name at the first dot of the whole path (map_name_from_path,
   src/cache_copy_requests.cpp), and in a system link match the host sends the
   path to the others, where each player names folders as they like */
struct port_package
{
	char name[16];               /* its folder's name for the game */
	char folder[PORT_PATH_SIZE]; /* the pack's folder on the host */
	char patch[PORT_PATH_SIZE];  /* the file there with its record; empty for a package that the game is to refuse */
	long start;                  /* where the record begins in that file */
	int pack;                    /* the number of its pack in the log */
	int has_map;                 /* the map's file is there */
	int hidden, placed, no_place; /* what it was counted as in port_packs */
};

/* whole lines for the log, and how many more there was no room for */
struct port_lines
{
	char text[16384];
	size_t length;
	int left_out;
};

/* who looks for packs */
enum port_packs_asker
{
	ASKED_BY_START, /* for the pack of a kept copy: the log hears nothing */
	ASKED_BY_CHECK, /* the look at the player's files, for the log: there is no game yet, and no list of its maps */
	ASKED_BY_GAME   /* the game's own search, with that list at hand */
};

/* one look for packs: the packages for the game, and the log's lines on them */
struct port_packs
{
	struct port_package *packages;
	int count, room;
	enum port_packs_asker asker;
	int packs, refused;               /* how many packs there are, and how many the game is to refuse */
	int maps, good, hidden, no_place; /* the maps passed to the game, and what becomes of them */
	int placed;                       /* how many of the menu's free places they take */
	struct port_lines faults, facts;
};

/* The game's search in its list for a map's number (level_find_multiplayer_map,
   src/level_catalog.cpp): the address of the entry, or 0. Only while the game asks
   for the packages is there a list, and it has the disc's own maps alone. By the game's name
   and defined weakly, as its screens in gamepad_script_screens.h: a program without
   the game has no list. */
port_game_address __attribute__((fastcall)) port_map_on_disc(LONG map)
	__asm__("?level_find_multiplayer_map@@Y" PORT_CC("I") "PAUs_multiplayer_level_entry@@J@Z") __attribute__((weak));
port_game_address __attribute__((fastcall)) port_map_on_disc(LONG map)
{
	(void)map;
	return 0;
}

/* the last look, NULL before the first. The game opens files on a thread of its own */
static struct port_packs *port_packs;
static pthread_mutex_t port_packs_lock = PTHREAD_MUTEX_INITIALIZER;

static unsigned long port_word_at(const unsigned char *bytes)
{
	return bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 | (unsigned long)bytes[3] << 24;
}

/* ---- files and folders ---- */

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

/* Lists the names in a folder in sorted order, leaving out those beginning with a dot.
   Returns an empty list if the folder is missing or cannot be opened. */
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

/* takes a name out of a list, if it is in it. The last one gets its place */
static void port_names_take_out(struct port_names *names, const char *name)
{
	int i;
	for (i = 0; i < names->count && strcmp(names->names[i], name) != 0; i++)
		;
	if (i == names->count)
		return;
	free(names->names[i]);
	names->names[i] = names->names[--names->count];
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
	int i, there;
	for (i = 0; i < names.count && strcasecmp(names.names[i], name) != 0; i++)
		;
	there = i < names.count && port_join(path, folder, names.names[i]) && !port_is_folder(path);
	port_names_free(&names);
	return there;
}

static int port_ends_in(const char *name, const char *ending)
{
	const char *dot = strrchr(name, '.');
	return dot && strcasecmp(dot, ending) == 0;
}

/* the names in a folder that are a map's */
static struct port_names port_maps_in(const char *folder)
{
	struct port_names names = port_names_in(folder);
	int i, maps = 0;
	for (i = 0; i < names.count; i++)
	{
		if (port_ends_in(names.names[i], ".map"))
			names.names[maps++] = names.names[i];
		else
			free(names.names[i]);
	}
	names.count = maps;
	return names;
}

static int port_has_maps(const char *folder)
{
	struct port_names maps = port_maps_in(folder);
	const int count = maps.count;
	port_names_free(&maps);
	return count != 0;
}

/* whether a file has others packed into it, by its name */
static int port_is_archive(const char *name)
{
	return port_ends_in(name, ".zip") || port_ends_in(name, ".rar") || port_ends_in(name, ".7z");
}

static unsigned long long port_file_length(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0 ? (unsigned long long)status.st_size : 0;
}

/* the first SIZE bytes of a file: how many were read, -1 when it does not open */
static long port_read_start(const char *path, unsigned char *bytes, size_t size)
{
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
	close(file);
	return (long)used;
}

/* ---- the log's lines ----

   They have numbers and plain words, so that a player's report answers a
   helper's questions. A folder's name stands at the end of a line alone: a
   report leaves out what follows one (windows/report.c, linux/check-pc.sh,
   android/app/java/Report.java). */

/* one line as it grows; a folder's whole path fits into it */
struct port_line
{
	char text[PORT_PATH_SIZE + 1024];
	size_t length;
};

/* adds words to a line, as far as they fit */
#define LINE_ADD(line, ...) \
	port_line_grown((line), snprintf((line)->text + (line)->length, sizeof((line)->text) - (line)->length, __VA_ARGS__))
static void port_line_grown(struct port_line *line, int length)
{
	const size_t room = sizeof(line->text) - line->length;
	line->length += length < 0 ? 0 : (size_t)length < room ? (size_t)length : room - 1;
}

#define PORT_SAYS "port runtime: map packs: "

/* puts a line behind the others. From the first with no room on they are only counted */
static void port_line_end(struct port_lines *lines, const struct port_line *line)
{
	const size_t room = sizeof(lines->text) - lines->length;
	if (!lines->left_out && sizeof(PORT_SAYS) + line->length + 1 < room)
		lines->length += (size_t)snprintf(lines->text + lines->length, room, PORT_SAYS "%s\n", line->text);
	else
		lines->left_out++;
}

/* the ending of a word for so many */
static const char *port_plural(int count)
{
	return count == 1 ? "" : "s";
}

/* the line in front of the others: what there is in all */
static void port_line_first(const struct port_packs *found, struct port_line *line)
{
	const int left_out = found->faults.left_out + found->facts.left_out;
	line->length = 0;
	if (!found->packs)
	{
		LINE_ADD(line, "none found.");
		if (!found->faults.length)
			LINE_ADD(line, " Each needs a folder of its own in the folder content, with all its files in it: " PORT_PATCH_NAME ", "
				PORT_PATCHES_NAME " where it has one, and its maps.");
		return;
	}
	LINE_ADD(line, "%d found with %d map%s, %d of them good.", found->packs, found->maps, port_plural(found->maps), found->good);
	if (found->hidden)
		LINE_ADD(line, " The menu hides %d until the player has reached the campaign's last level.", found->hidden);
	if (found->no_place)
		LINE_ADD(line, " The menu has %d places for them, and none for %d.", PACK_PLACES, found->no_place);
	if (found->refused)
		LINE_ADD(line, " Something is wrong with %d of the packs, and the menu says so.", found->refused);
	if (left_out)
		LINE_ADD(line, " %d line%s on them are left out here.", left_out, port_plural(left_out));
}

/* Logs the map pack counts and as many fault and pack details as fit. Repeats the report only when it changes,
   since the game searches each time it returns to its menu. */
static void port_packs_say(const struct port_packs *found)
{
	static char *said;
	const size_t size = sizeof(struct port_line) + found->faults.length + found->facts.length;
	struct port_line first;
	char *text = (char *)malloc(size);
	if (!text)
		return;
	port_line_first(found, &first);
	/* (whole, in one call: fprintf cuts a text at 1 KB on Windows) */
	snprintf(text, size, PORT_SAYS "%s\n%s%s", first.text, found->faults.text, found->facts.text);
	if (said && strcmp(said, text) == 0)
	{
		free(text);
		return;
	}
	free(said);
	said = text;
#ifdef PORT_APP
	port_app_keep(text); /* the app's log is short, and a match would push these lines out */
#else
	fputs(text, stderr);
#endif
}

/* ---- the packages ---- */

/* a new package for the game, of the pack that is looked at; NULL without memory */
static struct port_package *port_package_add(struct port_packs *found, const char *name, const char *folder)
{
	struct port_package *package;
	if (found->count == found->room)
	{
		const int room = found->room * 2 + 16;
		struct port_package *more = (struct port_package *)realloc(found->packages, (size_t)room * sizeof(*more));
		if (!more)
			return NULL;
		found->packages = more;
		found->room = room;
	}
	package = &found->packages[found->count++];
	memset(package, 0, sizeof(*package));
	snprintf(package->name, sizeof(package->name), "%s", name);
	snprintf(package->folder, sizeof(package->folder), "%s", folder);
	package->pack = found->packs;
	return package;
}

static struct port_package *port_package_named(const struct port_packs *found, const char *name, size_t length)
{
	int i;
	for (i = 0; i < found->count; i++)
		if (strlen(found->packages[i].name) == length && memcmp(found->packages[i].name, name, length) == 0)
			return &found->packages[i];
	return NULL;
}

/* ---- a map's file ---- */

static uint64_t port_time_at(const unsigned char *bytes)
{
	return port_word_at(bytes) | (uint64_t)port_word_at(bytes + 4) << 32;
}

/* whether the map was made for the shared files of the player's own copy: the
   header names the time each was made (cache_copy_advance, step 4) */
static int port_say_shared(struct port_line *line, const unsigned char *header)
{
	const uint64_t units_per_second = 10000000; /* file times count 100 ns units */
	const uint64_t day = 86400ull * units_per_second;
	unsigned char shared[MAP_HEADER_BYTES];
	char console_path[64], path[PORT_PATH_SIZE];
	int fits = 1;
	size_t i;
	for (i = 0; i < SHARED_MAPS; i++)
	{
		const uint64_t needed = port_time_at(header + MAP_NEEDED + i * MAP_TIME_BYTES);
		uint64_t here;
		if (!header[MAP_NEEDS + i])
			continue;
		snprintf(console_path, sizeof(console_path), "d:\\maps\\%s", port_shared_maps[i]);
		if (port_host_path(console_path, path, sizeof(path)) != 0 ||
			port_read_start(path, shared, sizeof(shared)) != MAP_HEADER_BYTES)
		{
			LINE_ADD(line, ", needs %s, which cannot be read", port_shared_maps[i]);
			fits = 0;
			continue;
		}
		here = port_time_at(shared + MAP_MADE);
		if (needed == here)
			continue;
		LINE_ADD(line, ", needs a %s %lu days %s than the one here", port_shared_maps[i],
			(unsigned long)((needed > here ? needed - here : here - needed) / day), needed > here ? "newer" : "older");
		fits = 0;
	}
	if (fits)
		LINE_ADD(line, ", goes with the shared files here");
	return fits;
}

/* keeps of two faults the one that the player hears of */
static void port_blame(enum port_pack_fault *fault, enum port_pack_fault found)
{
	if (found < *fault)
		*fault = found;
}

/* what a map's header tells of whether the game can play it. The menu lists
   the map all the same, as on the console */
static enum port_pack_fault port_say_map(struct port_line *line, const char *path)
{
	unsigned char header[MAP_HEADER_BYTES];
	const unsigned long long length = port_file_length(path);
	const long got = port_read_start(path, header, sizeof(header));
	unsigned long whole, version;
	enum port_pack_fault fault = PACK_IS_GOOD;
	LINE_ADD(line, " Its file has %llu bytes", length);
	if (got < MAP_HEADER_BYTES || memcmp(header, "daeh", 4) != 0 || memcmp(header + MAP_FOOTER, "toof", 4) != 0)
	{
		LINE_ADD(line, got < 0 ? " and cannot be opened." : " and is no map file.");
		return got < 0 ? PACK_IS_SHUT : PACK_MAP_IS_BAD;
	}
	whole = port_word_at(header + MAP_LENGTH);
	version = port_word_at(header + MAP_VERSION);
	if (length < whole)
	{
		LINE_ADD(line, " and is cut short: it should have %lu", whole);
		port_blame(&fault, PACK_MAP_IS_BAD);
	}
	if (whole > MAP_LARGEST)
	{
		LINE_ADD(line, ", more than the %lu this game takes", (unsigned long)MAP_LARGEST);
		port_blame(&fault, PACK_IS_OF_OTHER_VERSION);
	}
	LINE_ADD(line, ", version %lu", version);
	if (version != MAP_THIS_VERSION)
	{
		LINE_ADD(line, " where this game takes %d", MAP_THIS_VERSION);
		port_blame(&fault, PACK_IS_OF_OTHER_VERSION);
	}
	/* (which other build is not said: a report has no words out of the game's files) */
	if (strncmp((const char *)header + MAP_BUILD, port_game_build, MAP_BUILD_BYTES) == 0)
		LINE_ADD(line, ", this game's build");
	else
	{
		LINE_ADD(line, ", another build of the game");
		port_blame(&fault, PACK_IS_OF_OTHER_VERSION);
	}
	if (!port_say_shared(line, header))
		port_blame(&fault, PACK_IS_OF_OTHER_DISC);
	LINE_ADD(line, ".");
	return fault;
}

/* ---- a pack ---- */

/* the pack that is looked at */
struct port_pack
{
	const char *folder;
	char patch[PORT_PATH_SIZE]; /* its file with records */
	int several;                /* that is patch_v3.lvl */
	unsigned char *bytes;       /* the file's */
	long length;
	int map_files;             /* the maps in the folder */
	struct port_names unnamed; /* those of them that no record has named so far */
	int records;
	int refused; /* the game is to say that something is wrong with it */
	enum port_pack_fault fault;
};

/* the game's sum over a record, which counts the sum's own place as 0
   (map_file_checksum_valid; crc32_add_bytes, src/crc.cpp) */
static int port_sum_is_right(const unsigned char *record, long length)
{
	uint32_t sum = 0xffffffffu;
	long i;
	int bit;
	for (i = 0; i < length; i++)
	{
		sum ^= i >= PATCH_SUM && i < PATCH_SUM + 4 ? 0 : record[i];
		for (bit = 0; bit < 8; bit++)
			sum = sum & 1 ? sum >> 1 ^ 0xedb88320u : sum >> 1;
	}
	return port_word_at(record + PATCH_SUM) == sum;
}

/* whether the game would take the bytes at AT for a whole patch.lvl */
static int port_is_record(const struct port_pack *pack, long at)
{
	const unsigned char *bytes = pack->bytes + at;
	return pack->length - at >= PATCH_BYTES && port_word_at(bytes) == PATCH_TYPE &&
		port_word_at(bytes + PATCH_KIND) == PATCH_NEW_MAP && port_sum_is_right(bytes, PATCH_BYTES);
}

/* Logs the bytes skipped from AT up to END and decides whether to mark
   the pack for refusal. A gap large enough for a record counts as a fault.
   So does a shorter gap at the end of the file if it extends past
   PATCH_MAP_PATH and starts with the expected file type.
   The log also reports whether the checksum matches a different length.
   A later version of the game may use longer records. */
static void port_pack_no_record(struct port_packs *found, struct port_pack *pack, long at, long end)
{
	const unsigned char *bytes = pack->bytes + at;
	const long length = end - at;
	struct port_line line = {"", 0};
	LINE_ADD(&line, "pack %d, byte %ld: %ld bytes are no record", found->packs, at, length);
	if (length > PATCH_MAP_PATH)
	{
		const long part = pack->map_files ? pack->length / pack->map_files : 0;
		LINE_ADD(&line, ": type %lu, kind %lu, ", port_word_at(bytes), port_word_at(bytes + PATCH_KIND));
		if (length < PATCH_BYTES)
			LINE_ADD(&line, "too short");
		else if (port_sum_is_right(bytes, PATCH_BYTES))
			LINE_ADD(&line, "sum right");
		else if (part > PATCH_MAP_PATH && part <= length && port_sum_is_right(bytes, part))
			LINE_ADD(&line, "sum right for %ld bytes", part);
		else if (port_sum_is_right(bytes, length))
			LINE_ADD(&line, "sum right for all of them");
		else
			LINE_ADD(&line, "sum wrong");
		if (length >= PATCH_BYTES || (end == pack->length && port_word_at(bytes) == PATCH_TYPE))
		{
			pack->refused = 1;
			port_blame(&pack->fault, PACK_LIST_IS_BAD);
		}
	}
	LINE_ADD(&line, ".");
	port_line_end(&found->facts, &line);
}

/* the name of the map's file, as the game makes it of the path in a record: the last part, up to its first dot */
static void port_map_file_name(const unsigned char *record, char *name, size_t size)
{
	char path[PATCH_MAP_PATH_BYTES];
	const char *last;
	memcpy(path, record + PATCH_MAP_PATH, sizeof(path));
	path[sizeof(path) - 1] = 0;
	last = strrchr(path, '\\');
	last = last ? last + 1 : path;
	snprintf(name, size, "%.*s.map", (int)strcspn(last, "."), last);
}

/* a package without its map's file gives way to another pack's with the same map: it is out of the counts, and its place
   in the list is the other's */
static void port_package_give_way(struct port_packs *found, struct port_package *package, const char *folder)
{
	found->maps--;
	found->hidden -= package->hidden;
	found->placed -= package->placed;
	found->no_place -= package->no_place;
	snprintf(package->folder, sizeof(package->folder), "%s", folder);
	package->pack = found->packs;
}

/* the record at AT: a package for the game, unless its file is not there or another pack has the same map. Of two such
   packs the first one with the map's file counts. (A pack of a single map without its file goes to the game all the
   same, as on the console) */
static void port_pack_record(struct port_packs *found, struct port_pack *pack, long at)
{
	const unsigned char *record = pack->bytes + at;
	const unsigned long map = port_word_at(record + PATCH_MAP_ID);
	struct port_package *same, *package;
	struct port_line line = {"", 0};
	char name[16], file_name[PATCH_MAP_PATH_BYTES + 8], path[PORT_PATH_SIZE];
	enum port_pack_fault fault = PACK_LACKS_MAP;
	int there;
	pack->records++;
	LINE_ADD(&line, "pack %d, byte %ld: type %d, kind %d, sum right, map %lu.", found->packs, at, PATCH_TYPE, PATCH_NEW_MAP, map);
	port_map_file_name(record, file_name, sizeof(file_name));
	there = port_file_in(pack->folder, file_name, path);
	if (there)
	{
		port_names_take_out(&pack->unnamed, strrchr(path, '/') + 1);
		fault = port_say_map(&line, path);
	}
	else
		LINE_ADD(&line, " Its file is not in the folder.");
	port_blame(&pack->fault, fault);
	snprintf(name, sizeof(name), "%08lx", map);
	same = port_package_named(found, name, strlen(name));
	if (same && (same->has_map || !there))
		LINE_ADD(&line, " Left out: pack %d has the same map.", same->pack);
	else if (!there && pack->several)
	{
		LINE_ADD(&line, " Left out.");
		pack->refused = 1;
	}
	else if ((package = same ? same : port_package_add(found, name, pack->folder)) != NULL)
	{
		const int hidden = (record[PATCH_FLAGS] & PATCH_HIDDEN) != 0;
		/* one with the number of a map of the disc takes that one's place, and no free one */
		const int needs_place = found->asker != ASKED_BY_GAME || !port_map_on_disc((LONG)map);
		if (same)
		{
			LINE_ADD(&line, " It takes the place of pack %d, which has the same map without its file.", same->pack);
			port_package_give_way(found, same, pack->folder);
		}
		snprintf(package->patch, sizeof(package->patch), "%s", pack->patch);
		package->start = at;
		package->has_map = there;
		package->no_place = needs_place && found->placed == PACK_PLACES;
		package->placed = needs_place && !package->no_place;
		package->hidden = hidden && !package->no_place;
		found->maps++;
		found->good += fault == PACK_IS_GOOD;
		found->placed += package->placed;
		found->no_place += package->no_place;
		if (package->no_place)
		{
			LINE_ADD(&line, " The menu has no place left for it.");
			port_blame(&pack->fault, PACK_HAS_NO_PLACE);
		}
		else if (hidden)
		{
			LINE_ADD(&line, " The menu hides it until the player has reached the campaign's last level.");
			found->hidden++;
		}
		else
			LINE_ADD(&line, " The menu lists it.");
		if (fault != PACK_IS_GOOD)
			LINE_ADD(&line, " No match on it can begin.");
	}
	port_line_end(&found->facts, &line);
}

/* Reads the pack's records and logs which files the folder contains.
   If patch_v3.lvl is present, reads up to PATCH_MOST records' worth of
   bytes from it and ignores patch.lvl. Otherwise reads at most one
   record from the start of patch.lvl, just as the game does. */
static void port_pack_read(struct port_packs *found, struct port_pack *pack)
{
	char alone[PORT_PATH_SIZE], shown[PORT_PATH_SIZE];
	const int has_patch = port_file_in(pack->folder, PORT_PATCH_NAME, alone);
	struct port_line line = {"", 0};
	pack->several = port_file_in(pack->folder, PORT_PATCHES_NAME, pack->patch);
	pack->unnamed = port_maps_in(pack->folder);
	pack->map_files = pack->unnamed.count;
	if (!pack->several && has_patch)
		snprintf(pack->patch, sizeof(pack->patch), "%s", alone);
	LINE_ADD(&line, "pack %d: ", found->packs);
	if (pack->several || has_patch)
	{
		const unsigned long long length = port_file_length(pack->patch);
		const unsigned long long most = (unsigned long long)PATCH_BYTES * (pack->several ? PATCH_MOST : 1);
		const size_t size = (size_t)(length < most ? length : most);
		LINE_ADD(&line, "%s has %llu bytes (%llu records and %llu bytes)", pack->several ? PORT_PATCHES_NAME : PORT_PATCH_NAME,
			length, length / PATCH_BYTES, length % PATCH_BYTES);
		pack->bytes = (unsigned char *)malloc(size + 1);
		pack->length = pack->bytes ? port_read_start(pack->patch, pack->bytes, size) : -1;
		if (pack->length < 0)
		{
			LINE_ADD(&line, " and cannot be opened");
			port_blame(&pack->fault, PACK_IS_SHUT);
		}
		if (pack->several && has_patch)
			LINE_ADD(&line, ", " PORT_PATCH_NAME " has %llu and is passed over", port_file_length(alone));
		else
			LINE_ADD(&line, ", there is no %s", pack->several ? PORT_PATCH_NAME : PORT_PATCHES_NAME);
	}
	else
	{
		LINE_ADD(&line, "there is no " PORT_PATCH_NAME " and no " PORT_PATCHES_NAME " in it");
		port_blame(&pack->fault, PACK_LACKS_LIST);
	}
	port_shown(pack->folder, shown, sizeof(shown));
	LINE_ADD(&line, "; %d map file%s. The folder: %s", pack->map_files, port_plural(pack->map_files), shown);
	port_line_end(&found->facts, &line);
}

/* Adds the pack's highest-priority fault and its folder to the fault log
   for the player. */
static void port_pack_say_fault(struct port_packs *found, const struct port_pack *pack)
{
	char shown[PORT_PATH_SIZE];
	struct port_line line = {"", 0};
	port_shown(pack->folder, shown, sizeof(shown));
	LINE_ADD(&line, "fault: pack %d: %s The folder: %s", found->packs, port_fault_words[pack->fault], shown);
	port_line_end(&found->faults, &line);
}

/* Builds the game's packages from a pack's records and checks the bytes between them.
   If the pack has content the search refuses, an extra empty package makes the game's menu report a problem.
   FAULT: what is known to be wrong with the folder already, or PACK_IS_GOOD. */
static void port_pack_look(struct port_packs *found, const char *folder, enum port_pack_fault fault)
{
	struct port_pack pack = {folder, "", 0, NULL, 0, 0, {NULL, 0}, 0, 0, fault};
	struct port_line line = {"", 0};
	char name[16];
	long at = 0;
	found->packs++;
	port_pack_read(found, &pack);
	while (at < pack.length)
	{
		long record = at;
		while (record < pack.length && !port_is_record(&pack, record))
			record++;
		if (record > at)
			port_pack_no_record(found, &pack, at, record);
		if (record < pack.length)
			port_pack_record(found, &pack, record);
		at = record + PATCH_BYTES;
	}
	free(pack.bytes);
	if (pack.records && pack.unnamed.count)
	{
		LINE_ADD(&line, "pack %d: no record names %d of its map files.", found->packs, pack.unnamed.count);
		port_line_end(&found->facts, &line);
	}
	port_names_free(&pack.unnamed);
	if (!pack.records)
	{
		pack.refused = 1;
		port_blame(&pack.fault, PACK_LIST_IS_BAD);
	}
	if (pack.refused)
	{
		found->refused++;
		snprintf(name, sizeof(name), "refused%d", found->packs);
		port_package_add(found, name, folder);
	}
	if (pack.fault != PACK_IS_GOOD)
		port_pack_say_fault(found, &pack);
}

/* ---- the search ---- */

static int port_is_pack(const char *folder)
{
	char path[PORT_PATH_SIZE];
	return port_file_in(folder, PORT_PATCHES_NAME, path) || port_file_in(folder, PORT_PATCH_NAME, path);
}

/* a folder that is a pack, or else the packs in the folders below it, DEEPER levels of them */
static void port_packs_below(struct port_packs *found, const char *folder, int deeper)
{
	struct port_names names;
	char inner[PORT_PATH_SIZE];
	int i;
	if (port_is_pack(folder))
	{
		port_pack_look(found, folder, PACK_IS_GOOD);
		return;
	}
	if (!deeper)
		return;
	names = port_names_in(folder);
	for (i = 0; i < names.count; i++)
		if (port_join(inner, folder, names.names[i]) && port_is_folder(inner))
			port_packs_below(found, inner, deeper - 1);
	port_names_free(&names);
}

/* Searches the folder and up to DEEPER levels below it to explain why
   the normal search finds no pack. Returns PACK_IS_TOO_DEEP if it finds
   a pack there. Otherwise returns PACK_IS_PACKED if it finds an archive,
   or PACK_IS_GOOD if it finds neither. */
static enum port_pack_fault port_pack_instead(const char *folder, int deeper)
{
	struct port_names names = port_names_in(folder);
	enum port_pack_fault fault = port_is_pack(folder) ? PACK_IS_TOO_DEEP : PACK_IS_GOOD;
	char inner[PORT_PATH_SIZE];
	int i;
	for (i = 0; i < names.count; i++)
	{
		if (port_is_archive(names.names[i]))
			port_blame(&fault, PACK_IS_PACKED);
		else if (deeper && port_join(inner, folder, names.names[i]) && port_is_folder(inner))
			port_blame(&fault, port_pack_instead(inner, deeper - 1));
	}
	port_names_free(&names);
	return fault;
}

/* the packs in a folder "content". One whose files lie in that folder itself, with none of its own, counts too. A
   folder there with no pack in it is looked at as one that lacks its files */
static void port_packs_in(struct port_packs *found, const char *content)
{
	const int before = found->packs;
	struct port_names names = port_names_in(content);
	struct port_line line = {"", 0};
	char folder[PORT_PATH_SIZE];
	int i, archives = 0;
	if (port_is_pack(content) || port_has_maps(content))
		port_pack_look(found, content, PACK_IS_GOOD);
	for (i = 0; i < names.count; i++)
	{
		const int here = found->packs;
		archives += port_is_archive(names.names[i]);
		if (!port_join(folder, content, names.names[i]) || !port_is_folder(folder))
			continue;
		port_packs_below(found, folder, PACK_DEPTH - 1);
		if (found->packs == here)
			port_pack_look(found, folder, port_pack_instead(folder, PACK_DEPTH - 1 + PACK_DEPTH_TOLD));
	}
	if (names.count && found->packs == before)
	{
		port_shown(content, folder, sizeof(folder));
		LINE_ADD(&line, "fault: there is no pack among these files. Each needs a folder of its own there, with all its files as they "
			"are, and not packed into one. The folder: %s", folder);
		port_line_end(&found->faults, &line);
	}
	else if (archives)
	{
		LINE_ADD(&line, "%d packed file%s, such as a ZIP, beside the packs. The game reads only what is unpacked.", archives,
			port_plural(archives));
		port_line_end(&found->facts, &line);
	}
	port_names_free(&names);
}

/* looks through both places anew: beside the maps folder of the player's copy of the game, and on the port's drive t:.
   Without a folder for packs in either the log hears nothing */
static void port_packs_search(enum port_packs_asker asker)
{
	static const char *const places[] = {"d:\\content", "t:\\content"};
	struct port_packs *found = (struct port_packs *)calloc(1, sizeof(*found)), *before;
	char content[PORT_PATH_SIZE];
	size_t i;
	int there = 0;
	if (!found)
		return;
	found->asker = asker;
	for (i = 0; i < sizeof(places) / sizeof(places[0]); i++)
		if (port_host_path(places[i], content, sizeof(content)) == 0 && port_is_folder(content))
		{
			there = 1;
			port_packs_in(found, content);
		}
	if (asker != ASKED_BY_START && there)
		port_packs_say(found);
	pthread_mutex_lock(&port_packs_lock);
	before = port_packs;
	port_packs = found;
	pthread_mutex_unlock(&port_packs_lock);
	if (before)
		free(before->packages);
	free(before);
}

/* a copy of the package that a console path leads into, and what follows its name there; 0 for any other path */
static int port_package_behind(const char *console_path, struct port_package *package, const char **rest)
{
	const size_t place = sizeof(PORT_PACKS_PLACE) - 1;
	const struct port_package *named = NULL;
	int searched;
	if (strncmp(console_path, PORT_PACKS_PLACE, place) != 0)
		return 0;
	pthread_mutex_lock(&port_packs_lock);
	searched = port_packs != NULL;
	pthread_mutex_unlock(&port_packs_lock);
	/* the start asks for the pack of a kept copy before the game has searched (port_copies_compare, map_copies.c) */
	if (!searched)
		port_packs_search(ASKED_BY_START);
	console_path += place;
	*rest = console_path + strcspn(console_path, "\\");
	pthread_mutex_lock(&port_packs_lock);
	if (port_packs)
		named = port_package_named(port_packs, console_path, (size_t)(*rest - console_path));
	if (named)
		*package = *named;
	pthread_mutex_unlock(&port_packs_lock);
	return named && package->patch[0];
}

static int port_is_patch(const char *rest)
{
	return strcasecmp(rest, "\\" PORT_PATCH_NAME) == 0;
}

size_t port_map_pack_path(const char *console_path, char *host_path, size_t size)
{
	struct port_package package;
	const char *rest, *behind = package.folder;
	if (!port_package_behind(console_path, &package, &rest))
		return 0;
	if (port_is_patch(rest))
	{
		behind = package.patch;
		rest += strlen(rest);
	}
	return snprintf(host_path, size, "%s", behind) < (int)size ? (size_t)(rest - console_path) : 0;
}

long port_map_pack_start(const char *console_path)
{
	struct port_package package;
	const char *rest;
	return port_package_behind(console_path, &package, &rest) && port_is_patch(rest) ? package.start : 0;
}

/* A start that only looks at the player's files says what it finds here too. */
static void __attribute__((constructor(206))) port_packs_check(void)
{
	const int saved = errno;
	if (port_setting("HALO2_PORT_DATA_CHECK"))
		port_packs_search(ASKED_BY_CHECK);
	errno = saved;
}

/* ---- the game's calls ---- */

/* a search the game has begun: the place of the next package in the list */
struct port_content_search
{
	int next;
};

/* the next package of a search; 0 at the end. content_find_first copies the display name, which the game shows
   nowhere: the folder's own, letter by letter */
static int port_content_next(struct port_content_search *search, XCONTENT_FIND_DATA *data)
{
	int found;
	pthread_mutex_lock(&port_packs_lock);
	found = port_packs && search->next < port_packs->count;
	if (found)
	{
		const struct port_package *package = &port_packs->packages[search->next++];
		const char *shown = strrchr(package->folder, '/') + 1;
		size_t i;
		memset(data, 0, sizeof(*data));
		/* The directory has no trailing backslash because level_apply_map_package adds its own. */
		snprintf(data->szContentDirectory, sizeof(data->szContentDirectory), PORT_PACKS_PLACE "%s", package->name);
		for (i = 0; shown[i] && i + 1 < MAX_CONTENT_DISPLAY_NAME; i++)
			data->szDisplayName[i] = (unsigned char)shown[i];
	}
	pthread_mutex_unlock(&port_packs_lock);
	return found;
}

/* Starts a new search, fills DATA with the first package and returns a
   search handle. Returns INVALID_HANDLE_VALUE on failure.
   The game asks for t: alone and passes 0 as flags.
   An empty search must give ERROR_FILE_NOT_FOUND. The next call after
   the last package must give ERROR_NO_MORE_FILES. content_find_first and
   content_find_next (src/online_content.cpp) treat any other error as a
   failed read, and the main menu reports it. */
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
	port_packs_search(ASKED_BY_GAME);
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
