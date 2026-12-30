/* port/runtime/map_pack_forms_test.cpp tests what becomes of the maps of a pack whose patch_v3.lvl is in a form that the
   game does not know, damaged or empty (map_pack_records.c, map_pack_maps.c, map_pack_entries.c).

   The reported files have 8 bytes plus 185,344 per map. Their first and third numbers are both 3. The position
   of the four extra bytes per entry is unknown. The own_words and entries groups try four possible layouts
   (enum list_form). Each case in left_out uses just one layout.

   A map's file here says as much of itself as its pack's case wants (enum map_says): what the menu shows with a picture,
   the same without one, or nothing. So the port has to make the map's record of the map's file, or of its entry in
   patch_v3.lvl, or to leave the map out.

   HALO2_PORT_TEST_MODE picks the packs of a run:
   - without it, own_words: maps whose own files say enough for their records;
   - "entries": maps without a picture. Try the later list with and without a map number to check against it;
   - "left out": packs with maps that get no record;
   - "four packs" and "one missing": the check and the game read the same packs with an old patch.lvl;
   - "disc map": patch.lvl alone, first without a map file and then with one;
   - "wrong maps": one pack, most of whose maps have one wrong value in their own file (wrong_maps, test_wrong_maps).
   Each group is a run of its own, as the log has no room for all.
   map_pack_form_checks.py holds the log's lines against them. Start at main. */

#include "test.h"
#include "test_root.h"
#include "level_catalog.h"
#include "map_pack_test_files.h"

enum { DISC_MAP = 50 };
static s_multiplayer_level_entry g_disc;
static bool g_game_started;

s_multiplayer_level_entry *level_find_multiplayer_map(long number)
{
	if (!g_game_started)
		TEST_CHECK("XFindFirstContent", "the check never looks up a disc map", false);
	return number == DISC_MAP ? &g_disc : NULL;
}

/* ---- a map that says of itself what the menu shows ---- */

enum
{
	TAG_MEMORY = 0x80061000, /* k_cache_tag_memory_base_address */
	/* the file: its header, the two blocks of its data, and its picture */
	FIRST_BYTES = 0x200,
	SECOND_BYTES = 0x1200,
	MEMORY_BYTES = 0x4000,
	FIRST_AT = MAP_HEADER_BYTES,
	SECOND_AT = FIRST_AT + FIRST_BYTES,
	PICTURE_AT = SECOND_AT + SECOND_BYTES,
	FILE_ROW_BYTES = PATCH_ROW_BYTES + 0x10, /* a row of the file is a little longer than one of a record */
	PICTURE_BYTES = PATCH_ROWS * FILE_ROW_BYTES,
	OWN_MAP_BYTES = PICTURE_AT + PICTURE_BYTES,
	ROW_FILL = 0x30,
	ROW_PADDING = 0xee,
	OWN_WORDS_LETTER = 'O', /* Names and descriptions from the map itself. make_record uses 'M' for the list. */
	/* the first block has the list of the tags: the scenario and the picture */
	TAGS_AT = TAGS_BYTES,
	/* and the second what the two lead to */
	SCENARIO = 0,
	MENU = 0x3a0,
	ENTRY = 0x3c0,
	BITMAPS = 0x1030,
	BITMAP = 0x1080,
	IN_MENUS_FILE = 0x40000000, /* a picture's place in mainmenu.map */
	MENUS_PICTURE_AT = MAP_BYTES, /* make_shared_maps appends the picture to the file made by make_map */
	/* the name that the map has for a tag; the lower half is the tag's place in the list: the scenario, and the picture */
	FIRST_TAG = 0xe1740000
};

static BYTE g_map[OWN_MAP_BYTES];

/* where the game has a place of the second block, which it puts at the end of the memory */
static DWORD address_of(DWORD place)
{
	return TAG_MEMORY + MEMORY_BYTES - SECOND_BYTES + place;
}

static void put_list(BYTE *bytes, DWORD count, DWORD address)
{
	put_word(bytes, count);
	put_word(bytes + 4, address);
}

static void put_tag(int number, const char *group, DWORD address)
{
	BYTE *tag = g_map + FIRST_AT + TAGS_AT + number * TAG_BYTES;
	test_copy((char *)tag, group);
	put_word(tag + 4, FIRST_TAG + number);
	put_word(tag + TAG_ADDRESS, address);
}

/* Fill the visible bytes of each row and mark its first byte with the row number. */
static void put_rows(BYTE *rows, int bytes_in_a_row)
{
	for (int row = 0; row < PATCH_ROWS; row++)
	{
		BYTE *start = rows + row * bytes_in_a_row;
		test_fill(start, ROW_FILL, PATCH_ROW_BYTES);
		start[0] = (BYTE)row;
	}
}

/* Pad the file's rows with a distinct byte so a read that includes the padding fails the record check. */
static void put_picture(BYTE *rows)
{
	put_rows(rows, FILE_ROW_BYTES);
	for (int row = 0; row < PATCH_ROWS; row++)
		test_fill(rows + row * FILE_ROW_BYTES + PATCH_ROW_BYTES, ROW_PADDING, FILE_ROW_BYTES - PATCH_ROW_BYTES);
}

/* the header of g_map, which passes the pack search's checks for this disc */
static void put_header()
{
	made_map made = usual_map();
	made.declared_size = OWN_MAP_BYTES;
	put_map_header(g_map, made, 0);
	put_word(g_map + MAP_DATA_AT, FIRST_AT);
	put_word(g_map + MAP_DATA_FIRST, FIRST_BYTES);
	put_word(g_map + MAP_DATA_SECOND, SECOND_BYTES);
	put_word(g_map + MAP_DATA_MEMORY, MEMORY_BYTES);
}

/* Puts a whole map into g_map. Its scenario leads to an entry with its number and its words, and that to its picture.
   "rncs" is the kind of the scenario's tag and "mtib" that of the picture's: four letters, which stand backwards in the
   file. */
static void put_map(DWORD number)
{
	BYTE *second = g_map + SECOND_AT;
	test_fill(g_map, 0, sizeof(g_map));
	put_header();
	put_word(g_map + FIRST_AT + TAGS_LIST, TAG_MEMORY + TAGS_AT);
	put_word(g_map + FIRST_AT + TAGS_SCENARIO, FIRST_TAG);
	put_word(g_map + FIRST_AT + TAGS_COUNT, 2);
	test_copy((char *)g_map + FIRST_AT + TAGS_BYTES - 4, "sgat");
	put_tag(0, "rncs", address_of(SCENARIO));
	put_tag(1, "mtib", address_of(BITMAPS));

	second[SCENARIO + SCENARIO_TYPE] = SCENARIO_MULTIPLAYER;
	put_list(second + SCENARIO + SCENARIO_MENU, 1, address_of(MENU));
	put_list(second + MENU + MENU_MAPS, 1, address_of(ENTRY));
	test_fill(g_record, 0, PATCH_PICTURE);
	put_words(g_record, OWN_WORDS_LETTER);
	put_word(second + ENTRY + ENTRY_MAP_ID, number);
	put_word(second + ENTRY + ENTRY_PICTURE, FIRST_TAG + 1);
	for (int i = 0; i < PATCH_ORDER - PATCH_NAMES; i++)
		second[ENTRY + ENTRY_NAMES + i] = g_record[PATCH_NAMES + i];
	for (int i = 0; i < PATCH_PICTURE - PATCH_ORDER; i++)
		second[ENTRY + ENTRY_ORDER + i] = g_record[PATCH_ORDER + i];

	put_list(second + BITMAPS + BITMAP_LIST, 1, address_of(BITMAP));
	second[BITMAP + BITMAP_WIDTH] = PATCH_ROW_BYTES / 4;
	second[BITMAP + BITMAP_HEIGHT] = PATCH_ROWS;
	second[BITMAP + BITMAP_DEPTH] = 1;
	second[BITMAP + BITMAP_FORMAT] = BITMAP_32_BITS;
	put_word(second + BITMAP + BITMAP_PLACE, PICTURE_AT);
	put_word(second + BITMAP + BITMAP_LENGTH, PICTURE_BYTES);
	put_picture(g_map + PICTURE_AT);
}

/* returns true if the package has the record that the port has to make of such a map's file NAME.map */
static bool gives_own_record(const char *directory, DWORD number, const char *name)
{
	test_fill(g_record, 0, PATCH_PICTURE);
	put_word(g_record, PATCH_TYPE);
	put_word(g_record + PATCH_KIND, PATCH_NEW_MAP);
	test_copy((char *)g_record + PATCH_MAP_PATH, name);
	put_word(g_record + PATCH_MAP_ID, number);
	put_words(g_record, OWN_WORDS_LETTER);
	put_rows(g_record + PATCH_PICTURE, PATCH_ROW_BYTES);
	put_word(g_record + PATCH_SUM, sum_of(g_record, PATCH_BYTES));
	return gives_bytes(directory);
}

/* ---- a list in another form ---- */

enum
{
	LATER_KIND = 3, /* what the reported files have as their first number and as their third */
	FILE_HEADER = 8,
	REPORTED_ENTRY = 185344,
	MORE_BYTES = REPORTED_ENTRY - PATCH_BYTES,
	MOST_MAPS = 5
};

/* Where the four bytes stand that an entry has more than a record. In each form listed before OF_THE_GAME the file begins
   with a header of 8 bytes, and the entries follow it. begin_list goes by this order. */
enum list_form
{
	MORE_IN_FRONT,
	MORE_AT_THE_END,
	MORE_AFTER_HEADER, /* the entry's own: its type and its sum */
	ONE_HEADER_FOR_ALL,     /* no entry has a header, and twelve bytes more stand at its end */
	OF_THE_GAME,            /* no other form: records as the game has them, but with a wrong sum */
	NO_BYTES
};

static BYTE g_list[FILE_HEADER + MOST_MAPS * (REPORTED_ENTRY + 0x100)];
static DWORD g_list_bytes;

static void write_list_part(const BYTE *bytes, DWORD size)
{
	for (DWORD i = 0; i < size; i++)
		g_list[g_list_bytes++] = bytes[i];
}

static void begin_list(list_form form)
{
	static const BYTE header[FILE_HEADER] = {LATER_KIND, 0, 0, 0, 0x11, 0x22, 0x33, 0x84};
	g_list_bytes = 0;
	if (form < OF_THE_GAME)
		write_list_part(header, FILE_HEADER);
}

static void add_entry(list_form form, made_patch made)
{
	static const BYTE more[MORE_BYTES] = {LATER_KIND}, zeros[FILE_HEADER] = {0};
	if (form == NO_BYTES)
		return;
	if (form == OF_THE_GAME)
		made.wrong_sum = true;
	else
		made.type = made.kind = LATER_KIND;
	make_record(made);
	if (form == MORE_IN_FRONT)
		write_list_part(more, MORE_BYTES);
	if (form != ONE_HEADER_FOR_ALL)
		write_list_part(g_record, PATCH_KIND);
	if (form == MORE_AFTER_HEADER)
		write_list_part(more, MORE_BYTES);
	write_list_part(g_record + PATCH_KIND, PATCH_BYTES - PATCH_KIND);
	if (form == MORE_AT_THE_END || form == ONE_HEADER_FOR_ALL)
		write_list_part(more, MORE_BYTES);
	if (form == ONE_HEADER_FOR_ALL)
		write_list_part(zeros, FILE_HEADER);
}

/* ---- the packs ---- */

enum map_says { EVERYTHING, NO_PICTURE, NOTHING };
enum patch_lvl { OF_THE_FIRST_MAP, WITH_WRONG_SUM, OF_OTHER_KIND, OLD_DISC_MAP, NO_PATCH };
/* what is done to the list once it is made */
enum list_change
{
	NO_CHANGE,
	WORDS_OF_THE_MAPS,     /* each entry has the words of its map's own file, and only the picture is another */
	BYTES_BEFORE_THE_LAST, /* four more */
	LONGER_ENTRIES,
	NUMBERS_CHANGED_OVER,
	CUT_SHORT,
	NAME_AT_THE_END, /* Keep the file header and the number 3 that follows it. Zeros follow, up to the last map's name at the end. */
	NAME_WITHOUT_END
};

/* One pack, whose maps are form_XY, X the pack's place in the group and Y the map's in the pack. MADE_OF says for each map
   where its record has to come from: 'p' is patch.lvl, 'm' the map's own file, 'e' its entry in patch_v3.lvl, and '-'
   means that the game must not hear of the map */
struct pack_case
{
	const char *folder;
	list_form form;
	map_says says;
	patch_lvl patch;
	list_change change;
	const char *made_of;
	const char *what;
};

static const pack_case own_words[] = {
	{"d:\\content\\a in front", MORE_IN_FRONT, EVERYTHING, OF_THE_FIRST_MAP, NO_CHANGE, "pm",
		"two maps, four bytes in front of each entry: one from patch.lvl, one from its own file"},
	{"d:\\content\\b at the end", MORE_AT_THE_END, EVERYTHING, OF_THE_FIRST_MAP, NO_CHANGE, "pmmmm",
		"five maps, four bytes at the end of each entry: one from patch.lvl, four from their own files"},
	{"d:\\content\\c after the header", MORE_AFTER_HEADER, EVERYTHING, WITH_WRONG_SUM, WORDS_OF_THE_MAPS, "mm",
		"four bytes after each header and patch.lvl damaged: both from their own files"},
	{"d:\\content\\d one header", ONE_HEADER_FOR_ALL, EVERYTHING, NO_PATCH, NO_CHANGE, "mm",
		"one header for all and no patch.lvl: both from their own files"},
	{"d:\\content\\e damaged", OF_THE_GAME, EVERYTHING, OF_THE_FIRST_MAP, NO_CHANGE, "pm",
		"a patch_v3.lvl whose records are damaged: the second from its own file"},
	{"d:\\content\\f no bytes", NO_BYTES, EVERYTHING, WITH_WRONG_SUM, NO_CHANGE, "mm",
		"an empty patch_v3.lvl: both from their own files"}};

static const pack_case entries[] = {
	{"d:\\content\\a in front", MORE_IN_FRONT, NO_PICTURE, WITH_WRONG_SUM, NO_CHANGE, "eeeee",
		"five maps without a picture, four bytes in front of each entry: from the entries"},
	{"d:\\content\\b at the end", MORE_AT_THE_END, NO_PICTURE, OF_THE_FIRST_MAP, NO_CHANGE, "pe",
		"four bytes at the end of each entry: the second from its entry"},
	{"d:\\content\\c after the header", MORE_AFTER_HEADER, NO_PICTURE, WITH_WRONG_SUM, NO_CHANGE, "ee",
		"four bytes after each header: from the entries"},
	{"d:\\content\\d one header", ONE_HEADER_FOR_ALL, NO_PICTURE, NO_PATCH, NO_CHANGE, "ee",
		"one header for all: from the entries"},
	{"d:\\content\\e one map", MORE_AT_THE_END, NO_PICTURE, NO_PATCH, NO_CHANGE, "e",
		"a file with one entry: from the entry"},
	{"d:\\content\\f old list", MORE_AT_THE_END, NO_PICTURE, OLD_DISC_MAP, NO_CHANGE, "ee",
		"both maps get their entries from the later list beside an old patch.lvl"},
	{"d:\\content\\g no numbers", MORE_AT_THE_END, NOTHING, OLD_DISC_MAP, NO_CHANGE, "--",
		"neither file gives a map number to check against the later list"}};

static const pack_case left_out[] = {
	{"d:\\content\\a uneven", MORE_AT_THE_END, NO_PICTURE, OF_THE_FIRST_MAP, BYTES_BEFORE_THE_LAST, "p--",
		"entries that do not lie evenly are not used"},
	{"d:\\content\\b longer", MORE_AT_THE_END, NO_PICTURE, OF_THE_FIRST_MAP, LONGER_ENTRIES, "p-",
		"nor are entries much longer than a record"},
	{"d:\\content\\c other numbers", MORE_IN_FRONT, NO_PICTURE, OF_THE_FIRST_MAP, NUMBERS_CHANGED_OVER, "p-",
		"nor is an entry with another map's number"},
	{"d:\\content\\d cut short", MORE_AT_THE_END, NO_PICTURE, OF_THE_FIRST_MAP, CUT_SHORT, "p-",
		"nor is a file that is cut short"},
	{"d:\\content\\e name at the end", MORE_AT_THE_END, NO_PICTURE, OF_THE_FIRST_MAP, NAME_AT_THE_END, "p-",
		"a map's name as the last bytes of the file is no entry"},
	{"d:\\content\\f words", MORE_AFTER_HEADER, NO_PICTURE, OF_THE_FIRST_MAP, NAME_WITHOUT_END, "p-",
		"nor is one whose name has no end"},
	{"d:\\content\\g damaged", OF_THE_GAME, NO_PICTURE, OF_THE_FIRST_MAP, NO_CHANGE, "p-",
		"of a damaged patch_v3.lvl no entry is used"},
	{"d:\\content\\h silent", MORE_AT_THE_END, NOTHING, NO_PATCH, NO_CHANGE, "--",
		"maps that say nothing of themselves, and no patch.lvl"},
	{"d:\\content\\i other kind", MORE_AT_THE_END, NOTHING, OF_OTHER_KIND, NO_CHANGE, "--",
		"the same with a patch.lvl of a kind that the game does not know"}};

static int maps_of(const pack_case &pack)
{
	return (int)test_length(pack.made_of);
}

/* Give each test pack ten consecutive map numbers, as in map_pack_form_checks.py. */
static DWORD map_number(int pack, int map)
{
	enum { FIRST_TEST_MAP = 72000, PACK_NUMBER_STEP = 10 };
	return FIRST_TEST_MAP + pack * PACK_NUMBER_STEP + map;
}

/* puts into g_name the name of that map's file without .map */
static char g_name[] = "form_XY";
static void put_map_name(int pack, int map)
{
	g_name[5] = (char)('0' + pack);
	g_name[6] = (char)('0' + map);
}

/* the record of that map as patch.lvl has it */
static made_patch map_patch(int pack, int map)
{
	static char path[] = "scenarios\\multi\\made_up\\form_XY";
	put_map_name(pack, map);
	test_copy(path + sizeof(path) - sizeof(g_name), g_name);
	return usual_patch(map_number(pack, map), path);
}

static void write_map_file(const char *folder, const char *name)
{
	char file[32];
	test_copy(file, name);
	test_copy(file + test_length(file), ".map");
	add_to_file(folder, file, g_map, sizeof(g_map));
}

static void make_map_files(const pack_case &pack, int number)
{
	for (int map = 0; map < maps_of(pack); map++)
	{
		put_map(map_number(number, map));
		if (pack.says == NO_PICTURE)
			put_word(g_map + SECOND_AT + ENTRY + ENTRY_PICTURE, 0xffffffff);
		if (pack.says == NOTHING)
			put_list(g_map + SECOND_AT + SCENARIO + SCENARIO_MENU, 0, 0);
		put_map_name(number, map);
		write_map_file(pack.folder, g_name);
	}
}

/* After adding each map, apply the change for this test by editing the entry or appending bytes.
   WORDS_OF_THE_MAPS and NAME_WITHOUT_END locate the name and description fields
   relative to the end of the entry. Extra bytes before those fields do not
   change their distance from the end. */
static void change_list(list_change change, int map, int maps)
{
	static const BYTE zeros[0x100] = {0};
	if (change == WORDS_OF_THE_MAPS)
		put_words(g_list + g_list_bytes - PATCH_BYTES, OWN_WORDS_LETTER);
	if (change == LONGER_ENTRIES)
		write_list_part(zeros, 100);
	if (change == BYTES_BEFORE_THE_LAST && map == maps - 2)
		write_list_part(zeros, 4);
	if (change == NAME_WITHOUT_END && map == maps - 1)
		test_fill(g_list + g_list_bytes - PATCH_BYTES + PATCH_NAMES + PATCH_NAME_BYTES, 'x', PATCH_NAME_BYTES);
}

static void make_list(const pack_case &pack, int number)
{
	enum { CUT_TO = 300000, NAME_FILE_BYTES = 200000 };
	const int maps = maps_of(pack);
	begin_list(pack.form);
	for (int map = 0; map < maps; map++)
	{
		made_patch made = map_patch(number, map);
		if (pack.change == NUMBERS_CHANGED_OVER)
			made.map_id = map_number(number, maps - 1 - map);
		add_entry(pack.form, made);
		change_list(pack.change, map, maps);
	}
	if (pack.change == CUT_SHORT)
		g_list_bytes = CUT_TO;
	if (pack.change == NAME_AT_THE_END)
	{
		test_fill(g_list + FILE_HEADER + 4, 0, NAME_FILE_BYTES);
		put_map_name(number, maps - 1);
		test_copy((char *)g_list + NAME_FILE_BYTES - (sizeof(g_name) - 1), g_name);
		g_list_bytes = NAME_FILE_BYTES;
	}
	add_to_file(pack.folder, "patch_v3.lvl", g_list, g_list_bytes);
}

static void make_pack(const pack_case &pack, int number)
{
	CreateDirectoryA(pack.folder, NULL);
	make_map_files(pack, number);
	make_list(pack, number);
	made_patch patch = pack.patch == OLD_DISC_MAP ? usual_patch(DISC_MAP, "old") : map_patch(number, 0);
	patch.wrong_sum = pack.patch == WITH_WRONG_SUM;
	if (pack.patch == OF_OTHER_KIND)
		patch.kind = 2;
	if (pack.patch != NO_PATCH)
		add_record(pack.folder, "patch.lvl", patch);
}

/* ---- the checks ---- */

/* The folder that the game has for the map with this number, such as "t:\content\0001194b". The next call overwrites it. */
static const char *directory_of(DWORD number)
{
	static char directory[] = "t:\\content\\00000000";
	for (int i = 0; i < 8; i++)
		directory[sizeof(directory) - 2 - i] = "0123456789abcdef"[number >> i * 4 & 15];
	return directory;
}

/* Returns true if the game can open the map and read the expected record.
   For 'm' the expected record comes from the map's own data. For 'p' and
   'e' the same record is expected from patch.lvl and the list entry,
   respectively. For '-' the test returns true if the map cannot be opened. */
static bool map_is_right(char made_of, int pack, int map)
{
	const DWORD number = map_number(pack, map);
	const char *directory = directory_of(number);
	char path[MAX_PATH];
	put_map_name(pack, map);
	test_copy(path, directory);
	test_copy(path + test_length(path), "\\");
	test_copy(path + test_length(path), g_name);
	test_copy(path + test_length(path), ".map");
	if (made_of == '-')
		return !opens(path);
	return opens(path) && (made_of == 'm' ? gives_own_record(directory, number, g_name) :
		gives_record(directory, map_patch(pack, map)));
}

/* Follow the part of level_apply_map_package that replaces the path in the
   disc's slot. Read the number in the record, just as the game does. */
static void apply_to_disc(const char *directory)
{
	DWORD number = 0;
	if (!read_record(directory))
		return;
	for (int i = 0; i < 4; i++)
		number |= (DWORD)g_read[PATCH_MAP_ID + i] << (8 * i);
	s_multiplayer_level_entry *entry = level_find_multiplayer_map(number);
	if (!entry)
		return;
	/* These test records have just the file name in the path field. */
	const char *name = (const char *)g_read + PATCH_MAP_PATH;
	test_copy(entry->map_path, directory);
	test_copy(entry->map_path + test_length(directory), "\\");
	test_copy(entry->map_path + test_length(directory) + 1, name);
}

static long packages_found(bool check_disc = false)
{
	XCONTENT_FIND_DATA content;
	long packages = 0;
	HANDLE find = XFindFirstContent("t:\\", 0, &content);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		if (check_disc)
			apply_to_disc(content.szContentDirectory);
		packages++;
	}
	while (XFindNextContent(find, &content));
	XFindClose(find);
	return packages;
}

/* make_four_packs in map_pack_checks.py writes these before the startup check. */
static void test_four_packs(bool missing)
{
	const int sizes[] = {2, 5, 2, 2};
	TEST_CHECK("XFindNextContent", "only the pack maps with files reach the game", packages_found(true) == (missing ? 10 : 11));
	TEST_CHECK("ReadFile", "the disc map keeps its own path after the game reads all four packs",
		test_same(g_disc.map_path, "disc"));
	for (int pack = 0; pack < 4; pack++)
		for (int map = 0; map < sizes[pack]; map++)
		{
			bool absent = missing && pack == 3 && map == 1;
			TEST_CHECK("ReadFile", "each available map supplies its own record", map_is_right(absent ? '-' : 'm', pack, map));
		}
}

static void test_disc_map()
{
	const char *folder = "d:\\content\\disc";
	made_patch replacement = usual_patch(DISC_MAP, "replacement");
	make_patch(folder, replacement);
	make_patch("d:\\content\\new", usual_patch(72000, "new"));
	TEST_CHECK("XFindNextContent", "without either map file the disc pack is refused and only the new map is listed",
		packages_found(true) == 2 && !opens("t:\\content\\00000032\\patch.lvl") &&
		gives_record(directory_of(72000), usual_patch(72000, "new")));
	TEST_CHECK("ReadFile", "a missing map in patch.lvl alone leaves the disc map intact", test_same(g_disc.map_path, "disc"));
	make_map(folder, "replacement.map", usual_map(), 1);
	TEST_CHECK("XFindNextContent", "the package with its file replaces the disc map",
		packages_found(true) == 2 && test_same(g_disc.map_path, "t:\\content\\00000032\\replacement") &&
		gives_record(directory_of(DISC_MAP), replacement) && opens("t:\\content\\00000032\\replacement.map"));
}

/* returns true if a record that the port has made, the last one held against g_record, can be read in two parts and ends
   where a patch.lvl ends */
static bool reads_in_parts(const char *directory)
{
	enum { FIRST_PART = 1000 };
	char path[MAX_PATH];
	DWORD first = 0, second = 0, extra_bytes_read = 1;
	BYTE byte;
	patch_path(path, directory);
	HANDLE file = open_pack_file(path);
	ReadFile(file, g_read, FIRST_PART, &first, NULL);
	ReadFile(file, g_read + FIRST_PART, PATCH_BYTES - FIRST_PART, &second, NULL);
	ReadFile(file, &byte, 1, &extra_bytes_read, NULL);
	CloseHandle(file);
	bool same = first == FIRST_PART && second == PATCH_BYTES - FIRST_PART && !extra_bytes_read;
	for (long i = 0; i < PATCH_BYTES && same; i++)
		same = g_read[i] == g_record[i];
	return same;
}

/* Makes the packs in a group and checks each map. REFUSED counts the
   extra packages the game must reject. In left_out, the cut and damaged
   lists each count once even though patch.lvl supplies the first map.
   The silent and other kind packs each count once because neither
   supplies a record. */
static void test_group(const pack_case *packs, int count, long refused)
{
	long maps = 0;
	for (int i = 0; i < count; i++)
	{
		make_pack(packs[i], i);
		for (const char *made_of = packs[i].made_of; *made_of; made_of++)
			maps += *made_of != '-';
	}
	TEST_CHECK("XFindNextContent", "gives the game each map that has a record, and a package to refuse for each pack without any",
		packages_found() == maps + refused);
	for (int i = 0; i < count; i++)
	{
		bool right = true;
		for (int map = 0; map < maps_of(packs[i]); map++)
			right = map_is_right(packs[i].made_of[map], i, map) && right;
		TEST_CHECK("ReadFile", packs[i].what, right);
	}
}

/* ---- maps that say something wrong of themselves ---- */

/* One map of the pack "wrong maps". A word of its file has another value than it should. */
struct wrong_map
{
	DWORD place, value;
	const char *what;
};

static const wrong_map wrong_maps[] = {
	{MAP_DATA_AT, 0x7ffffff0, "data past the end of the file"},
	{MAP_DATA_FIRST, 0xffffffff, "a first block longer than the memory for it"},
	{MAP_DATA_MEMORY, 0, "no memory for its data"},
	{FIRST_AT + TAGS_LIST, 0xfffffff8, "a list of tags at the end of all addresses"},
	{FIRST_AT + TAGS_COUNT, 0, "a list with no tag"},
	{FIRST_AT + TAGS_SCENARIO, 0xffffffff, "no scenario"},
	{FIRST_AT + TAGS_AT + TAG_ADDRESS, TAG_MEMORY + MEMORY_BYTES - 4, "the scenario extends past allocated memory"},
	{FIRST_AT + TAGS_AT + TAG_ADDRESS, TAG_MEMORY + FIRST_BYTES + 0x10, "a scenario between the two blocks"},
	{SECOND_AT + SCENARIO + SCENARIO_TYPE, 0, "a scenario of the campaign"},
	{SECOND_AT + SCENARIO + SCENARIO_MENU, 2, "two entries for the menu"},
	{SECOND_AT + MENU + MENU_MAPS + 4, 0x7fffffff, "an entry outside the memory"},
	{SECOND_AT + MENU + MENU_MAPS + 4, TAG_MEMORY + MEMORY_BYTES - 0x100, "the entry extends past allocated memory"},
	{SECOND_AT + ENTRY + ENTRY_MAP_ID, 0xffffffff, "no number"},
	{SECOND_AT + ENTRY + ENTRY_NAMES, 0, "no name"},
	{SECOND_AT + ENTRY + ENTRY_ORDER + 4, 0x82, "flags that the game does not have"},
	{SECOND_AT + ENTRY + ENTRY_ORDER + 8, 0x09080808, "nine teams"},
	{SECOND_AT + ENTRY + ENTRY_PICTURE, FIRST_TAG, "a scenario in the place of a picture"},
	{SECOND_AT + BITMAPS + BITMAP_LIST, 0, "an empty picture"},
	{SECOND_AT + BITMAP + BITMAP_WIDTH, 64 | 64 << 16, "a small picture"},
	{SECOND_AT + BITMAP + BITMAP_LENGTH, PATCH_ROWS * 0x100, "too few points"},
	{SECOND_AT + BITMAP + BITMAP_PLACE, PICTURE_AT + 0x400, "the picture extends past the end of the file"},
	{SECOND_AT + BITMAP + BITMAP_PLACE, 0xc0000800, "a picture in a shared file that is not there"},
	{SECOND_AT + BITMAP + BITMAP_PLACE, IN_MENUS_FILE + MENUS_PICTURE_AT, "a picture in the menu's file, which the map does not name"}};

/* The pack "wrong maps" has a map for each line of the table, and three more: one that is cut short, one whose file's name
   has a dot in it, and one whose picture is in the menu's own file and has nothing wrong. */
static void test_wrong_maps()
{
	enum { COUNT = sizeof(wrong_maps) / sizeof(wrong_maps[0]) };
	enum { FIRST = 72900, CUT = 72980, WITH_A_DOT = 72981, FROM_THE_MENU = 72990 }; /* the maps' numbers */
	static const char folder[] = "d:\\content\\wrong maps";
	char name[] = "map_00", path[MAX_PATH];
	CreateDirectoryA(folder, NULL);
	for (int i = 0; i < COUNT; i++)
	{
		name[4] = (char)('0' + i / 10);
		name[5] = (char)('0' + i % 10);
		put_map(FIRST + i);
		put_word(g_map + wrong_maps[i].place, wrong_maps[i].value);
		write_map_file(folder, name);
	}
	put_map(CUT);
	add_to_file(folder, "map_cut.map", g_map, sizeof(g_map) - 1);
	put_map(WITH_A_DOT);
	write_map_file(folder, "map_dot.b");
	put_map(FROM_THE_MENU);
	g_map[MAP_NEEDS] = 1;
	g_map[MAP_NEEDED + TIME_DAY_BYTE] = SHARED_MADE_ON_DAY;
	put_word(g_map + SECOND_AT + BITMAP + BITMAP_PLACE, IN_MENUS_FILE + MENUS_PICTURE_AT);
	test_fill(g_map + PICTURE_AT, 0x77, PICTURE_BYTES);
	write_map_file(folder, "Map_menu");
	begin_list(MORE_AT_THE_END);
	add_entry(MORE_AT_THE_END, map_patch(0, 0));
	add_to_file(folder, "patch_v3.lvl", g_list, g_list_bytes);

	TEST_CHECK("XFindNextContent", "of a pack of wrong maps the game gets the one that is in order", packages_found() == 1);
	for (int i = 0; i < COUNT; i++)
	{
		patch_path(path, directory_of(FIRST + i));
		TEST_CHECK("CreateFileA", wrong_maps[i].what, !opens(path));
	}
	patch_path(path, directory_of(CUT));
	TEST_CHECK("CreateFileA", "a map that is cut short", !opens(path));
	patch_path(path, directory_of(WITH_A_DOT));
	TEST_CHECK("CreateFileA", "a file whose name has a dot in it", !opens(path));
	TEST_CHECK("ReadFile", "a picture in the menu's own file", gives_own_record(directory_of(FROM_THE_MENU), FROM_THE_MENU, "Map_menu"));
}

/* the shared map files of the player's copy: the menu's, with a picture for a pack's map, and the other */
static void make_shared_maps()
{
	static BYTE picture[PICTURE_BYTES];
	CreateDirectoryA("d:\\maps", NULL);
	make_map("d:\\maps", "shared.map", usual_map(), SHARED_MADE_ON_DAY);
	make_map("d:\\maps", "mainmenu.map", usual_map(), SHARED_MADE_ON_DAY);
	put_picture(picture);
	add_to_file("d:\\maps", "mainmenu.map", picture, sizeof(picture));
	CreateDirectoryA("d:\\content", NULL);
}

#define GROUP(packs) packs, (int)(sizeof(packs) / sizeof(packs[0]))

int main()
{
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	test_own_root();
	g_game_started = true;
	g_disc.map_id = DISC_MAP;
	test_copy(g_disc.map_path, "disc");
	const bool four_packs = mode && (test_same(mode, "four packs") || test_same(mode, "one missing"));
	if (!four_packs)
		make_shared_maps();
	if (!mode)
	{
		test_group(GROUP(own_words), 0);
		TEST_CHECK("ReadFile", "a record that the port has made can be read in two parts, and then it ends",
			map_is_right('m', 0, 1) && reads_in_parts(directory_of(map_number(0, 1))));
	}
	else if (test_same(mode, "entries"))
		test_group(GROUP(entries), 1);
	else if (test_same(mode, "left out"))
		test_group(GROUP(left_out), 4);
	else if (four_packs)
		test_four_packs(test_same(mode, "one missing"));
	else if (test_same(mode, "disc map"))
		test_disc_map();
	else
		test_wrong_maps();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return 0;
}
