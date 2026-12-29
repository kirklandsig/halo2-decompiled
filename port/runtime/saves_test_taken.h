/* port/runtime/saves_test_taken.h takes a save's files away while the game
   uses it, as a delete on another PC does in a folder kept the same on two
   PCs (save_known.c).
   Start with taken(). The game tries to write a campaign as it leaves a
   level or to change a setting. If another PC removes a save the game
   knows, the write must restore it. a_save_goes() checks its name,
   profile and new contents again at the next start.
   Other tests check when the game must leave a missing save or name
   alone. These cover deliberate deletion, a save the game has never
   listed and a different folder in place of the original disk. */

/* what goes from the save's folder */
enum e_gone { GONE_ALL, GONE_NAME, GONE_PROFILE, GONE_ALL_BUT_THE_FOLDER, GONE_KINDS };
static const char *const g_gone[GONE_KINDS] = {"the folder", "the name", "the profile", "every file"};

static void take_away(const s_namesake &save, int gone)
{
	if (gone != GONE_PROFILE)
		DeleteFileA(file_in(save, "savename.port"));
	if (gone != GONE_NAME)
		DeleteFileA(own_file(save));
	if (gone == GONE_ALL || gone == GONE_ALL_BUT_THE_FOLDER)
		DeleteFileA(file_in(save, "auxilary.bin"));
	if (gone == GONE_ALL)
		RemoveDirectoryA(save.folder);
}

/* Renames a file or a folder of the game's by the host's own call. */
static bool renamed(const char *from, const char *to)
{
	char host_from[1100], host_to[1100];
	return port_host_path(from, host_from, sizeof(host_from)) == 0 && port_host_path(to, host_to, sizeof(host_to)) == 0 &&
		HOST_RENAME(__real_)(host_from, host_to) == 0;
}

static bool campaign_written(const s_namesake &save, DWORD number)
{
	test_copy(g_campaign, file_in(save, "auxilary.bin"));
	return save_campaign(number);
}

/* Writes a profile over the one that is there, without a look at it first: the game has it in its memory. */
static bool setting_written(const s_namesake &save, DWORD number)
{
	const HANDLE file = test_open(own_file(save), GENERIC_WRITE, OPEN_EXISTING, 0);
	own_bytes(save, number, save.listed);
	const bool good = file != INVALID_HANDLE_VALUE && put(file, 0, g_data, own_file_size(save) + MARK);
	CloseHandle(file);
	return good;
}

/* The player has a save and a second one lies beside it. The first goes, and the game writes to it. */
static void a_save_goes(int gone, bool campaign)
{
	char what[160];
	make_matching_saves();
	port_saves_start();
	list();
	bool good = changed_by_the_game(g_first, g_first.listed, 11);       /* (what the game wrote last comes back) */
	take_away(g_first, gone);
	good = good && (campaign ? campaign_written(g_first, 12) : setting_written(g_first, 12));
	good = good && namesakes_listed(g_copied_twice, 2);
	port_saves_start();
	good = good && namesakes_listed(g_copied_twice, 2) && file_agrees(g_first, campaign ? 11 : 12, g_first.listed) &&
		file_agrees(g_second, 2, g_second.listed) && (!campaign || campaign_is(12));
	sprintf(what, "%s of a save goes, and the game writes %s: the save is there again", g_gone[gone],
		campaign ? "the campaign" : "a setting");
	TEST_CHECK("CreateFileA", what, good);
	empty_u();
}

/* Copy the first save and let the game remember it during its startup search. */
static void make_first_save_known()
{
	copied_save(g_first, 1);
	port_saves_start();
	list();
}

/* The files of the save go while the campaign is written: its name and its profile, or all with the folder.
   On Windows the folder may stay if the file system cannot remove the open file's name at once. */
static void a_save_that_goes_during_a_write(bool all)
{
	static t_names files;
	char host[1100];
	BYTE mark[MARK];
	const DWORD size = HEADER + g_body;
	make_first_save_known();
	fill(12, size);
	sign(g_data, size, mark);
	test_copy(g_campaign, file_in(g_first, "auxilary.bin"));
	const HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_ALWAYS, 0);
	bool good = file != INVALID_HANDLE_VALUE && put(file, 0, g_data, size);
	for (int at = names_of(file_in(g_first, "*"), files) - 1; at >= 0; at--)
		if (all || !strstr(files[at], "auxilary.bin"))
		{
			port_host_path(file_in(g_first, files[at]), host, sizeof(host));
			HOST_UNLINK(__real_)(host);
		}
	port_host_path(g_first.folder, host, sizeof(host));
	HOST_REMOVE_FOLDER(__real_)(host);
	good = good && !is_there(own_file(g_first)) && put(file, size, mark, MARK);
	CloseHandle(file);
	good = good && list() == 1 && campaign_is(12) && file_agrees(g_first, 1, g_first.listed);
	TEST_CHECK("CloseHandle", all ? "a save whose folder goes while its campaign is written is there again" :
		"a save whose name and profile go while its campaign is written is there again", good);
	empty_u();
}

/* The other PC writes the save and then deletes it. What comes back is as new as the last search saw it. */
static void a_save_that_changes_and_goes()
{
	/* Wait past a clock tick. The search skips the profile if the folder's modification time is unchanged. */
	enum { FOLDER_TIME_WAIT_MS = 250 };
	make_first_save_known();
	Sleep(FOLDER_TIME_WAIT_MS);
	take_away(g_first, GONE_ALL);
	copied_save(g_first, 21);
	list();
	take_away(g_first, GONE_ALL);
	const bool good = campaign_written(g_first, 12) && file_agrees(g_first, 21, g_first.listed) && list() == 1;
	TEST_CHECK("CreateFileA", "a save that another PC changed before it went comes back with that change", good);
	empty_u();
}

/* Only the name goes, and the profile there is newer than the one the game had: it is not written over. */
static void a_name_goes_beside_a_newer_profile()
{
	make_first_save_known();
	copied_save(g_first, 31);
	take_away(g_first, GONE_NAME);
	const bool good = campaign_written(g_first, 12) && file_agrees(g_first, 31, g_first.listed) && list() == 1;
	TEST_CHECK("CreateFileA", "a save that comes back keeps the newer profile that is still there", good);
	empty_u();
}

/* A new save may not come into the folder of one that went: the game would write the first player's into it. */
static void a_new_save_after_one_that_went()
{
	char path[256];
	make_first_save_known();
	take_away(g_first, GONE_ALL);
	bool good = XCreateSaveGame("u:\\", L"Profile: New", CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS &&
		test_same(path, "u:\\00000002\\");
	good = good && setting_written(g_first, 12) && file_agrees(g_first, 12, g_first.listed) && list() == 2;
	TEST_CHECK("XCreateSaveGame", "a new save does not take the folder of one that went while the game used it", good);
	empty_u();
}

/* What the player deletes stays deleted, whatever is written there later. */
static void a_save_that_the_player_deletes()
{
	make_first_save_known();
	XDeleteSaveGame("u:\\", g_first.listed);
	const bool good = !setting_written(g_first, 12) && !campaign_written(g_first, 12) && !is_there(g_first.folder) && list() == 0;
	TEST_CHECK("XDeleteSaveGame", "a save that the player deletes does not come back", good);
	empty_u();
}

/* Check that the game can change a setting in a save it has never listed
   without restoring the missing name. */
static void a_save_that_the_game_does_not_have()
{
	make_first_save_known();
	copied_save(g_second, 2);
	take_away(g_second, GONE_NAME);
	const bool good = setting_written(g_second, 12) && !is_there(file_in(g_second, "savename.port")) && list() == 1;
	TEST_CHECK("CreateFileA", "a save that the game does not have gets no name", good);
	empty_u();
}

/* Another copy of the game has begun to delete the save and put its name away. */
static void a_save_that_is_being_deleted()
{
	make_first_save_known();
	const bool good = renamed(file_in(g_first, "savename.port"), file_in(g_first, "savename.old-00000000")) &&
		setting_written(g_first, 12) && !is_there(file_in(g_first, "savename.port"));
	TEST_CHECK("CreateFileA", "a save that another copy of the game is deleting gets no new name", good);
	DeleteFileA(file_in(g_first, "savename.old-00000000"));
	empty_u();
}

/* The disk of the saves is away, and the folder on which it was mounted is there without it. The saves lie in a folder of that
   disk, or the disk has nothing but them. */
static void another_folder_of_saves(bool whole_disk)
{
	char host[1100], away[1200];
	port_host_path("u:\\", host, sizeof(host));
	g_whole_disk = whole_disk ? host : NULL;
	make_first_save_known();
	test_copy(away, beside(host, "-away"));
	bool good = HOST_RENAME(__real_)(host, away) == 0 && HOST_MAKE_FOLDER(__real_)(host, 0777) == 0;
	good = good && !setting_written(g_first, 12) && !campaign_written(g_first, 12) && !is_there(g_first.folder);
	HOST_REMOVE_FOLDER(__real_)(host);
	good = HOST_RENAME(__real_)(away, host) == 0 && good && setting_written(g_first, 13) &&
		file_agrees(g_first, 13, g_first.listed);
	g_whole_disk = NULL;
	TEST_CHECK("CreateFileA", whole_disk ? "a save does not come back where the disk was that has only the saves" :
		"a save does not come back into another folder than that of the saves", good);
	empty_u();
}

static void taken()
{
	g_body = SMALL_BODY;
	for (int gone = 0; gone < GONE_KINDS; gone++)
	{
		a_save_goes(gone, true);
		a_save_goes(gone, false);
	}
	a_save_that_goes_during_a_write(false);
	a_save_that_goes_during_a_write(true);
	a_save_that_changes_and_goes();
	a_name_goes_beside_a_newer_profile();
	a_new_save_after_one_that_went();
	a_save_that_the_player_deletes();
	a_save_that_the_game_does_not_have();
	a_save_that_is_being_deleted();
	another_folder_of_saves(false);
	another_folder_of_saves(true);
	g_body = BODY;
}
