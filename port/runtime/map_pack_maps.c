/* port/runtime/map_pack_maps.c checks a map pack's map file and builds a menu record from it (port/docs/map_packs.md).

   Start at port_say_map for the length and header checks. A map can pass them and still fail to load.

   When a map lacks a usable record, port_record_of_map builds one from that map's scenario entry.
   Other maps in the same pack may still have readable records. port_map_number reads just the map
   number. The full record also needs the names, descriptions, flags, team limits and picture.
   The runtime checks each address and length against the available data.

   The offsets and layout numbers are in map_pack_layout.h. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#endif

#include "disc_files.h"
#include "runtime.h"
#include "map_packs.h"
#include "map_pack_layout.h"

/* the largest multiplayer map (cache_file_get_maximum_size, src/maps/cache_file_size_limits.cpp) */
#define MAP_LARGEST 0x5000000ul
/* where the memory for a map's data begins (k_cache_tag_memory_base_address, map_tags_and_load_progress.h) */
#define TAG_MEMORY 0x80061000u
/* A match sends the first 127 letters of a map's path to the other players (k_session_scenario_path_length). In front of
   the file's name stand the 20 of "t:\content\0001117d\" */
#define NAME_MOST (127 - 20)

/* the build whose maps the game loads (version_is_compatible, src/saves/version_compatibility.cpp) */
static const char port_game_build[] = "02.09.27.09809";

/* the shared files, in the order of a header's bytes for them
   (cache_file_slot_from_type, src/maps/cache_file_slots.cpp) */
static const char *const port_shared_maps[SHARED_MAPS] = {"mainmenu.map", "shared.map", "single_player_shared.map"};

/* ---- whether the game can play it ---- */

static uint64_t port_time_at(const unsigned char *bytes)
{
	return port_word_at(bytes) | (uint64_t)port_word_at(bytes + 4) << 32;
}

/* Writes the host path of shared map file NUMBER from the player's copy into PATH, which needs PORT_PATH_SIZE bytes.
   Returns 1 on success, or 0 if mapping the path fails. */
static int port_shared_path(int number, char *path)
{
	char console_path[64];
	snprintf(console_path, sizeof(console_path), "d:\\maps\\%s", port_shared_maps[number]);
	return port_host_path(console_path, path, PORT_PATH_SIZE) == 0;
}

/* Looks up shared map file NUMBER from the player's copy, caches the result in FOUND, and returns its entry.
   Only the first call for a given NUMBER opens the file. Sets THERE if the file opens and its header timestamp is read,
   and stores that timestamp in MADE. */
static const struct port_shared_map *port_shared_look(struct port_packs *found, int number)
{
	struct port_shared_map *shared = &found->shared[number];
	struct port_disc_file file;
	unsigned char made[MAP_TIME_BYTES];
	char path[PORT_PATH_SIZE];
	if (shared->asked)
		return shared;
	shared->asked = 1;
	if (!port_shared_path(number, path) || port_disc_open(path, &file) != 0)
		return shared;
	shared->there = file.size >= MAP_HEADER_BYTES && port_disc_read(&file, MAP_MADE, made, sizeof(made)) == sizeof(made);
	if (shared->there)
		shared->made = port_time_at(made);
	port_disc_close(&file);
	return shared;
}

/* Checks whether the map's required shared files match the player's copy and appends the result to LINE.
   The header stores the timestamp each shared file was made (cache_copy_advance, step 4).
   Returns 1 if every required shared file is readable and has the matching timestamp, or 0 otherwise. */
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
		{
			const unsigned long days = (unsigned long)((needed > here->made ? needed - here->made : here->made - needed) / day);
			LINE_ADD(line, " The required %s is ", port_shared_maps[i]);
			if (days)
				LINE_ADD(line, "%lu day%s", days, days == 1 ? "" : "s");
			else
				LINE_ADD(line, "less than a day");
			LINE_ADD(line, " %s than your copy.", needed > here->made ? "newer" : "older");
		}
		else
			LINE_ADD(line, " Cannot read the required file %s.", port_shared_maps[i]);
		fits = 0;
	}
	if (fits)
		LINE_ADD(line, " Shared files match.");
	return fits;
}

/* Reads MAP_HEADER_BYTES from the start of FILE into HEADER and checks the "daeh" and "toof" markers.
   Returns 1 if the full header is read and both markers match, or 0 otherwise. */
static int port_header_read(const struct port_disc_file *file, unsigned char *header)
{
	return port_disc_read(file, 0, header, MAP_HEADER_BYTES) == MAP_HEADER_BYTES && memcmp(header, "daeh", 4) == 0 &&
		memcmp(header + MAP_FOOTER, "toof", 4) == 0;
}

/* Checks the header against the file's actual LENGTH and the game's requirements.
   Adds the results to the log line. Returns PACK_IS_GOOD if all checks pass
   or the highest-priority fault if any fail. */
static enum port_pack_fault port_say_header(struct port_packs *found, struct port_line *line, const unsigned char *header,
	unsigned long long length)
{
	const unsigned long whole = port_word_at(header + MAP_LENGTH), version = port_word_at(header + MAP_VERSION);
	enum port_pack_fault fault = PACK_IS_GOOD;
	if (length < whole)
	{
		LINE_ADD(line, " (incomplete, expected %lu)", whole);
		port_blame(&fault, PACK_MAP_IS_BAD);
	}
	if (whole > MAP_LARGEST)
	{
		LINE_ADD(line, ". The map exceeds the limit of %lu bytes", MAP_LARGEST);
		port_blame(&fault, PACK_IS_OF_OTHER_VERSION);
	}
	LINE_ADD(line, ". Map version %lu", version);
	if (version != MAP_THIS_VERSION)
	{
		LINE_ADD(line, " (expected %d)", MAP_THIS_VERSION);
		port_blame(&fault, PACK_IS_OF_OTHER_VERSION);
	}
	/* (which other build is not said: a report has no words out of the game's files) */
	if (strncmp((const char *)header + MAP_BUILD, port_game_build, MAP_BUILD_BYTES) == 0)
		LINE_ADD(line, ". Game build matches.");
	else
	{
		LINE_ADD(line, ". Made for a different build of the game.");
		port_blame(&fault, PACK_IS_OF_OTHER_VERSION);
	}
	if (!port_say_shared(found, line, header))
		port_blame(&fault, PACK_IS_OF_OTHER_DISC);
	return fault;
}

enum port_pack_fault port_say_map(struct port_packs *found, struct port_line *line, const char *path)
{
	struct port_disc_file file;
	unsigned char header[MAP_HEADER_BYTES];
	const unsigned long long length = port_file_length(path);
	int is_map;
	LINE_ADD(line, " File size %llu bytes", length);
	if (port_disc_open(path, &file) != 0)
	{
		LINE_ADD(line, ". Cannot open the map file.");
		return PACK_IS_SHUT;
	}
	is_map = port_header_read(&file, header);
	port_disc_close(&file);
	if (is_map)
		return port_say_header(found, line, header, length);
	LINE_ADD(line, ". The map header is missing or invalid.");
	return PACK_MAP_IS_BAD;
}

/* ---- the map's data ---- */

/* An open map file and the data the game loads from it. The two blocks are consecutive in the file.
   The game loads the first at the start of the allocated memory and the second at the end. */
struct port_map_data
{
	struct port_disc_file file;
	uint32_t place;                   /* where the first block begins in the file */
	uint32_t first, second, memory;   /* the lengths of the two and of that memory */
	unsigned char needs[SHARED_MAPS]; /* whether the map goes with each of the shared files */
	char short_name[MAP_SHORT_NAME_BYTES]; /* its own name for its file */
};

/* Opens a map's file and fills in DATA. Returns 1 with data->file open, which the caller closes. Returns 0 with nothing open
   if the file cannot be opened, is no map, or has two blocks that do not fit into the memory for them. */
static int port_data_open(const char *path, struct port_map_data *data)
{
	unsigned char header[MAP_HEADER_BYTES];
	if (port_disc_open(path, &data->file) != 0)
		return 0;
	if (port_header_read(&data->file, header))
	{
		data->place = (uint32_t)port_word_at(header + MAP_DATA_AT);
		data->first = (uint32_t)port_word_at(header + MAP_DATA_FIRST);
		data->second = (uint32_t)port_word_at(header + MAP_DATA_SECOND);
		data->memory = (uint32_t)port_word_at(header + MAP_DATA_MEMORY);
		memcpy(data->needs, header + MAP_NEEDS, sizeof(data->needs));
		memcpy(data->short_name, header + MAP_SHORT_NAME, sizeof(data->short_name));
		data->short_name[sizeof(data->short_name) - 1] = 0;
		if (data->first <= data->memory && data->second <= data->memory - data->first)
			return 1;
	}
	port_disc_close(&data->file);
	return 0;
}

/* Reads what the game has at ADDRESS once it has loaded the map. Returns 1, or 0 where the map has no such SIZE bytes. */
static int port_data_read(const struct port_map_data *data, uint32_t address, void *bytes, uint32_t size)
{
	const uint32_t offset = address - TAG_MEMORY, second_at = data->memory - data->second;
	long long place = data->place;
	if (offset > data->memory || size > data->memory - offset)
		return 0;
	if (offset >= second_at)
		place += (long long)data->first + (offset - second_at);
	else if (offset <= data->first && size <= data->first - offset)
		place += offset;
	else
		return 0;
	return port_disc_read(&data->file, place, bytes, size) == (long)size;
}

/* the address of the one record of a list, which is its length and its address; 0 if it has none or several */
static uint32_t port_list_of_one(const struct port_map_data *data, uint32_t address)
{
	unsigned char list[8];
	return port_data_read(data, address, list, sizeof(list)) && port_word_at(list) == 1 ? (uint32_t)port_word_at(list + 4) : 0;
}

/* The address of a tag's data; 0 if there is no such tag of the GROUP. A tag is one piece of the map's data, such as the
   scenario or a picture. The lower half of TAG is its place in the list of tags, and the upper half is not checked. GROUP
   is the kind of tag: four letters, which stand backwards in the file. */
static uint32_t port_tag_address(const struct port_map_data *data, uint32_t tag, const char *group)
{
	unsigned char tags[TAGS_BYTES], entry[TAG_BYTES];
	const uint32_t number = tag & 0xffff;
	if (!port_data_read(data, TAG_MEMORY, tags, sizeof(tags)) || memcmp(tags + TAGS_BYTES - 4, "sgat", 4) != 0 ||
		number >= port_word_at(tags + TAGS_COUNT) ||
		!port_data_read(data, (uint32_t)port_word_at(tags + TAGS_LIST) + number * TAG_BYTES, entry, sizeof(entry)) ||
		memcmp(entry, group, 4) != 0)
		return 0;
	return (uint32_t)port_word_at(entry + TAG_ADDRESS);
}

/* ---- the map's record ---- */

static int port_half_at(const unsigned char *bytes)
{
	return bytes[0] | bytes[1] << 8;
}

/* reads the map's entry for the menu, which its scenario has; NULL, or the check that failed */
static const char *port_entry_read(const struct port_map_data *data, unsigned char *entry)
{
	unsigned char tag[4], type[2];
	uint32_t scenario = 0, menu, entry_at;
	if (port_data_read(data, TAG_MEMORY + TAGS_SCENARIO, tag, sizeof(tag)))
		scenario = port_tag_address(data, (uint32_t)port_word_at(tag), "rncs");
	if (!scenario)
		return "the scenario is missing or unreadable";
	if (!port_data_read(data, scenario + SCENARIO_TYPE, type, sizeof(type)) || port_half_at(type) != SCENARIO_MULTIPLAYER)
		return "the scenario does not identify a multiplayer map";
	menu = port_list_of_one(data, scenario + SCENARIO_MENU);
	entry_at = menu ? port_list_of_one(data, menu + MENU_MAPS) : 0;
	return entry_at && port_data_read(data, entry_at, entry, ENTRY_BYTES) ? NULL : "the scenario has no usable menu entry";
}

/* Reads the rows of a picture into ROWS out of the map's own file or of the shared file that BITMAP names. NULL, or the
   check that failed. The file's rows may be longer than a record's */
static const char *port_rows_read(const struct port_map_data *data, const unsigned char *bitmap, unsigned char *rows)
{
	const uint32_t place = (uint32_t)port_word_at(bitmap + BITMAP_PLACE);
	const uint32_t stored_row_length = (uint32_t)port_word_at(bitmap + BITMAP_LENGTH) / PATCH_ROWS;
	const int shared = (int)(place >> 30) - 1; /* -1: the map's own file (cache_location_file_type, cache_file_reads.cpp) */
	struct port_disc_file file = data->file;
	char path[PORT_PATH_SIZE];
	int row, whole = 1;
	if (shared >= 0 && (!data->needs[shared] || !port_shared_path(shared, path) || port_disc_open(path, &file) != 0))
		return "the shared file for the menu picture is unavailable";
	for (row = 0; row < PATCH_ROWS && whole; row++)
		whole = port_disc_read(&file, (long long)(place & 0x3fffffff) + (long long)row * stored_row_length,
			rows + row * PATCH_ROW_BYTES, PATCH_ROW_BYTES) == PATCH_ROW_BYTES;
	if (shared >= 0)
		port_disc_close(&file);
	return whole ? NULL : "the game could not read the entire menu picture";
}

/* reads the picture of the bitmap TAG into ROWS, as a record has it; NULL, or the check that failed */
static const char *port_picture_read(const struct port_map_data *data, uint32_t tag, unsigned char *rows)
{
	const uint32_t bitmaps = port_tag_address(data, tag, "mtib");
	const uint32_t bitmap_at = bitmaps ? port_list_of_one(data, bitmaps + BITMAP_LIST) : 0;
	unsigned char bitmap[BITMAP_BYTES];
	unsigned long length;
	if (!bitmap_at || !port_data_read(data, bitmap_at, bitmap, sizeof(bitmap)))
		return "the menu picture is missing or unreadable";
	length = port_word_at(bitmap + BITMAP_LENGTH);
	if (port_half_at(bitmap + BITMAP_WIDTH) != PATCH_ROW_BYTES / 4 || port_half_at(bitmap + BITMAP_HEIGHT) != PATCH_ROWS ||
		bitmap[BITMAP_DEPTH] != 1 || port_half_at(bitmap + BITMAP_TYPE) != BITMAP_FLAT ||
		port_half_at(bitmap + BITMAP_FORMAT) != BITMAP_32_BITS || length % PATCH_ROWS || length / PATCH_ROWS < PATCH_ROW_BYTES)
		return "the menu picture has the wrong size or format";
	return port_rows_read(data, bitmap, rows);
}

/* Puts the name of the map's file into a record, without its ending. Its letters are those of the map's own name for the
   file where only the capitals differ: in a system link match the machines compare the whole path, and a copy of a pack may
   have other capitals. NULL, or the check that failed */
static const char *port_name_put(const struct port_map_data *data, const char *path, unsigned char *record)
{
	const char *name = strrchr(path, '/') + 1;
	const size_t length = strcspn(name, "."); /* (the game ends a map's name at the first dot) */
	if (strcasecmp(name + length, ".map") != 0)
		return "the file name has an extra dot before .map";
	if (length > NAME_MOST)
		return "the file name is too long";
	memcpy(record + PATCH_MAP_PATH, name, length);
	if (strlen(data->short_name) == length && strncasecmp(name, data->short_name, length) == 0)
		memcpy(record + PATCH_MAP_PATH, data->short_name, length);
	return NULL;
}

unsigned long port_map_number(const char *path)
{
	struct port_map_data data;
	unsigned char entry[ENTRY_BYTES];
	unsigned long number = 0;
	if (!port_data_open(path, &data))
		return 0;
	if (!port_entry_read(&data, entry))
		number = port_word_at(entry + ENTRY_MAP_ID);
	port_disc_close(&data.file);
	return number > MAP_NUMBER_MOST ? 0 : number;
}

const char *port_record_of_map(const char *path, unsigned char *record)
{
	struct port_map_data data;
	unsigned char entry[ENTRY_BYTES];
	const char *wrong;
	if (!port_data_open(path, &data))
		return "the map header is unreadable or invalid";
	memset(record, 0, PATCH_BYTES);
	wrong = port_entry_read(&data, entry);
	if (!wrong)
	{
		memcpy(record + PATCH_MAP_ID, entry + ENTRY_MAP_ID, 4);
		memcpy(record + PATCH_NAMES, entry + ENTRY_NAMES, PATCH_ORDER - PATCH_NAMES);
		memcpy(record + PATCH_ORDER, entry + ENTRY_ORDER, PATCH_PICTURE - PATCH_ORDER);
		wrong = port_record_wrong(record);
	}
	if (!wrong)
		wrong = port_picture_read(&data, (uint32_t)port_word_at(entry + ENTRY_PICTURE), record + PATCH_PICTURE);
	if (!wrong)
		wrong = port_name_put(&data, path, record);
	port_disc_close(&data.file);
	if (!wrong)
		port_record_finish(record);
	return wrong;
}
