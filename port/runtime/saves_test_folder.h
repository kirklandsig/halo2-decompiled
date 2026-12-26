/* port/runtime/saves_test_folder.h: the "broken" tests in saves_test.cpp.
   Check which damaged or unfinished saves the game lists or recovers,
   and whether it can still create and delete a save beside them. */

static const wchar_t g_second_name[] = L"Second";

static void strange_neighbours()
{
	static const struct { const char *what, *folder, *file, *bytes; int size; } left[] = {
		{"a folder with nothing in it", "u:\\00000001", NULL, NULL, 0},
		{"a folder with an empty name file", "u:\\00000001", "u:\\00000001\\savename.port", "", 0},
		{"a name file of one byte", "u:\\00000001", "u:\\00000001\\savename.port", "P", 1},
		{"a name file of zeros", "u:\\00000001", "u:\\00000001\\savename.port", "\0\0\0\0\0\0\0\0", 8},
		{"a name file far too long", "u:\\00000001", "u:\\00000001\\savename.port", NULL, 70000},
		{"a folder in the name file's place", "u:\\00000001", "u:\\00000001\\savename.port", NULL, -1},
		{"a file where a save's folder goes", NULL, "u:\\00000001", "words", 5},
		{"a player's own files beside the saves", "u:\\my saves", "u:\\notes.txt", "words", 5},
		{"a whole file with nothing beside it", "u:\\00000001", "u:\\00000001\\profile.port-whole", "words", 5}};
	char folder[256], host[1100];
	for (int i = 0; i < (int)(sizeof(left) / sizeof(left[0])); i++)
	{
		int before;
		if (left[i].folder)
			CreateDirectoryA(left[i].folder, NULL);
		if (left[i].size < 0)
			CreateDirectoryA(left[i].file, NULL);
		else if (port_host_path(left[i].file, host, sizeof(host)) == 0)
		{
			memset(g_back, 'a', sizeof(g_back));
			if (left[i].file)
				make_file(host, left[i].bytes ? (const void *)left[i].bytes : g_back, left[i].size);
		}
		/* Wait until the runtime can rule out a save still being made by another program. */
		if (left[i].folder)
			Sleep(PAST_MAKING_MS);
		before = list();
		bool good = XCreateSaveGame("u:\\", g_second_name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS &&
			list() == before + 1;
		good = good && XCreateSaveGame("u:\\", g_second_name, CREATE_NEW, 0, folder, sizeof(folder)) != ERROR_SUCCESS;
		XDeleteSaveGame("u:\\", g_second_name);
		TEST_CHECK("XCreateSaveGame", left[i].what, good && list() == before);
		if (left[i].file && left[i].size >= 0)
			DeleteFileA(left[i].file);
		else if (left[i].file)
			RemoveDirectoryA(left[i].file);
		if (left[i].folder)
		{
			DeleteFileA("u:\\00000001\\profile");
			RemoveDirectoryA(left[i].folder);
		}
	}
}

/* A save with an unreadable name stays off the list. A new save must leave its profile in place. */
static void lost_names()
{
	char folder[256], host[1100];
	static const struct { const char *what, *bytes; int size; } lost[] = {
		{"a save whose name is lost: an empty file", "", 0},
		{"a save whose name is lost: zeros", "\0\0\0\0\0\0\0\0", 8},
		{"a save whose name is lost: half a letter", "P", 1}};
	for (int i = 0; i < 3; i++)
	{
		CreateDirectoryA("u:\\00000001", NULL);
		port_host_path("u:\\00000001\\profile", host, sizeof(host));
		make_file(host, "words", 5);
		port_host_path("u:\\00000001\\savename.port", host, sizeof(host));
		make_file(host, lost[i].bytes, lost[i].size);
		bool good = list() == 0 && XCreateSaveGame("u:\\", g_second_name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS &&
			strstr(folder, "00000002") != NULL && list() == 1;
		XDeleteSaveGame("u:\\", g_second_name);
		good = good && list() == 0 && GetFileAttributesA("u:\\00000001\\profile") != 0xffffffff;
		TEST_CHECK("XFindFirstSaveGame", lost[i].what, good);
		DeleteFileA("u:\\00000001\\savename.port");
		DeleteFileA("u:\\00000001\\profile");
		RemoveDirectoryA("u:\\00000001");
	}
}

/* Which saves count when the profile is empty? made is the folder's timestamp,
   or zero for a save another program may still be writing. saves is the expected list size. */
static void half_made_saves()
{
	char folder[256], host[1100];
	static const struct { const char *what; int size; long long made; int saves; const char *picture; } half[] = {
		{"a save that was being made when the program ended is none", 0, 1000000000ll, 0, ""},
		{"the same with its picture still to be put in its place is none", 0, 1000000000ll, 0, ".port-whole"},
		{"the same in a folder whose time is ahead of the PC's clock is none", 0, 4000000000ll, 0, ""},
		{"the same with its file written is one", 5, 1000000000ll, 1, ""},
		{"a save another program is making now is one", 0, 0, 1, ""}};
	for (int i = 0; i < 5; i++)
	{
		CreateDirectoryA("u:\\00000001", NULL);
		port_host_path("u:\\00000001\\savename.port", host, sizeof(host));
		make_file(host, g_second_name, sizeof(g_second_name) - sizeof(g_second_name[0]));
		port_host_path("u:\\00000001\\profile", host, sizeof(host));
		make_file(host, "words", half[i].size);
		port_host_path("u:\\00000001\\SaveImage.xbx", host, sizeof(host));
		make_file(beside(host, half[i].picture), "picture", 7);
		port_host_path("u:\\00000001\\profile", host, sizeof(host));
		host[test_length(host) - sizeof("/profile") + 1] = 0;
#ifdef __ELF__
		if (half[i].made)
			host_age(host, half[i].made);
#else
		if (half[i].made && !half[i].size)
			Sleep(400); /* (Windows's C library sets no folder's time) */
#endif
		bool good = list() == half[i].saves && (!half[i].made || list() == half[i].saves);
		for (int again = 0; !good && !half[i].made && again < 20; again++)
		{
			/* Refresh the folder's timestamp in case the test outlasts the wait for a new profile. */
			CreateDirectoryA("u:\\00000001\\now", NULL);
			RemoveDirectoryA("u:\\00000001\\now");
			good = list() == half[i].saves;
		}
		/* The name is free exactly when the old save is absent from the list. */
		if (half[i].made)
			good = good &&
				(XCreateSaveGame("u:\\", g_second_name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS)
					== !half[i].saves &&
				list() == 1;
		XDeleteSaveGame("u:\\", g_second_name);
		TEST_CHECK("XFindFirstSaveGame", half[i].what, good && (!half[i].made || list() == 0));
		DeleteFileA("u:\\00000001\\SaveImage.xbx");
		DeleteFileA("u:\\00000001\\SaveImage.xbx.port-whole");
		DeleteFileA("u:\\00000001\\savename.port");
		DeleteFileA("u:\\00000001\\profile");
		RemoveDirectoryA("u:\\00000001");
	}
}

#ifdef __ELF__
/* the saves of a PC whose clock was wrong: check the year of each save */
static void strange_dates()
{
	char folder[256], host[1100];
	static const struct { const char *what; long long seconds; int year; } dates[] = {{"a save of 1970", 0, 1970},
		{"a save of 1960", -315619200, 1960}, {"a save of 2040", 2208988800ll, 2040}, {"a save of 2110", 4417977600ll, 2110}};
	for (int i = 0; i < 4; i++)
	{
		XGAME_FIND_DATA data;
		SYSTEMTIME time;
		FILETIME local;
		memset(&time, 0, sizeof(time));
		XCreateSaveGame("u:\\", g_second_name, OPEN_ALWAYS, 0, folder, sizeof(folder));
		port_host_path(folder, host, sizeof(host));
		host[test_length(host) - (host[test_length(host) - 1] == '/')] = 0;
		host_age(host, dates[i].seconds + 40 * 86400);
		HANDLE find = XFindFirstSaveGame("u:\\", &data);
		TEST_CHECK("XFindFirstSaveGame", dates[i].what, find != INVALID_HANDLE_VALUE &&
			FileTimeToLocalFileTime(&data.wfd.ftLastWriteTime, &local) && FileTimeToSystemTime(&local, &time) &&
			time.wYear == dates[i].year);
		XFindClose(find);
	}
}
#endif

/* Checks that a search retries an interrupted rename's recovery after the first attempt
   to restore the old save's name fails. */
static void retry_name()
{
	char host[1100];
	CreateDirectoryA("u:\\00000001", NULL);
	port_host_path("u:\\00000001\\profile", host, sizeof(host));
	make_file(host, "words", 5);
	port_host_path("u:\\00000001\\savename.old-00000002", host, sizeof(host));
	make_file(host, g_name, sizeof(g_name));
	g_refuse_name = 1;
	const bool hidden = list() == 0;
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a scanner lets go of an interrupted rename after the first search",
		hidden && list() == 1);
	XDeleteSaveGame("u:\\", g_name);
}

/* A first profile whose signed file never got its final name. */
static void waiting_profile()
{
	char host[1100];
	CreateDirectoryA("u:\\00000001", NULL);
	port_host_path("u:\\00000001\\savename.port", host, sizeof(host));
	make_file(host, g_name, sizeof(g_name));
	port_host_path("u:\\00000001\\profile", host, sizeof(host));
	make_file(host, "", 0);
	fill(7, PROFILE);
	sign(g_data, PROFILE, g_data + PROFILE);
	make_file(beside(host, ".port-new-00000abc"), g_data, PROFILE + MARK);
#ifdef __ELF__
	port_host_path("u:\\00000001", host, sizeof(host));
	host_age(host, 1000000000);
#else
	Sleep(PAST_MAKING_MS);
#endif
	g_scanned_until = seconds_now() + 3600;
	port_saves_start();
	g_scanned_until = 0;
	TEST_CHECK("XFindFirstSaveGame", "a first profile waiting beside an empty file survives cleanup",
		list() == 1 && read_back("u:\\00000001\\profile", PROFILE) == 7);
	XDeleteSaveGame("u:\\", g_name);
}

/* An interrupted rename leaves the new profile full of zeros and its signed
   replacement beside it. Recover the replacement before choosing which save to keep. */
static void waiting_name()
{
	char host[1100];
	CreateDirectoryA("u:\\00000001", NULL);
	CreateDirectoryA("u:\\00000002", NULL);
	port_host_path("u:\\00000001\\savename.old-00000002", host, sizeof(host));
	make_file(host, g_name, sizeof(g_name));
	port_host_path("u:\\00000002\\savename.port", host, sizeof(host));
	make_file(host, g_second_name, sizeof(g_second_name));
	for (DWORD number = 1; number <= 2; number++)
	{
		port_host_path(number == 1 ? "u:\\00000001\\profile" : "u:\\00000002\\profile", host, sizeof(host));
		fill(number, PROFILE);
		sign(g_data, PROFILE, g_data + PROFILE);
		make_file(number == 1 ? host : beside(host, ".port-new-00000abc"), g_data, PROFILE + MARK);
	}
	memset(g_data, 0, PROFILE + MARK);
	make_file(host, g_data, PROFILE + MARK);
	other_drive();
	TEST_CHECK("XFindFirstSaveGame", "a new name whose file waits beside zeros is the one that counts",
		list() == 1 && read_back("u:\\00000002\\profile", PROFILE) == 2 && GetFileAttributesA("u:\\00000001") == 0xFFFFFFFF);
	XDeleteSaveGame("u:\\", g_second_name);
}

/* The saves of two PCs in one folder. The game deletes a save by its name, so no two may have one. */
static const struct { const char *folder; const wchar_t *copied, *listed; } g_namesakes[] = {
	{"u:\\00000001", L"Profile: Halo0001", L"Profile: Halo0001"},
	{"u:\\00000002", L"Profile: Halo0001 2", L"Profile: Halo0001 2"},
	{"u:\\00000003", L"Profile: Halo0001", L"Profile: Halo0001 3"},
	{"u:\\00000004", L"Slayer: Halo0001", L"Slayer: Halo0001"},
	{"u:\\00000005", L"Profile: ABCDEFGHIJKLMNOP", L"Profile: ABCDEFGHIJKLMNOP"},
	{"u:\\00000006", L"Profile: ABCDEFGHIJKLMNOP", L"Profile: ABCDEFGHIJKLMN 2"}}; /* (the game keeps 16 letters) */
enum { NAMESAKES = sizeof(g_namesakes) / sizeof(g_namesakes[0]) };

/* whether the search gives these names in this order, and no more */
static bool namesakes_listed()
{
	XGAME_FIND_DATA data;
	int count = 0;
	bool good = true;
	HANDLE find = XFindFirstSaveGame("u:\\", &data);
	if (find == INVALID_HANDLE_VALUE)
		return false;
	do
	{
		int i = 0;
		while (count < NAMESAKES && data.szSaveGameName[i] && data.szSaveGameName[i] == g_namesakes[count].listed[i])
			i++;
		good = good && count < NAMESAKES && data.szSaveGameName[i] == g_namesakes[count].listed[i];
		count++;
	} while (XFindNextSaveGame(find, &data));
	XFindClose(find);
	return good && count == NAMESAKES;
}

/* a save's folder as a player's copying makes it; HOST: the host path of its profile */
static void copied_save(const char *folder, const wchar_t *name, char *host, int host_size)
{
	char path[300];
	int length = 0;
	while (name[length])
		length++;
	CreateDirectoryA(folder, NULL);
	sprintf(path, "%s\\savename.port", folder);
	port_host_path(path, host, host_size);
	make_file(host, name, length * sizeof(wchar_t));
	sprintf(path, "%s\\profile", folder);
	port_host_path(path, host, host_size);
	make_file(host, "words", 5);
}

/* Two saves whose names fill the game's record to its last letter, as only a damaged or a made-up one can: the number of
   the second has to fit in as well. */
static void saves_with_the_longest_name()
{
	XGAME_FIND_DATA data;
	const int room = sizeof(data.szSaveGameName) / sizeof(data.szSaveGameName[0]);
	wchar_t name[sizeof(data.szSaveGameName) / sizeof(data.szSaveGameName[0])];
	char host[1100];
	for (int i = 0; i < room - 1; i++)
		name[i] = i == room - 6 ? L':' : i == room - 5 ? L' ' : L'n';
	name[room - 1] = 0;
	copied_save("u:\\00000001", name, host, sizeof(host));
	copied_save("u:\\00000002", name, host, sizeof(host));
	HANDLE find = XFindFirstSaveGame("u:\\", &data);
	bool good = find != INVALID_HANDLE_VALUE && XFindNextSaveGame(find, &data) && data.szSaveGameName[room - 3] == ' ' &&
		data.szSaveGameName[room - 2] == '2' && data.szSaveGameName[room - 1] == 0;
	XFindClose(find);
	TEST_CHECK("XFindFirstSaveGame", "the number behind the longest name takes the place of its end", good);
	XDeleteSaveGame("u:\\", data.szSaveGameName);
	XDeleteSaveGame("u:\\", name);
}

static void saves_of_two_players()
{
	char host[1100];
	for (int i = 0; i < NAMESAKES; i++)
		copied_save(g_namesakes[i].folder, g_namesakes[i].copied, host, sizeof(host));
	copied_save("u:\\00000001 - Kopie", g_namesakes[0].copied, host, sizeof(host));
	TEST_CHECK("XFindFirstSaveGame", "of two saves with one name the second gets another", namesakes_listed());
	TEST_CHECK("XFindFirstSaveGame", "and has it from then on", namesakes_listed());
	XDeleteSaveGame("u:\\", g_namesakes[2].listed);
	TEST_CHECK("XDeleteSaveGame", "a delete of the second leaves the first", list() == NAMESAKES - 1 &&
		GetFileAttributesA("u:\\00000001\\profile") != 0xFFFFFFFF && GetFileAttributesA("u:\\00000003") == 0xFFFFFFFF);
	for (int i = 0; i < NAMESAKES; i++)
		XDeleteSaveGame("u:\\", g_namesakes[i].listed);
	const bool left = GetFileAttributesA("u:\\00000001 - Kopie\\profile") != 0xFFFFFFFF;
	XDeleteSaveGame("u:\\", g_namesakes[0].copied);
	TEST_CHECK("XFindFirstSaveGame", "a copy in a folder whose name is too long for the game stays as it is", left &&
		GetFileAttributesA("u:\\00000001 - Kopie") == 0xFFFFFFFF);
}

static void broken()
{
	retry_name();
	waiting_name();
	waiting_profile();
	strange_neighbours();
	lost_names();
	half_made_saves();
	saves_of_two_players();
	saves_with_the_longest_name();
#ifdef __ELF__
	strange_dates();
#endif
}
