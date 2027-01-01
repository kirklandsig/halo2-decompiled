/* port/runtime/map_pack_records.c: what one of a player's map packs holds
   (map_packs.c finds them; port/docs/map_packs.md).

   A pack's patch.lvl or patch_v3.lvl holds a record for each of its maps.
   The map files lie beside it. The game itself knows patch.lvl alone, with
   one record. So a pack goes through these steps, each for the maps that the
   steps before it left without a record:

   1. the records in patch_v3.lvl, in the form that patch.lvl has;
   2. patch.lvl, if the first step gave no map that is in the folder;
   3. a record that the port makes, if patch_v3.lvl is in another form or
      damaged: of what the map's own file says for the menu
      (port_record_of_map), or else of the map's part of patch_v3.lvl
      (port_record_of_entry). The port tries an entry only if the first
      step finds no record and reports an unknown format. It keeps valid
      records even if other bytes in the list are damaged.

   The first record with a file wins for each map number. Only a pack
   with the file can replace a disc map. Some packs have an old patch.lvl
   for a map they never included. Check the other maps before reporting
   that file missing.

   The log describes each record and each stretch of bytes between or
   outside the records. The player hears about the highest-priority fault
   in each pack. The log counts the lines that do not fit and leaves them out.

   Start at port_pack_look. It takes the steps for one pack.
   port_pack_give decides which records become packages for the game. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

#include "disc_files.h"
#include "runtime.h"
#include "map_packs.h"
#include "map_pack_layout.h"

/* how many records' worth of bytes to read from patch_v3.lvl */
#define PATCH_MOST 64

/* what the player reads of each fault, and what to do */
static const char *const port_fault_words[] = {
	[PACK_IS_TOO_DEEP] = "the pack is too many folders deep. Move the folder containing " PORT_PATCH_NAME " or "
		PORT_PATCHES_NAME " directly into content.",
	[PACK_IS_PACKED] = "the pack is still in an archive. Unpack it into its own folder under content.",
	[PACK_LACKS_LIST] = "both map lists are missing. Copy the whole pack, including " PORT_PATCH_NAME " or "
		PORT_PATCHES_NAME ", or move this folder out of content.",
	[PACK_IS_SHUT] = "the game cannot read a file in this pack. Give your account permission to read the pack or copy it again.",
	[PACK_LIST_IS_BAD] = "the map list is empty, incomplete or damaged. Copy the whole pack again.",
	[PACK_LIST_IS_UNKNOWN] = "the game does not recognize the map list format. "
		"Move the pack out of content and send a report.",
	[PACK_LACKS_MAP] = "a map file listed in the pack is missing. Copy all the pack's map files into the folder with the list.",
	[PACK_MAP_IS_BAD] = "a map file is incomplete or damaged. Copy the whole pack again.",
	[PACK_IS_OF_OTHER_VERSION] = "a map needs a different version of the game. Choose another map or move the pack out of content.",
	[PACK_IS_OF_OTHER_DISC] = "a map needs shared files that are missing, unreadable or from a different disc. "
		"Choose another map or restore the shared files from your disc.",
	[PACK_MAP_IS_LEFT_OUT] = "the game cannot read a map's menu entry from the list or the map file. "
		"Choose another map and send a report.",
	[PACK_HAS_NO_PLACE] = "the map menu is full. Move an unused pack out of content."
};

/* The game's search in its list for a map's number (level_find_multiplayer_map,
   src/maps/level_catalog.cpp): the address of the entry, or 0. The port searches the list only
   when the game asks for the packages. It then has the disc's own maps alone. By the game's name
   and defined weakly, as its screens in gamepad_script_screens.h: a program without
   the game has no list. */
port_game_address __attribute__((fastcall)) port_map_on_disc(LONG map)
	__asm__("?level_find_multiplayer_map@@Y" PORT_CC("I") "PAUs_multiplayer_level_entry@@J@Z") __attribute__((weak));
port_game_address __attribute__((fastcall)) port_map_on_disc(LONG map)
{
	(void)map;
	return 0;
}

/* ---- a pack ---- */

struct port_pack
{
	const char *folder;
	const struct port_names *files; /* the names in the folder except those that begin with a dot */
	int has_patch, has_patch_v3;
	struct port_names map_names;     /* the names of the map files in the folder, */
	struct port_pack_map *maps;      /* and what is known of each */
	int map_count;
	int records;                     /* valid ones (except patch.lvl ones left out), and those that the port made */
	int used;                        /* those of them whose map is in the folder */
	int missing_fallback;            /* patch.lvl beside patch_v3.lvl names a file the folder lacks */
	int refused;                     /* the game is to say that something is wrong with it */
	enum port_pack_fault list_fault; /* what is wrong with its lists. port_pack_judge uses it when the pack
	                                   has no records or leaves a map out. */
	const char *fault_list;          /* which list gave list_fault */
	const char *unreadable_list;     /* PACK_IS_SHUT can also come from a map file */
	enum port_pack_fault fault;
};

/* a record for one map of the pack */
struct port_record
{
	const unsigned char *bytes;
	const struct port_pack_list *list;
	long start;                 /* where it stands in the list */
	int is_made;                /* the port made it, and it stands in no list. LIST is then the pack's patch_v3.lvl, whose path
	                               the package gets, as one without a path is refused */
	enum port_pack_fault fault; /* what is wrong with the map's file */
};

/* ---- what is a record ---- */

/* the game's checksum with one byte more (crc32_add_bytes, src/base/crc.cpp) */
static uint32_t port_sum_add(uint32_t sum, unsigned char byte)
{
	int bit;
	sum ^= byte;
	for (bit = 0; bit < 8; bit++)
		sum = sum & 1 ? sum >> 1 ^ 0xedb88320u : sum >> 1;
	return sum;
}

/* the game's checksum of the bytes from FROM up to END. Its own four bytes count as zeros (map_package_checksum_valid) */
static uint32_t port_sum_of(const unsigned char *bytes, long from, long end)
{
	uint32_t sum = 0xffffffffu;
	for (; from < end; from++)
		sum = port_sum_add(sum, from >= PATCH_SUM && from < PATCH_SUM + 4 ? 0 : bytes[from]);
	return sum;
}

/* Finds how far the checksum at PATCH_SUM reaches. Returns the smallest number of bytes from FROM on that have this sum, or 0
   if there is none up to LENGTH. Each candidate must include at least the byte at PATCH_MAP_PATH.
   A later version of the game may use longer records, or one sum for the whole file. */
static long port_sum_reach(const unsigned char *bytes, long from, long length)
{
	uint32_t sum = port_sum_of(bytes, from, PATCH_MAP_PATH);
	long i;
	for (i = PATCH_MAP_PATH; i < length; i++)
		if ((sum = port_sum_add(sum, bytes[i])) == port_word_at(bytes + PATCH_SUM))
			return i + 1 - from;
	return 0;
}

/* whether a whole record at AT passes the game's type, kind and checksum checks */
static int port_is_record(const struct port_pack_list *list, long at)
{
	const unsigned char *bytes = list->bytes + at;
	return list->length - at >= PATCH_BYTES && port_word_at(bytes) == PATCH_TYPE &&
		port_word_at(bytes + PATCH_KIND) == PATCH_NEW_MAP && port_sum_of(bytes, 0, PATCH_BYTES) == port_word_at(bytes + PATCH_SUM);
}

/* whether a text of 16-bit letters, for which there are SIZE bytes, ends within them */
static int port_text_ends(const unsigned char *text, int size)
{
	int at;
	for (at = 0; at < size; at += 2)
		if (!text[at] && !text[at + 1])
			return 1;
	return 0;
}

const char *port_record_wrong(const unsigned char *record)
{
	enum { TEAMS = 8 };
	const unsigned long map = port_word_at(record + PATCH_MAP_ID);
	int i;
	if (!map || map > MAP_NUMBER_MOST)
		return "the map number is missing or invalid";
	if (record[PATCH_NAMES] < ' ' && !record[PATCH_NAMES + 1])
		return "the map name is missing or invalid";
	for (i = 0; i < PATCH_LANGUAGES; i++)
		if (!port_text_ends(record + PATCH_NAMES + i * PATCH_NAME_BYTES, PATCH_NAME_BYTES) ||
			!port_text_ends(record + PATCH_DESCRIPTIONS + i * PATCH_DESCRIPTION_BYTES, PATCH_DESCRIPTION_BYTES))
			return "a name or description has no end marker";
	if (port_word_at(record + PATCH_FLAGS) > PATCH_HIDDEN)
		return "the game does not recognize the map flags";
	for (i = PATCH_TEAMS; i < PATCH_PICTURE; i++)
		if (record[i] > TEAMS)
			return "the team limit exceeds 8";
	return NULL;
}

static void port_word_put(unsigned char *bytes, unsigned long word)
{
	int i;
	for (i = 0; i < 4; i++)
		bytes[i] = (unsigned char)(word >> i * 8);
}

void port_record_finish(unsigned char *record)
{
	port_word_put(record, PATCH_TYPE);
	port_word_put(record + PATCH_KIND, PATCH_NEW_MAP);
	port_word_put(record + PATCH_SUM, port_sum_of(record, 0, PATCH_BYTES));
}

/* ---- a record for the game ---- */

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

/* Removes a package without its map file from the counts and reuses its
   place in the list for a record with the same map number and a file.
   The new record can come from the same pack or another pack. */
static void port_package_give_way(struct port_packs *found, struct port_package *package, const char *folder)
{
	found->maps--;
	found->hidden -= package->hidden;
	found->placed -= package->placed;
	found->no_place -= package->no_place;
	snprintf(package->folder, sizeof(package->folder), "%s", folder);
	package->pack = found->packs;
}

/* gives a package its record, the file's or the made one's bytes; without memory for these the game is to refuse it */
static void port_package_take(struct port_package *package, const struct port_record *record)
{
	free(package->made);
	package->made = record->is_made ? (unsigned char *)malloc(PATCH_BYTES) : NULL;
	if (package->made)
		memcpy(package->made, record->bytes, PATCH_BYTES);
	snprintf(package->patch, sizeof(package->patch), "%s", record->is_made && !package->made ? "" : record->list->path);
	package->start = record->start;
	package->has_map = record->fault != PACK_LACKS_MAP;
}

/* gives a package the record, and counts what the menu makes of it */
static void port_package_fill(struct port_packs *found, struct port_pack *pack, struct port_package *package,
	const struct port_record *record, int on_disc, struct port_line *line)
{
	const int hidden = (record->bytes[PATCH_FLAGS] & PATCH_HIDDEN) != 0;
	port_package_take(package, record);
	package->no_place = !on_disc && found->placed == PACK_PLACES;
	package->placed = !on_disc && !package->no_place;
	package->hidden = hidden && !package->no_place;
	found->maps++;
	found->good += record->fault == PACK_IS_GOOD;
	found->placed += package->placed;
	found->no_place += package->no_place;
	found->hidden += package->hidden;
	if (package->no_place)
	{
		LINE_ADD(line, " The map menu is full.");
		port_blame(&pack->fault, PACK_HAS_NO_PLACE);
	}
	else if (hidden)
		LINE_ADD(line, " The menu hides it until the player has finished the campaign's last level.");
	else
		LINE_ADD(line, " The menu lists it.");
	if (record->fault != PACK_IS_GOOD)
		LINE_ADD(line, " You cannot start a match on this map.");
}

/* A package would replace a disc map's path even without the file.
   The check has no disc list, but it too can set aside an old patch.lvl
   until port_pack_judge knows how many maps got entries. */
static int port_leave_out_missing(struct port_pack *pack, const struct port_pack_list *list, int on_disc,
	int duplicate, struct port_line *line)
{
	const int fallback = !list->is_later && pack->has_patch_v3 && pack->map_count;
	const int refuse = list->is_later && !duplicate;
	if (fallback)
		pack->missing_fallback = 1;
	else
		port_blame(&pack->fault, PACK_LACKS_MAP);
	if (refuse)
		pack->refused = 1;
	if (on_disc)
		LINE_ADD(line, " Left out: the disc has this map, and its file is not in the pack.");
	else if (fallback)
		LINE_ADD(line, " Left out: its file is not in the pack.");
	else
	{
		LINE_ADD(line, " The listed map file is missing from this folder.");
		if (refuse)
			LINE_ADD(line, " Left out.");
	}
	return on_disc || fallback || refuse;
}

/* Give the game one package per map number. A record with a file takes
   precedence over an earlier one without it, even across packs. */
static void port_pack_give(struct port_packs *found, struct port_pack *pack, const struct port_record *record,
	struct port_line *line)
{
	const int lacks_map = record->fault == PACK_LACKS_MAP;
	const unsigned long number = port_word_at(record->bytes + PATCH_MAP_ID);
	const int on_disc = found->asker == ASKED_BY_GAME && port_map_on_disc((LONG)number);
	struct port_package *package;
	char name[16];
	snprintf(name, sizeof(name), "%08lx", number);
	package = port_package_named(found, name, strlen(name));
	if (lacks_map)
	{
		if (port_leave_out_missing(pack, record->list, on_disc, package != NULL, line))
		{
			pack->records += record->list->is_later;
			return;
		}
	}
	else
		port_blame(&pack->fault, record->fault);
	pack->records++;
	pack->used += !lacks_map;
	if (package && (package->has_map || lacks_map))
	{
		LINE_ADD(line, " Skipped duplicate map number already in pack %d.", package->pack);
		return;
	}
	if (package)
	{
		LINE_ADD(line, " Replaces the missing map in pack %d.", package->pack);
		port_package_give_way(found, package, pack->folder);
	}
	else
		package = port_package_add(found, name, pack->folder);
	if (package)
		port_package_fill(found, pack, package, record, on_disc, line);
}

/* ---- the records in a list ---- */

/* Decides whether a stretch of bytes that fails the record check is damaged
   or in an unknown format. SUMMED is the number of bytes whose checksum
   matches, or zero if none matches. With no match, the stretch counts as
   damaged if it starts with the game's type and kind or if the file type
   is zero or above LAST_TYPE. Otherwise its format is unknown. */
static enum port_pack_fault port_stretch_fault(const unsigned char *bytes, long summed)
{
	enum { LAST_TYPE = 15 }; /* (the types are small numbers: 2 is known, and 3 is reported) */
	const unsigned long type = port_word_at(bytes);
	const int is_of_game = type == PATCH_TYPE && port_word_at(bytes + PATCH_KIND) == PATCH_NEW_MAP;
	return !summed && (is_of_game || !type || type > LAST_TYPE) ? PACK_LIST_IS_BAD : PACK_LIST_IS_UNKNOWN;
}

/* Logs the bytes skipped from AT up to END and decides whether they say
   that something is wrong with the list. A gap large enough for a record
   does. So does a shorter gap at the end of the file if it extends past
   PATCH_MAP_PATH and starts with the expected file type. */
static void port_list_no_record(struct port_packs *found, struct port_pack *pack, const struct port_pack_list *list, long at,
	long end)
{
	enum { FILE_HEADER = 8 }; /* a type and a sum: the sum may be that of what follows them */
	const unsigned char *bytes = list->bytes + at;
	const long length = end - at;
	struct port_line line = {"", 0};
	LINE_ADD(&line, "pack %d, %s: skipped data outside standard records (byte %ld, %ld bytes).", found->packs,
		list->log_prefix, at, length);
	if (length > PATCH_MAP_PATH)
	{
		const int fits = length >= PATCH_BYTES;
		const long summed = fits ? port_sum_reach(bytes, 0, length) : 0;
		const long after_header = fits && !summed ? port_sum_reach(bytes, FILE_HEADER, length) : 0;
		if (!fits)
			LINE_ADD(&line, " Too short for a record");
		else if (!summed && !after_header)
			LINE_ADD(&line, " No matching checksum");
		else
			LINE_ADD(&line, " Checksum matches%s", after_header ? " without the header" : "");
		LINE_ADD(&line, " (type %lu, kind %lu", port_word_at(bytes), port_word_at(bytes + PATCH_KIND));
		if (summed || after_header)
			LINE_ADD(&line, ", start byte %ld, length %ld bytes", at + (after_header ? FILE_HEADER : 0), summed + after_header);
		LINE_ADD(&line, ").");
		if (fits)
			port_blame(&pack->list_fault, port_stretch_fault(bytes, summed + after_header));
		else if (end == list->length && port_word_at(bytes) == PATCH_TYPE)
			port_blame(&pack->list_fault, PACK_LIST_IS_BAD);
	}
	port_line_end(&found->facts, &line);
}

/* looks at the file of a record's map: what is wrong with it, PACK_LACKS_MAP where the pack has none */
static enum port_pack_fault port_pack_map(struct port_packs *found, struct port_pack *pack, const unsigned char *record,
	struct port_line *line)
{
	char name[PATCH_MAP_PATH_BYTES + 8], path[PORT_PATH_SIZE];
	int i;
	port_map_file_name(record, name, sizeof(name));
	if (!port_file_among(pack->files, pack->folder, name, path))
		return PACK_LACKS_MAP;
	for (i = 0; i < pack->map_count; i++)
		if (strcmp(pack->maps[i].name, strrchr(path, '/') + 1) == 0)
		{
			pack->maps[i].has_record = 1;
			LINE_ADD(line, " Map file %d.", i + 1);
			break;
		}
	return port_say_map(found, line, path);
}

/* finds the records in a list, gives the game their maps, and logs each and what lies between them */
static void port_list_records(struct port_packs *found, struct port_pack *pack, const struct port_pack_list *list)
{
	long at = 0;
	const enum port_pack_fault before = pack->list_fault;
	while (at < list->length)
	{
		struct port_record record = {NULL, list, at, 0, PACK_IS_GOOD};
		struct port_line line = {"", 0};
		while (record.start < list->length && !port_is_record(list, record.start))
			record.start++;
		if (record.start > at)
			port_list_no_record(found, pack, list, at, record.start);
		if (record.start == list->length)
			break;
		record.bytes = list->bytes + record.start;
		LINE_ADD(&line, "pack %d, %s: valid record (byte %ld, type %d, kind %d, map %lu).", found->packs, list->log_prefix,
			record.start, PATCH_TYPE, PATCH_NEW_MAP, port_word_at(record.bytes + PATCH_MAP_ID));
		record.fault = port_pack_map(found, pack, record.bytes, &line);
		port_pack_give(found, pack, &record, &line);
		port_line_end(&found->facts, &line);
		at = record.start + PATCH_BYTES;
	}
	if (pack->list_fault != before)
		pack->fault_list = list->log_prefix;
}

/* ---- records that the port makes ---- */

/* Makes a map's record in BYTES: of what the map's file at PATH says of itself, or else, if MAY_USE_ENTRY, of the map's entry
   in PATCH_V3. MAP_INDEX is the map's place in pack->maps. Returns whether it made one. The line says which way made it, or
   which check failed on each. */
static int port_pack_record(const struct port_pack *pack, const struct port_pack_list *patch_v3, int may_use_entry,
	int map_index, const char *path, unsigned char *bytes, struct port_line *line)
{
	const char *wrong = port_record_of_map(path, bytes);
	if (!wrong)
	{
		const long same = port_entry_same(patch_v3, &pack->maps[map_index], bytes);
		LINE_ADD(line, " Used the map file for the menu entry (map %lu).", port_word_at(bytes + PATCH_MAP_ID));
		if (same >= 0)
			LINE_ADD(line, " Compared menu data with " PORT_PATCHES_NAME " (%ld of %d bytes match from the start).", same,
				PATCH_BYTES - PATCH_NAMES);
		return 1;
	}
	LINE_ADD(line, " Cannot use the map file for the menu entry because %s.", wrong);
	if (!may_use_entry)
		return 0;
	wrong = port_record_of_entry(patch_v3, pack->maps, pack->map_count, map_index, bytes);
	if (wrong)
		LINE_ADD(line, " Cannot use " PORT_PATCHES_NAME ": %s.", wrong);
	else
		LINE_ADD(line, " Used " PORT_PATCHES_NAME " for the menu entry (map %lu).", port_word_at(bytes + PATCH_MAP_ID));
	return !wrong;
}

/* Give the game a record for MAP_INDEX only if the map file passes port_say_map and we can build its menu entry. */
static void port_pack_make_one(struct port_packs *found, struct port_pack *pack, const struct port_pack_list *patch_v3,
	int may_use_entry, int map_index, unsigned char *bytes)
{
	struct port_record record = {bytes, patch_v3, 0, 1, PACK_MAP_IS_BAD};
	struct port_line line = {"", 0};
	char path[PORT_PATH_SIZE];
	LINE_ADD(&line, "pack %d, map file %d: no standard record lists this file.", found->packs, map_index + 1);
	if (port_join(path, pack->folder, pack->maps[map_index].name))
		record.fault = port_say_map(found, &line, path);
	port_blame(&pack->fault, record.fault);
	if (record.fault == PACK_IS_GOOD && port_pack_record(pack, patch_v3, may_use_entry, map_index, path, bytes, &line))
	{
		pack->maps[map_index].has_record = 1;
		port_pack_give(found, pack, &record, &line);
	}
	else
		LINE_ADD(&line, " Left out.");
	port_line_end(&found->facts, &line);
}

/* Makes records for maps that still have none. PATCH_V3_RECORDS and
   PATCH_V3_FAULT give the record count and fault from the first scan of
   PATCH_V3. If the list has bytes but no records, the log first says
   where the maps' paths occur in it. The port tries to build records
   from entries only if that scan finds no records and reports an unknown
   format. Each entry must then pass the checks in port_record_of_entry. */
static void port_pack_make(struct port_packs *found, struct port_pack *pack, const struct port_pack_list *patch_v3,
	int patch_v3_records, enum port_pack_fault patch_v3_fault)
{
	unsigned char *bytes = (unsigned char *)malloc(PATCH_BYTES);
	char path[PORT_PATH_SIZE];
	int i;
	if (!bytes)
		return;
	if (!patch_v3_records && patch_v3->length > 0)
	{
		for (i = 0; i < pack->map_count; i++)
			pack->maps[i].number = port_join(path, pack->folder, pack->maps[i].name) ? port_map_number(path) : 0;
		if (port_entries_find(found, patch_v3, pack->maps, pack->map_count))
		{
			pack->list_fault = PACK_LIST_IS_BAD;
			pack->fault_list = PORT_PATCHES_NAME;
		}
	}
	for (i = 0; i < pack->map_count; i++)
		if (!pack->maps[i].has_record)
			port_pack_make_one(found, pack, patch_v3, !patch_v3_records && patch_v3_fault == PACK_LIST_IS_UNKNOWN, i, bytes);
	free(bytes);
}

/* ---- the whole pack ---- */

/* Reads up to RECORDS records' worth of a list and logs the file's length.
   If allocation or opening fails, the list's length is -1 and the pack
   gets the fault PACK_IS_SHUT. A read error gives a length of zero.
   The caller frees the list's bytes. */
static void port_list_read(struct port_pack *pack, struct port_pack_list *list, int records, struct port_line *line)
{
	struct port_disc_file file;
	unsigned long long length;
	size_t size = (size_t)PATCH_BYTES * records;
	length = port_file_length(list->path);
	size = length < size ? (size_t)length : size;
	LINE_ADD(line, "%s has %llu bytes (space for %llu record%s and %llu extra bytes)", list->log_prefix, length,
		length / PATCH_BYTES, length / PATCH_BYTES == 1 ? "" : "s", length % PATCH_BYTES);
	list->length = -1;
	list->bytes = (unsigned char *)malloc(size + 1);
	if (list->bytes && port_disc_open(list->path, &file) == 0)
	{
		const long got = port_disc_read(&file, 0, list->bytes, size);
		list->length = got < 0 ? 0 : got;
		port_disc_close(&file);
		if (got == (long)size)
			return;
		LINE_ADD(line, " but the game could not read the requested data (%ld of %lu bytes)", list->length, (unsigned long)size);
	}
	else
		LINE_ADD(line, " and could not be opened");
	pack->unreadable_list = list->log_prefix;
	port_blame(&pack->fault, PACK_IS_SHUT);
}

/* fills in what is in the pack's folder: its lists' paths and its map files, by their names */
static void port_pack_begin(struct port_pack *pack, struct port_pack_list *patch_v3, struct port_pack_list *patch)
{
	int i;
	pack->has_patch = port_file_among(pack->files, pack->folder, PORT_PATCH_NAME, patch->path);
	pack->has_patch_v3 = port_file_among(pack->files, pack->folder, PORT_PATCHES_NAME, patch_v3->path);
	pack->map_names = port_maps_among(pack->files, pack->folder);
	pack->maps = (struct port_pack_map *)calloc((size_t)pack->map_names.count + 1, sizeof(*pack->maps));
	pack->map_count = pack->maps ? pack->map_names.count : 0;
	for (i = 0; i < pack->map_count; i++)
	{
		pack->maps[i].name = pack->map_names.names[i];
		pack->maps[i].place = -1;
	}
}

/* Read patch_v3.lvl first if present. For patch.lvl read at most one record, as the game does.
   Log both lists' sizes and the number of map files. */
static void port_pack_read(struct port_packs *found, struct port_pack *pack, struct port_pack_list *patch_v3,
	struct port_pack_list *patch)
{
	char shown[PORT_PATH_SIZE];
	struct port_line line = {"", 0};
	LINE_ADD(&line, "pack %d: ", found->packs);
	if (pack->has_patch_v3)
	{
		port_list_read(pack, patch_v3, PATCH_MOST, &line);
		if (pack->has_patch)
			LINE_ADD(&line, ", " PORT_PATCH_NAME " has %llu bytes", port_file_length(patch->path));
		else
			LINE_ADD(&line, ", there is no " PORT_PATCH_NAME);
	}
	else if (pack->has_patch)
	{
		port_list_read(pack, patch, 1, &line);
		LINE_ADD(&line, ", there is no " PORT_PATCHES_NAME);
	}
	else
		LINE_ADD(&line, "no " PORT_PATCH_NAME " or " PORT_PATCHES_NAME " found");
	port_shown(pack->folder, shown, sizeof(shown));
	LINE_ADD(&line, "; %d map file%s. The folder: %s", pack->map_count, port_plural(pack->map_count), shown);
	port_line_end(&found->facts, &line);
}

/* Takes the pack's patch.lvl, as the original game does, where its patch_v3.lvl gave no map that is in the folder. */
static void port_pack_fall_back(struct port_packs *found, struct port_pack *pack, struct port_pack_list *patch)
{
	struct port_line line = {"", 0};
	LINE_ADD(&line, "pack %d: no usable map record in " PORT_PATCHES_NAME ". Checking the other list. ", found->packs);
	port_list_read(pack, patch, 1, &line);
	LINE_ADD(&line, ".");
	port_line_end(&found->facts, &line);
	port_list_records(found, pack, patch);
}

/* A missing file never reaches port_pack_make_one. For the form players
   reported, infer a missing file only if the two identifying words match
   and the data after the header divides evenly into entries of the reported size. */
static int port_list_has_more_maps(const struct port_pack_list *list, int map_count)
{
	enum { HEADER = 8, ENTRY = 185344 };
	const long bytes = list->length - HEADER;
	return bytes >= ENTRY && bytes % ENTRY == 0 && bytes / ENTRY > map_count &&
		port_word_at(list->bytes) == 3 && port_word_at(list->bytes + HEADER) == 3;
}

/* Either list can supply a record on its own. With some records, the list fault matters if a map has no record.
   REFUSED makes the game's menu report the pack. It is set here if the pack gave no record, or if a list is
   damaged and a map has no record for it. */
static void port_pack_judge(struct port_packs *found, struct port_pack *pack, const struct port_pack_list *patch_v3)
{
	struct port_line line = {"", 0};
	int left = 0, i;
	for (i = 0; i < pack->map_count; i++)
		left += !pack->maps[i].has_record;
	if (pack->missing_fallback && port_list_has_more_maps(patch_v3, pack->map_count))
		port_blame(&pack->fault, PACK_LACKS_MAP);
	if (!pack->records)
	{
		pack->refused = 1;
		if (!pack->has_patch && !pack->has_patch_v3)
			port_blame(&pack->fault, PACK_LACKS_LIST);
		else if (pack->list_fault != PACK_IS_GOOD)
			port_blame(&pack->fault, pack->list_fault);
		else if (pack->fault == PACK_IS_GOOD)
			port_blame(&pack->fault, PACK_LIST_IS_BAD);
	}
	else if (left && pack->list_fault == PACK_IS_GOOD)
	{
		LINE_ADD(&line, "pack %d: the list omits some map files. Check that all files belong to this pack (%d omitted).",
			found->packs, left);
		port_line_end(&found->facts, &line);
	}
	else if (left && pack->list_fault == PACK_LIST_IS_BAD)
	{
		pack->refused = 1;
		port_blame(&pack->fault, PACK_LIST_IS_BAD);
	}
	else if (left)
		port_blame(&pack->fault, PACK_MAP_IS_LEFT_OUT);
}

/* Adds the pack's highest-priority fault and its folder to the fault log
   for the player. */
static void port_pack_say_fault(struct port_packs *found, const struct port_pack *pack)
{
	char shown[PORT_PATH_SIZE];
	struct port_line line = {"", 0};
	port_shown(pack->folder, shown, sizeof(shown));
	LINE_ADD(&line, "fault: pack %d: ", found->packs);
	if (pack->fault == PACK_IS_SHUT && pack->unreadable_list)
		LINE_ADD(&line, "%s: ", pack->unreadable_list);
	else if (pack->fault == PACK_LIST_IS_BAD || pack->fault == PACK_LIST_IS_UNKNOWN)
		LINE_ADD(&line, "%s: ", pack->fault_list ? pack->fault_list : PORT_PATCH_NAME);
	LINE_ADD(&line, "%s The folder: %s", port_fault_words[pack->fault], shown);
	port_line_end(&found->faults, &line);
}

void port_pack_look(struct port_packs *found, const char *folder, const struct port_names *files, enum port_pack_fault fault)
{
	struct port_pack pack = {.folder = folder, .files = files, .list_fault = PACK_IS_GOOD, .fault = fault};
	struct port_pack_list patch_v3 = {.is_later = 1, .log_prefix = PORT_PATCHES_NAME};
	struct port_pack_list patch = {.log_prefix = PORT_PATCH_NAME};
	char name[16];
	found->packs++;
	port_pack_begin(&pack, &patch_v3, &patch);
	port_pack_read(found, &pack, &patch_v3, &patch);
	port_list_records(found, &pack, pack.has_patch_v3 ? &patch_v3 : &patch);
	if (pack.has_patch_v3)
	{
		const int patch_v3_records = pack.records;
		enum port_pack_fault patch_v3_fault;
		if (!patch_v3_records && pack.list_fault == PACK_IS_GOOD)
		{
			pack.list_fault = PACK_LIST_IS_BAD; /* too little data for a record */
			pack.fault_list = PORT_PATCHES_NAME;
		}
		patch_v3_fault = pack.list_fault;
		if (!pack.used && pack.has_patch)
			port_pack_fall_back(found, &pack, &patch);
		if (patch_v3_fault != PACK_IS_GOOD)
			port_pack_make(found, &pack, &patch_v3, patch_v3_records, patch_v3_fault);
	}
	port_pack_judge(found, &pack, &patch_v3);
	free(patch_v3.bytes);
	free(patch.bytes);
	free(pack.maps);
	port_names_free(&pack.map_names);
	if (pack.refused)
	{
		found->refused++;
		snprintf(name, sizeof(name), "refused%d", found->packs);
		port_package_add(found, name, folder);
	}
	if (pack.fault != PACK_IS_GOOD)
		port_pack_say_fault(found, &pack);
}
