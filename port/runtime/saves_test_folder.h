/* port/runtime/saves_test_folder.h tests how the game handles damaged,
   unfinished and copied saves in the "broken" mode of saves_test.cpp.
   Start with broken() for the order of the checks. They cover listing
   and recovery, creating and deleting saves beside damaged ones,
   duplicate and unusually long names, and save dates on Linux. */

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
		good = good && XCreateSaveGame("u:\\", g_second_name, CREATE_NEW, 0, folder, sizeof(folder)) != ERROR_SUCCESS &&
			list() == before + 1;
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

/* An interrupted rename whose new file is whole, but cannot be read at the next start: neither save may go for that. */
static void held_name()
{
	char host[1100];
	for (DWORD number = 1; number <= 2; number++)
	{
		CreateDirectoryA(number == 1 ? "u:\\00000001" : "u:\\00000002", NULL);
		port_host_path(number == 1 ? "u:\\00000001\\savename.old-00000002" : "u:\\00000002\\savename.port", host, sizeof(host));
		make_file(host, number == 1 ? g_name : g_second_name, number == 1 ? sizeof(g_name) : sizeof(g_second_name));
		port_host_path(number == 1 ? "u:\\00000001\\profile" : "u:\\00000002\\profile", host, sizeof(host));
		fill(number, PROFILE);
		sign(g_data, PROFILE, g_data + PROFILE);
		make_file(host, g_data, PROFILE + MARK);
	}
	other_drive();
	g_held = "/00000002/profile";
	list();
	unwatch();
	bool good = read_back("u:\\00000001\\profile", PROFILE) == 1 && read_back("u:\\00000002\\profile", PROFILE) == 2;
	TEST_CHECK("XFindFirstSaveGame", "a new name whose file another program holds: both saves stay until it can be read", good);
	good = list() == 1 && read_back("u:\\00000002\\profile", PROFILE) == 2 && GetFileAttributesA("u:\\00000001") == 0xFFFFFFFF;
	TEST_CHECK("XFindFirstSaveGame", "and then the new one counts", good);
	XDeleteSaveGame("u:\\", g_second_name);
}

static void broken()
{
	retry_name();
	waiting_name();
	held_name();
	waiting_profile();
	strange_neighbours();
	lost_names();
	half_made_saves();
#ifdef __ELF__
	strange_dates();
#endif
}
