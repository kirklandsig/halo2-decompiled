/* port/runtime/lost_files_test_saves.h: the player's saves on a stick that
   goes away between two of the game's calls or in the middle of one.
   lost_files_test.cpp includes this file after defining the helpers and data it uses,
   including pull_out_for_a_moment, back_again, reads, writes, g_page, PIECE and g_answers.

   Start with played_through. A play is what the game does for one wish of the
   player's, call by call: a new profile, another name for it, a look at the
   list, a delete. It is played once with the stick in its place, and then
   again and again, each time with the stick pulled out before the next step.
   It has to end as the first time: the game does each of these once, and
   shows what comes out as the truth.

   called_through does the same with one call alone. The stick goes
   as each host call that reaches count_host_call begins.

   Most checks run twice (g_goes). First the stick and its folders disappear.
   Then the system still remembers the folders but loses their contents.
   The menu list check runs only the first time. If a folder still appears
   to exist, the game cannot tell a missing profile from one that was
   never there. */

enum { PROFILE_BYTES = PIECE, SIGNATURE = 20, SAVES_MOST = 4 }; /* two sizes in bytes; saves_are counts no further than the last */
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

/* Returns the console path of the file NAME in a save's folder. It is valid until the next call. */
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

/* Makes an empty file and closes it, then opens it for writing and returns that handle. The game does it in the same two
   steps (file_ref_create_on_disk, then file_ref_open). */
static HANDLE new_file(const char *path)
{
	next_step();
	CloseHandle(test_open(path, GENERIC_WRITE, CREATE_ALWAYS));
	next_step();
	return test_open(path, GENERIC_WRITE, OPEN_EXISTING);
}

/* Writes a page filled with VALUE followed by its signature to the existing profile file.
   Returns whether both were written. */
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

/* the folder of the save "Old" that a run began with, and whether its campaign is still there */
static char g_old_folder[256];
static bool old_one_is_kept() { return GetFileAttributesA(file_of(g_old_folder, "auxilary.bin")) == FILE_ATTRIBUTE_NORMAL; }

/* Renames a profile by creating a new save, reserving space for its profile and copying the campaign
   (saved_game_file_copy_create to saved_game_file_copy_finish). Here the reservation includes the signature.
   The game reserves only the data. On success the test asks to delete the old save, checks for the old
   campaign and writes the new profile. The runtime keeps the old save until the new profile is signed.
   If the size or copy step fails, the test asks to delete the new save instead. Returns true if the setup,
   copy, check and profile write succeed. */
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
	return good && old_one_is_kept() && profile_is_written(to, 'N');
}

static bool delete_profile()
{
	next_step();
	XDeleteSaveGame("u:\\", L"Old");
	return true;
}

/* Check each listed save for a profile, the first file type tried by saved_game_storage_list_files. */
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

/* Says how many runs had a wait, for output_checks.py. Only waits with the folders gone are counted
   there for the player's messages. */
static void say_waits(int waited)
{
	printf("the game waited for the stick %d times%s\n", waited, g_goes == pull_out ? "" : ", without a word");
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

/* Deletes the saves "New" and "Old". If OLD is set, it then makes "Old" anew, with a profile and a campaign. The stick stays
   in its place meanwhile. */
static void begin_with(bool old)
{
	g_pull_before = 0;
	XDeleteSaveGame("u:\\", L"New");
	XDeleteSaveGame("u:\\", L"Old");
	if (!old || !folder_is_made(L"Old", g_old_folder))
		return;
	CloseHandle(new_file(file_of(g_old_folder, "profile")));
	profile_is_written(g_old_folder, 'O');
	const HANDLE campaign = new_file(file_of(g_old_folder, "auxilary.bin"));
	writes(campaign, 0, 'C');
	CloseHandle(campaign);
}

/* Run PLAY once to count its steps, then once per step with the stick pulled out before it. If OLD is set,
   each run begins with the save "Old". Returns whether PLAY and ENDS_WELL succeeded each time and prints the
   steps where one failed. output_checks.py counts the waits reported for a stick that lost its folders. */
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
	say_waits(waited);
	return good;
}

/* ---- the stick goes in the middle of a call ---- */

/* brings the stick back each time that the game waits for it, or has ended its call without it, until g_plugging_ends */
static volatile bool g_plugging_ends, g_call_ended;
static DWORD WINAPI plug_in_each_time(void *)
{
	while (!g_plugging_ends)
	{
		if (g_answers || g_call_ended)
			plug_in();
		Sleep(1);
	}
	return 0;
}

static char g_made[256];
static bool make_folder() { return XCreateSaveGame("u:\\", L"New", CREATE_NEW, 0, g_made, sizeof(g_made)) == ERROR_SUCCESS; }
static bool find_folder() { return XCreateSaveGame("u:\\", L"Old", OPEN_EXISTING, 0, g_made, sizeof(g_made)) == ERROR_SUCCESS; }
static bool delete_folder()
{
	XDeleteSaveGame("u:\\", L"Old");
	return true;
}
static bool list_folders()
{
	XGAME_FIND_DATA found;
	const HANDLE search = XFindFirstSaveGame("u:\\", &found);
	const bool one = search != INVALID_HANDLE_VALUE && !XFindNextSaveGame(search, &found);
	XFindClose(search);
	return one;
}

/* Returns true for a supplied name if exactly one save exists and has that name, whatever is in it.
   With NULL it returns true if the search finds zero saves or more than one. */
static bool named_alone(const wchar_t *name)
{
	char folder[256];
	const bool one = list_folders();
	return name ? one && XCreateSaveGame("u:\\", name, OPEN_EXISTING, 0, folder, sizeof(folder)) == ERROR_SUCCESS : !one;
}
/* Count occupied names in the first 32 numbered slots, here and before a call.
   What a delete left as the stick went may stay without a name until the next start. */
static int save_folders()
{
	enum { MOST = 32 };
	char folder[] = "u:\\000000??";
	int count = 0;
	for (int number = 1; number <= MOST; number++)
	{
		folder[9] = "0123456789ABCDEF"[number >> 4];
		folder[10] = "0123456789ABCDEF"[number & 15];
		count += GetFileAttributesA(folder) != (DWORD)-1;
	}
	return count;
}
static int g_folders_before;

/* Look for an abandoned folder by counting the occupied slots before and after creation. */
static bool new_name_alone() { return named_alone(L"New") && save_folders() <= g_folders_before + 1; }
static bool old_name_alone() { return named_alone(L"Old"); }
static bool no_name() { return named_alone(NULL); }
/* what there is before a call */
static void begin_with_none()
{
	begin_with(false);
	g_folders_before = save_folders();
}
static void begin_with_one() { begin_with(true); }
/* Sets up the old save and an incomplete replacement. The new profile has space for its contents and signature.
   The campaign is still in the old save alone. */
static void begin_with_a_new_name()
{
	begin_with(true);
	make_folder();
	const HANDLE file = new_file(file_of(g_made, "profile"));
	length_is_set(file, PROFILE_BYTES + SIGNATURE);
	CloseHandle(file);
}

/* Runs CALL once with the stick in place to count the host calls that reach count_host_call.
   It then repeats CALL with the stick removed at the start of each counted call in turn.
   BEGIN sets up each run. Prints where CALL or ENDS_WELL fails.
   Returns true if both succeed on every run and the first run has at least FEWEST_HOST_CALLS counted calls. */
static bool called_through(void (*begin)(), bool (*call)(), bool (*ends_well)())
{
	enum { FEWEST_HOST_CALLS = 4 };
	bool good = true;
	int waited = 0;
	LONG calls = 0;
	g_plugging_ends = false;
	const HANDLE plugging = CreateThread(NULL, 0, plug_in_each_time, NULL, 0, NULL);
	for (LONG at = 0; at <= calls; at++)
	{
		begin();
		g_host_calls = g_answers = 0;
		g_call_ended = false;
		g_goes_at_call = at;
		const bool done = call();
		g_goes_at_call = 0;
		g_call_ended = true;
		waited += g_answers > 0;
		if (!at)
			calls = g_host_calls;
		while (g_away || g_folders_alone)
			Sleep(1);
		if (!done || !ends_well())
		{
			printf("the stick goes at host call %ld of %ld: %s\n", at, calls, done ? "a wrong end" : "the call failed");
			good = false;
		}
	}
	g_plugging_ends = true;
	back_again(plugging);
	begin_with(false);
	say_waits(waited);
	return good && calls >= FEWEST_HOST_CALLS;
}

/* what holds however the stick goes */
static void saves_wait_with_the_copies()
{
	TEST_CHECK("XCreateSaveGame", "a new profile on the disk of the copies, which goes away before any of the calls: it is made",
		played_through(false, make_profile, new_one_alone));
	TEST_CHECK("XCreateSaveGame", "the same with another name for a profile: it has that name alone, and its campaign",
		played_through(true, rename_profile, new_one_with_the_campaign));
	TEST_CHECK("XDeleteSaveGame", "the same with a delete: the profile is gone", played_through(true, delete_profile, none));
	TEST_CHECK("XCreateSaveGame", "the disk goes in the middle of the call for a new save: it is made, once",
		called_through(begin_with_none, make_folder, new_name_alone));
	TEST_CHECK("XCreateSaveGame", "of the call that looks for one: it is found", called_through(begin_with_one, find_folder, old_name_alone));
	TEST_CHECK("XFindFirstSaveGame", "of the call for the list: the save is in it", called_through(begin_with_one, list_folders,
		old_name_alone));
	TEST_CHECK("XDeleteSaveGame", "of a delete: the save is gone", called_through(begin_with_one, delete_folder, no_name));
	TEST_CHECK("XDeleteSaveGame", "of the delete that ends a new name: the old save stays until the new one is whole",
		called_through(begin_with_a_new_name, delete_folder, old_one_is_kept));
}

static void names_wait_with_the_copies()
{
	saves_wait_with_the_copies();
	/* (not with folders alone: the game asks for a listed save's file, and nothing tells it from one that was never there) */
	TEST_CHECK("XFindFirstSaveGame", "the list of the saves, on a disk that goes away before any of the calls: it has the profile",
		played_through(true, list_profiles, old_one_was_listed));
	printf("the same with a system that remembers the folders of the disk that is gone:\n");
	g_goes = pull_out_but_for_its_folders;
	saves_wait_with_the_copies();
	g_goes = pull_out;
}
