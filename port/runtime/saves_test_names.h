/* port/runtime/saves_test_names.h tests how the runtime handles copied
   saves with the same name and saves whose listed name differs from the
   name inside the file (save_names.c).
   Start with names() for the checks in one run of saves_test.cpp.
   The tests use the game's own records and follow its rule for writing
   a save again under the name inside the file.
   names_ended() tests what survives an interruption or a full disk while
   startup gives two saves different names. */

#include "player_profile_storage.h"
#include "game_variant_validation.h"

/* a copied save: its folder, the name it comes with, and the one the start has to give it */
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

/* A copy with a player-chosen folder name keeps its path through the display name tests. */
static const s_namesake g_copied_twice[2] = {
	{"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001"},
	{"u:\\00000001 - Twin", L"Profile: Halo0001", L"Profile: Halo0001 2"}};
static const s_namesake &g_first = g_copied_twice[0], &g_second = g_copied_twice[1];
/* the two before the start has told them apart */
static const s_namesake g_both_alike[2] = {g_first, {g_second.folder, g_second.copied, g_second.copied}};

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
	const wchar_t *part = name;
	while (part[0] && (part[0] != ':' || part[1] != ' '))
		part++;
	return *part ? part + 2 : name;
}

/* ---- a save's own file ---- */

static bool is_profile(const s_namesake &save) { return save.copied[0] == 'P'; }

static DWORD own_file_size(const s_namesake &save) { return is_profile(save) ? sizeof(s_player_profile) : sizeof(s_game_variant); }

static wchar_t *name_in(const s_namesake &save, BYTE *bytes)
{
	return is_profile(save) ? ((s_player_profile *)bytes)->name : ((s_game_variant *)bytes)->name;
}

/* Return the path of name in the save's folder. The next three calls
   leave the path intact. The fourth overwrites it. */
static const char *file_in(const s_namesake &save, const char *name)
{
	static char paths[4][300];
	static int next;
	char *path = paths[next++ % 4];
	sprintf(path, "%s\\%s", save.folder, name);
	return path;
}

/* Return the file name without the save's folder. */
static const char *own_file_name(const s_namesake &save)
{
	return is_profile(save) ? "profile" : "slayer";
}

static const char *own_file(const s_namesake &save) { return file_in(save, own_file_name(save)); }

static void make_file_in(const s_namesake &save, const char *name, const void *bytes, unsigned int size)
{
	char host[1100];
	port_host_path(save.folder, host, sizeof(host));
	sprintf(host + test_length(host), "/%s", name);
	make_file(host, bytes, size);
}

/* the bytes of a save's own file, signed, into g_data: NUMBER, and what a player sees of NAME */
static void own_bytes(const s_namesake &save, DWORD number, const wchar_t *name)
{
	const DWORD size = own_file_size(save);
	fill(number, size);
	name_inside((BYTE *)name_in(save, g_data), seen_part(name));
	sign(g_data, size, g_data + size);
}

/* a file of a save, signed, with NUMBER and the save's name in it */
static void signed_file(const s_namesake &save, const char *name, DWORD number)
{
	own_bytes(save, number, save.copied);
	make_file_in(save, name, g_data, own_file_size(save) + MARK);
}

/* Makes a save's folder as a player's copying leaves it, with NUMBER in its own file. */
static void copied_save(const s_namesake &save, DWORD number)
{
	CreateDirectoryA(save.folder, NULL);
	make_file_in(save, "savename.port", save.copied, words_length(save.copied) * sizeof(wchar_t));
	signed_file(save, own_file_name(save), number);
}

/* Make a profile and its copy with the same display name. */
static void make_matching_saves()
{
	copied_save(g_first, 1);
	copied_save(g_second, 2);
}

/* whether a save's own file is the one with this number, with the name that the list shows and else as it was copied */
static bool file_agrees(const s_namesake &save, DWORD number, const wchar_t *listed)
{
	if (read_back(own_file(save), own_file_size(save)) != number)
		return false;
	own_bytes(save, number, listed);
	return memcmp(g_back, g_data, own_file_size(save) + MARK) == 0;
}

static bool is_there(const char *path) { return GetFileAttributesA(path) != 0xFFFFFFFF; }

/* whether nothing of an unfinished change lies in the save's folder */
static bool is_tidy(const s_namesake &save)
{
	return !is_there(file_in(save, "savename.new")) && !is_there(file_in(save, "savename.new-file"));
}

/* Change a setting as the game does in saved_game_file_write_async.
   Return true if the write succeeds and the signed file reads back with NUMBER.
   KNOWN is the name on the game's list. If the name inside the file agrees,
   write the change to that file. Otherwise try to create a save under the
   name from the file, as in saved_game_file_copy_update.
   If creation succeeds, ask to delete KNOWN before writing the change.
   If creation fails, ask to delete the new name and return false. */
static bool changed_by_the_game(const s_namesake &save, const wchar_t *known, DWORD number)
{
	const DWORD size = own_file_size(save);
	char path[300];
	wchar_t name[64];
	int length = (int)(seen_part(known) - known);
	if (!read_back(own_file(save), size))
		return false;
	for (int i = 0; i < length; i++)
		name[i] = known[i];
	for (const wchar_t *part = name_in(save, g_back); *part && length < 63; part++)
		name[length++] = *part;
	name[length] = 0;
	test_copy(path, own_file(save));
	if (!same_words(name, known))
	{
		if (XCreateSaveGame("u:\\", name, CREATE_NEW, 0, path, 256) != ERROR_SUCCESS)
		{
			XDeleteSaveGame("u:\\", name);
			return false;
		}
		test_copy(path + test_length(path), own_file_name(save));
		HANDLE made = test_open(path, GENERIC_WRITE, CREATE_ALWAYS, 0);
		SetFilePointer(made, size, NULL, FILE_BEGIN);
		SetEndOfFile(made);
		CloseHandle(made);
		XDeleteSaveGame("u:\\", known);
	}
	own_bytes(save, number, name);
	HANDLE file = test_open(path, GENERIC_WRITE, OPEN_EXISTING, 0);
	const bool good = file != INVALID_HANDLE_VALUE && put(file, 0, g_data, size + MARK);
	CloseHandle(file);
	return good && read_back(path, size) == number;
}

/* ---- the saves of two players ---- */

/* whether a search gives these display names in this order, and no more */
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

/* whether the first save and its copy have the start's names, the copy with this number */
static bool told_apart(DWORD number)
{
	return namesakes_listed(g_copied_twice, 2) && file_agrees(g_first, 1, g_first.listed) &&
		file_agrees(g_second, number, g_second.listed) && is_tidy(g_second);
}

/* whether both still have the one name, in both places, the copy with this number */
static bool still_alike(DWORD number)
{
	return namesakes_listed(g_both_alike, 2) && file_agrees(g_first, 1, g_first.copied) &&
		file_agrees(g_second, number, g_second.copied) && is_tidy(g_second);
}

static void saves_of_two_players()
{
	const s_namesake too_long = {"u:\\00000001 - Kopie", g_namesakes[0].copied, g_namesakes[0].copied};
	bool agree = true, kept = true;
	for (int i = 0; i < NAMESAKES; i++)
		copied_save(g_namesakes[i], i + 1);
	copied_save(too_long, 99);
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "of two saves with one name the second gets another", namesakes_listed(g_namesakes, NAMESAKES));
	for (int i = 0; i < NAMESAKES; i++)
		agree = agree && file_agrees(g_namesakes[i], i + 1, g_namesakes[i].listed);
	TEST_CHECK("XFindFirstSaveGame", "a profile and a game type have the new name in their own files, and the rest as it was", agree);
	for (int i = 0; i < NAMESAKES; i++)
		kept = changed_by_the_game(g_namesakes[i], g_namesakes[i].listed, i + 101) && kept;
	for (int i = 0; i < NAMESAKES; i++)
		kept = file_agrees(g_namesakes[i], i + 101, g_namesakes[i].listed) && kept;
	TEST_CHECK("CreateFileA", "a change of each of them is kept, and touches no other", kept);
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "and each has its name from then on", namesakes_listed(g_namesakes, NAMESAKES));
	XDeleteSaveGame("u:\\", g_namesakes[2].listed);
	TEST_CHECK("XDeleteSaveGame", "a delete of the second leaves the first", list() == NAMESAKES - 1 &&
		file_agrees(g_namesakes[0], 101, g_namesakes[0].listed) && !is_there("u:\\00000003"));
	for (int i = 0; i < NAMESAKES; i++)
		XDeleteSaveGame("u:\\", g_namesakes[i].listed);
	XDeleteSaveGame("u:\\", too_long.copied);
	TEST_CHECK("XFindFirstSaveGame", "a copy in a folder whose name is too long for the game stays as it is",
		file_agrees(too_long, 99, too_long.copied));
	DeleteFileA(own_file(too_long));
	DeleteFileA(file_in(too_long, "savename.port"));
	RemoveDirectoryA(too_long.folder);
}

/* ---- a copy that comes while the game runs ---- */

/* the copy, in a folder before the save that the game has, and that save */
static const s_namesake g_late_and_own[2] = {
	{"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001 2"},
	{"u:\\00000002", L"Profile: Halo0001", L"Profile: Halo0001"}};
static const s_namesake &g_late = g_late_and_own[0], &g_own = g_late_and_own[1];

/* Whether both saves are as they came: the profile's file of each has its content and the name inside, the player's own with
   this number, the file with the name beside it is still there, and nothing of an unfinished change lies with the copy.
   Looks without a search, which could change them. */
static bool both_as_copied(const s_namesake &own, const s_namesake &late, DWORD number)
{
	return file_agrees(own, number, own.copied) && file_agrees(late, 2, late.copied) && is_tidy(late) &&
		is_there(file_in(own, "savename.port")) && is_there(file_in(late, "savename.port"));
}

/* Whether the game's list has just these two display names in the expected order of their folders. */
static bool both_listed(const s_namesake &own, const s_namesake &late)
{
	const bool own_first = strcmp(own.folder, late.folder) < 0;
	const s_namesake listed[2] = {own_first ? own : late, own_first ? late : own};
	return namesakes_listed(listed, 2);
}

/* whether the copy alone has another name, in both places and in the list, and the player's own has this number */
static bool copy_numbered(const s_namesake &own, const s_namesake &late, DWORD number)
{
	return both_listed(own, late) && file_agrees(own, number, own.listed) && file_agrees(late, 2, late.listed) && is_tidy(late);
}

/* Whether the game gets this save's folder when it opens the name that the save was copied with. Another save may have the
   same name. */
static bool is_meant(const s_namesake &save)
{
	char path[256];
	return XCreateSaveGame("u:\\", save.copied, OPEN_EXISTING, 0, path, sizeof(path)) == ERROR_SUCCESS &&
		strstr(path, save.folder) == path && path[test_length(save.folder)] == '\\';
}

/* Simulates another program holding this file by refusing opens of it. */
static void hold_file(const s_namesake &save, const char *name)
{
	static char held[64];
	sprintf(held, "/%s/%s", save.folder + test_length("u:\\"), name);
	g_held_suffix = held;
}

/* Put the player's own save where the start finds it, and the copy beside it once the game has listed its saves. */
static void add_late_copy(const s_namesake &own, const s_namesake &late)
{
	copied_save(own, 1);
	port_saves_start();
	list();
	copied_save(late, 2);
}

/* Checks that a copy which comes once the game has its list takes nothing from the save that the game has: the name goes on
   standing for that one, and the copy gets a number as soon as its files can be changed, and keeps it at the next start. The
   game opens a save by name in XCreateSaveGame. It writes a setting through the location stored for the file index. */
static void a_copy_that_comes_late(const s_namesake &own, const s_namesake &late)
{
	add_late_copy(own, late);
	TEST_CHECK("XCreateSaveGame", "until the next search the name stands for the save that the game has", is_meant(own));
	XDeleteSaveGame("u:\\", own.listed);
	TEST_CHECK("XDeleteSaveGame", "a delete that may mean either of two saves takes none", both_as_copied(own, late, 1));
	hold_file(late, "savename.port");
	XDeleteSaveGame("u:\\", own.listed);
	unwatch();
	TEST_CHECK("XDeleteSaveGame", "nor where the name of the other cannot be read", both_as_copied(own, late, 1));
	hold_file(late, "profile");
	bool good = list() == 1 && is_meant(own);
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a copy that comes while the game runs is not in the list while its file is held", good &&
		both_as_copied(own, late, 1));
	g_hold_names = true;
	good = list() == 1 && is_meant(own);
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "nor while its name is, and the name stands for the save that the game has", good &&
		both_as_copied(own, late, 1));
	TEST_CHECK("XFindFirstSaveGame", "the next search gives the number to the copy that came while the game ran, whichever folder is first",
		copy_numbered(own, late, 1));
	good = changed_by_the_game(own, own.listed, 101);
	TEST_CHECK("CreateFileA", "a change of the save that the game has is kept, and touches no other", good && copy_numbered(own, late, 101));
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "and at the next start each still has its name", copy_numbered(own, late, 101));
	XDeleteSaveGame("u:\\", late.listed);
	TEST_CHECK("XDeleteSaveGame", "and then a delete takes the one it means", list() == 1 && file_agrees(own, 101, own.listed));
	empty_u();
}

/* The number that the copy would get may be the name of a third save, which cannot be read. */
static void a_late_copy_beside_a_held_name()
{
	const s_namesake third = {"u:\\00000003", g_late.listed, g_late.listed};
	copied_save(third, 3);
	add_late_copy(g_own, g_late);
	hold_file(third, "savename.port");
	const bool good = list() == 1 && both_as_copied(g_own, g_late, 1);
	unwatch();
	const s_namesake apart[3] = {{g_late.folder, g_late.copied, L"Profile: Halo0001 3"}, g_own, third};
	TEST_CHECK("XFindFirstSaveGame", "a copy that comes late gets no number while another save's name cannot be read, and then a free one",
		good && namesakes_listed(apart, 3) && file_agrees(g_late, 2, apart[0].listed) && file_agrees(g_own, 1, g_own.listed));
	empty_u();
}

/* A copy that no search could name while the game ran is a second save for the next start. */
static void a_late_copy_at_the_next_start()
{
	add_late_copy(g_first, g_second);
	g_hold_names = true;
	list();
	unwatch();
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "the next start tells them apart", told_apart(2));
	empty_u();
}

/* A save that could not be read at the start is no newcomer, whenever it turns up. */
static void a_save_that_was_out_of_reach()
{
	make_matching_saves();
	g_held_suffix = "/00000001/savename.port";
	port_saves_start();
	list();
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a save whose name was held at the start gets no number when it is listed again", still_alike(2));
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "and at the next start the copy gets it", told_apart(2));
	empty_u();
}

static void a_copy_before_a_new_save()
{
	const wchar_t *const deleted = L"Profile: Other";
	char path[256];
	port_saves_start();
	XCreateSaveGame("u:\\", deleted, CREATE_NEW, 0, path, sizeof(path)); /* (it takes the first folder) */
	XCreateSaveGame("u:\\", g_own.listed, CREATE_NEW, 0, path, sizeof(path));
	copied_save(g_own, 1);
	XDeleteSaveGame("u:\\", deleted);
	copied_save(g_late, 2);
	TEST_CHECK("XFindFirstSaveGame", "a save that the game has just made keeps its name, and a copy in a deleted save's folder does not",
		test_same(path, "u:\\00000002\\") && namesakes_listed(g_late_and_own, 2));
	empty_u();
}

/* Checks that a save which the game has just made stays in its list beside a whole copy with the same name. The game has a
   save from the moment it makes it, and writes its file a moment later. */
static void a_copy_beside_a_save_being_made()
{
	char path[256];
	port_saves_start();
	XCreateSaveGame("u:\\", g_first.listed, CREATE_NEW, 0, path, sizeof(path));
	copied_save(g_second, 2);
	TEST_CHECK("XFindFirstSaveGame", "a save that the game is making stays in its list beside a copy that is whole",
		namesakes_listed(g_copied_twice, 2));
	empty_u();
}

/* ---- a name that cannot change now ---- */

/* A second save that cannot get its new name keeps the old one in both places, and gets it at a later start. */
static void names_that_cannot_change()
{
	make_matching_saves();
	g_refuse_name = -1;
	g_break_in_place = true;
	port_saves_start();
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a save whose files can neither be replaced nor written over stays whole", still_alike(2));
	g_hold_names = true;
	port_saves_start();
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a save whose name another program holds keeps that name in its file too", still_alike(2));
	g_held_suffix = "/profile";
	port_saves_start();
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a save whose file another program holds keeps the name beside it too", still_alike(2));
#ifdef __ELF__
	char host[1100];
	port_host_path(g_second.folder, host, sizeof(host));
	chmod(host, 0300);
	port_saves_start();
	chmod(host, 0700);
	TEST_CHECK("XFindFirstSaveGame", "a save whose folder cannot be listed keeps the name beside its file", still_alike(2));
#endif
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "and gets the new one in both places later", told_apart(2));
	empty_u();
}

/* The number that the second save would get may be the name of a third, which cannot be read. */
static void a_name_that_may_be_taken()
{
	const s_namesake third = {"u:\\00000003", g_second.listed, g_second.listed};
	make_matching_saves();
	copied_save(third, 3);
	g_held_suffix = "/00000003/savename.port";
	port_saves_start();
	unwatch();
	const s_namesake as_they_were[3] = {g_first, g_both_alike[1], third};
	TEST_CHECK("XFindFirstSaveGame", "a second save gets no number while a third save's name cannot be read",
		namesakes_listed(as_they_were, 3) && file_agrees(g_second, 2, g_second.copied));
	port_saves_start();
	const s_namesake apart[3] = {g_first, {g_second.folder, g_second.copied, L"Profile: Halo0001 3"}, third};
	TEST_CHECK("XFindFirstSaveGame", "and then one that is free", namesakes_listed(apart, 3) && file_agrees(third, 3, third.listed) &&
		file_agrees(g_second, 2, apart[1].listed));
	empty_u();
}

/* Check a save whose new name is inside its file but not in savename.port. The start changes the file first. Another program
   then blocks the rename to savename.port, and also the rename that would put the old file back. */
static void names_changed_halfway()
{
	make_matching_saves();
	g_let_renames = 1;
	port_saves_start();
	unwatch();
	bool good = file_agrees(g_second, 2, g_second.listed) && namesakes_listed(g_both_alike, 2);
	/* The game creates a save under the name inside the file. It asks to delete
	   the old name. Both original saves have that name, so both must stay. */
	good = good && changed_by_the_game(g_second, g_second.copied, 3);
	TEST_CHECK("XDeleteSaveGame", "a name that changed in the file alone: the next change is kept, and costs no save", good &&
		list() == 3 && file_agrees(g_first, 1, g_first.listed) && file_agrees(g_second, 2, g_second.listed));
	port_saves_start();
	const s_namesake three[3] = {g_first, {g_second.folder, g_second.copied, L"Profile: Halo0001 3"},
		{"u:\\00000002", g_second.listed, g_second.listed}};
	good = namesakes_listed(three, 3);
	for (int i = 0; i < 3; i++)
		good = file_agrees(three[i], i + 1, three[i].listed) && good;
	TEST_CHECK("XFindFirstSaveGame", "and at the next start each has a name of its own", good);
	XDeleteSaveGame("u:\\", g_second.listed);
	empty_u();
}

/* ---- what else lies in the folder ---- */

/* a new file that an ended program left without its last name: the save's own under NAME, with NUMBER */
static void waiting_file(const char *name, DWORD number)
{
	signed_file(g_second, name, number);
}

/* The name must go into the file that counts, and that may still be a new one beside the old. */
static void newer_files_that_wait()
{
	char side[sizeof("profile") + sizeof(g_other_suffix)] = "profile";
	test_copy(side + test_length(side), g_other_suffix);
	make_matching_saves();
	waiting_file("profile.port-whole", 3);
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "a copy whose newer file still waits gets the name in that one", told_apart(3));

	copied_save(g_second, 2);
	waiting_file(side, 3);
	g_scanned_until = seconds_now() + SCANNER_HOLD_SECONDS;
	port_saves_start();
	const bool kept = is_there(file_in(g_second, side)) && still_alike(2);
	g_scanned_until = 0;
	TEST_CHECK("XFindFirstSaveGame", "while a scanner holds that one, both saves stay as they are", kept);
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "and then the name goes into it", told_apart(3) && !is_there(file_in(g_second, side)));

	copied_save(g_second, 2);
	make_file_in(g_second, "profile", "words", 5);
	waiting_file(side, 3);
	g_scanned_until = seconds_now() + SCANNER_HOLD_SECONDS;
	port_saves_start();
	const bool stayed = is_there(file_in(g_second, side)) && namesakes_listed(g_both_alike, 2);
	g_scanned_until = 0;
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "the same beside a damaged file", stayed && told_apart(3));

	char host[1100];
	waiting_file(side, 2);
	port_host_path(file_in(g_second, side), host, sizeof(host));
	host_age(host, OLD_SAVE_TIME);
	g_held_suffix = "/profile";
	list();
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "an older file does not replace one that cannot be read", told_apart(3));
	empty_u();
}

/* Files of other names: a damaged one, one in capitals and a player's own copies. */
static void files_of_other_names()
{
	make_matching_saves();
	make_file_in(g_second, "profile", "words", 5);
	port_saves_start();
	HANDLE file = test_open(own_file(g_second), GENERIC_READ, OPEN_EXISTING, 0);
	TEST_CHECK("XFindFirstSaveGame", "a damaged save gets the name beside its file, which stays as it is",
		namesakes_listed(g_copied_twice, 2) && GetFileSize(file, NULL) == 5);
	CloseHandle(file);

	copied_save(g_second, 2);
	DeleteFileA(own_file(g_second));
	own_bytes(g_second, 2, g_second.copied);
	make_file_in(g_second, "PROFILE", g_data, PROFILE + MARK);
	make_file_in(g_second, "AUXILARY.BIN", g_data, PROFILE + MARK);
	port_saves_start();
	Sleep(1100); /* (the names of a folder are remembered for a second: paths.c) */
	const bool campaign = read_back(file_in(g_second, "auxilary.bin"), PROFILE) == 2;
	TEST_CHECK("XFindFirstSaveGame", "a save with names in capitals gets the name in its profile, and its campaign stays", campaign &&
		same_words(name_in(g_second, g_back), seen_part(g_second.copied)) && told_apart(2));
	empty_u();

	static const char *const others[] = {"a profile", "profile - Copy", "profile.bak", "zz"};
	copied_save(g_first, 1);
	CreateDirectoryA(g_second.folder, NULL);
	own_bytes(g_second, 5, g_second.copied);
	for (int i = 0; i < 4; i++)
		make_file_in(g_second, others[i], g_data, PROFILE + MARK);
	copied_save(g_second, 2);
	port_saves_start();
	bool good = told_apart(2);
	own_bytes(g_second, 5, g_second.copied);
	for (int i = 0; i < 4; i++)
		good = read_back(file_in(g_second, others[i]), PROFILE) == 5 && memcmp(g_back, g_data, PROFILE + MARK) == 0 && good;
	TEST_CHECK("XFindFirstSaveGame", "a player's own copies of the file beside it stay as they are", good);
	empty_u();
}

/* Two saves whose names fill the game's record to its last letter, as only a damaged or a made-up one can: the number of
   the second has to fit in as well. The ": " stands so near the end that only three letters follow it. Further forward, the
   game's limit of 16 letters would cut the name before the end of the record does. */
static void saves_with_the_longest_name()
{
	XGAME_FIND_DATA data;
	const int room = sizeof(data.szSaveGameName) / sizeof(data.szSaveGameName[0]);
	wchar_t name[room];
	for (int i = 0; i < room - 1; i++)
		name[i] = i == room - 6 ? L':' : i == room - 5 ? L' ' : L'n';
	name[room - 1] = 0;
	const s_namesake first = {"u:\\00000001", name, name}, second = {"u:\\00000002", name, name};
	copied_save(first, 1);
	copied_save(second, 2);
	port_saves_start();
	HANDLE find = XFindFirstSaveGame("u:\\", &data);
	bool good = find != INVALID_HANDLE_VALUE && XFindNextSaveGame(find, &data) && data.szSaveGameName[room - 3] == ' ' &&
		data.szSaveGameName[room - 2] == '2' && data.szSaveGameName[room - 1] == 0 &&
		file_agrees(second, 2, data.szSaveGameName);
	XFindClose(find);
	TEST_CHECK("XFindFirstSaveGame", "shorten the longest name to fit the number", good);
	XDeleteSaveGame("u:\\", data.szSaveGameName);
	XDeleteSaveGame("u:\\", name);
}

/* ---- two names that differ ---- */

/* Make the second save with its new name in savename.port alone. Its own file still has the old name inside, as after a change
   that was cut off or when an old file came back. NUMBER marks the content of the file, as in fill(). */
static void numbered_beside_alone(DWORD number)
{
	copied_save(g_second, number);
	make_file_in(g_second, "savename.port", g_second.listed, words_length(g_second.listed) * sizeof(wchar_t));
}

static void names_that_differ()
{
	copied_save(g_first, 1);
	numbered_beside_alone(2);
	g_held_suffix = "/profile";
	port_saves_start();
	unwatch();
	/* The game cannot create a save under the name inside the file.
	   It asks to delete that name. The runtime must keep both saves. */
	bool good = !changed_by_the_game(g_second, g_second.listed, 3);
	TEST_CHECK("XDeleteSaveGame", "a new save that could not be made costs no other of its name", good && list() == 2 &&
		file_agrees(g_first, 1, g_first.listed) && file_agrees(g_second, 2, g_second.copied));
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "a save whose two names differ has the one beside its file at the next start", told_apart(2));
	good = changed_by_the_game(g_second, g_second.listed, 3) && told_apart(3);
	TEST_CHECK("CreateFileA", "and then a change of it is kept", good);

	/* A new save whose name is taken: the game asks for the disk's room, to say why it has none, and deletes nothing
	   (saved_game_file_allocate_disk_slot). A delete that comes later is the player's, who means the save that is there. */
	char folder[256];
	ULARGE_INTEGER room;
	good = XCreateSaveGame("u:\\", g_first.listed, CREATE_NEW, 0, folder, sizeof(folder)) != ERROR_SUCCESS &&
		GetDiskFreeSpaceExA("u:\\", &room, NULL, NULL);
	XDeleteSaveGame("u:\\", g_first.listed);
	TEST_CHECK("XDeleteSaveGame", "a save whose name was asked for can still be deleted", good && list() == 1 && !is_there(g_first.folder));
	empty_u();
}

/* The only save is in a copied folder, and its name cannot be read: it could be any. */
static void a_copy_with_a_held_name()
{
	char folder[256];
	copied_save(g_second, 2);
	hold_file(g_second, "savename.port");
	const bool refused = XCreateSaveGame("u:\\", g_second.copied, CREATE_NEW, 0, folder, sizeof(folder)) != ERROR_SUCCESS &&
		XCreateSaveGame("u:\\", g_second.copied, OPEN_ALWAYS, 0, folder, sizeof(folder)) != ERROR_SUCCESS;
	/* The runtime protects an older save from cleanup after a failed CREATE_NEW.
	   OPEN_ALWAYS already cleared that safeguard. List the saves as the game
	   does before a separate delete, while the name is still unreadable. */
	list();
	XDeleteSaveGame("u:\\", g_second.copied);
	unwatch();
	TEST_CHECK("XCreateSaveGame", "makes no second save of a name while a copied folder's name cannot be read", refused &&
		list() == 1 && file_agrees(g_second, 2, g_second.copied));
	empty_u();
}

/* The search must return the new path on the very call that moves the
   copy. Keep a folder without a save in the way of the next number. */
static void a_windows_copy_gets_a_number()
{
	const s_namesake copy = {"u:\\00000001 - Copy", g_first.copied, g_second.listed};
	const s_namesake numbered = {"u:\\00000003", copy.copied, copy.listed};
	copied_save(g_first, 1);
	port_saves_start();
	CreateDirectoryA("u:\\00000002", NULL);
	copied_save(copy, 2);
	XGAME_FIND_DATA data;
	HANDLE find = XFindFirstSaveGame("u:\\", &data);
	bool good = find != INVALID_HANDLE_VALUE && same_words(data.szSaveGameName, g_first.listed) &&
		XFindNextSaveGame(find, &data) && same_words(data.szSaveGameName, copy.listed) &&
		test_same(data.wfd.cFileName, "00000003") && test_same(data.szSaveGameDirectory, "u:\\00000003\\") &&
		!XFindNextSaveGame(find, &data);
	if (find != INVALID_HANDLE_VALUE)
		XFindClose(find);
	TEST_CHECK("XFindFirstSaveGame", "a Windows copy takes the first free folder number", good &&
		is_there("u:\\00000002") && !is_there(copy.folder) && file_agrees(numbered, 2, numbered.listed));
	port_saves_start();
	TEST_CHECK("CreateFileA", "a change to the numbered copy leaves the original intact",
		changed_by_the_game(numbered, numbered.listed, 3) && file_agrees(g_first, 1, g_first.listed));
	empty_u();
}

/* Two copies of one profile can arrive together from different PCs.
   The third name must take account of the second one just assigned. */
static void two_windows_copies()
{
	const s_namesake copies[] = {
		{"u:\\00000001 - Copy", g_first.copied, g_second.listed},
		{"u:\\00000002 - Copy", g_first.copied, L"Profile: Halo0001 3"}};
	const s_namesake listed[] = {g_first,
		{"u:\\00000002", g_first.copied, copies[0].listed},
		{"u:\\00000003", g_first.copied, copies[1].listed}};
	copied_save(g_first, 1);
	copied_save(copies[0], 2);
	copied_save(copies[1], 3);
	watch();
	port_saves_start();
	bool good = namesakes_listed(listed, 3) && !is_there(copies[0].folder) && !is_there(copies[1].folder);
	port_saves_start();
	good = good && namesakes_listed(listed, 3) && g_moves == 2;
	unwatch();
	for (int i = 0; i < 3; i++)
		good = good && file_agrees(listed[i], i + 1, listed[i].listed);
	TEST_CHECK("XFindFirstSaveGame", "two Windows copies each get one folder and keep their own profile", good);
	empty_u();
}

/* Once the game has seen a path it can write there until the next
   start, even if the disk now has room or the folder is free again. */
static void windows_copy_cannot_move(int error)
{
	const s_namesake copy = {"u:\\00000001 - Copy", g_first.copied, g_second.listed};
	const s_namesake held[] = {g_first, copy};
	const s_namesake moved[] = {g_first, {"u:\\00000002", copy.copied, copy.listed}};
	copied_save(g_first, 1);
	port_saves_start();
	copied_save(copy, 2);
	watch();
	g_move_error = error;
	const bool stayed = namesakes_listed(held, 2) && g_moves == 1;
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", error == HOST_NO_ROOM ? "a full disk leaves the copy at its old path" :
		"a refused folder move leaves the copy at its old path",
		stayed && namesakes_listed(held, 2) && !is_there(moved[1].folder) &&
		file_agrees(copy, 2, copy.listed) && file_agrees(g_first, 1, g_first.listed));
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "the next start can move the copy without listing it twice",
		namesakes_listed(moved, 2) && !is_there(copy.folder) && file_agrees(moved[1], 2, copy.listed) &&
		file_agrees(g_first, 1, g_first.listed));
	empty_u();
}

/* Two numbered folders arrive with the same profile name. */
static const s_namesake g_two_players[2] = {
	{"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001"},
	{"u:\\00000002", L"Profile: Halo0001", L"Profile: Halo0001 2"}};

/* Open by the name the player sees. Both files must still belong to that player. */
static bool player_files(int player, DWORD setting, DWORD campaign)
{
	const s_namesake &save = g_two_players[player];
	return open_save(OPEN_EXISTING, save.listed) && test_same(g_profile, own_file(save)) &&
		file_agrees(save, setting, save.listed) && campaign_is(campaign);
}

/* Two players bring profiles with the same name and different campaigns.
   Try deleting either one first, including the one that kept the old name. */
static void separate_campaigns(int remove)
{
	for (int i = 0; i < 2; i++)
	{
		copied_save(g_two_players[i], i + 1);
		test_copy(g_campaign, file_in(g_two_players[i], "auxilary.bin"));
		TEST_CHECK("CreateFileA", "each copy starts with a campaign", save_campaign(10 + i));
	}
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "the two names still open the right profiles and campaigns",
		namesakes_listed(g_two_players, 2) && player_files(0, 1, 10) && player_files(1, 2, 11));
	for (int i = 0; i < 2; i++)
	{
		const s_namesake &save = g_two_players[i];
		TEST_CHECK("CreateFileA", "each player can change a setting and save a campaign",
			changed_by_the_game(save, save.listed, 20 + i) && open_save(OPEN_EXISTING, save.listed) && save_campaign(30 + i));
	}
	port_saves_start();
	TEST_CHECK("XCreateSaveGame", "each player's changes survive a restart",
		player_files(0, 20, 30) && player_files(1, 21, 31));
	const int keep = 1 - remove;
	XDeleteSaveGame("u:\\", g_two_players[remove].listed);
	port_saves_start();
	TEST_CHECK("XDeleteSaveGame", remove ? "deleting the renamed profile leaves the original and its campaign" :
		"deleting the original leaves the renamed profile and its campaign",
		!is_there(g_two_players[remove].folder) && namesakes_listed(&g_two_players[keep], 1) &&
		player_files(keep, 20 + keep, 30 + keep));
	empty_u();
}

static void names()
{
	separate_campaigns(0);
	separate_campaigns(1);
	a_windows_copy_gets_a_number();
	two_windows_copies();
	windows_copy_cannot_move(HOST_NO_ROOM);
	windows_copy_cannot_move(HOST_REFUSED);
	saves_of_two_players();
	a_copy_that_comes_late(g_first, g_second);
	a_copy_that_comes_late(g_own, g_late);
	a_late_copy_beside_a_held_name();
	a_late_copy_at_the_next_start();
	a_copy_before_a_new_save();
	a_copy_beside_a_save_being_made();
	a_save_that_was_out_of_reach();
	names_that_cannot_change();
	a_name_that_may_be_taken();
	names_changed_halfway();
	newer_files_that_wait();
	files_of_other_names();
	saves_with_the_longest_name();
	names_that_differ();
	a_copy_with_a_held_name();
}

/* ---- the mode names ended: the start that gives a new name, ended at a call ---- */

/* whether both are there with these names in both places */
static bool both_named(const wchar_t *second)
{
	const s_namesake saves[2] = {g_two_players[0], {g_two_players[1].folder, g_two_players[1].copied, second}};
	return namesakes_listed(saves, 2) && file_agrees(saves[0], 1, saves[0].listed) && file_agrees(saves[1], 2, second);
}

/* Check that startup recovers both saves from the previous run with distinct
   names that agree with the names inside their files. Make the two saves
   again with the same name and run startup again.
   At last_call, end the program or cut the power as host specifies.
   With host "filled", fill the disk instead and let startup finish.
   Both saves may still share a name if each file agrees with the list. */
static int names_ended(const char *host, int last_call)
{
	const bool filled = host && test_same(host, "filled");
	told_open();
	if (g_told[0])
	{
		port_saves_start();
		printf("NAMES %s\n", both_named(g_two_players[1].listed) ? "apart" : "WRONG");
	}
	for (int i = 0; i < 2; i++)
		copied_save(g_two_players[i], i + 1);
	tell(0, 1);
	fflush(NULL);
	watch();
	g_power = host && strstr(host, "power") != NULL;
	g_power_names = host && test_same(host, "power names");
	if (filled)
		g_fill_at = last_call;
	else
		g_last_call = last_call;
	port_saves_start();
	unwatch();
	if (filled)
	{
		/* saves_test.py reads "apart" as success here even when the disk
		   filled before the rename. The next start must distinguish the saves. */
		const bool names_agree = both_named(g_two_players[1].listed) || both_named(g_two_players[1].copied);
		printf("NAMES %s\n", names_agree ? "apart" : "WRONG");
	}
	printf("CALLS %d\ndone ok\n", g_calls);
	if (g_power)
		power_goes();
	return 0;
}
