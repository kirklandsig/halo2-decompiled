/* port/runtime/saves_test_unread.h checks that the game treats a save it
   cannot read right now as neither missing nor damaged. It also tests
   recovery at the longest path the game can use for a campaign.

   Start with unread() for the first test. It runs each state in g_states
   through two starts of the game. At the first start, it makes one file
   or folder inaccessible at a time in each applicable way in g_ways.
   At the second start, everything is accessible. The result must match
   a run in which everything is accessible throughout.

   For the separate long path test, start with longest_path(). */

/* ---- the states ---- */

static const s_namesake g_one = {"u:\\00000001", L"Profile: One", L"Profile: One"};
static const s_namesake g_two = {"u:\\00000002", L"Profile: Two", L"Profile: Two"};
/* The runtime tries to give a complete file this name before it takes the profile's place (saves.c). */
static const char g_whole[] = "profile.port-whole";

/* Leave a signed profile in another program's numbered file beside the old one. */
static void write_waiting_profile(const s_namesake &save, DWORD number)
{
	signed_file(save, beside("profile", g_other_suffix), number);
}

/* Write a signed campaign with the same data length as a profile.
   This lets describe_u() and longest_path() read both with read_back(path, PROFILE). */
static void small_campaign(const s_namesake &save, const char *name, DWORD number)
{
	fill(number, PROFILE);
	sign(g_data, PROFILE, g_data + PROFILE);
	make_file_in(save, name, g_data, PROFILE + MARK);
}

/* A zero-filled profile at its full signed length. During a rename the game reserves only the data length. */
static void file_of_zeros(const s_namesake &save)
{
	memset(g_data, 0, PROFILE + MARK);
	make_file_in(save, "profile", g_data, PROFILE + MARK);
}

/* Move the first save's display name from savename.port to savename.old-NEXT.
   NEXT names the replacement folder. Eight zeros mean there is no replacement. */
static void put_away(const char *next)
{
	char name[64];
	sprintf(name, "savename.old-%s", next);
	DeleteFileA(file_in(g_one, "savename.port"));
	make_file_in(g_one, name, g_one.copied, words_length(g_one.copied) * sizeof(wchar_t));
}

/* the number that the second of two would get is taken by a third */
static void a_number_that_is_taken()
{
	static const s_namesake three[] = {{"u:\\00000001", L"Profile: Halo0001", NULL}, {"u:\\00000002", L"Profile: Halo0001", NULL},
		{"u:\\00000003", L"Profile: Halo0001 2", NULL}};
	DWORD number = 1;
	for (const auto &save : three)
		copied_save(save, number++);
}

static void two_names_that_differ() { numbered_beside_alone(2); }

static void a_newer_file_waits()
{
	copied_save(g_one, 1);
	write_waiting_profile(g_one, 2);
}

/* Make a save with a complete copy in .port-whole and a still newer
   copy in a numbered .port-new file. */
static void two_newer_files_wait()
{
	copied_save(g_one, 1);
	signed_file(g_one, g_whole, 2);
	write_waiting_profile(g_one, 3);
}

/* a save whose second name could not go after the next save was in place */
static void an_older_whole_file()
{
	char host[1100];
	copied_save(g_one, 2);
	signed_file(g_one, g_whole, 1);
	port_host_path(file_in(g_one, g_whole), host, sizeof(host));
	host_age(host, OLD_SAVE_TIME);
}

static void a_first_file_waits()
{
	copied_save(g_one, 1);
	make_file_in(g_one, "profile", "", 0);
	write_waiting_profile(g_one, 1);
}

static void a_delete_cut_off()
{
	copied_save(g_one, 1);
	put_away("00000000");
	copied_save(g_two, 2);
}

/* the old save of a new name, and the new one begun */
static void a_new_name_begun()
{
	copied_save(g_one, 1);
	small_campaign(g_one, "auxilary.bin", 5);
	copied_save(g_two, 2);
	small_campaign(g_two, "auxilary.bin", 5);
	file_of_zeros(g_two);
	put_away("00000002");
}

static void a_new_name_done()
{
	a_new_name_begun();
	signed_file(g_two, "profile", 2);
}

static void a_new_name_waits()
{
	a_new_name_begun();
	write_waiting_profile(g_two, 2);
}

/* Begin renaming a save whose first profile still waits in a numbered
   file. The new folder has a profile filled with zeros. */
static void a_new_name_for_a_waiting_file()
{
	a_first_file_waits();
	copied_save(g_two, 2);
	file_of_zeros(g_two);
	put_away("00000002");
}

/* a profile that was never written, with a campaign of its own that still waits over a copy of another's */
static void a_campaign_waits()
{
	copied_save(g_one, 1);
	small_campaign(g_one, "auxilary.bin", 5);
	copied_save(g_two, 2);
	file_of_zeros(g_two);
	small_campaign(g_two, "auxilary.bin", 5);
	small_campaign(g_two, "auxilary.bin.port-whole", 6);
}

static void a_save_never_written()
{
	copied_save(g_one, 1);
	copied_save(g_two, 2);
	make_file_in(g_two, "profile", "", 0);
}

/* outcome: a part of describe_u's text after the two starts.
   old: the folders are to look as if they had been left days ago */
static const struct s_state { const char *what; void (*make)(); const char *outcome; bool old; } g_states[] = {
	{"two saves of one name", make_matching_saves,
		"Twin is Profile: Halo0001 2, inside too", false},
	{"two saves of one name, whose number is taken", a_number_that_is_taken,
		"00000003 is Profile: Halo0001 2, inside too", false},
	{"a save whose two names differ", two_names_that_differ,
		"Twin is Profile: Halo0001 2, inside too", false},
	{"a newer file that waits for its name", a_newer_file_waits,
		"/profile=2", false},
	{"two newer files that wait", two_newer_files_wait,
		"/profile=3", false},
	{"an older file with the second name", an_older_whole_file,
		"/profile=2", false},
	{"a first file that waits", a_first_file_waits,
		"/profile=1", true},
	{"a delete that was cut off", a_delete_cut_off,
		"\n /00000002=0 /00000002/profile=2", false},
	{"a new name that was cut off at its start", a_new_name_begun,
		"\n /00000001=0 /00000001/auxilary.bin=5 /00000001/profile=1 /00000001/savename.port=0", true},
	{"a new name that was cut off at its end", a_new_name_done,
		"\n /00000002=0 /00000002/auxilary.bin=5 /00000002/profile=2", true},
	{"a new name whose file waits", a_new_name_waits,
		"\n /00000002=0 /00000002/auxilary.bin=5 /00000002/profile=2", true},
	{"a new name for a save whose first file waits", a_new_name_for_a_waiting_file,
		"\n /00000001=0 /00000001/profile=1 /00000001/savename.port=0", true},
	{"a campaign that waits beside a profile of zeros", a_campaign_waits,
		"/00000002/auxilary.bin=6", true},
	{"a save that was never written", a_save_never_written, "00000001 is Profile: One, inside too", true}};
enum { STATES = sizeof(g_states) / sizeof(g_states[0]) };

/* ---- describing and comparing saves ---- */

/* Write the game's list of saves into text. Add "inside too" when the name
   in the profile matches the name the game lists.
   On the next line, write each path under u: and its save number. Use zero
   if read_back cannot open the path or verify the file's length and signature. */
static void describe_u(char *text)
{
	XGAME_FIND_DATA data;
	static t_names paths;
	HANDLE find = XFindFirstSaveGame("u:\\", &data);
	bool more = find != INVALID_HANDLE_VALUE;
	while (more)
	{
		s_namesake save = {data.szSaveGameDirectory, data.szSaveGameName, data.szSaveGameName};
		char path[300];
		text += sprintf(text, "%s is ", data.wfd.cFileName);
		for (const wchar_t *letter = data.szSaveGameName; *letter; letter++)
			*text++ = (char)*letter;
		sprintf(path, "%sprofile", data.szSaveGameDirectory);
		const bool inside = read_back(path, PROFILE) && same_words(seen_part(save.listed), name_in(save, g_back));
		text += sprintf(text, inside ? ", inside too; " : "; ");
		more = XFindNextSaveGame(find, &data);
	}
	if (find != INVALID_HANDLE_VALUE)
		XFindClose(find);
	text += sprintf(text, "\n ");
	const int count = paths_in_u(paths);
	for (int i = 1; i < count; i++)
	{
		char path[300];
		sprintf(path, "u:%s", paths[i]);
		text += sprintf(text, "%s=%lu ", paths[i], read_back(path, PROFILE));
	}
}

/* Return true if the descriptions match. On Windows, the list of saves
   in got must begin with the list in wanted. Each expected path and
   number must occur in the remaining text. Extra entries are allowed.
   The game removes an unfinished save a day after its folder changes,
   and the test cannot set a folder's time back on Windows. */
static bool same_saves(const char *wanted, const char *got)
{
#ifndef __ELF__
	char word[NAME_SIZE + 24];
	while (*wanted && *wanted == *got && *wanted != '\n')
	{
		wanted++;
		got++;
	}
	if (*wanted == '\n' && *got)
	{
		int length = 0;
		for (wanted += 2; *wanted; wanted++)
		{
			word[length++] = *wanted;
			word[length] = 0;
			if (*wanted != ' ' || wanted[1] != '/')
				continue;
			if (!strstr(got, word))
				return false;
			length = 0;
		}
		return !length || strstr(got, word);
	}
#endif
	return strcmp(wanted, got) == 0;
}

/* ---- the two starts ---- */

/* unread() tries open failures on files, listing failures on folders and status failures on both.
   WAY_HELD blocks every open of the file. WAY_OPEN_RENAME_DELETE_REFUSED blocks its rename and its delete too.
   WAY_LIST_ENDS breaks each listing off after a few names. WAY_LISTED_ONCE refuses each listing after the first. */
enum e_way
{
	WAY_NONE, WAY_HELD, WAY_OPEN_RENAME_DELETE_REFUSED, WAY_OPEN_AND_STATUS_REFUSED,
	WAY_STATUS_REFUSED, WAY_UNLISTED, WAY_LIST_ENDS, WAY_LISTED_ONCE, WAYS
};
static const char *const g_ways[WAYS] = {"", "cannot be opened", "is held", "can neither be opened nor told of", "cannot be told of",
	"cannot be listed", "cannot be listed to its end", "can be listed only once"};

static void out_of_reach(const char *path, int way)
{
	if (way >= WAY_HELD && way <= WAY_OPEN_AND_STATUS_REFUSED)
		g_held_suffix = path;
	g_block_rename_and_delete = way == WAY_OPEN_RENAME_DELETE_REFUSED;
	if (way == WAY_OPEN_AND_STATUS_REFUSED || way == WAY_STATUS_REFUSED)
		g_refused_status_suffix = path;
	if (way >= WAY_UNLISTED)
		g_unlisted = path;
	g_lists_left = way == WAY_LISTED_ONCE;
	g_list_ends = way == WAY_LIST_ENDS ? 3 : -1; /* (two of them are "." and "..") */
}

/* The start of the game, which has not looked at u: before: how many saves it finds. */
static int start_anew()
{
	other_drive();
	port_saves_start();
	return list();
}

/* Rebuild the state and start the game twice. On the first start, apply
   the failure selected by way to path. Store the number of saves found
   in listed[0]. Remove the failure and search again before restarting.
   Store that count in listed[1]. After the second start, describe the
   saves in text. */
static void two_starts(const s_state &state, const char *path, int way, char *text, int listed[2])
{
	empty_u();
	state.make();
	if (state.old)
	{
#ifdef __ELF__
		char host[1100];
		for (int i = 1; i <= 2; i++)
			if (port_host_path(i == 1 ? g_one.folder : g_two.folder, host, sizeof(host)) == 0)
				host_age(host, OLD_SAVE_TIME);
#endif
	}
	out_of_reach(path, way);
	listed[0] = start_anew();
	unwatch();
	listed[1] = list();
	start_anew();
	describe_u(text);
}

/* Whether a save that is there may be missing from the list for the moment: its name is out of reach, or the folder of all,
   or a folder in which the name is put away. */
static bool may_be_unlisted(const char *path, int way)
{
	char name[300];
	if (test_same(path, "/u") || strstr(path, "/savename."))
		return true;
	sprintf(name, "u:%s\\savename.port", path);
	return way >= WAY_UNLISTED && !is_there(name);
}

/* The folder of all saves has the longest path in which the game can still open a campaign: a newer file beside it, whose
   path is longer, is found all the same. (saves_test.py makes the folder) */
static void longest_path()
{
	copied_save(g_one, 1);
	small_campaign(g_one, "auxilary.bin", 1);
	small_campaign(g_one, beside("auxilary.bin", g_other_suffix), 2);
	write_waiting_profile(g_one, 2);
	port_saves_start();
	TEST_CHECK("XFindFirstSaveGame", "newer files that wait are found where the paths are as long as they can be", list() == 1 &&
		read_back(file_in(g_one, "profile"), PROFILE) == 2 && read_back(file_in(g_one, "auxilary.bin"), PROFILE) == 2);
	char path[64];
	TEST_CHECK("XCreateSaveGame", "a folder beside the saves in which every path is too long stops no new save",
		XCreateSaveGame("u:\\", g_other_name, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS);
}

/* unread() tests every STATE_ROWS-th state, beginning with the state ROW, so that three programs can share them.
   STATE_ROWS in saves_test.py must be the same number. */
enum { STATE_ROWS = 3 };

static void unread(int row)
{
	static char wanted[8000], got[8000];
	static t_names paths;
	for (int i = row; i < STATES; i += STATE_ROWS)
	{
		int wrong = 0, tried = 0;
		bool unlisted[MOST_NAMES][WAYS];
		empty_u();
		g_states[i].make();
		const int count = paths_in_u(paths);
		for (int at = 0; at < count; at++)
			for (int way = 0; way < WAYS; way++)
				unlisted[at][way] = may_be_unlisted(paths[at], way);
		int baseline_counts[2], trial_counts[2];
		two_starts(g_states[i], "", WAY_NONE, wanted, baseline_counts);
		if (!strstr(wanted, g_states[i].outcome))
		{
			wrong++;
			printf("UNREAD %s: with nothing out of reach: %s\n    wanted %s\n", g_states[i].what, wanted, g_states[i].outcome);
		}
		for (int at = 0; at < count; at++)
			for (int way = WAY_NONE + 1; way < WAYS; way++)
			{
				const bool folder = !strstr(paths[at] + 1, "/");
				if (folder ? way < WAY_STATUS_REFUSED : way > WAY_STATUS_REFUSED)
					continue;
				two_starts(g_states[i], paths[at], way, got, trial_counts);
				const bool hidden = (trial_counts[0] < baseline_counts[0] && !unlisted[at][way]) ||
					trial_counts[1] < baseline_counts[1];
				tried++;
				if (!hidden && same_saves(wanted, got))
					continue;
				wrong++;
				printf("UNREAD %s: %s %s: %s%s\n    wanted %s\n", g_states[i].what, paths[at], g_ways[way],
					hidden ? "a save is hidden; " : "", got, wanted);
			}
		printf("%s XFindFirstSaveGame %s: what cannot be read at one start costs nothing at the next (%d of %d)\n",
			wrong ? "FAIL" : "PASS", g_states[i].what, tried - (wrong < tried ? wrong : tried), tried);
		test_failures += wrong != 0;
	}
	empty_u();
}
