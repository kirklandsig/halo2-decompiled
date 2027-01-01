/* port/runtime/map_pack_test_files.h: the made-up map packs of map_packs_test.cpp and map_pack_forms_test.cpp, and the
   game's own reading of them. A record normally has the words, the picture and the checksum that the game wants.
   Some tests give it a wrong checksum. These maps have no usable data after the header.
   map_pack_forms_test.cpp makes other maps that supply the information the menu displays.
   Include after test.h. */
#ifndef PORT_RUNTIME_MAP_PACK_TEST_FILES_H
#define PORT_RUNTIME_MAP_PACK_TEST_FILES_H

#include "map_pack_layout.h"

enum
{
	MAP_BYTES = 0x1000,
	MAP_TYPE = 0x140,
	MAP_MULTIPLAYER = 1,
	/* shared.map is the second of the shared files: whether a map goes with it, and when it was made then */
	MAP_NEEDS_SHARED = MAP_NEEDS + 1,
	MAP_SHARED_TIME_AT = MAP_NEEDED + MAP_TIME_BYTES,
	TIME_DAY_BYTE = 5, /* the sixth byte of a time: a little more than a day each */
	SHARED_MADE_ON_DAY = 7,
	LONGER_BYTES = PATCH_BYTES + 320 /* a record as no version is known to have it */
};

static BYTE g_record[LONGER_BYTES], g_read[PATCH_BYTES];

static void put_word(BYTE *bytes, DWORD value)
{
	for (int i = 0; i < 4; i++)
		bytes[i] = (BYTE)(value >> i * 8);
}

/* Append to the file, creating it if necessary. */
static void add_to_file(const char *folder, const char *name, const void *bytes, DWORD size)
{
	char path[MAX_PATH];
	DWORD written = 0;
	test_copy(path, folder);
	test_copy(path + test_length(path), "\\");
	test_copy(path + test_length(path), name);
	HANDLE file = test_open(path, GENERIC_WRITE, OPEN_ALWAYS, 0);
	SetFilePointer(file, 0, NULL, FILE_END);
	if (!WriteFile(file, bytes, size, &written, NULL) || written != size)
		TEST_CHECK("WriteFile", "writes a made-up pack", false);
	CloseHandle(file);
}

/* ---- made-up packs ---- */

struct made_patch
{
	DWORD type, kind, map_id;
	const char *map_path;
	bool hidden, wrong_sum;
	DWORD size;
};

static made_patch usual_patch(DWORD map_id, const char *map_path)
{
	made_patch patch = {PATCH_TYPE, PATCH_NEW_MAP, map_id, map_path, false, false, PATCH_BYTES};
	return patch;
}

/* The game's checksum of SIZE bytes. The four bytes at PATCH_SUM must still be zero, as the game counts them so. */
static DWORD sum_of(const BYTE *bytes, DWORD size)
{
	DWORD sum = 0xffffffff;
	for (DWORD i = 0; i < size; i++)
	{
		sum ^= bytes[i];
		for (int bit = 0; bit < 8; bit++)
			sum = sum & 1 ? sum >> 1 ^ 0xedb88320 : sum >> 1;
	}
	return sum;
}

/* Writes the menu fields of RECORD: in each language a short 16-bit name and description starting with LETTER,
   the display order and the team limits. Only the bytes left untouched in each name and description
   need to be zero, including the high bytes of the characters written here. */
static void put_words(BYTE *record, char letter)
{
	for (int language = 0; language < PATCH_LANGUAGES; language++)
	{
		BYTE *name = record + PATCH_NAMES + language * PATCH_NAME_BYTES;
		BYTE *words = record + PATCH_DESCRIPTIONS + language * PATCH_DESCRIPTION_BYTES;
		name[0] = words[0] = (BYTE)letter;
		name[2] = words[2] = (BYTE)('1' + language);
		words[4] = '.';
	}
	put_word(record + PATCH_ORDER, 500);
	test_fill(record + PATCH_TEAMS, 8, PATCH_PICTURE - PATCH_TEAMS);
}

/* Fills g_record with the record that MADE describes, with its checksum. With a size above PATCH_BYTES the sum is that of all
   these bytes. With a smaller size it is still that of a whole record, of which add_record writes only the first part.
   If MADE.wrong_sum is true, the function adds one to the sum before storing it. */
static void make_record(const made_patch &made)
{
	test_fill(g_record, 0x5a, sizeof(g_record));
	test_fill(g_record, 0, PATCH_PICTURE);
	put_word(g_record, made.type);
	put_word(g_record + PATCH_KIND, made.kind);
	test_copy((char *)g_record + PATCH_MAP_PATH, made.map_path);
	put_word(g_record + PATCH_MAP_ID, made.map_id);
	put_words(g_record, 'M');
	g_record[PATCH_FLAGS] = made.hidden;
	put_word(g_record + PATCH_SUM, sum_of(g_record, made.size > PATCH_BYTES ? made.size : PATCH_BYTES) + made.wrong_sum);
}

static void add_record(const char *folder, const char *name, const made_patch &made)
{
	make_record(made);
	add_to_file(folder, name, g_record, made.size);
}

static void make_patch(const char *folder, const made_patch &made)
{
	CreateDirectoryA(folder, NULL);
	add_record(folder, "patch.lvl", made);
}

struct made_map
{
	DWORD version, declared_size;
	const char *build;
	BYTE needs_shared; /* sixth byte of the required shared.map time, or 0 for no dependency */
	DWORD file_size;
};

static made_map usual_map()
{
	made_map map = {MAP_THIS_VERSION, MAP_BYTES, "02.09.27.09809", SHARED_MADE_ON_DAY, MAP_BYTES};
	return map;
}

/* Puts the header MADE describes into the zeros at MAP. MADE_ON supplies the sixth byte of the map's timestamp. */
static void put_map_header(BYTE *map, const made_map &made, BYTE made_on)
{
	test_copy((char *)map, "daeh");
	put_word(map + MAP_VERSION, made.version);
	put_word(map + MAP_LENGTH, made.declared_size);
	test_copy((char *)map + MAP_BUILD, made.build);
	map[MAP_TYPE] = MAP_MULTIPLAYER;
	map[MAP_NEEDS_SHARED] = made.needs_shared != 0;
	map[MAP_MADE + TIME_DAY_BYTE] = made_on;
	map[MAP_SHARED_TIME_AT + TIME_DAY_BYTE] = made.needs_shared;
	test_copy((char *)map + MAP_FOOTER, "toof");
}

static void make_map(const char *folder, const char *name, const made_map &made, BYTE made_on)
{
	static BYTE map[MAP_BYTES];
	test_fill(map, 0, sizeof(map));
	put_map_header(map, made, made_on);
	add_to_file(folder, name, map, made.file_size);
}

/* ---- as the game reads them ---- */

/* Open a pack file for reading with the game's sharing mode. */
static HANDLE open_pack_file(const char *path)
{
	return CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
}

static bool opens(const char *path)
{
	HANDLE file = open_pack_file(path);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(file);
	return true;
}

/* Build the path the game opens for this package's record. */
static void patch_path(char *path, const char *directory)
{
	test_copy(path, directory);
	test_copy(path + test_length(path), "\\patch.lvl");
}

/* Read one record from where patch.lvl opens, as level_load_map_patch does. */
static bool read_record(const char *directory)
{
	char path[MAX_PATH];
	DWORD read = 0;
	patch_path(path, directory);
	if (GetFileAttributesA(path) == 0xffffffff)
		return false;
	HANDLE file = open_pack_file(path);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	test_fill(g_read, 0, sizeof(g_read));
	bool whole = ReadFile(file, g_read, sizeof(g_read), &read, NULL) && read == sizeof(g_read);
	CloseHandle(file);
	return whole;
}

static bool gives_bytes(const char *directory)
{
	bool same = read_record(directory);
	for (long i = 0; i < PATCH_BYTES && same; i++)
		same = g_read[i] == g_record[i];
	return same;
}

/* Returns true if the first record read after opening the package's
   patch.lvl matches the record described by MADE byte for byte.
   The file may contain more records. */
static bool gives_record(const char *directory, const made_patch &made)
{
	make_record(made);
	return gives_bytes(directory);
}

#endif
