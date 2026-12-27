/* port/runtime/map_packs_test.cpp tests how map_packs.c finds map packs
   and presents their files to the game. Start at main for the order of
   the tests. Each search includes the packs from earlier tests.

   The tests use the calls that content_find_first and content_find_next
   make in src/online_content.cpp and that level_load_map_patch makes in
   src/multiplayer_map_packages.cpp.

   The tests make the packs, their maps and the shared map file. A record
   has the game's checksum. It stands alone in patch.lvl or with other
   records in patch_v3.lvl. A map has a header and dummy data.
   map_pack_checks.py checks what the log says about the packs.

   In the runs with HALO2_PORT_TEST_MODE and HALO2_PORT_DATA_CHECK the program
   only looks at the test's files: the search logs its results before main,
   when the game has no list of maps. */

#include "test.h"
#include "test_root.h"
#include "level_catalog.h"

enum
{
	PATCH_BYTES = 0x2d3fc,
	PATCH_SUM = 0x4,
	PATCH_KIND = 0x8,
	PATCH_MAP_PATH = 0xc,
	PATCH_MAP_ID = 0x10c,
	PATCH_FLAGS = 0xc58,
	PATCH_PICTURE = 0xc6c,
	PATCH_TYPE = 2,
	PATCH_NEW_MAP = 1,

	MAP_BYTES = 0x1000,
	MAP_LARGEST = 0x5000000, /* multiplayer */
	MAP_VERSION = 0x4,
	MAP_LENGTH = 0x8,
	MAP_BUILD = 0x120,
	MAP_TYPE = 0x140,
	MAP_MULTIPLAYER = 1,
	MAP_NEEDS_SHARED = 0x175,
	MAP_MADE = 0x178,
	MAP_SHARED_TIME = 0x188,
	MAP_FOOTER = 0x7fc,
	MAP_HEADER_BYTES = 0x800,
	MAP_THIS_VERSION = 8,
	SHARED_MAP_TIME = 7,
	LONGER_BYTES = PATCH_BYTES + 320, /* a record as no version is known to have it */
	BUNDLE_MAP = 70002,
	FIRST_MAP = 70001, /* 0x11171 */
	NO_BODYS_MAP = 70099
};

/* This substitute for the game's lookup returns an entry for map b and
   NULL for every other map. The test disc and a pack both contain map b.
   A lookup during the check before the game starts fails the test because
   the game has no list of maps yet. */
enum { DISC_MAP = 71000 + 'b' };
s_multiplayer_level_entry *level_find_multiplayer_map(long map_id)
{
	static s_multiplayer_level_entry entry;
	if (getenv("HALO2_PORT_TEST_MODE"))
		TEST_CHECK("XFindFirstContent", "the look before the game asks for no list of its maps", false);
	return map_id == DISC_MAP ? &entry : NULL;
}

static XCONTENT_FIND_DATA g_content;
static BYTE g_record[LONGER_BYTES], g_read[PATCH_BYTES];

static void put_word(BYTE *bytes, DWORD value)
{
	for (int i = 0; i < 4; i++)
		bytes[i] = (BYTE)(value >> i * 8);
}

/* writes behind what the file has, if anything */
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

/* the bytes of a record in g_record */
static void make_record(const made_patch &made)
{
	test_fill(g_record, 0x5a, sizeof(g_record));
	test_fill(g_record, 0, PATCH_PICTURE);
	put_word(g_record, made.type);
	put_word(g_record + PATCH_KIND, made.kind);
	test_copy((char *)g_record + PATCH_MAP_PATH, made.map_path);
	put_word(g_record + PATCH_MAP_ID, made.map_id);
	g_record[PATCH_FLAGS] = made.hidden;
	DWORD sum = 0xffffffff;
	for (DWORD i = 0; i < (made.size > PATCH_BYTES ? made.size : PATCH_BYTES); i++)
	{
		sum ^= g_record[i];
		for (int bit = 0; bit < 8; bit++)
			sum = sum & 1 ? sum >> 1 ^ 0xedb88320 : sum >> 1;
	}
	put_word(g_record + PATCH_SUM, made.wrong_sum ? sum + 1 : sum);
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
	DWORD version, length;
	const char *build;
	BYTE needs_shared; /* it goes with a shared.map made at this time; 0: with none */
	DWORD size;
};

static made_map usual_map()
{
	made_map map = {MAP_THIS_VERSION, MAP_BYTES, "02.09.27.09809", SHARED_MAP_TIME, MAP_BYTES};
	return map;
}

static void make_map(const char *folder, const char *name, const made_map &made, BYTE made_at)
{
	static BYTE map[MAP_BYTES];
	test_fill(map, 0, sizeof(map));
	test_copy((char *)map, "daeh");
	put_word(map + MAP_VERSION, made.version);
	put_word(map + MAP_LENGTH, made.length);
	test_copy((char *)map + MAP_BUILD, made.build);
	map[MAP_TYPE] = MAP_MULTIPLAYER;
	/* (the times' sixth bytes: a little more than a day each) */
	map[MAP_NEEDS_SHARED] = made.needs_shared != 0;
	map[MAP_MADE + 5] = made_at;
	map[MAP_SHARED_TIME + 5] = made.needs_shared;
	test_copy((char *)map + MAP_FOOTER, "toof");
	map[MAP_HEADER_BYTES] = 1;
	add_to_file(folder, name, map, made.size);
}

static void make_pack(const char *folder, DWORD map_id, const made_map &map)
{
	make_patch(folder, usual_patch(map_id, "scenarios\\multi\\made_up\\made_up"));
	make_map(folder, "made_up.map", map, 1);
}

/* ---- the checks ---- */

static void test_no_packs()
{
	SetLastError(0);
	TEST_CHECK("XFindFirstContent", "none without a content folder, with ERROR_FILE_NOT_FOUND",
		XFindFirstContent("t:\\", 0, &g_content) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	CreateDirectoryA("t:\\content", NULL);
	XFindFirstContent("t:\\", 0, &g_content); /* (for the line on an empty folder) */
	add_to_file("t:\\content", "readme.txt", "note", 4);
	SetLastError(0);
	TEST_CHECK("XFindFirstContent", "none in an empty one (a file is not a pack), ERROR_FILE_NOT_FOUND",
		XFindFirstContent("t:\\", 0, &g_content) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	TEST_CHECK("XFindNextContent", "fails on a handle that is not a content search",
		XFindNextContent(INVALID_HANDLE_VALUE, &g_content) == FALSE);
}

/* Creates test map packs in both content folders, with good and faulty packs in the first and duplicates
   in the second. Folder names determine the search order within each. */
static void make_packs()
{
	made_patch patch;
	made_map map;

	CreateDirectoryA("d:\\maps", NULL);
	make_map("d:\\maps", "shared.map", usual_map(), SHARED_MAP_TIME);
	CreateDirectoryA("d:\\content", NULL);

	/* unpacked into a folder of its own, beside a folder that is no pack */
	CreateDirectoryA("d:\\content\\Bundle", NULL);
	CreateDirectoryA("d:\\content\\Bundle\\Notes", NULL);
	patch = usual_patch(BUNDLE_MAP, "scenarios\\multi\\made_up\\Bundle_Map");
	patch.hidden = true;
	make_patch("d:\\content\\Bundle\\Inner pack", patch);
	make_map("d:\\content\\Bundle\\Inner pack", "BUNDLE_MAP.MAP", usual_map(), 1);

	map = usual_map();
	map.size = 0x900;
	make_pack("d:\\content\\cut map", 70010, map);
	CreateDirectoryA("d:\\content\\empty", NULL);
	make_patch("d:\\content\\no map", usual_patch(70011, "scenarios\\multi\\made_up\\made_up"));
	map = usual_map();
	map.build = "03.00.00.00001";
	make_pack("d:\\content\\other build", 70012, map);
	patch = usual_patch(70013, "made_up");
	patch.kind = 3;
	make_patch("d:\\content\\other kind", patch);
	map = usual_map();
	map.needs_shared = SHARED_MAP_TIME + 2;
	make_pack("d:\\content\\other shared", 70014, map);
	map = usual_map();
	map.version = MAP_THIS_VERSION + 1;
	make_pack("d:\\content\\other version", 70015, map);
	make_pack("d:\\content\\Pack 1.0 (new)", FIRST_MAP, usual_map());
	patch = usual_patch(70016, "made_up");
	patch.size = 100;
	make_patch("d:\\content\\short patch", patch);
	map = usual_map();
	map.length = MAP_LARGEST + 1;
	make_pack("d:\\content\\too large", 70017, map);
	patch = usual_patch(70018, "made_up");
	patch.wrong_sum = true;
	make_patch("d:\\content\\wrong sum", patch);

	make_pack("t:\\content\\again", FIRST_MAP, usual_map());
	/* the map of the folder "no map", with its file */
	make_pack("t:\\content\\again, whole", 70011, usual_map());
}

static bool plain_name(const char *directory)
{
	for (; *directory; directory++)
		if (*directory == '.' || *directory == ' ' || *directory == '(')
			return false;
	return true;
}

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

/* Each search returns the packages from earlier checks too.
   The first search gives the game eight distinct maps and four packages
   to refuse for the empty folder, wrong kind, short patch and wrong sum.
   The seven terms in LATER_MAPS count the maps from z1 through z7 in order.
   A pack can supply usable records and still give the game a package to
   refuse. There is one refusal each for z2, z4, z5 and z6.
   The last two maps come from z8 and content itself. The last two
   refusals come from z9 and the folder with the ZIP file. */
enum
{
	INITIAL_REFUSALS = 4,
	INITIAL_PACKAGES = 8 + INITIAL_REFUSALS,
	LATER_MAPS = 5 + 2 + 2 + 1 + 1 + 0 + 1,
	LATER_REFUSALS = 4,
	MISPLACED_MAPS = 2,
	MISPLACED_REFUSALS = 2,
	TOTAL_REFUSALS = INITIAL_REFUSALS + LATER_REFUSALS + MISPLACED_REFUSALS,
	LATER_PACKAGES = INITIAL_PACKAGES + LATER_MAPS + LATER_REFUSALS + MISPLACED_MAPS + MISPLACED_REFUSALS,
	EXTRA_PACKAGES = 40,
	FINAL_PACKAGES = LATER_PACKAGES + EXTRA_PACKAGES
};

static void test_packs()
{
	/* This test leaves room for the map name. A match can send 127 bytes
	   for the whole path (k_session_scenario_path_length includes the terminator). */
	const unsigned long directory_limit = 32;
	long packs = 0, first = 0, bundle = 0;
	bool plain = true, short_enough = true, named = false;
	HANDLE find = XFindFirstContent("t:\\", 0, &g_content);
	TEST_CHECK("XFindFirstContent", "finds the packs beside the maps folder", find != INVALID_HANDLE_VALUE && find != NULL);
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			packs++;
			plain = plain && plain_name(g_content.szContentDirectory);
			short_enough = short_enough && test_length(g_content.szContentDirectory) < directory_limit;
			if (test_same(g_content.szContentDirectory, "t:\\content\\00011171"))
			{
				first++;
				named = g_content.szDisplayName[0] == 'P' && g_content.szDisplayName[6] == '.' && g_content.szDisplayName[14] == 0;
			}
			bundle += test_same(g_content.szContentDirectory, "t:\\content\\00011172");
		}
		while (XFindNextContent(find, &g_content));
	}
	TEST_CHECK("XFindNextContent", "ends with ERROR_NO_MORE_FILES (content_find_next)", GetLastError() == ERROR_NO_MORE_FILES);
	TEST_CHECK("XFindNextContent", "gives the game every pack, those it will refuse too", packs == INITIAL_PACKAGES);
	TEST_CHECK("XFindNextContent", "names a pack by its map's number, and one map once", first == 1);
	TEST_CHECK("XFindNextContent", "looks one folder deeper", bundle == 1);
	TEST_CHECK("XFindNextContent", "gives names with no dot, at which the game would end the map's path", plain && short_enough);
	TEST_CHECK("XFindFirstContent", "the display name is the folder's own", named);
	XFindClose(find);
	TEST_CHECK("XFindClose", "closes a content search", XFindNextContent(find, &g_content) == FALSE);

	TEST_CHECK("CreateFileA", "a pack's patch.lvl opens by its name for the game", opens("t:\\content\\00011171\\patch.lvl"));
	TEST_CHECK("CreateFileA", "so does its map", opens("t:\\content\\00011171\\made_up.map"));
	TEST_CHECK("CreateFileA", "and a map whose name has capitals on the disk", opens("t:\\content\\00011172\\bundle_map.map"));
	TEST_CHECK("CreateFileA", "of two packs with one map the one that has its file counts", opens("t:\\content\\0001117b\\made_up.map"));
	TEST_CHECK("CreateFileA", "a map of no pack here is missing", !opens("t:\\content\\0000beef\\made_up.map"));
}

/* ---- packs with a file for later versions ---- */

/* the record of a map that goes by a letter: its number is 71000 and the letter's.
   The next call overwrites the path. */
static made_patch map_of(char letter)
{
	static char path[] = "scenarios\\multi\\made_up\\map_a";
	path[sizeof(path) - 2] = letter;
	return usual_patch(71000 + letter, path);
}

/* The folder of such a pack, with the patch.lvl that names a map nobody has,
   and a map file for each letter of LETTERS */
static void begin_pack(const char *folder, const char *letters)
{
	char name[] = "map_a.map";
	CreateDirectoryA(folder, NULL);
	add_record(folder, "patch.lvl", usual_patch(NO_BODYS_MAP, "scenarios\\multi\\made_up\\nobodys"));
	for (; *letters; letters++)
	{
		name[4] = *letters;
		make_map(folder, name, usual_map(), 1);
	}
}

static void add_later(const char *folder, const made_patch &made)
{
	add_record(folder, "patch_v3.lvl", made);
}

static void make_later_packs()
{
	const char *folder = "d:\\content\\z1 five.map"; /* (a folder, and one more in it) */
	made_patch patch;
	begin_pack(folder, "abcde");
	CreateDirectoryA("d:\\content\\z1 five.map\\notes.map", NULL);
	for (char letter = 'a'; letter <= 'e'; letter++)
		add_later(folder, map_of(letter));

	folder = "d:\\content\\z2 one bad record";
	begin_pack(folder, "fgh");
	add_later(folder, map_of('f'));
	patch = map_of('g');
	patch.wrong_sum = true;
	add_later(folder, patch);
	add_later(folder, map_of('h'));

	folder = "d:\\content\\z3 bytes in front";
	begin_pack(folder, "ij");
	add_to_file(folder, "patch_v3.lvl", "\2\0\0\0 like a record", 18); /* (their number, say) */
	add_later(folder, map_of('i'));
	add_later(folder, map_of('j'));

	folder = "d:\\content\\z4 cut short";
	begin_pack(folder, "kl");
	add_later(folder, map_of('k'));
	patch = map_of('l');
	patch.size = 100000;
	add_later(folder, patch);

	folder = "d:\\content\\z5 a map missing";
	begin_pack(folder, "m");
	add_later(folder, map_of('m'));
	add_later(folder, map_of('n'));

	folder = "d:\\content\\z6 longer records";
	begin_pack(folder, "op");
	patch = map_of('o');
	patch.size = LONGER_BYTES;
	add_later(folder, patch);
	patch = map_of('p');
	patch.size = LONGER_BYTES;
	add_later(folder, patch);

	/* a map that another pack has, one that two records name, and one whose file no record names */
	folder = "d:\\content\\z7 alone";
	CreateDirectoryA(folder, NULL);
	make_map(folder, "map_a.map", usual_map(), 1);
	make_map(folder, "map_q.map", usual_map(), 1);
	make_map(folder, "map_r.map", usual_map(), 1);
	add_record(folder, "PATCH_V3.LVL", map_of('a'));
	add_record(folder, "PATCH_V3.LVL", map_of('q'));
	add_record(folder, "PATCH_V3.LVL", map_of('q'));
}

/* Creates packs at the search limit of four folders below content and
   one folder deeper. Both paths include a folder named after a ZIP file.
   It also puts a ZIP file in a folder, a 7z file beside the folders and
   an unpacked map and its patch directly in content. */
static void make_misplaced_packs()
{
	static const char *const folders[] = {"d:\\content\\z8 a drive.zip", "d:\\content\\z8 a drive.zip\\a",
		"d:\\content\\z8 a drive.zip\\a\\b", "d:\\content\\z9 too deep", "d:\\content\\z9 too deep\\a",
		"d:\\content\\z9 too deep\\a\\b.zip", "d:\\content\\z9 too deep\\a\\b.zip\\c"};
	for (int i = 0; i < (int)(sizeof(folders) / sizeof(folders[0])); i++)
		CreateDirectoryA(folders[i], NULL);
	make_patch("d:\\content\\z8 a drive.zip\\a\\b\\pack", map_of('s'));
	make_map("d:\\content\\z8 a drive.zip\\a\\b\\pack", "map_s.map", usual_map(), 1);
	make_patch("d:\\content\\z9 too deep\\a\\b.zip\\c\\pack", map_of('t'));
	CreateDirectoryA("d:\\content\\zip in a folder", NULL);
	add_to_file("d:\\content\\zip in a folder", "A pack.ZIP", "PK", 2);
	add_to_file("d:\\content", "beside.7z", "7z", 2);
	make_patch("t:\\content", map_of('u'));
	make_map("t:\\content", "map_u.map", usual_map(), 1);
}

/* Build the path the game opens for this package's record. */
static void patch_path(char *path, const char *directory)
{
	test_copy(path, directory);
	test_copy(path + test_length(path), "\\patch.lvl");
}

/* Returns true if the first record of patch.lvl matches the expected record byte for byte.
   Like level_load_map_patch, it reads one record and closes the file. */
static bool gives_record(const char *directory, const made_patch &made)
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
	bool same = ReadFile(file, g_read, sizeof(g_read), &read, NULL) && read == sizeof(g_read);
	CloseHandle(file);
	make_record(made);
	for (long i = 0; i < PATCH_BYTES && same; i++)
		same = g_read[i] == g_record[i];
	return same;
}

static bool is_refused(const char *directory)
{
	const char *refused = "t:\\content\\refused";
	while (*refused && *refused == *directory)
		refused++, directory++;
	return !*refused;
}

static void test_later_packs()
{
	long packages = 0, refused = 0, nobodys = 0;
	bool opened = false;
	HANDLE find = XFindFirstContent("t:\\", 0, &g_content);
	if (find != INVALID_HANDLE_VALUE)
		do
		{
			char path[MAX_PATH];
			packages++;
			nobodys += test_same(g_content.szContentDirectory, "t:\\content\\000111d3");
			if (!is_refused(g_content.szContentDirectory))
				continue;
			refused++;
			patch_path(path, g_content.szContentDirectory);
			opened = opened || opens(path);
		}
		while (XFindNextContent(find, &g_content));
	XFindClose(find);
	TEST_CHECK("XFindNextContent", "gives the game each map of a pack with several", packages == LATER_PACKAGES);
	TEST_CHECK("XFindNextContent", "and a package to refuse for a pack with a fault, once", refused == TOTAL_REFUSALS);
	TEST_CHECK("CreateFileA", "a package to refuse has no patch.lvl", !opened);
	TEST_CHECK("XFindNextContent", "passes over the patch.lvl beside a patch_v3.lvl", nobodys == 0);

	/* the numbers are 71000 and the letter's */
	TEST_CHECK("ReadFile", "the first map's patch.lvl is the first record", gives_record("t:\\content\\000115b9", map_of('a')));
	TEST_CHECK("ReadFile", "the second map's is the second", gives_record("t:\\content\\000115ba", map_of('b')));
	TEST_CHECK("ReadFile", "the fifth map's is the fifth", gives_record("t:\\content\\000115bd", map_of('e')));
	TEST_CHECK("ReadFile", "a record behind a bad one is found", gives_record("t:\\content\\000115c0", map_of('h')));
	TEST_CHECK("ReadFile", "and one behind bytes that are no record", gives_record("t:\\content\\000115c1", map_of('i')));
	TEST_CHECK("CreateFileA", "the fifth map opens", opens("t:\\content\\000115bd\\map_e.map"));
	TEST_CHECK("CreateFileA", "no map whose record is bad does", !opens("t:\\content\\000115bf\\map_g.map"));
	TEST_CHECK("CreateFileA", "the map of a pack below three folders opens", opens("t:\\content\\000115cb\\map_s.map"));
	TEST_CHECK("CreateFileA", "and that of one whose files lie in the folder content", opens("t:\\content\\000115cd\\map_u.map"));
}

/* Checks that the search returns more packs than the menu can hold.
   The first search repeats the previous one so map_pack_checks.py can
   check that the log skips an unchanged report. Adding packs changes it. */
static void test_many_packs()
{
	char folder[] = "t:\\content\\many 00";
	HANDLE find = XFindFirstContent("t:\\", 0, &g_content);
	XFindClose(find);
	for (int i = 0; i < EXTRA_PACKAGES; i++)
	{
		folder[16] = (char)('0' + i / 10);
		folder[17] = (char)('0' + i % 10);
		make_pack(folder, 80000 + i, usual_map());
	}
	long packs = 0;
	find = XFindFirstContent("t:\\", 0, &g_content);
	if (find != INVALID_HANDLE_VALUE)
		do
			packs++;
		while (XFindNextContent(find, &g_content));
	XFindClose(find);
	TEST_CHECK("XFindNextContent", "gives the game more packs than its list has places", packs == FINAL_PACKAGES);
}

int main()
{
	test_own_root();
	if (getenv("HALO2_PORT_TEST_MODE"))
	{
		printf("done ok\n");
		return 0;
	}
	test_no_packs();
	make_packs();
	test_packs();
	make_later_packs();
	make_misplaced_packs();
	test_later_packs();
	test_many_packs();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return 0;
}
