/* port/runtime/saves_test_game.h makes, reads, lists and renames saves
   for saves_test.cpp using the game's own steps.
   Start with open_save(), then save_campaign() or save_profile().
   For a new profile, call create_empty_profile() before save_profile().
   read_back() checks the file and its signature. The folder helpers
   list and remove test files. tell() records which saves the test starts
   and finishes. look() compares those numbers with the save on disk.
   rename_save() follows the game's steps for a change of name. */

#include "player_profile_storage.h"

/* The sizes of the game's files in bytes. A campaign's file has a header and a
   body, a profile's file has PROFILE bytes. Behind each comes its signature of
   MARK bytes, which CAMPAIGN and PROFILE leave out. */
enum { HEADER = 0x1288, BODY = 0x3fcd78, MARK = 20, CAMPAIGN = HEADER + BODY,
	PROFILE = k_saved_profile_size, SMALL_BODY = 0x10000, COPY_WRITE_BYTES = 0x100000 };

static BYTE g_data[CAMPAIGN], g_back[CAMPAIGN + MARK + 1];
static DWORD g_body = BODY; /* (a small one where hundreds of disks are made of it) */
static const wchar_t g_name[] = L"Player", g_other_name[] = L"Second";
static const wchar_t *g_open_name = g_name; /* of the save that open_save opened last */
static char g_campaign[300], g_profile[300], g_campaign_host[1100], g_profile_host[1100];

static void sign(const void *bytes, DWORD size, void *mark)
{
	HANDLE sum = XCalculateSignatureBegin(0);
	XCalculateSignatureUpdate(sum, (const BYTE *)bytes, size);
	XCalculateSignatureEnd(sum, (XCALCSIG_SIGNATURE *)mark);
}

static bool put(HANDLE file, DWORD at, const void *bytes, DWORD size)
{
	DWORD done = 0;
	return SetFilePointer(file, (LONG)at, NULL, FILE_BEGIN) == at && WriteFile(file, bytes, size, &done, NULL) && done == size;
}

/* Fill size bytes of g_data with repeatable data. The first word identifies the save. */
static void fill(DWORD number, DWORD size)
{
	DWORD value = number * 2654435761u, *words = (DWORD *)g_data;
	for (DWORD i = 0; i < size / 4; i++)
		words[i] = value = value * 1664525u + 1013904223u;
	words[0] = number;
}

/* Writes a numbered campaign save in the game's order, with the real header replacing a blank one
   before the signature goes in. Returns true if the file opens and all writes succeed. */
static bool save_campaign(DWORD number)
{
	static const BYTE empty[HEADER] = {0};
	BYTE mark[MARK];
	HANDLE file;
	const DWORD size = HEADER + g_body;
	fill(number, size);
	file = test_open(g_campaign, GENERIC_WRITE, OPEN_ALWAYS, 0);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	bool good = put(file, 0, empty, HEADER);
	good = good && put(file, HEADER, g_data + HEADER, g_body);
	good = good && put(file, 0, g_data, HEADER);
	sign(g_data, size, mark);
	good = good && put(file, size, mark, MARK);
	CloseHandle(file); /* The game ignores the result of close. */
	return good;
}

/* Copy the name into the profile or game type, leaving room for the terminating zero. */
static void name_inside(BYTE *at, const wchar_t *name)
{
	memset(at, 0, k_saved_profile_name_capacity * sizeof(wchar_t));
	for (int i = 0; i < k_saved_profile_name_capacity - 1 && name[i]; i++)
		((wchar_t *)at)[i] = name[i];
}

/* Create the empty profile that the game opens again to write the save. Return true if it could be created and closed. */
static bool create_empty_profile()
{
	const HANDLE file = test_open(g_profile, GENERIC_WRITE, CREATE_ALWAYS, 0);
	return file != INVALID_HANDLE_VALUE && CloseHandle(file);
}

/* Write a numbered profile in the game's order. Put the open save's name
   in s_player_profile::name. Return true if the file opens and both writes
   succeed. The game ignores the result of close. */
static bool save_profile(DWORD number)
{
	BYTE mark[MARK];
	HANDLE file;
	fill(number, PROFILE);
	name_inside(g_data + offsetof(s_player_profile, name), g_open_name);
	file = test_open(g_profile, GENERIC_WRITE, OPEN_EXISTING);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	bool good = put(file, 0, g_data, PROFILE);
	sign(g_data, PROFILE, mark);
	good = good && put(file, PROFILE, mark, MARK);
	CloseHandle(file);
	return good;
}

/* Return the save number, or zero if the file cannot be opened or its length or signature is wrong.
   size excludes the signature. Read into g_back, one extra byte to detect an oversized file. */
static DWORD read_back(const char *path, DWORD size)
{
	BYTE mark[MARK];
	DWORD got = 0;
	HANDLE file = test_open(path, GENERIC_READ, OPEN_EXISTING, 0);
	if (file == INVALID_HANDLE_VALUE)
		return 0;
	ReadFile(file, g_back, size + MARK + 1, &got, NULL);
	CloseHandle(file);
	if (got != size + MARK)
		return 0;
	sign(g_back, size, mark);
	return memcmp(mark, g_back + size, MARK) == 0 ? *(DWORD *)g_back : 0;
}

static bool campaign_is(DWORD number) { return read_back(g_campaign, HEADER + g_body) == number; }

/* Count the saves the game sees at startup. Listing them also triggers recovery. */
static int list()
{
	XGAME_FIND_DATA data;
	int count = 0;
	HANDLE find = XFindFirstSaveGame("u:\\", &data);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
		count++;
	while (XFindNextSaveGame(find, &data));
	XFindClose(find);
	return count;
}

/* Makes the next call for u: look once more for what ended programs left
   there, as at a start. A search of another drive has that effect. */
static void other_drive()
{
	XGAME_FIND_DATA data;
	CreateDirectoryA("w:\\", NULL);
	XFindFirstSaveGame("w:\\", &data);
}

/* Count all matching directory entries, returning zero if the search cannot start. */
static int count_matches(const char *pattern)
{
	WIN32_FIND_DATA data;
	int count = 0;
	HANDLE find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
		count++;
	while (FindNextFileA(find, &data));
	CloseHandle(find);
	return count;
}

/* Count the port's files left in the open save's folder. */
static int left_over()
{
	char pattern[300];
	test_copy(pattern, g_campaign);
	test_copy(pattern + test_length(pattern) - test_length("auxilary.bin"), "*.port-*");
	return count_matches(pattern);
}

/* Return the host path with end appended. The next call overwrites the result. */
static const char *beside(const char *host, const char *end)
{
	static char path[1200];
	test_copy(path, host);
	test_copy(path + test_length(path), end);
	return path;
}

static void make_file(const char *path, const void *bytes, unsigned int size)
{
	int file = HOST_OPEN(__real_)(path, HOST_NEW_FILE, 0644);
	HOST_WRITE(__real_)(file, bytes, size);
	HOST_CLOSE(__real_)(file);
}

/* Open or create the named save. Return true if the save opens and both
   the campaign and profile paths are available in console and host form.
   Keep name valid while the save is current. save_profile() uses it later. */
static bool open_save(DWORD disposition, const wchar_t *name = g_name)
{
	char folder[256];
	if (XCreateSaveGame("u:\\", name, disposition, 0, folder, sizeof(folder)) != ERROR_SUCCESS)
		return false;
	g_open_name = name;
	test_copy(g_campaign, folder);
	test_copy(g_campaign + test_length(g_campaign), "auxilary.bin");
	test_copy(g_profile, folder);
	test_copy(g_profile + test_length(g_profile), "profile");
	return port_host_path(g_campaign, g_campaign_host, sizeof(g_campaign_host)) == 0 &&
		port_host_path(g_profile, g_profile_host, sizeof(g_profile_host)) == 0;
}

/* Copy the open save's host folder into a buffer as large as g_profile_host. */
static void copy_save_host_folder(char *folder)
{
	test_copy(folder, g_profile_host);
	folder[test_length(folder) - test_length("/profile")] = 0;
}

/* ---- the folder of all saves ---- */

enum { MOST_NAMES = 24, NAME_SIZE = 80 };
typedef char t_names[MOST_NAMES][NAME_SIZE];

/* Store matching names in alphabetical order and return the number stored.
   Skip names that start with a dot. Keep the first MOST_NAMES matches
   that pass this test. */
static int names_of(const char *pattern, t_names names)
{
	WIN32_FIND_DATA data;
	int count = 0;
	HANDLE find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
		if (data.cFileName[0] != '.' && count < MOST_NAMES)
		{
			int at = count++;
			for (; at && strcmp(names[at - 1], data.cFileName) > 0; at--)
				test_copy(names[at], names[at - 1]);
			test_copy(names[at], data.cFileName);
		}
	while (FindNextFileA(find, &data));
	CloseHandle(find);
	return count;
}

/* Stores the ends of the test save paths in u: and returns how many there are. "/u" itself is the first.
   Then come entries whose names start with 0, as "/00000001". Each folder's entries follow it,
   as "/00000001/profile". Names that start with a dot are skipped. */
static int paths_in_u(t_names paths)
{
	static t_names folders, files;
	int count = 0;
	test_copy(paths[count++], "/u");
	const int folder_count = names_of("u:\\0*", folders);
	for (int i = 0; i < folder_count; i++)
	{
		char pattern[300];
		sprintf(paths[count++], "/%s", folders[i]);
		sprintf(pattern, "u:\\%s\\*", folders[i]);
		const int file_count = names_of(pattern, files);
		for (int j = 0; j < file_count; j++)
			sprintf(paths[count++], "/%s/%s", folders[i], files[j]);
	}
	return count;
}

/* Removes the test save folders and files that paths_in_u lists. */
static void empty_u()
{
	static t_names paths;
	char path[300];
	for (int at = paths_in_u(paths) - 1; at > 0; at--)
	{
		sprintf(path, "u:%s", paths[at]);
		if (!DeleteFileA(path))
			RemoveDirectoryA(path);
	}
}

/* Give the open save's folder the name Windows gives a copy and reopen the save.
   Return true if the save is already in a copy folder or if the rename succeeds
   and the save reopens in a copy folder.
   Before a rename, try to remove empty copy folders among the first
   MOST_NAMES matches for "0* - Copy". The program can stop just before it
   removes one. Startup leaves such empty copy folders alone. */
static bool copied_by_windows()
{
	static t_names copies;
	char folder[sizeof(g_profile_host)];
	if (strstr(g_profile, " - Copy"))
		return true;
	for (int at = names_of("u:\\0* - Copy", copies) - 1; at >= 0; at--)
	{
		char path[300];
		sprintf(path, "u:\\%s", copies[at]);
		RemoveDirectoryA(path);
	}
	copy_save_host_folder(folder);
	return HOST_RENAME(__real_)(folder, beside(folder, " - Copy")) == 0 && open_save(OPEN_EXISTING, g_open_name) &&
		strstr(g_profile, " - Copy");
}

/* ---- the last save begun and the last one done ---- */

/* Each pair in told.bin records the last save begun and the last one completed. */
enum { CAMPAIGN_BEGUN, CAMPAIGN_DONE, PROFILE_BEGUN, PROFILE_DONE, TOLD_WORDS };
static DWORD g_told[TOLD_WORDS];
static HANDLE g_told_file;

static void tell(int which, DWORD number)
{
	g_told[which] = number;
	if (g_record < 0)
		put(g_told_file, 0, g_told, sizeof(g_told));
	else
	{
		const int base = which < PROFILE_BEGUN ? CAMPAIGN_BEGUN : PROFILE_BEGUN;
		recorded(base == CAMPAIGN_BEGUN ? "campaign" : "profile", -1, g_told[base], g_told[base + 1]);
	}
}

static void told_open()
{
	DWORD got = 0;
	g_told_file = test_open("z:\\told.bin", GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, 0);
	ReadFile(g_told_file, g_told, sizeof(g_told), &got, NULL);
}

/* Report what survived the previous run. A whole save's number must lie between
   the last one reported done and the last one begun. which is CAMPAIGN_BEGUN or PROFILE_BEGUN. The number of the last one
   done stands right behind that one in g_told. */
static void look(const char *what, const char *path, DWORD size, int which)
{
	const DWORD found = read_back(path, size);
	printf("LOOK %s %lu, begun %lu, done %lu: %s\n", what, found, g_told[which], g_told[which + 1],
		GetFileAttributesA(path) == 0xFFFFFFFF ? "NONE" :
		!found ? "LOST" :
		found < g_told[which + 1] ? "OLDER" :
		found > g_told[which] ? "STRANGE" : "whole");
}

/* ---- a save's new name ---- */

static bool g_old_name_held; /* another program holds the old save's name as it is to go */
static bool g_old_campaign_held; /* or the old save's campaign as the game wants to copy it */
static bool g_new_file_held; /* or the new save's file, still empty, as the old save is to go */
static bool g_new_folder_unlisted; /* or the disk does not tell what is in the new save's folder as the old save is to go */

/* Rename a save as the game does. Start with a zero-filled profile and copy
   any campaign that opens. Request deletion of the old save before writing
   the numbered profile. The test ignores the result of the deletion request.
   Return true if preparation succeeds and the numbered profile is written.
   If left_out is true, stop after the deletion request and return true
   to simulate an unfinished rename. */
static bool rename_save(const wchar_t *from, const wchar_t *to, DWORD number, bool left_out = false)
{
	static BYTE copy[CAMPAIGN + MARK];
	char old_campaign[300], new_folder[sizeof(g_profile_host)];
	DWORD size = 0, got = 0;
	HANDLE file, old;
	bool good;
	if (!open_save(OPEN_EXISTING, from))
		return false;
	test_copy(old_campaign, g_campaign);
	if (!open_save(CREATE_NEW, to))
		return false;
	create_empty_profile();
	file = test_open(g_profile, GENERIC_WRITE, OPEN_EXISTING, 0);
	good = file != INVALID_HANDLE_VALUE && SetFilePointer(file, PROFILE + MARK, NULL, FILE_BEGIN) == PROFILE + MARK && SetEndOfFile(file);
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	g_held_suffix = g_old_campaign_held ? "/auxilary.bin" : NULL;
	old = good ? test_open(old_campaign, GENERIC_READ, OPEN_EXISTING, 0) : INVALID_HANDLE_VALUE;
	g_held_suffix = NULL;
	if (old != INVALID_HANDLE_VALUE)
	{
		ReadFile(old, copy, sizeof(copy), &size, NULL);
		CloseHandle(old);
		file = test_open(g_campaign, GENERIC_WRITE, CREATE_ALWAYS, 0);
		good = file != INVALID_HANDLE_VALUE && SetFilePointer(file, size, NULL, FILE_BEGIN) == size && SetEndOfFile(file);
		for (DWORD at = 0; good && at < size; at += got)
			good = SetFilePointer(file, at, NULL, FILE_BEGIN) == at &&
				WriteFile(file, copy + at, size - at < COPY_WRITE_BYTES ? size - at : COPY_WRITE_BYTES, &got, NULL) && got;
		if (file != INVALID_HANDLE_VALUE)
			CloseHandle(file);
	}
	if (!good)
	{
		XDeleteSaveGame("u:\\", to);
		return false;
	}
	g_refuse_name = g_old_name_held;
	g_held_suffix = g_new_file_held ? "/profile" : NULL;
	copy_save_host_folder(new_folder);
	g_unlisted = g_new_folder_unlisted ? new_folder : NULL;
	XDeleteSaveGame("u:\\", from);
	g_held_suffix = g_unlisted = NULL;
	return left_out || save_profile(number);
}
