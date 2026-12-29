/* port/runtime/disc_files_test.cpp: tests drive d: as the image of a disc
   (disc_files.c, disc_image.c) through the game's own calls.

   Start at main. disc_checks.py makes three images under the root:
   "disc.iso" and "other.iso" hold the game's part of a disc alone, and
   "whole.iso" puts the game's part at its offset on a whole disc.
   The folder "copy" holds only the files
   the game takes. The test puts "copy", "disc.iso" and "whole.iso" into
   the drive in turn, by HALO2_PORT_DRIVE_D, asks the same
   questions and compares the answers letter by letter. The rest is what only
   an image has: nothing in it can be changed, it can go away and come back,
   several threads read it at once, and map packs lie beside it. */

#include "test.h"
#include "test_root.h"
#include "map_pack_layout.h"

/* the host's own calls: on Windows through the runtime's (host_windows.h) */
#ifndef __ELF__
#define snprintf port_host_snprintf
#define rename port_host_rename
#endif
extern "C" int __cdecl snprintf(char *text, size_t size, const char *format, ...);
extern "C" int __cdecl strcmp(const char *a, const char *b);
extern "C" int __cdecl rename(const char *from, const char *to);

/* ---- a sheet of answers ---- */

enum { SHEET_BYTES = 65536, NAMES = 64 };
struct sheet
{
	char text[SHEET_BYTES];
	unsigned long length;
};
#define WRITE(sheet, ...) \
	((sheet)->length += (unsigned long)snprintf((sheet)->text + (sheet)->length, SHEET_BYTES - (sheet)->length, __VA_ARGS__))

/* Goes on with a checksum over some more bytes and returns it: 32-bit FNV-1a, begun with first_of_sum. */
static unsigned long summed(unsigned long sum, const unsigned char *bytes, unsigned long size)
{
	while (size--)
		sum = (sum ^ *bytes++) * 16777619ul;
	return sum;
}
static const unsigned long first_of_sum = 2166136261ul;

static const char *root()
{
	return getenv("HALO2_PORT_ROOT");
}

/* puts a copy of the game into the drive: a name under the root */
static void insert(const char *name)
{
	static char path[1024];
	snprintf(path, sizeof(path), "%s/%s", root(), name);
	setenv("HALO2_PORT_DRIVE_D", path, 1);
}

/* ---- the questions ---- */

/* reads an open file to its end in pieces of a size, at most BLOCK: how many bytes, and their sum. Each thread that reads
   has a place of its own for them */
enum { BLOCK = 65536, READERS = 6, MAIN_THREAD = READERS };
static unsigned long read_all(HANDLE file, unsigned long piece, unsigned long *sum, int thread = MAIN_THREAD)
{
	static unsigned char blocks[READERS + 1][BLOCK];
	unsigned char *const block = blocks[thread];
	unsigned long all = 0;
	DWORD got = 1;
	*sum = first_of_sum;
	while (got && ReadFile(file, block, piece, &got, NULL))
	{
		*sum = summed(*sum, block, got);
		all += got;
	}
	return all;
}

/* moves in a file and reads a few bytes there */
static void ask_position(sheet *to, HANDLE file, long distance, DWORD method)
{
	unsigned char bytes[8] = {0};
	DWORD got = 77;
	SetLastError(0);
	const DWORD at = SetFilePointer(file, distance, NULL, method);
	const DWORD error = GetLastError();
	const BOOL good = ReadFile(file, bytes, sizeof(bytes), &got, NULL);
	WRITE(to, " move %ld %lu: at %lu (%lu), read %d %lu %08lx", distance, method, at, error, good, got, summed(first_of_sum, bytes, 8));
}

/* everything that the game can ask about a name */
static void ask_name(sheet *to, const char *path)
{
	WIN32_FILE_ATTRIBUTE_DATA data;
	unsigned long sum;
	test_fill(&data, 0, sizeof(data));
	SetLastError(0);
	const DWORD attributes = GetFileAttributesA(path);
	WRITE(to, "[%s] attributes %lx (%lu)", path, attributes, GetLastError());
	SetLastError(0);
	const BOOL more = GetFileAttributesExA(path, GetFileExInfoStandard, &data);
	WRITE(to, ", more %d (%lu): %lx, %lu bytes, time %lu", more, GetLastError(), data.dwFileAttributes, data.nFileSizeLow,
		data.dwFileAttributes == FILE_ATTRIBUTE_NORMAL ? data.ftLastWriteTime.dwLowDateTime : 0);
	SetLastError(0);
	HANDLE file = test_open(path, GENERIC_READ, OPEN_EXISTING);
	WRITE(to, ", open %d (%lu)", file != INVALID_HANDLE_VALUE, GetLastError());
	if (file != INVALID_HANDLE_VALUE)
	{
		DWORD high = 7;
		const DWORD size = GetFileSize(file, &high);
		WRITE(to, ", size %lu %lu", size, high);
		const unsigned long all = read_all(file, BLOCK, &sum);
		WRITE(to, ", %lu bytes read %08lx", all, sum);
		ask_position(to, file, 0, FILE_BEGIN);
		ask_position(to, file, 5, FROM_CURRENT_POSITION);
		ask_position(to, file, -3, FILE_END);
		ask_position(to, file, 9000000, FILE_BEGIN);
		ask_position(to, file, -1, FILE_BEGIN);
		SetFilePointer(file, 1, NULL, FILE_BEGIN);
		const unsigned long rest = read_all(file, 4099, &sum);
		WRITE(to, ", then %lu bytes %08lx", rest, sum);
		CloseHandle(file);
	}
	WRITE(to, "\n");
}

/* the names that a search finds, sorted by name, each with its attributes
   and the low 32 bits of its last write time or zero for a folder */
static void ask_search(sheet *to, const char *pattern)
{
	static WIN32_FIND_DATA found[NAMES];
	int order[NAMES], count = 0, i, j;
	SetLastError(0);
	HANDLE search = FindFirstFileA(pattern, &found[0]);
	WRITE(to, "<%s> %d (%lu)", pattern, search != INVALID_HANDLE_VALUE, GetLastError());
	if (search != INVALID_HANDLE_VALUE)
	{
		for (count = 1; count < NAMES && FindNextFileA(search, &found[count]); count++)
			;
		WRITE(to, " end %lu", GetLastError());
		CloseHandle(search);
	}
	for (i = 0; i < count; i++)
	{
		for (j = i; j > 0 && strcmp(found[order[j - 1]].cFileName, found[i].cFileName) > 0; j--)
			order[j] = order[j - 1];
		order[j] = i;
	}
	/* (each folder has a time of its own, an image one for all) */
	for (i = 0; i < count; i++)
		WRITE(to, " %s=%lx/%lu", found[order[i]].cFileName, found[order[i]].dwFileAttributes,
			found[order[i]].dwFileAttributes == FILE_ATTRIBUTE_NORMAL ? found[order[i]].ftLastWriteTime.dwLowDateTime : 0);
	WRITE(to, "\n");
}

static void ask_all(sheet *to)
{
	static const char *const names[] = {"d:\\maps\\mainmenu.map", "D:\\Maps\\SHARED.Map", "d:/maps/fonts/../a.map", "maps\\b.map",
		"d:\\maps\\.\\single_player_shared.map", "d:\\default.xbe", "d:\\bink\\intro.bik", "d:\\BINK\\end.BIK",
		"d:\\maps\\fonts\\font_table.txt", "d:\\maps\\fonts\\one-12", "d:\\maps", "d:\\maps\\", "d:\\maps\\Fonts", "d:\\", "d:",
		"d:\\none.map", "d:\\maps\\none.map", "d:\\none\\a.map", "d:\\maps\\a.map\\more", "d:\\extras\\title.bik", "d:\\map",
		"d:\\maps\\a.ma", "d:\\launch.txt", ""};
	static const char *const patterns[] = {"d:\\maps\\*.map", "d:\\maps\\*.*", "d:\\*", "d:\\maps\\fonts\\*", "d:\\maps\\S*.MAP",
		"d:\\maps\\?.map", "d:\\maps\\none*", "d:\\none\\*", "d:\\bink\\*.bik", "*.xbe", "d:\\maps"};
	size_t i;
	to->length = 0;
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		ask_name(to, names[i]);
	for (i = 0; i < sizeof(patterns) / sizeof(patterns[0]); i++)
		ask_search(to, patterns[i]);
}

/* Whether two sheets have the same answers. If not, prints the first line that differs, from each sheet. */
static bool same_answers(const sheet *a, const sheet *b)
{
	unsigned long i, line = 0;
	for (i = 0; a->text[i] && a->text[i] == b->text[i]; i++)
		if (a->text[i] == '\n')
			line = i + 1;
	if (a->text[i] == b->text[i])
		return true;
	const char *const texts[] = {a->text + line, b->text + line};
	for (const char *text : texts)
	{
		unsigned long length = 0;
		while (text[length] && text[length] != '\n')
			length++;
		printf("%.*s\n", (int)length, text);
	}
	return false;
}

#ifdef __ELF__
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl close(int descriptor);

/* Check the same image through an open file descriptor, as the Android app supplies it. */
static bool same_by_descriptor(const sheet *folder)
{
	static sheet image;
	char setting[32];
	const int descriptor = open(getenv("HALO2_PORT_DRIVE_D"), 0 /* O_RDONLY */);
	if (descriptor < 0)
		return false;
	snprintf(setting, sizeof(setting), "descriptor:%d", descriptor);
	const bool set = setenv("HALO2_PORT_DRIVE_D", setting, 1) == 0;
	if (set)
		ask_all(&image);
	close(descriptor);
	return set && same_answers(folder, &image);
}
#endif

static void answers()
{
	static sheet folder, image, whole;
	insert("copy");
	ask_all(&folder);
	insert("disc.iso");
	ask_all(&image);
	insert("whole.iso");
	ask_all(&whole);
	TEST_CHECK("CreateFileA", "the questions have answers", folder.length > 4000 && folder.length < SHEET_BYTES - 1);
	TEST_CHECK("ReadFile", "an image of the game's part gives the folder's answers to every question", same_answers(&folder, &image));
	bool same = same_answers(&folder, &whole);
#ifdef __ELF__
	same = same && same_by_descriptor(&folder);
#endif
	TEST_CHECK("ReadFile", "an image of the whole disc does too", same);
}

/* ---- what cannot be changed ---- */

static bool refused(const char *path, DWORD access_mode, DWORD disposition, DWORD want)
{
	SetLastError(0);
	HANDLE file = test_open(path, access_mode, disposition);
	const DWORD error = GetLastError();
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	if (file == INVALID_HANDLE_VALUE && error == want)
		return true;
	printf("%s %lx %lu: %s, error %lu\n", path, access_mode, disposition, file == INVALID_HANDLE_VALUE ? "no file" : "opened", error);
	return false;
}

static void refuses_to_write()
{
	enum { A_MAP_BYTES = MAP_HEADER_BYTES + 70000 }; /* maps/a.map in test_discs.game_files */
	static const char *const paths[] = {"d:\\maps\\a.map", "d:\\new.txt", "d:\\", "d:\\maps", "d:"};
	static const DWORD dispositions[] = {CREATE_NEW, CREATE_ALWAYS, OPEN_EXISTING, OPEN_ALWAYS, TRUNCATE_EXISTING};
	const DWORD exists = 0x20000000 | 17; /* the runtime's own code for "it is there already" (runtime.h) */
	bool writes = true, reads = true;
	insert("disc.iso");
	for (const char *path : paths)
		for (DWORD disposition : dispositions)
			writes = refused(path, GENERIC_WRITE, disposition, ERROR_ACCESS_DENIED) &&
				refused(path, GENERIC_READ | GENERIC_WRITE, disposition, ERROR_ACCESS_DENIED) && writes;
	TEST_CHECK("CreateFileA", "no file of an image opens for writing, and none is made", writes);
	reads = refused("d:\\new.txt", GENERIC_READ, OPEN_ALWAYS, ERROR_ACCESS_DENIED) &&
		refused("d:\\new.txt", GENERIC_READ, CREATE_NEW, ERROR_ACCESS_DENIED) &&
		refused("d:\\maps\\a.map", GENERIC_READ, CREATE_NEW, exists) &&
		refused("d:\\maps\\a.map", GENERIC_READ, TRUNCATE_EXISTING, ERROR_ACCESS_DENIED);
	HANDLE file = test_open("d:\\maps\\a.map", GENERIC_READ, OPEN_ALWAYS);
	TEST_CHECK("CreateFileA", "an open for reading makes no file in it either, and opens one that is there", reads &&
		file != INVALID_HANDLE_VALUE);
	DWORD put = 5;
	const bool written = WriteFile(file, "port", 4, &put, NULL) || put;
	SetFilePointer(file, 4, NULL, FILE_BEGIN);
	const bool cut = SetEndOfFile(file) != 0;
	TEST_CHECK("WriteFile", "an open file of it takes no bytes and no other length", !written && !cut &&
		GetFileSize(file, NULL) == A_MAP_BYTES);
	CloseHandle(file);
	bool deleted = false, made = false;
	for (const char *path : paths)
	{
		SetLastError(0);
		deleted = deleted || DeleteFileA(path) || RemoveDirectoryA(path) || GetLastError() == 0;
		made = made || CreateDirectoryA(path, NULL);
	}
	TEST_CHECK("DeleteFileA", "nothing of it is deleted, nor the image itself", !deleted);
	SetLastError(0);
	made = made || CreateDirectoryA("d:\\maps\\more", NULL) || GetLastError() != ERROR_ACCESS_DENIED;
	SetLastError(0);
	made = made || CreateDirectoryA("d:\\maps\\fonts", NULL) || GetLastError() != exists;
	TEST_CHECK("CreateDirectoryA", "no folder is made in it", !made);
	TEST_CHECK("SetFileAttributesA", "says whether the name is there", SetFileAttributesA("d:\\maps\\a.map", FILE_ATTRIBUTE_NORMAL) &&
		!SetFileAttributesA("d:\\maps\\none.map", FILE_ATTRIBUTE_NORMAL));
	ULARGE_INTEGER available, total, room;
	available.QuadPart = total.QuadPart = room.QuadPart = 1;
	TEST_CHECK("GetDiskFreeSpaceExA", "a disc has no room", GetDiskFreeSpaceExA("d:\\", &available, &total, &room) &&
		!available.QuadPart && !room.QuadPart);
}

/* ---- an image that goes away ---- */

static void goes_and_comes()
{
	static char here[1024], away[1024], other[1024];
	unsigned long before, during;
	snprintf(here, sizeof(here), "%s/disc.iso", root());
	snprintf(away, sizeof(away), "%s/away.iso", root());
	snprintf(other, sizeof(other), "%s/other.iso", root());
	insert("disc.iso");
	HANDLE open = test_open("d:\\maps\\shared.map", GENERIC_READ, OPEN_EXISTING);
	const unsigned long all = read_all(open, BLOCK, &before);
	SetFilePointer(open, 0, NULL, FILE_BEGIN);
	const bool moved = rename(here, away) == 0;
	const bool gone = GetFileAttributesA("d:\\maps\\shared.map") == 0xffffffff && GetFileAttributesA("d:\\") == 0xffffffff &&
		test_open("d:\\maps\\shared.map", GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE;
	WIN32_FIND_DATA data;
	const bool none = FindFirstFileA("d:\\maps\\*.map", &data) == INVALID_HANDLE_VALUE;
	TEST_CHECK("CreateFileA", "an image that is gone has no files", moved && gone && none);
	TEST_CHECK("ReadFile", "a file that was open goes on", read_all(open, BLOCK, &during) == all && during == before);
	CloseHandle(open);
	/* another image of the same length that takes the name */
	const bool changed = rename(other, here) == 0;
	TEST_CHECK("CreateFileA", "another image in its place is not taken for it", changed &&
		test_open("d:\\maps\\shared.map", GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE);
	const bool back = rename(here, other) == 0 && rename(away, here) == 0;
	open = test_open("d:\\maps\\shared.map", GENERIC_READ, OPEN_EXISTING);
	TEST_CHECK("CreateFileA", "one that is back can be read again", back && open != INVALID_HANDLE_VALUE &&
		read_all(open, BLOCK, &during) == all && during == before);
	CloseHandle(open);
}

/* ---- several readers ---- */

enum { ROUNDS = 12 };
static const char *const g_read_files[READERS] = {"d:\\maps\\shared.map", "d:\\maps\\single_player_shared.map", "d:\\maps\\shared.map",
	"d:\\bink\\intro.bik", "d:\\maps\\a.map", "d:\\maps\\mainmenu.map"};
static unsigned long g_read_sums[READERS];
static long g_read_wrong;

/* one of the threads: reads its file over and over in pieces of a size of its own */
static DWORD WINAPI reader(void *number)
{
	const size_t which = (size_t)number;
	for (int round = 0; round < ROUNDS; round++)
	{
		unsigned long sum;
		HANDLE file = test_open(g_read_files[which], GENERIC_READ, OPEN_EXISTING);
		read_all(file, 1009 * (unsigned long)(which + 1) + 4096 * round, &sum, (int)which);
		if (sum != g_read_sums[which])
			__atomic_add_fetch(&g_read_wrong, 1, __ATOMIC_SEQ_CST);
		CloseHandle(file);
	}
	return 0;
}

static void several_readers()
{
	HANDLE threads[READERS];
	size_t i;
	insert("copy");
	for (i = 0; i < READERS; i++)
	{
		HANDLE file = test_open(g_read_files[i], GENERIC_READ, OPEN_EXISTING);
		read_all(file, BLOCK, &g_read_sums[i]);
		CloseHandle(file);
	}
	insert("whole.iso");
	for (i = 0; i < READERS; i++)
		threads[i] = CreateThread(NULL, 0x40000, reader, (void *)i, 0, NULL);
	for (i = 0; i < READERS; i++)
	{
		WaitForSingleObject(threads[i], INFINITE);
		CloseHandle(threads[i]);
	}
	TEST_CHECK("ReadFile", "six threads read an image at once, each its own bytes", __atomic_load_n(&g_read_wrong, __ATOMIC_SEQ_CST) == 0);
}

/* ---- map packs beside an image ---- */

/* The number of packages that the game's search finds. *opens says whether the map of the first one opens for reading. */
static int packages(bool *opens)
{
	XCONTENT_FIND_DATA data;
	char map[MAX_PATH + 16];
	int count = 0;
	HANDLE search = XFindFirstContent("t:\\", 0, &data);
	*opens = false;
	if (search == INVALID_HANDLE_VALUE)
		return 0;
	do
		if (!count++)
		{
			snprintf(map, sizeof(map), "%s\\a_map.map", data.szContentDirectory);
			HANDLE file = test_open(map, GENERIC_READ, OPEN_EXISTING);
			*opens = file != INVALID_HANDLE_VALUE;
			CloseHandle(file);
		}
	while (XFindNextContent(search, &data));
	CloseHandle(search);
	return count;
}

enum { CONTENT_NAME_BYTES = 1024 }; /* the room for what HALO2_PORT_CONTENT is set to */

#ifdef __ELF__
extern "C" int __cdecl chdir(const char *folder);
extern "C" int __cdecl chmod(const char *path, unsigned int mode);

/* The game tries to open the map of a pack that the player may not read.
   disc_checks.py looks for the line that tells the player. */
static void pack_that_may_not_be_read()
{
	char map[1100], console_map[1100];
	XCONTENT_FIND_DATA pack;
	/* The player's "packs" folder is beside drive t:'s "pack", outside it. */
	snprintf(map, sizeof(map), "%s/pack", root());
	setenv("HALO2_PORT_DRIVE_T", map, 1);
	CloseHandle(XFindFirstContent("t:\\", 0, &pack));
	snprintf(map, sizeof(map), "%s/packs/one/a_map.map", root());
	chmod(map, 0);
	snprintf(console_map, sizeof(console_map), "%s\\a_map.map", pack.szContentDirectory);
	const bool refused = test_open(console_map, GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE;
	chmod(map, 0644);
	setenv("HALO2_PORT_DRIVE_T", "", 1);
	TEST_CHECK("CreateFileA", "a pack's map that may not be read fails", refused);
}
#else
/* Windows lets a program read a file whatever its mark. */
static void pack_that_may_not_be_read() {}
#endif

/* Sets HALO2_PORT_CONTENT to one pack's own folder, in a way that has no slash: by its name alone from the folder above,
   which stays the program's current folder, or with Windows's own separators. NAME gets the setting's text and has room for
   CONTENT_NAME_BYTES. */
static void name_a_pack_without_a_slash(char *name)
{
#ifdef __ELF__
	snprintf(name, CONTENT_NAME_BYTES, "%s/packs", root());
	chdir(name);
	test_copy(name, "one");
#else
	snprintf(name, CONTENT_NAME_BYTES, "%s/packs/one", root());
	for (char *letter = name; *letter; letter++)
		if (*letter == '/')
			*letter = '\\';
#endif
	setenv("HALO2_PORT_CONTENT", name, 1);
}

static void map_packs()
{
	static char content[CONTENT_NAME_BYTES];
	bool opens;
	insert("disc.iso");
	const int beside = packages(&opens);
	TEST_CHECK("XFindFirstContent", "a pack in the folder d with the saves, beside an image", beside == 1 && opens);
	snprintf(content, sizeof(content), "%s/packs", root());
	setenv("HALO2_PORT_CONTENT", content, 1);
	const int named = packages(&opens);
	TEST_CHECK("XFindFirstContent", "the packs of the folder that HALO2_PORT_CONTENT names", named == 2 && opens);
	pack_that_may_not_be_read();
	name_a_pack_without_a_slash(content);
	const int alone = packages(&opens);
	TEST_CHECK("XFindFirstContent", "that folder is a pack itself, by a name with no slash in it", alone == 1 && opens);
	insert("copy");
	const int folder = packages(&opens);
	TEST_CHECK("XFindFirstContent", "a folder has its own folder for packs, whatever that names", folder == 0);
	setenv("HALO2_PORT_CONTENT", "", 1);
}

int main()
{
	test_own_root();
	answers();
	refuses_to_write();
	goes_and_comes();
	several_readers();
	map_packs();
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}
