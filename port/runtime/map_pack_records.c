/* port/runtime/map_pack_records.c: what one of a player's map packs holds
   (map_packs.c finds them; port/docs/map_packs.md).

   A pack's patch.lvl or patch_v3.lvl holds a record for each of its maps.
   The map files lie beside it. A valid record can give the game a package
   even if the map cannot be played, as on the console. A missing map file
   rules out a record in patch_v3.lvl. A record in patch.lvl alone can
   still qualify. For each map number, the first record with a map file
   takes precedence.

   The log describes each record and each stretch of bytes between or
   outside the records. The player hears about the highest-priority fault
   in each pack.

   Start at port_pack_look. It reads one pack and finds its records.
   port_pack_record decides which records become packages for the game. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "map_packs.h"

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
	MAP_LARGEST = 0x5000000
};

/* the build whose maps the game loads (version_is_compatible, src/version_compatibility.cpp) */
static const char port_game_build[] = "02.09.27.09809";

/* the shared files, in the order of a header's bytes for them
   (cache_file_slot_from_type, src/cache_file_slots.cpp) */
static const char *const port_shared_maps[SHARED_MAPS] = {"mainmenu.map", "shared.map", "single_player_shared.map"};

/* what the player reads of each fault, and what to do */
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

static unsigned long port_word_at(const unsigned char *bytes)
{
	return bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 | (unsigned long)bytes[3] << 24;
}

/* ---- a map's file ---- */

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

static uint64_t port_time_at(const unsigned char *bytes)
{
	return port_word_at(bytes) | (uint64_t)port_word_at(bytes + 4) << 32;
}

/* the shared file NUMBER of the player's own copy: whether it is there, and when it was made */
static const struct port_shared_map *port_shared_look(struct port_packs *found, int number)
{
	struct port_shared_map *shared = &found->shared[number];
	unsigned char header[MAP_HEADER_BYTES];
	char console_path[64], path[PORT_PATH_SIZE];
	if (shared->asked)
		return shared;
	shared->asked = 1;
	snprintf(console_path, sizeof(console_path), "d:\\maps\\%s", port_shared_maps[number]);
	shared->there = port_host_path(console_path, path, sizeof(path)) == 0 &&
		port_read_start(path, header, sizeof(header)) == MAP_HEADER_BYTES;
	if (shared->there)
		shared->made = port_time_at(header + MAP_MADE);
	return shared;
}

/* whether the map was made for the shared files of the player's own copy: the
   header names the time each was made (cache_copy_advance, step 4) */
static int port_say_shared(struct port_packs *found, struct port_line *line, const unsigned char *header)
{
	const uint64_t units_per_second = 10000000; /* file times count 100 ns units */
	const uint64_t day = 86400ull * units_per_second;
	int fits = 1, i;
	for (i = 0; i < SHARED_MAPS; i++)
	{
		const uint64_t needed = port_time_at(header + MAP_NEEDED + i * MAP_TIME_BYTES);
		const struct port_shared_map *const here = header[MAP_NEEDS + i] ? port_shared_look(found, i) : NULL;
		if (!here || (here->there && needed == here->made))
			continue;
		if (here->there)
			LINE_ADD(line, ", needs a %s %lu days %s than the one here", port_shared_maps[i],
				(unsigned long)((needed > here->made ? needed - here->made : here->made - needed) / day),
				needed > here->made ? "newer" : "older");
		else
			LINE_ADD(line, ", needs %s, which cannot be read", port_shared_maps[i]);
		fits = 0;
	}
	if (fits)
		LINE_ADD(line, ", goes with the shared files here");
	return fits;
}

/* Adds the results of checking the map file and its header to the log line.
   Returns PACK_IS_GOOD if the checks pass or the highest-priority fault
   otherwise. As on the console, the menu can list an unplayable map. */
static enum port_pack_fault port_say_map(struct port_packs *found, struct port_line *line, const char *path)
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
	if (!port_say_shared(found, line, header))
		port_blame(&fault, PACK_IS_OF_OTHER_DISC);
	LINE_ADD(line, ".");
	return fault;
}

/* ---- a pack ---- */

/* the pack that is looked at */
struct port_pack
{
	const char *folder;
	const struct port_names *files; /* all that is in the folder */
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

/* Returns 1 if the stored checksum matches the game's checksum over
   LENGTH bytes of the record. The calculation treats the checksum field
   as zero (map_file_checksum_valid and crc32_add_bytes in src/crc.cpp). */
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

/* looks at the file of a record's map: what is wrong with it, PACK_LACKS_MAP where the pack has none */
static enum port_pack_fault port_pack_map(struct port_packs *found, struct port_pack *pack, const unsigned char *record,
	struct port_line *line)
{
	char name[PATCH_MAP_PATH_BYTES + 8], path[PORT_PATH_SIZE];
	port_map_file_name(record, name, sizeof(name));
	if (!port_file_among(pack->files, pack->folder, name, path))
	{
		LINE_ADD(line, " Its file is not in the folder.");
		return PACK_LACKS_MAP;
	}
	port_names_take_out(&pack->unnamed, strrchr(path, '/') + 1);
	return port_say_map(found, line, path);
}

/* gives a package the record at AT, whose map has FAULT, and counts what the menu makes of it */
static void port_package_fill(struct port_packs *found, struct port_pack *pack, struct port_package *package, long at,
	enum port_pack_fault fault, struct port_line *line)
{
	const unsigned char *record = pack->bytes + at;
	const int hidden = (record[PATCH_FLAGS] & PATCH_HIDDEN) != 0;
	/* one with the number of a map of the disc takes that one's place, and no free one */
	const int needs_place = found->asker != ASKED_BY_GAME || !port_map_on_disc((LONG)port_word_at(record + PATCH_MAP_ID));
	snprintf(package->patch, sizeof(package->patch), "%s", pack->patch);
	package->start = at;
	package->has_map = fault != PACK_LACKS_MAP;
	package->no_place = needs_place && found->placed == PACK_PLACES;
	package->placed = needs_place && !package->no_place;
	package->hidden = hidden && !package->no_place;
	found->maps++;
	found->good += fault == PACK_IS_GOOD;
	found->placed += package->placed;
	found->no_place += package->no_place;
	found->hidden += package->hidden;
	if (package->no_place)
	{
		LINE_ADD(line, " The menu has no place left for it.");
		port_blame(&pack->fault, PACK_HAS_NO_PLACE);
	}
	else if (hidden)
		LINE_ADD(line, " The menu hides it until the player has reached the campaign's last level.");
	else
		LINE_ADD(line, " The menu lists it.");
	if (fault != PACK_IS_GOOD)
		LINE_ADD(line, " No match on it can begin.");
}

/* the record at AT: a package for the game, unless its file is not there or another pack has the same map. Of two such
   packs the first one with the map's file counts. (A pack of a single map without its file goes to the game all the
   same, as on the console) */
static void port_pack_record(struct port_packs *found, struct port_pack *pack, long at)
{
	const unsigned long map = port_word_at(pack->bytes + at + PATCH_MAP_ID);
	struct port_package *same, *package;
	struct port_line line = {"", 0};
	char name[16];
	enum port_pack_fault fault;
	pack->records++;
	LINE_ADD(&line, "pack %d, byte %ld: type %d, kind %d, sum right, map %lu.", found->packs, at, PATCH_TYPE, PATCH_NEW_MAP, map);
	fault = port_pack_map(found, pack, pack->bytes + at, &line);
	port_blame(&pack->fault, fault);
	snprintf(name, sizeof(name), "%08lx", map);
	same = port_package_named(found, name, strlen(name));
	if (same && (same->has_map || fault == PACK_LACKS_MAP))
		LINE_ADD(&line, " Left out: pack %d has the same map.", same->pack);
	else if (fault == PACK_LACKS_MAP && pack->several)
	{
		LINE_ADD(&line, " Left out.");
		pack->refused = 1;
	}
	else if (same)
	{
		LINE_ADD(&line, " It takes the place of pack %d, which has the same map without its file.", same->pack);
		port_package_give_way(found, same, pack->folder);
		port_package_fill(found, pack, same, at, fault, &line);
	}
	else if ((package = port_package_add(found, name, pack->folder)) != NULL)
		port_package_fill(found, pack, package, at, fault, &line);
	port_line_end(&found->facts, &line);
}

/* Reads the pack's records and logs which files the folder contains.
   If patch_v3.lvl is present, reads up to PATCH_MOST records' worth of
   bytes from it and ignores patch.lvl. Otherwise reads at most one
   record from the start of patch.lvl, just as the game does. */
static void port_pack_read(struct port_packs *found, struct port_pack *pack)
{
	char alone[PORT_PATH_SIZE], shown[PORT_PATH_SIZE];
	const int has_patch = port_file_among(pack->files, pack->folder, PORT_PATCH_NAME, alone);
	struct port_line line = {"", 0};
	pack->several = port_file_among(pack->files, pack->folder, PORT_PATCHES_NAME, pack->patch);
	pack->unnamed = port_maps_among(pack->files, pack->folder);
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

void port_pack_look(struct port_packs *found, const char *folder, const struct port_names *files, enum port_pack_fault fault)
{
	struct port_pack pack = {.folder = folder, .files = files, .fault = fault};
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
