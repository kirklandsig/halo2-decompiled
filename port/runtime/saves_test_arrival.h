/* port/runtime/saves_test_arrival.h copies another PC's save into the
   folder of the saves file by file, as a slow copy or a folder kept the
   same on two PCs does.
   Start with arrival(). It tries each order of the files. The game looks
   once, by a search or a start, after one of the steps. Once the whole
   copy is there, the game changes both saves. A startup trial stops before
   the look if the name and profile are already complete.
   saves_test.py runs it once for each of g_arrivals with each of
   g_names_until_whole.
   Neither player may lose a change, a name or a campaign by it. */

/* the files of a save: the one with its name, its own file (here the profile) and the campaign. arrival() has the orders in
   which they come */
enum { FILE_NAME, FILE_OWN, FILE_CAMPAIGN, SAVE_FILES };
/* each file comes in two steps: it is there, and it is whole */
enum { ARRIVAL_STEPS = 2 * SAVE_FILES };
/* what the files hold, to know them again: the copy's campaign and its profile as it comes, the player's own profile, and what
   the game changes the two profiles to */
enum { CAMPAIGN_NUMBER = 7, COPY_NUMBER = 2, OWN_NUMBER = 1, OWN_CHANGED = 101, COPY_CHANGED = 102 };

/* a file's name until it is whole: its own (NULL), or the one that a sync program gives it */
static const char *const g_names_until_whole[] = {NULL, "~syncthing~%s.tmp", "%s.!sync"};

/* Write or delete the sync program's temporary file for FILE in COPY,
   using WAY as the name format. When WHOLE is false, write PROFILE / 2
   bytes of test data based on the file index. When WHOLE is true, delete
   the temporary file before the caller writes the complete file. */
static void file_arrives_aside(const s_namesake &copy, int file, const char *way, bool whole)
{
	static const char *const names[SAVE_FILES] = {"savename.port", "profile", "auxilary.bin"};
	char name[64];
	sprintf(name, way, names[file]);
	if (whole)
		DeleteFileA(file_in(copy, name));
	else
	{
		fill(file, PROFILE / 2);
		make_file_in(copy, name, g_data, PROFILE / 2);
	}
}

/* Puts one file of the copy there. Before it is whole, one that comes under its own name is an empty name, a save's own
   file with its length and nothing in it, or half of a campaign. */
static void file_arrives(const s_namesake &copy, int file, const char *way, bool whole)
{
	if (way)
		file_arrives_aside(copy, file, way, whole);
	if (way && !whole)
		return;
	if (file == FILE_NAME)
		make_file_in(copy, "savename.port", copy.copied, whole ? words_length(copy.copied) * sizeof(wchar_t) : 0);
	else if (file == FILE_OWN && whole)
		signed_file(copy, "profile", COPY_NUMBER);
	else if (file == FILE_OWN)
		file_of_zeros(copy);
	else
	{
		fill(CAMPAIGN_NUMBER, PROFILE);
		sign(g_data, PROFILE, g_data + PROFILE);
		make_file_in(copy, "auxilary.bin", g_data, whole ? PROFILE + MARK : PROFILE / 2);
	}
}

/* Sets the folder's time far back, as if nothing had come for long. When the folder's timestamp differs from
   the current time by at least 200 ms, a search hides a save with no player data if its folder has eight
   uppercase hex digits for a name and the game
   does not already know it (port_save_half_made, save_contents.c). On Windows this does nothing, since the C
   library there sets no folder's time. LOOK_LATE is the same as LOOK_NOW. */
static void nothing_came_for_long(const s_namesake &copy)
{
#ifdef __ELF__
	char host[1100];
	port_host_path(copy.folder, host, sizeof(host));
	host_age(host, OLD_SAVE_TIME);
#else
	(void)copy;
#endif
}

/* when the game looks at the saves on the way: in a search right after a step or long after it, or as it starts */
enum e_look { LOOK_NOW, LOOK_LATE, LOOK_AT_START, LOOKS };

/* Puts a copy beside the player's own save step by step, and has the game look once, after STEP.
   Return true if both saves keep the change that the game makes in each once the copy is there, and both have their
   names at the next start. The game must not be given a copy with the player's name before its profile is whole.
   Also return true, with nothing checked, where the look is a start and the copy has its name and its whole profile by
   then: names() tries two whole saves at a start. arrival() counts such a run as tried.
   WAY is one of g_names_until_whole. */
static bool arrives(const s_namesake &own, const s_namesake &copy, const char *way, const int order[SAVE_FILES], int step,
	int look)
{
	const bool twin = same_words(own.copied, copy.copied);
	bool whole[SAVE_FILES] = {false, false, false}, good = true;
	empty_u();
	copied_save(own, OWN_NUMBER);
	port_saves_start();
	list();
	CreateDirectoryA(copy.folder, NULL);
	for (int i = 0; i < ARRIVAL_STEPS; i++)
	{
		const int file = order[i / 2];
		whole[file] = i % 2 != 0;
		file_arrives(copy, file, way, whole[file]);
		if (i != step)
			continue;
		if (look == LOOK_LATE)
			nothing_came_for_long(copy);
		if (look == LOOK_AT_START)
		{
			if (whole[FILE_NAME] && whole[FILE_OWN])
				return true; /* (two whole saves at a start: names() tries those) */
			port_saves_start();
		}
		const int listed = list();
		good = !twin || listed == (whole[FILE_NAME] && whole[FILE_OWN] ? 2 : 1);
	}
	good = good && both_listed(own, copy) && changed_by_the_game(own, own.listed, OWN_CHANGED) &&
		changed_by_the_game(copy, copy.listed, COPY_CHANGED);
	port_saves_start();
	return good && both_listed(own, copy) && file_agrees(own, OWN_CHANGED, own.listed) &&
		file_agrees(copy, COPY_CHANGED, copy.listed) &&
		read_back(file_in(copy, "auxilary.bin"), PROFILE) == CAMPAIGN_NUMBER;
}

/* The incoming save may share the player's name or have another. Its folder sorts before or after the player's. */
static const struct s_arrival { const char *what; s_namesake own, copy; } g_arrivals[] = {
	{"a copy with the player's name, in a folder before theirs", {"u:\\00000002", L"Profile: Halo0001", L"Profile: Halo0001"},
		{"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001 2"}},
	{"a copy with the player's name in a folder that sorts after the original", {"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001"},
		{"u:\\00000002", L"Profile: Halo0001", L"Profile: Halo0001 2"}},
	{"a copy with a name of its own", {"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001"},
		{"u:\\00000002", L"Profile: Other", L"Profile: Other"}}};
enum { ARRIVALS = sizeof(g_arrivals) / sizeof(g_arrivals[0]) };

/* Test every file order for one arrival and one naming rule.
   Try each time the game can look. Skip the startup check once the name
   and profile are both complete, even if the campaign is still arriving.
   names() tests startup with two complete profiles.
   NUMBER starts at zero. It runs through all entries in g_arrivals before moving
   to the next entry in g_names_until_whole. */
static void arrival(int number)
{
	static const int orders[][SAVE_FILES] = {{FILE_NAME, FILE_OWN, FILE_CAMPAIGN}, {FILE_NAME, FILE_CAMPAIGN, FILE_OWN},
		{FILE_OWN, FILE_NAME, FILE_CAMPAIGN}, {FILE_OWN, FILE_CAMPAIGN, FILE_NAME}, {FILE_CAMPAIGN, FILE_NAME, FILE_OWN},
		{FILE_CAMPAIGN, FILE_OWN, FILE_NAME}};
	static const char *const files[SAVE_FILES] = {"name", "profile", "campaign"};
	static const char *const looks[LOOKS] = {"a search after", "a search long after", "a start after"};
	const s_arrival &one = g_arrivals[number % ARRIVALS];
	const char *const way = g_names_until_whole[number / ARRIVALS];
	int tried = 0, wrong = 0;
	for (int at = 0; at < (int)(sizeof(orders) / sizeof(orders[0])); at++)
		for (int step = 0; step < ARRIVAL_STEPS; step++)
			for (int look = 0; look < LOOKS; look++)
			{
				tried++;
				if (arrives(one.own, one.copy, way, orders[at], step, look))
					continue;
				wrong++;
				printf("ARRIVAL %s: %s, %s, %s, %s step %d\n", one.what, files[orders[at][0]], files[orders[at][1]],
					files[orders[at][2]], looks[look], step + 1);
			}
	printf("%s XFindFirstSaveGame %s that comes file by file%s%s costs neither player anything (%d of %d)\n",
		wrong ? "FAIL" : "PASS", one.what, way ? ", each first as " : "", way ? way : "", tried - wrong, tried);
	test_failures += wrong != 0;
	empty_u();
}
