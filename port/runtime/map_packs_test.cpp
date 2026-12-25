/* port/runtime/map_packs_test.cpp: tests of the search for map packs
   (map_packs.c) through the game's calls (content_find_first and
   content_find_next, src/online_feedback.cpp; level_load_map_patch,
   src/multiplayer_map_packages.cpp). The packs, their maps and the shared map
   file beside them are made up: a patch.lvl with the game's own sum, and a map
   that is a header with nothing behind it. What the log says of them is
   output_checks.py's to check. */

#include "test.h"
#include "test_root.h"

enum
{
	PATCH_BYTES = 0x2d3fc,
	MAP_BYTES = 0x1000,
	BUNDLE_MAP = 70002,
	FIRST_MAP = 70001 /* 0x11171 */
};

static XCONTENT_FIND_DATA g_content;
static BYTE g_patch[PATCH_BYTES];

static void put_word(BYTE *bytes, DWORD value)
{
	for (int i = 0; i < 4; i++)
		bytes[i] = (BYTE)(value >> i * 8);
}

static bool make_file(const char *folder, const char *name, const void *bytes, DWORD size)
{
	char path[MAX_PATH];
	DWORD written = 0;
	test_copy(path, folder);
	test_copy(path + test_length(path), "\\");
	test_copy(path + test_length(path), name);
	HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	bool good = file != INVALID_HANDLE_VALUE && WriteFile(file, bytes, size, &written, NULL) && written == size;
	CloseHandle(file);
	return good;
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
	made_patch patch = {2, 1, map_id, map_path, false, false, PATCH_BYTES};
	return patch;
}

static void make_patch(const char *folder, const made_patch &made)
{
	test_fill(g_patch, 0x5a, sizeof(g_patch));
	test_fill(g_patch, 0, 0xc6c);
	put_word(g_patch, made.type);
	put_word(g_patch + 8, made.kind);
	test_copy((char *)g_patch + 0xc, made.map_path);
	put_word(g_patch + 0x10c, made.map_id);
	g_patch[0xc58] = made.hidden;
	DWORD sum = 0xffffffff;
	for (long i = 0; i < PATCH_BYTES; i++)
	{
		sum ^= g_patch[i];
		for (int bit = 0; bit < 8; bit++)
			sum = sum & 1 ? sum >> 1 ^ 0xedb88320 : sum >> 1;
	}
	put_word(g_patch + 4, made.wrong_sum ? sum + 1 : sum);
	CreateDirectoryA(folder, NULL);
	make_file(folder, "patch.lvl", g_patch, made.size);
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
	made_map map = {8, MAP_BYTES, "02.09.27.09809", 7, MAP_BYTES};
	return map;
}

static void make_map(const char *folder, const char *name, const made_map &made, BYTE made_at)
{
	static BYTE map[MAP_BYTES];
	test_fill(map, 0, sizeof(map));
	test_copy((char *)map, "daeh");
	put_word(map + 4, made.version);
	put_word(map + 8, made.length);
	test_copy((char *)map + 0x120, made.build);
	map[0x140] = 1;
	map[0x175] = made.needs_shared != 0;
	map[0x178] = made_at;
	map[0x188] = made.needs_shared;
	test_copy((char *)map + 0x7fc, "toof");
	map[0x800] = 1;
	make_file(folder, name, map, made.size);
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
	make_file("t:\\content", "readme.txt", "note", 4);
	SetLastError(0);
	TEST_CHECK("XFindFirstContent", "none in an empty one (a file is not a pack), ERROR_FILE_NOT_FOUND",
		XFindFirstContent("t:\\", 0, &g_content) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	TEST_CHECK("XFindNextContent", "fails on a handle that is not a content search",
		XFindNextContent(INVALID_HANDLE_VALUE, &g_content) == FALSE);
}

/* good ones and one of each fault, in both places. Their names give the order of the log's line */
static void make_packs()
{
	made_patch patch;
	made_map map;

	CreateDirectoryA("d:\\maps", NULL);
	make_map("d:\\maps", "shared.map", usual_map(), 7);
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
	map.needs_shared = 9;
	make_pack("d:\\content\\other shared", 70014, map);
	map = usual_map();
	map.version = 9;
	make_pack("d:\\content\\other version", 70015, map);
	make_pack("d:\\content\\Pack 1.0 (new)", FIRST_MAP, usual_map());
	patch = usual_patch(70016, "made_up");
	patch.size = 100;
	make_patch("d:\\content\\short patch", patch);
	map = usual_map();
	map.length = 0x5000001;
	make_pack("d:\\content\\too large", 70017, map);
	patch = usual_patch(70018, "made_up");
	patch.wrong_sum = true;
	make_patch("d:\\content\\wrong sum", patch);

	make_pack("t:\\content\\again", FIRST_MAP, usual_map());
}

static bool plain_name(const char *directory)
{
	for (; *directory; directory++)
		if (*directory == '.' || *directory == ' ' || *directory == '(')
			return false;
	return true;
}

static bool opens(const char *path)
{
	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(file);
	return true;
}

static void test_packs()
{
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
			/* a match sends the others 127 letters of the map's path at the most */
			short_enough = short_enough && test_length(g_content.szContentDirectory) < 32;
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
	TEST_CHECK("XFindNextContent", "gives the game every pack, those it will refuse too", packs == 12);
	TEST_CHECK("XFindNextContent", "names a pack by its map's number, and one map once", first == 1);
	TEST_CHECK("XFindNextContent", "looks one folder deeper", bundle == 1);
	TEST_CHECK("XFindNextContent", "gives names with no dot, at which the game would end the map's path", plain && short_enough);
	TEST_CHECK("XFindFirstContent", "the display name is the folder's own", named);
	XFindClose(find);
	TEST_CHECK("XFindClose", "closes a content search", XFindNextContent(find, &g_content) == FALSE);

	TEST_CHECK("CreateFileA", "a pack's patch.lvl opens by its name for the game", opens("t:\\content\\00011171\\patch.lvl"));
	TEST_CHECK("CreateFileA", "so does its map", opens("t:\\content\\00011171\\made_up.map"));
	TEST_CHECK("CreateFileA", "and a map whose name has capitals on the disk", opens("t:\\content\\00011172\\bundle_map.map"));
	TEST_CHECK("CreateFileA", "a map of no pack here is missing", !opens("t:\\content\\0000beef\\made_up.map"));
}

/* the same again says nothing new; more packs than the menu has places for do */
static void test_many_packs()
{
	char folder[] = "t:\\content\\many 00";
	HANDLE find = XFindFirstContent("t:\\", 0, &g_content);
	XFindClose(find);
	for (int i = 0; i < 40; i++)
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
	TEST_CHECK("XFindNextContent", "gives the game more packs than its list has places", packs == 52);
}

int main()
{
	test_own_root();
	test_no_packs();
	make_packs();
	test_packs();
	test_many_packs();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return 0;
}
