/* port/runtime/map_pack_entries.c: a patch_v3.lvl in a form that the game does not know (port/docs/map_packs.md).

   The reported length is 8 bytes plus 185,344 per map, four more per map than a record takes. No complete
   record was found at any offset. The layout is unconfirmed, so the search uses each map's file name and
   the number in its own file.

   The map number immediately follows the path field in a record. port_entries_find looks for both and
   logs their offsets so a report can confirm the layout. port_record_of_entry makes a record of
   what stands from there on if the number matches and the record fits. The paths must give a length between
   FROM_PATH and FROM_PATH + MORE_BYTES, with at most MORE_BYTES left over in the list. The words, the flags
   and the limits of teams must pass port_record_wrong. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <strings.h>
#endif

#include "runtime.h"
#include "map_packs.h"
#include "map_pack_layout.h"

enum
{
	FIRST_NUMBERS = 4,                            /* of the list, for the log */
	FROM_PATH = PATCH_BYTES - PATCH_MAP_PATH,     /* a record from its map's path on */
	NUMBER_PLACE = PATCH_MAP_ID - PATCH_MAP_PATH, /* byte offset of the map number from the start of the path */
	NUMBER_FARTHEST = 0x200,                      /* and how far it is looked for, for the log */
	/* the most bytes that an entry may have beyond FROM_PATH, and that the file may have besides its whole entries */
	MORE_BYTES = 64
};

/* ---- where the paths and the numbers stand ---- */

static int port_is_printable(unsigned char byte)
{
	return byte >= ' ' && byte <= '~';
}

/* Return the byte offset of the first match for the map number after START, or 0 if none begins within NUMBER_FARTHEST
   bytes. Zero means the map number is unavailable and is never searched for.
   A four-byte number can start at any byte. */
static long port_number_offset(const struct port_pack_list *list, long start, unsigned long number)
{
	long offset;
	for (offset = 1; number && offset <= NUMBER_FARTHEST && start + offset + 4 <= list->length; offset++)
		if (port_word_at(list->bytes + start + offset) == number)
			return offset;
	return 0;
}

/* Returns the start of a possible path whose file name begins with the LETTERS bytes at AT.
   Returns -1 if those bytes do not start the file name or if the next byte is neither zero nor a dot.
   The file name must follow a backslash or a nonprintable byte, or start the list.
   The search for the start of the path goes back at most PATCH_MAP_PATH_BYTES bytes. */
static long port_path_begin(const struct port_pack_list *list, long at, long letters)
{
	const unsigned char *bytes = list->bytes;
	long start = at;
	if (bytes[at + letters] && bytes[at + letters] != '.')
		return -1;
	while (start > 0 && at - start < PATCH_MAP_PATH_BYTES && port_is_printable(bytes[start - 1]))
		start--;
	return start == at || bytes[at - 1] == '\\' ? start : -1;
}

/* Finds the map's path in the list. Prefers the first path where the nearest occurrence of the map's number
   after the start of the path is where a record has it. Otherwise takes the first path. */
static void port_entry_find(const struct port_pack_list *list, struct port_pack_map *map)
{
	const long letters = (long)strcspn(map->name, ".");
	const int first = map->name[0] | 0x20; /* (as a small letter. This one byte is compared first, as most places fail by it) */
	long at;
	map->place = -1;
	map->number_offset = 0;
	for (at = 0; at + letters < list->length && map->number_offset != NUMBER_PLACE; at++)
	{
		long start, offset;
		if ((list->bytes[at] | 0x20) != first || strncasecmp((const char *)list->bytes + at, map->name, (size_t)letters) != 0 ||
			(start = port_path_begin(list, at, letters)) < 0)
			continue;
		offset = port_number_offset(list, start, map->number);
		if (map->place >= 0 && offset != NUMBER_PLACE)
			continue;
		map->place = start;
		map->number_offset = offset;
	}
}

/* Logs the list's first numbers, at most FIRST_NUMBERS of them. Where all four bytes of a number are printable, the
   log has the word "letters" in its place: a report has no words of the file. */
static void port_say_first_numbers(struct port_packs *found, const struct port_pack_list *list)
{
	struct port_line line = {"", 0};
	long i;
	if (list->length < 4)
		return;
	LINE_ADD(&line, "pack %d, " PORT_PATCHES_NAME ": first numbers: ", found->packs);
	for (i = 0; i < FIRST_NUMBERS && (i + 1) * 4 <= list->length; i++)
	{
		const unsigned char *four = list->bytes + i * 4;
		if (i)
			LINE_ADD(&line, ", ");
		if (port_is_printable(four[0]) && port_is_printable(four[1]) && port_is_printable(four[2]) && port_is_printable(four[3]))
			LINE_ADD(&line, "letters");
		else
			LINE_ADD(&line, "%lu", port_word_at(four));
	}
	LINE_ADD(&line, ".");
	port_line_end(&found->facts, &line);
}

int port_entries_find(struct port_packs *found, const struct port_pack_list *list, struct port_pack_map *maps, int count)
{
	int i, is_cut = 0;
	port_say_first_numbers(found, list);
	for (i = 0; i < count; i++)
	{
		struct port_line line = {"", 0};
		port_entry_find(list, &maps[i]);
		is_cut |= maps[i].number_offset == NUMBER_PLACE && list->length - maps[i].place < FROM_PATH;
		LINE_ADD(&line, "pack %d, map file %d, " PORT_PATCHES_NAME ": ", found->packs, i + 1);
		if (maps[i].place < 0)
			LINE_ADD(&line, "no matching file name");
		else if (!maps[i].number)
			LINE_ADD(&line, "found the file name");
		else if (!maps[i].number_offset)
			LINE_ADD(&line, "no matching map number near the path");
		else if (maps[i].number_offset != NUMBER_PLACE)
			LINE_ADD(&line, "map number in an unexpected position");
		else
			LINE_ADD(&line, "file name and map number match");
		if (!maps[i].number)
			LINE_ADD(&line, ". Cannot read a map number from the map file");
		if (maps[i].place >= 0)
		{
			LINE_ADD(&line, " (path at byte %ld", maps[i].place);
			if (maps[i].number_offset)
				LINE_ADD(&line, ", map number at byte %ld, offset %ld", maps[i].place + maps[i].number_offset,
					maps[i].number_offset);
			LINE_ADD(&line, ")");
		}
		LINE_ADD(&line, ".");
		port_line_end(&found->facts, &line);
	}
	return is_cut;
}

long port_entry_same(const struct port_pack_list *list, const struct port_pack_map *map, const unsigned char *record)
{
	const long from = map->place + PATCH_NAMES - PATCH_MAP_PATH, most = PATCH_BYTES - PATCH_NAMES;
	long same = 0;
	if (map->place < 0 || !map->number_offset)
		return -1;
	while (same < most && from + same < list->length && list->bytes[from + same] == record[PATCH_NAMES + same])
		same++;
	return same;
}

/* ---- a record of an entry ---- */

/* Returns the length of an entry in the list, as the paths show it: how far this map's path stands from the nearest path of
   the pack's other maps. Returns 0 if another map matches this path or lies off that spacing. With no other path
   there it is the way to the list's end. */
static long port_entry_length(const struct port_pack_list *list, const struct port_pack_map *maps, int count, int map_index)
{
	const long place = maps[map_index].place;
	long nearest = 0;
	int i;
	for (i = 0; i < count; i++)
	{
		const long apart = maps[i].place > place ? maps[i].place - place : place - maps[i].place;
		if (i == map_index || maps[i].place < 0)
			continue;
		if (!apart)
			return 0; /* two maps matched the same path */
		if (!nearest || apart < nearest)
			nearest = apart;
	}
	if (!nearest)
		return list->length - place;
	for (i = 0; i < count; i++)
		if (maps[i].place >= 0 && (maps[i].place - place) % nearest)
			return 0;
	return nearest;
}

const char *port_record_of_entry(const struct port_pack_list *list, const struct port_pack_map *maps, int count, int map_index,
	unsigned char *record)
{
	const long place = maps[map_index].place;
	const char *wrong;
	long length;
	if (place < 0)
		return "no entry matches the file name";
	if (!maps[map_index].number)
		return "no map number to verify the entry";
	if (maps[map_index].number_offset != NUMBER_PLACE)
		return "the map number is missing or in the wrong place";
	length = port_entry_length(list, maps, count, map_index);
	if (length < FROM_PATH || length > FROM_PATH + MORE_BYTES)
		return "the map entries have an unexpected size or spacing";
	if (list->length - place < FROM_PATH)
		return "the list ends partway through this map's entry";
	if (list->length % length > MORE_BYTES)
		return "the list does not divide into complete entries";
	memset(record, 0, PATCH_MAP_PATH);
	memcpy(record + PATCH_MAP_PATH, list->bytes + place, FROM_PATH);
	wrong = port_record_wrong(record);
	if (!wrong)
		port_record_finish(record);
	return wrong;
}
