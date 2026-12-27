/* port/runtime/saves_test_names.h: part of the test of the saves
   (saves_test.cpp): two saves of one name (save_names.c), as a player's own
   copying leaves them. The files are made of the game's own records, and
   written again by the game's own rule: under the name in the file. */

#include "player_profile_storage.h"
#include "game_variant_validation.h"

/* a copied save: its folder, the name it comes with, and the one the search has to give it */
struct s_namesake
{
	const char *folder;
	const wchar_t *copied, *listed;
};

/* The saves of two PCs in one folder. The game deletes a save by its name, so no two may have one. */
static const s_namesake g_namesakes[] = {
	{"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001"},
	{"u:\\00000002", L"Profile: Halo0001 2", L"Profile: Halo0001 2"},
	{"u:\\00000003", L"Profile: Halo0001", L"Profile: Halo0001 3"},
	{"u:\\00000004", L"Slayer: Halo0001", L"Slayer: Halo0001"},
	{"u:\\00000005", L"Slayer: Halo0001", L"Slayer: Halo0001 2"},
	{"u:\\00000006", L"Profile: ABCDEFGHIJKLMNOP", L"Profile: ABCDEFGHIJKLMNOP"},
	{"u:\\00000007", L"Profile: ABCDEFGHIJKLMNOP", L"Profile: ABCDEFGHIJKLMN 2"}}; /* (the game keeps 16 letters) */
enum { NAMESAKES = sizeof(g_namesakes) / sizeof(g_namesakes[0]) };

static bool same_words(const wchar_t *a, const wchar_t *b)
{
	while (*a && *a == *b)
	{
		a++;
		b++;
	}
	return *a == *b;
}

static int words_length(const wchar_t *words)
{
	int length = 0;
	while (words[length])
		length++;
	return length;
}

/* the part of a save's name that a player sees */
static const wchar_t *seen_part(const wchar_t *name)
{
	while (name[0] && (name[0] != ':' || name[1] != ' '))
		name++;
	return *name ? name + 2 : name;
}

/* ---- a save's own file ---- */

static bool is_profile(const s_namesake &save) { return save.copied[0] == 'P'; }

static DWORD own_file_size(const s_namesake &save) { return is_profile(save) ? sizeof(s_player_profile) : sizeof(s_game_variant); }

static wchar_t *name_in(const s_namesake &save, BYTE *bytes)
{
	return is_profile(save) ? ((s_player_profile *)bytes)->name : ((s_game_variant *)bytes)->name;
}

static const char *own_file(const s_namesake &save)
{
	static char path[300];
	sprintf(path, "%s\\%s", save.folder, is_profile(save) ? "profile" : "slayer");
	return path;
}

/* Makes a save's folder as a player's copying leaves it, with NUMBER in the first word of its own file. */
static void copied_save(const s_namesake &save, DWORD number)
{
	char path[300], host[1100];
	const wchar_t *seen = seen_part(save.copied);
	const DWORD size = own_file_size(save);
	CreateDirectoryA(save.folder, NULL);
	sprintf(path, "%s\\savename.port", save.folder);
	port_host_path(path, host, sizeof(host));
	make_file(host, save.copied, words_length(save.copied) * sizeof(wchar_t));
	memset(g_data, 0, size);
	*(DWORD *)g_data = number;
	for (int i = 0; seen[i] && i < 31; i++)
		name_in(save, g_data)[i] = seen[i];
	sign(g_data, size, g_data + size);
	port_host_path(own_file(save), host, sizeof(host));
	make_file(host, g_data, size + MARK);
}

/* whether a save's own file is the one with this number, whole, and has the name that the list shows */
static bool file_agrees(const s_namesake &save, DWORD number, const wchar_t *listed)
{
	return read_back(own_file(save), own_file_size(save)) == number &&
		same_words(name_in(save, g_back), seen_part(listed));
}

/* Gives a save another number as the game changes a setting (saved_game_file_write_async): it writes the file where the
   name in it is the one listed. Else it takes that name for a new one, makes a save of it, and deletes what has the name
   when that fails (saved_game_file_copy_update). */
static bool written_by_the_game(const s_namesake &save, DWORD from, DWORD to)
{
	const DWORD size = own_file_size(save);
	if (!file_agrees(save, from, save.listed))
	{
		wchar_t name[64];
		char folder[256];
		const wchar_t *part = save.copied;
		int length = 0;
		for (; part != seen_part(save.copied); part++)
			name[length++] = *part;
		for (part = name_in(save, g_back); *part && length < 63; part++)
			name[length++] = *part;
		name[length] = 0;
		if (XCreateSaveGame("u:\\", name, CREATE_NEW, 0, folder, sizeof(folder)) != ERROR_SUCCESS)
			XDeleteSaveGame("u:\\", name);
		return false;
	}
	*(DWORD *)g_back = to;
	sign(g_back, size, g_back + size);
	HANDLE file = CreateFileA(own_file(save), GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	const bool good = file != INVALID_HANDLE_VALUE && put(file, 0, g_back, size + MARK);
	CloseHandle(file);
	return good && file_agrees(save, to, save.listed);
}

/* ---- the saves of two players ---- */

/* whether the search gives these saves by these names in this order, and no more */
static bool namesakes_listed(const s_namesake *saves, int count)
{
	XGAME_FIND_DATA data;
	int found = 0;
	bool good = true;
	HANDLE find = XFindFirstSaveGame("u:\\", &data);
	if (find == INVALID_HANDLE_VALUE)
		return false;
	do
	{
		good = good && found < count && same_words(data.szSaveGameName, saves[found].listed);
		found++;
	} while (XFindNextSaveGame(find, &data));
	XFindClose(find);
	return good && found == count;
}

static void saves_of_two_players()
{
	const s_namesake too_long = {"u:\\00000001 - Kopie", g_namesakes[0].copied, g_namesakes[0].copied};
	bool agree = true, kept = true;
	for (int i = 0; i < NAMESAKES; i++)
		copied_save(g_namesakes[i], i + 1);
	copied_save(too_long, 99);
	TEST_CHECK("XFindFirstSaveGame", "of two saves with one name the second gets another", namesakes_listed(g_namesakes, NAMESAKES));
	for (int i = 0; i < NAMESAKES; i++)
		agree = agree && file_agrees(g_namesakes[i], i + 1, g_namesakes[i].listed);
	TEST_CHECK("XFindFirstSaveGame", "a profile and a game type have the new name in their own files, and the rest as it was", agree);
	for (int i = 0; i < NAMESAKES; i++)
		kept = written_by_the_game(g_namesakes[i], i + 1, i + 101) && kept;
	for (int i = 0; i < NAMESAKES; i++)
		kept = file_agrees(g_namesakes[i], i + 101, g_namesakes[i].listed) && kept;
	TEST_CHECK("CreateFileA", "a change of each of them is kept, and touches no other", kept);
	TEST_CHECK("XFindFirstSaveGame", "and each has its name from then on", namesakes_listed(g_namesakes, NAMESAKES));
	XDeleteSaveGame("u:\\", g_namesakes[2].listed);
	TEST_CHECK("XDeleteSaveGame", "a delete of the second leaves the first", list() == NAMESAKES - 1 &&
		file_agrees(g_namesakes[0], 101, g_namesakes[0].listed) && GetFileAttributesA("u:\\00000003") == 0xFFFFFFFF);
	for (int i = 0; i < NAMESAKES; i++)
		XDeleteSaveGame("u:\\", g_namesakes[i].listed);
	const bool left = file_agrees(too_long, 99, too_long.copied);
	XDeleteSaveGame("u:\\", too_long.copied);
	TEST_CHECK("XFindFirstSaveGame", "a copy in a folder whose name is too long for the game stays as it is", left &&
		GetFileAttributesA(too_long.folder) == 0xFFFFFFFF);
}

/* the shortest case: a profile, and a copy of it that Windows named */
static const s_namesake g_copied_twice[2] = {
	{"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001"},
	{"u:\\00000001 - Copy", L"Profile: Halo0001", L"Profile: Halo0001 2"}};

/* A second save that cannot get its new name keeps the old one in both places, and gets it at a later search. */
static void names_that_cannot_change()
{
	const s_namesake *first = g_copied_twice, *second = g_copied_twice + 1;
	const s_namesake still[2] = {*first, {second->folder, second->copied, second->copied}};
	char host[1100];
	copied_save(*first, 1);
	copied_save(*second, 2);
	g_refuse_name = -1;
	bool good = namesakes_listed(still, 2) && file_agrees(*first, 1, first->listed) && file_agrees(*second, 2, second->copied);
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a save whose name another program holds keeps that name in its file too", good);
	g_hold_profile = true;
	good = namesakes_listed(still, 2);
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a save whose file another program holds keeps the name beside it too", good &&
		file_agrees(*second, 2, second->copied));
	TEST_CHECK("XFindFirstSaveGame", "and gets the new one in both places later", namesakes_listed(g_copied_twice, 2) &&
		file_agrees(*second, 2, second->listed));

	/* a new file that an ended program left without its last name */
	copied_save(*second, 3);
	port_host_path(own_file(*second), host, sizeof(host));
	make_file(beside(host, ".port-whole"), g_data, own_file_size(*second) + MARK);
	copied_save(*second, 2);
	TEST_CHECK("XFindFirstSaveGame", "a copy whose newer file still waits gets the name in that one", namesakes_listed(g_copied_twice, 2) &&
		file_agrees(*second, 3, second->listed));

	/* a file that is damaged */
	copied_save(*second, 2);
	port_host_path(own_file(*second), host, sizeof(host));
	make_file(host, "words", 5);
	good = namesakes_listed(g_copied_twice, 2);
	HANDLE file = CreateFileA(own_file(*second), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	TEST_CHECK("XFindFirstSaveGame", "a damaged save gets the name beside its file, which stays as it is", good &&
		GetFileSize(file, NULL) == 5);
	CloseHandle(file);
	XDeleteSaveGame("u:\\", second->listed);
	XDeleteSaveGame("u:\\", first->listed);
}

/* Two saves whose names fill the game's record to its last letter, as only a damaged or a made-up one can: the number of
   the second has to fit in as well. */
static void saves_with_the_longest_name()
{
	XGAME_FIND_DATA data;
	const int room = sizeof(data.szSaveGameName) / sizeof(data.szSaveGameName[0]);
	wchar_t name[sizeof(data.szSaveGameName) / sizeof(data.szSaveGameName[0])];
	for (int i = 0; i < room - 1; i++)
		name[i] = i == room - 6 ? L':' : i == room - 5 ? L' ' : L'n';
	name[room - 1] = 0;
	const s_namesake first = {"u:\\00000001", name, name}, second = {"u:\\00000002", name, name};
	copied_save(first, 1);
	copied_save(second, 2);
	HANDLE find = XFindFirstSaveGame("u:\\", &data);
	bool good = find != INVALID_HANDLE_VALUE && XFindNextSaveGame(find, &data) && data.szSaveGameName[room - 3] == ' ' &&
		data.szSaveGameName[room - 2] == '2' && data.szSaveGameName[room - 1] == 0;
	XFindClose(find);
	TEST_CHECK("XFindFirstSaveGame", "the number behind the longest name takes the place of its end", good);
	XDeleteSaveGame("u:\\", data.szSaveGameName);
	XDeleteSaveGame("u:\\", name);
}

/* ---- the mode names: the search that gives a new name, ended at a call ---- */

/* the same two saves in folders of the runtime's own names, whose calls the test counts */
static const s_namesake g_two_players[2] = {
	{"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001"},
	{"u:\\00000002", L"Profile: Halo0001", L"Profile: Halo0001 2"}};

/* Looks at what the start before left, whose search ended at a host call: both saves have to be there, each by its name.
   Then it makes the two again and searches, and ends at the host call LAST_CALL; with HOST "power" the PC's power goes
   with the program. */
static int names_mode(const char *host, int last_call)
{
	told_open();
	if (g_told[0])
	{
		port_saves_start();
		const bool good = namesakes_listed(g_two_players, 2) && file_agrees(g_two_players[0], 1, g_two_players[0].listed) &&
			file_agrees(g_two_players[1], 2, g_two_players[1].listed);
		printf("NAMES %s\n", good ? "apart" : "WRONG");
	}
	for (int i = 0; i < 2; i++)
		copied_save(g_two_players[i], i + 1);
	tell(0, 1);
	fflush(NULL);
	watch();
	g_last_call = last_call;
	g_power = host && test_same(host, "power");
	list();
	unwatch();
	printf("CALLS %d\ndone ok\n", g_calls);
	if (g_power)
		power_goes();
	return 0;
}
