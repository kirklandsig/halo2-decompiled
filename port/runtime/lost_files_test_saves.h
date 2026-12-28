/* port/runtime/lost_files_test_saves.h: the player's saves on a stick that
   goes away between two of the game's calls, for lost_files_test.cpp.

   Start with played_through. A play is what the game does for one wish of the
   player's, call by call: a new profile, another name for it, a look at the
   list, a delete. It is played once with the stick in its place, and then
   again and again, each time with the stick pulled out before the next step.
   It has to end as the first time: the game does each of these once, and
   shows what comes out as the truth. */

enum { PROFILE_BYTES = PIECE, SIGNATURE = 20, SAVES_MOST = 4 };
static int g_steps, g_pull_before; /* the steps of this play so far, and the one before which the stick goes; 0: none */
static HANDLE g_plugging;

/* Counts the next step of a play, and pulls the stick out for a moment if it has to go before this one. Stands before each
   step: a call of the game's, or a few that belong together, such as a seek and the read after it. */
static void next_step()
{
	if (++g_steps == g_pull_before)
		g_plugging = pull_out_for_a_moment();
}

/* ---- what the game does ---- */

/* a save's folder on the console, with a file's name behind it */
static const char *file_of(const char *folder, const char *name)
{
	static char path[300];
	test_copy(path, folder);
	test_copy(path + test_length(path), name);
	return path;
}

static bool folder_is_made(const wchar_t *name, char folder[256])
{
	next_step();
	return XCreateSaveGame("u:\\", name, CREATE_NEW, 0, folder, 256) == ERROR_SUCCESS;
}

/* an empty file, and the file open for writing (file_ref_create_on_disk, then file_ref_open) */
static HANDLE new_file(const char *path)
{
	next_step();
	CloseHandle(test_open(path, GENERIC_WRITE, CREATE_ALWAYS));
	next_step();
	return test_open(path, GENERIC_WRITE, OPEN_EXISTING);
}

/* a profile with a signature, as every file of a save has one */
static bool profile_is_written(const char *folder, char value)
{
	XCALCSIG_SIGNATURE signature;
	DWORD done = 0;
	next_step();
	const HANDLE file = test_open(file_of(folder, "profile"), GENERIC_WRITE, OPEN_EXISTING);
	next_step();
	bool good = writes(file, 0, value);
	const HANDLE sum = XCalculateSignatureBegin(0);
	XCalculateSignatureUpdate(sum, (const BYTE *)g_page, PROFILE_BYTES);
	XCalculateSignatureEnd(sum, &signature);
	next_step();
	good = good && WriteFile(file, &signature, SIGNATURE, &done, NULL) && done == SIGNATURE;
	next_step();
	CloseHandle(file);
	return good;
}

/* a new profile (saved_game_file_allocate_disk_slot) */
static bool make_profile()
{
	char folder[256];
	if (!folder_is_made(L"New", folder))
		return false;
	CloseHandle(new_file(file_of(folder, "profile")));
	return profile_is_written(folder, 'N');
}

/* sets the length of a file that is open for writing: a save's whole length, before what is to be in it */
static bool length_is_set(HANDLE file, DWORD length)
{
	next_step();
	return SetFilePointer(file, (LONG)length, NULL, FILE_BEGIN) == length && SetEndOfFile(file);
}

/* the campaign goes from the old folder to the new one (file_copy_open and what follows it) */
static bool campaign_is_copied(const char *from, const char *to)
{
	DWORD got = 0, put = 0;
	next_step();
	const HANDLE old = test_open(file_of(from, "auxilary.bin"), GENERIC_READ, OPEN_EXISTING);
	next_step();
	const HANDLE file = test_open(file_of(to, "auxilary.bin"), GENERIC_WRITE, CREATE_ALWAYS);
	next_step();
	bool good = GetFileSize(old, NULL) == PIECE && length_is_set(file, PIECE);
	next_step();
	good = good && SetFilePointer(old, 0, NULL, FILE_BEGIN) == 0 && ReadFile(old, g_page, PIECE, &got, NULL) && got == PIECE;
	next_step();
	good = good && SetFilePointer(file, 0, NULL, FILE_BEGIN) == 0 && WriteFile(file, g_page, PIECE, &put, NULL) && put == PIECE;
	next_step();
	CloseHandle(old);
	next_step();
	CloseHandle(file);
	return good;
}

/* another name for the profile: a new save with all of the old one, which then goes (saved_game_file_copy_create to
   saved_game_file_copy_finish), and then the profile itself */
static bool rename_profile()
{
	char from[256], to[256];
	next_step();
	if (XCreateSaveGame("u:\\", L"Old", OPEN_EXISTING, 0, from, sizeof(from)) != ERROR_SUCCESS || !folder_is_made(L"New", to))
		return false;
	const HANDLE file = new_file(file_of(to, "profile"));
	bool good = length_is_set(file, PROFILE_BYTES + SIGNATURE);
	next_step();
	CloseHandle(file);
	good = good && campaign_is_copied(from, to);
	next_step();
	XDeleteSaveGame("u:\\", good ? L"Old" : L"New");
	return good && profile_is_written(to, 'N');
}

static bool delete_profile()
{
	next_step();
	XDeleteSaveGame("u:\\", L"Old");
	return true;
}

/* the list of the menus (saved_game_storage_list_files): each save, and which file it has */
static int g_listed;
static bool list_profiles()
{
	XGAME_FIND_DATA found;
	g_listed = 0;
	next_step();
	const HANDLE search = XFindFirstSaveGame("u:\\", &found);
	BOOL more = search != INVALID_HANDLE_VALUE;
	while (more)
	{
		next_step();
		g_listed += GetFileAttributesA(file_of(found.szSaveGameDirectory, "profile")) == FILE_ATTRIBUTE_NORMAL;
		next_step();
		more = XFindNextSaveGame(search, &found);
	}
	next_step();
	XFindClose(search);
	return true;
}

/* ---- what is there afterwards ---- */

/* whether the save has this page in a file of its own */
static bool saved_byte_is(const char *folder, const char *name, char value)
{
	const HANDLE file = test_open(file_of(folder, name), GENERIC_READ, OPEN_EXISTING);
	const bool good = file != INVALID_HANDLE_VALUE && reads(file, 0, value);
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	return good;
}

/* whether the saves are the one of this name alone, with its profile and, where CAMPAIGN is a letter, its campaign; with
   no name whether there is none */
static bool saves_are(const wchar_t *name, char profile, char campaign)
{
	XGAME_FIND_DATA found;
	char folder[256];
	int saves = 0;
	const HANDLE search = XFindFirstSaveGame("u:\\", &found);
	for (BOOL more = search != INVALID_HANDLE_VALUE; more && saves < SAVES_MOST; more = XFindNextSaveGame(search, &found))
		saves++;
	XFindClose(search);
	if (!name)
		return !saves;
	return saves == 1 && XCreateSaveGame("u:\\", name, OPEN_EXISTING, 0, folder, sizeof(folder)) == ERROR_SUCCESS &&
		saved_byte_is(folder, "profile", profile) && (!campaign || saved_byte_is(folder, "auxilary.bin", campaign));
}

static bool new_one_alone() { return saves_are(L"New", 'N', 0); }
static bool new_one_with_the_campaign() { return saves_are(L"New", 'N', 'C'); }
static bool none() { return saves_are(NULL, 0, 0); }
static bool old_one_was_listed() { return g_listed == 1 && saves_are(L"Old", 'O', 'C'); }

/* ---- the plays ---- */

/* one save, "Old", or none */
static void begin_with(bool old)
{
	char folder[256];
	g_pull_before = 0;
	XDeleteSaveGame("u:\\", L"New");
	XDeleteSaveGame("u:\\", L"Old");
	if (!old || !folder_is_made(L"Old", folder))
		return;
	CloseHandle(new_file(file_of(folder, "profile")));
	profile_is_written(folder, 'O');
	const HANDLE campaign = new_file(file_of(folder, "auxilary.bin"));
	writes(campaign, 0, 'C');
	CloseHandle(campaign);
}

/* whether the play ends as it should, wherever the stick was pulled out; the steps where not are printed */
static bool played_through(bool old, bool (*play)(), bool (*ends_well)())
{
	bool good = true;
	int waited = 0;
	for (int pull_before = 0, steps = 0; pull_before <= steps; pull_before++)
	{
		begin_with(old);
		g_steps = 0;
		g_pull_before = pull_before;
		g_plugging = NULL;
		g_answers = 0;
		const bool done = play();
		if (g_plugging)
			back_again(g_plugging);
		waited += g_answers > 0;
		if (!pull_before)
			steps = g_steps;
		if (!done || !ends_well())
		{
			printf("the stick pulled out before step %d of %d: %s\n", pull_before, steps, done ? "a wrong end" : "a call failed");
			good = false;
		}
	}
	begin_with(false);
	printf("the game waited for the stick %d times\n", waited);
	return good;
}

static void names_wait_with_the_copies()
{
	TEST_CHECK("XCreateSaveGame", "a new profile on the disk of the copies, which goes away before any of the calls: it is made",
		played_through(false, make_profile, new_one_alone));
	TEST_CHECK("XCreateSaveGame", "the same with another name for a profile: it has that name alone, and its campaign",
		played_through(true, rename_profile, new_one_with_the_campaign));
	TEST_CHECK("XFindFirstSaveGame", "the same with the list of the saves: it has the profile",
		played_through(true, list_profiles, old_one_was_listed));
	TEST_CHECK("XDeleteSaveGame", "the same with a delete: the profile is gone", played_through(true, delete_profile, none));
}
