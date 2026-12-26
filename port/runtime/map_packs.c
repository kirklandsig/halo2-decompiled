/* port/runtime/map_packs.c: the map packs that a player already owns, for the
   game's own search for downloaded content (README.md, "Map packs").

   The game takes a package for one map: a folder with patch.lvl, which has the
   map's number, its words and its picture, and with the map's own file. A
   player's pack may bring several maps. Then its patch_v3.lvl holds a record
   like a patch.lvl for each. So this file finds the packs in the folders named
   "content" and gives the game a package for each record in them. The log says
   what was found. */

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
	PATCH_HIDDEN = 1,  /* the flag of a map that the menu hides (level_build_multiplayer_list, src/level_catalog.cpp) */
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
	PACK_PLACES = 38
};

/* the build whose maps the game loads (version_is_compatible, src/version_compatibility.cpp) */
static const char port_game_build[] = "02.09.27.09809";

/* the shared files, in the order of a header's bytes for them
   (cache_file_slot_from_type, src/cache_file_slots.cpp) */
static const char *const port_shared_maps[] = {"mainmenu.map", "shared.map", "single_player_shared.map"};
#define SHARED_MAPS (sizeof(port_shared_maps) / sizeof(port_shared_maps[0]))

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
};

/* one look for packs: the packages for the game, and the log's lines on them */
struct port_packs
{
	struct port_package *packages;
	int count, room;
	int asked;                        /* the game asks for them, with its list of maps at hand */
	int packs, faulty;                /* how many packs there are, and with how many something is wrong */
	int maps, good, hidden, no_place; /* the maps with a record, and what becomes of them */
	int placed;                       /* how many of the menu's free places they take */
	char lines[16384];
	size_t lines_length;
	int lines_left_out;
};

/* The game's search in its list for a map's number (level_find_multiplayer_map,
   src/level_catalog.cpp): the address of the entry, or 0. While the game asks
   for the packages the list has the disc's own maps alone. By the game's name
   and defined weakly, as its screens in gamepad_script.c: a program without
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
	int i, there;
	for (i = 0; i < names.count && strcasecmp(names.names[i], name) != 0; i++)
		;
	there = i < names.count && port_join(path, folder, names.names[i]) && !port_is_folder(path);
	port_names_free(&names);
	return there;
}

static int port_maps_in(const char *folder)
{
	struct port_names names = port_names_in(folder);
	int i, maps = 0;
	for (i = 0; i < names.count; i++)
	{
		const char *ending = strrchr(names.names[i], '.');
		maps += ending && strcasecmp(ending, ".map") == 0;
	}
	port_names_free(&names);
	return maps;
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
static void port_line_end(struct port_packs *found, struct port_line *line)
{
	const size_t room = sizeof(found->lines) - found->lines_length;
	if (!found->lines_left_out && sizeof(PORT_SAYS) + line->length + 1 < room)
		found->lines_length += (size_t)snprintf(found->lines + found->lines_length, room, PORT_SAYS "%s\n", line->text);
	else
		found->lines_left_out++;
}

/* the ending of a word for so many */
static const char *port_plural(int count)
{
	return count == 1 ? "" : "s";
}

/* the line in front of the others: what there is in all */
static void port_line_first(const struct port_packs *found, struct port_line *line)
{
	line->length = 0;
	if (!found->packs)
	{
		LINE_ADD(line, "none found. Each needs a folder of its own in the folder content, with all its files in it: "
			PORT_PATCH_NAME ", " PORT_PATCHES_NAME " where it has one, and its maps.");
		return;
	}
	LINE_ADD(line, "%d found with %d map%s, %d of them good.", found->packs, found->maps, port_plural(found->maps), found->good);
	if (found->hidden)
		LINE_ADD(line, " The menu hides %d until the player has reached the campaign's last level.", found->hidden);
	if (found->no_place)
		LINE_ADD(line, " The menu has %d places for them, and none for %d.", PACK_PLACES, found->no_place);
	if (found->faulty)
		LINE_ADD(line, " Something is wrong with %d of the packs, and the menu says so.", found->faulty);
	if (found->lines_left_out)
		LINE_ADD(line, " %d line%s on them are left out here.", found->lines_left_out, port_plural(found->lines_left_out));
}

/* says it all, and again only when it has changed: the game searches each time it comes back to its menu */
static void port_packs_say(const struct port_packs *found)
{
	static char *said;
	const size_t size = sizeof(struct port_line) + found->lines_length;
	struct port_line first;
	char *text = (char *)malloc(size);
	if (!text)
		return;
	port_line_first(found, &first);
	/* (whole, in one call: fprintf cuts a text at 1 KB on Windows) */
	snprintf(text, size, PORT_SAYS "%s\n%s", first.text, found->lines);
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

static const struct port_package *port_package_named(const struct port_packs *found, const char *name, size_t length)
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
	const uint64_t day = 864000000000ull;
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

/* what a map's header tells of whether the game can play it. The menu lists
   the map all the same, as on the console */
static int port_say_map(struct port_line *line, const char *path)
{
	unsigned char header[MAP_HEADER_BYTES];
	const unsigned long long length = port_file_length(path);
	const long got = port_read_start(path, header, sizeof(header));
	unsigned long whole, version;
	int good = 1;
	LINE_ADD(line, " Its file has %llu bytes", length);
	if (got < MAP_HEADER_BYTES || memcmp(header, "daeh", 4) != 0 || memcmp(header + MAP_FOOTER, "toof", 4) != 0)
	{
		LINE_ADD(line, got < 0 ? " and cannot be opened." : " and is no map file.");
		return 0;
	}
	whole = port_word_at(header + MAP_LENGTH);
	version = port_word_at(header + MAP_VERSION);
	if (length < whole)
	{
		LINE_ADD(line, " and is cut short: it should have %lu", whole);
		good = 0;
	}
	if (whole > MAP_LARGEST)
	{
		LINE_ADD(line, ", more than the %lu this game takes", (unsigned long)MAP_LARGEST);
		good = 0;
	}
	LINE_ADD(line, ", version %lu", version);
	if (version != MAP_THIS_VERSION)
	{
		LINE_ADD(line, " where this game takes %d", MAP_THIS_VERSION);
		good = 0;
	}
	/* (which other build is not said: a report has no words out of the game's files) */
	if (strncmp((const char *)header + MAP_BUILD, port_game_build, MAP_BUILD_BYTES) == 0)
		LINE_ADD(line, ", this game's build");
	else
	{
		LINE_ADD(line, ", another build of the game");
		good = 0;
	}
	good &= port_say_shared(line, header);
	LINE_ADD(line, ".");
	return good;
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
	int map_files, map_files_used; /* the maps in the folder, and those that a record names */
	int records, faults;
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

/* The bytes from AT to END are no record. They are a fault where they could
   have been one: when there are enough of them, or when the file ends in what
   begins like one. The log says what stands there, also by what other length
   their sum would be right: a later version's records may be longer ones. */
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
		pack->faults += length >= PATCH_BYTES || (end == pack->length && port_word_at(bytes) == PATCH_TYPE);
	}
	LINE_ADD(&line, ".");
	port_line_end(found, &line);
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

/* the record at AT: a package for the game, unless another has its map or its file is not there. (A pack of a single
   map without its file goes to the game all the same, as on the console) */
static void port_pack_record(struct port_packs *found, struct port_pack *pack, long at)
{
	const unsigned char *record = pack->bytes + at;
	const unsigned long map = port_word_at(record + PATCH_MAP_ID);
	const struct port_package *same;
	struct port_package *package;
	struct port_line line = {"", 0};
	char name[16], file_name[PATCH_MAP_PATH_BYTES + 8], path[PORT_PATH_SIZE];
	int there, good = 0;
	pack->records++;
	LINE_ADD(&line, "pack %d, byte %ld: type %d, kind %d, sum right, map %lu.", found->packs, at, PATCH_TYPE, PATCH_NEW_MAP, map);
	port_map_file_name(record, file_name, sizeof(file_name));
	there = port_file_in(pack->folder, file_name, path);
	pack->map_files_used += there;
	if (there)
		good = port_say_map(&line, path);
	else
		LINE_ADD(&line, " Its file is not in the folder.");
	snprintf(name, sizeof(name), "%08lx", map);
	same = port_package_named(found, name, strlen(name));
	if (same)
		LINE_ADD(&line, " Left out: pack %d has the same map.", same->pack);
	else if (!there && pack->several)
	{
		LINE_ADD(&line, " Left out.");
		pack->faults++;
	}
	else if ((package = port_package_add(found, name, pack->folder)) != NULL)
	{
		const int hidden = (record[PATCH_FLAGS] & PATCH_HIDDEN) != 0;
		/* one with the number of a map of the disc takes that one's place, and no free one */
		const int needs_place = !found->asked || !port_map_on_disc((LONG)map);
		const int no_place = needs_place && found->placed == PACK_PLACES;
		snprintf(package->patch, sizeof(package->patch), "%s", pack->patch);
		package->start = at;
		found->maps++;
		found->good += good;
		found->placed += needs_place && !no_place;
		found->no_place += no_place;
		if (no_place)
			LINE_ADD(&line, " The menu has no place left for it.");
		else if (hidden)
		{
			LINE_ADD(&line, " The menu hides it until the player has reached the campaign's last level.");
			found->hidden++;
		}
		else
			LINE_ADD(&line, " The menu lists it.");
		if (!good)
			LINE_ADD(&line, " No match on it can begin.");
	}
	port_line_end(found, &line);
}

/* reads the pack's file with records, and says which files there are. A patch.lvl beside a patch_v3.lvl is passed over.
   Where that is alone, the game reads the length of one record from its beginning, and so does this */
static void port_pack_read(struct port_packs *found, struct port_pack *pack)
{
	char alone[PORT_PATH_SIZE], shown[PORT_PATH_SIZE];
	const int has_patch = port_file_in(pack->folder, PORT_PATCH_NAME, alone);
	struct port_line line = {"", 0};
	pack->several = port_file_in(pack->folder, PORT_PATCHES_NAME, pack->patch);
	pack->map_files = port_maps_in(pack->folder);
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
			LINE_ADD(&line, " and cannot be opened");
		if (pack->several && has_patch)
			LINE_ADD(&line, ", " PORT_PATCH_NAME " has %llu and is passed over", port_file_length(alone));
		else
			LINE_ADD(&line, ", there is no %s", pack->several ? PORT_PATCH_NAME : PORT_PATCHES_NAME);
	}
	else
		LINE_ADD(&line, "there is no " PORT_PATCH_NAME " and no " PORT_PATCHES_NAME " in it");
	port_shown(pack->folder, shown, sizeof(shown));
	LINE_ADD(&line, "; %d map file%s. The folder: %s", pack->map_files, port_plural(pack->map_files), shown);
	port_line_end(found, &line);
}

/* a pack: each record in its file, and what stands between them. Where something in it cannot be used the game gets one
   more package, with nothing in it, at which its menu says that something is wrong */
static void port_pack_look(struct port_packs *found, const char *folder)
{
	struct port_pack pack = {folder, "", 0, NULL, 0, 0, 0, 0, 0};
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
	if (pack.records && pack.map_files > pack.map_files_used)
	{
		const int more = pack.map_files - pack.map_files_used;
		LINE_ADD(&line, "pack %d: no record names %d of its map files.", found->packs, more);
		port_line_end(found, &line);
	}
	if (pack.faults || !pack.records)
	{
		found->faulty++;
		snprintf(name, sizeof(name), "refused%d", found->packs);
		port_package_add(found, name, folder);
	}
}

/* ---- the search ---- */

static int port_is_pack(const char *folder)
{
	char path[PORT_PATH_SIZE];
	return port_file_in(folder, PORT_PATCHES_NAME, path) || port_file_in(folder, PORT_PATCH_NAME, path);
}

/* the packs in one folder: each folder in it, or, where that is none, the packs in that (they were unpacked into a folder
   of their own) */
static void port_packs_in(struct port_packs *found, const char *content)
{
	struct port_names names = port_names_in(content);
	char folder[PORT_PATH_SIZE], deeper[PORT_PATH_SIZE];
	int i, j;
	for (i = 0; i < names.count; i++)
	{
		const int before = found->packs;
		if (!port_join(folder, content, names.names[i]) || !port_is_folder(folder))
			continue;
		if (!port_is_pack(folder))
		{
			struct port_names inner = port_names_in(folder);
			for (j = 0; j < inner.count; j++)
				if (port_join(deeper, folder, inner.names[j]) && port_is_folder(deeper) && port_is_pack(deeper))
					port_pack_look(found, deeper);
			port_names_free(&inner);
		}
		if (found->packs == before)
			port_pack_look(found, folder);
	}
	port_names_free(&names);
}

/* looks through both places anew: beside the maps folder of the player's copy of the game, and on the port's drive t:.
   SAY: for the log too, where there is a folder for packs at all */
static void port_packs_search(int say)
{
	static const char *const places[] = {"d:\\content", "t:\\content"};
	struct port_packs *found = (struct port_packs *)calloc(1, sizeof(*found)), *before;
	char content[PORT_PATH_SIZE];
	size_t i;
	int there = 0;
	if (!found)
		return;
	found->asked = say;
	for (i = 0; i < sizeof(places) / sizeof(places[0]); i++)
		if (port_host_path(places[i], content, sizeof(content)) == 0 && port_is_folder(content))
		{
			there = 1;
			port_packs_in(found, content);
		}
	if (say && there)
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
		port_packs_search(0);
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
		snprintf(data->szContentDirectory, sizeof(data->szContentDirectory), PORT_PACKS_PLACE "%s", package->name);
		for (i = 0; shown[i] && i + 1 < MAX_CONTENT_DISPLAY_NAME; i++)
			data->szDisplayName[i] = (unsigned char)shown[i];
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
	port_packs_search(1);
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
