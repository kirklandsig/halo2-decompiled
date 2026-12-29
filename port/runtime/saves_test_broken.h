/* port/runtime/saves_test_broken.h tests how the runtime handles damaged and
   unfinished saves, and a player's own files beside them, in the "broken"
   mode of saves_test.cpp.
   Start with broken() for the order of the checks. They cover damaged
   name files, unfinished profiles, interrupted renames, creating and
   deleting saves beside damaged ones, and save dates on Linux.
   See saves_test_names.h for duplicate names and the longest name. */

/* Write a test file directly on the host using its console path. */
static void make_console_file(const char *path, const void *bytes, unsigned int size)
{
	char host[1100];
	if (port_host_path(path, host, sizeof(host)) == 0)
		make_file(host, bytes, size);
}

/* Checks that a new save can be made, listed once and deleted beside each of
   these things. folder is made first, then file with size bytes. Where bytes is
   NULL the file is full of the letter a. A size of -1 makes file a folder. */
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
	char folder[256];
	for (const auto &entry : left)
	{
		int before;
		if (entry.folder)
			CreateDirectoryA(entry.folder, NULL);
		if (entry.size < 0)
			CreateDirectoryA(entry.file, NULL);
		else if (entry.file)
		{
			memset(g_back, 'a', sizeof(g_back));
			make_console_file(entry.file, entry.bytes ? (const void *)entry.bytes : g_back, entry.size);
		}
		/* Wait until the runtime can rule out a save still being made by another program. */
		if (entry.folder)
			Sleep(PAST_MAKING_MS);
		before = list();
		bool good = XCreateSaveGame("u:\\", g_other_name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS &&
			list() == before + 1;
		good = good && XCreateSaveGame("u:\\", g_other_name, CREATE_NEW, 0, folder, sizeof(folder)) != ERROR_SUCCESS &&
			list() == before + 1;
		XDeleteSaveGame("u:\\", g_other_name);
		TEST_CHECK("XCreateSaveGame", entry.what, good && list() == before);
		if (entry.file && entry.size >= 0)
			DeleteFileA(entry.file);
		else if (entry.file)
			RemoveDirectoryA(entry.file);
		if (entry.folder)
		{
			DeleteFileA("u:\\00000001\\profile");
			RemoveDirectoryA(entry.folder);
		}
	}
}

/* A save whose name is empty or cut off before the first complete letter stays off the list.
   A new save must leave its profile in place. */
static void lost_names()
{
	char folder[256];
	static const struct { const char *what, *bytes; int size; } lost[] = {
		{"a save whose name is lost: an empty file", "", 0},
		{"a save whose name is lost: zeros", "\0\0\0\0\0\0\0\0", 8},
		{"a save whose name is lost: half a letter", "P", 1}};
	for (const auto &entry : lost)
	{
		CreateDirectoryA("u:\\00000001", NULL);
		make_console_file("u:\\00000001\\profile", "words", 5);
		make_console_file("u:\\00000001\\savename.port", entry.bytes, entry.size);
		bool good = list() == 0 && XCreateSaveGame("u:\\", g_other_name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS &&
			strstr(folder, "00000002") != NULL && list() == 1;
		XDeleteSaveGame("u:\\", g_other_name);
		good = good && list() == 0 && is_there("u:\\00000001\\profile");
		TEST_CHECK("XFindFirstSaveGame", entry.what, good);
		DeleteFileA("u:\\00000001\\savename.port");
		DeleteFileA("u:\\00000001\\profile");
		RemoveDirectoryA("u:\\00000001");
	}
}

/* Checks which saves are in the list while their profile may still be empty, and that the name of one that is not
   can be used again. size is the profile's length. picture is the end of the picture's file name, behind SaveImage.xbx.
   made is the folder's timestamp, or zero for a save another program may still be writing. saves is the expected list
   size. */
static void half_made_saves()
{
	static const long long FUTURE_SAVE_TIME = 4000000000ll;
	char folder[256], host[1100];
	static const struct { const char *what; int size; long long made; int saves; const char *picture; } half[] = {
		{"a save that was being made when the program ended is none", 0, OLD_SAVE_TIME, 0, ""},
		{"the same with its picture still to be put in its place is none", 0, OLD_SAVE_TIME, 0, ".port-whole"},
		{"the same in a folder whose time is ahead of the PC's clock is none", 0, FUTURE_SAVE_TIME, 0, ""},
		{"the same with its file written is one", 5, OLD_SAVE_TIME, 1, ""},
		{"a save another program is making now is one", 0, 0, 1, ""}};
	for (const auto &one : half)
	{
		CreateDirectoryA("u:\\00000001", NULL);
		make_console_file("u:\\00000001\\savename.port", g_other_name, sizeof(g_other_name) - sizeof(g_other_name[0]));
		make_console_file("u:\\00000001\\profile", "words", one.size);
		port_host_path("u:\\00000001\\SaveImage.xbx", host, sizeof(host));
		make_file(beside(host, one.picture), "picture", 7);
#ifdef __ELF__
		port_host_path("u:\\00000001", host, sizeof(host));
		if (one.made)
			host_age(host, one.made);
#else
		if (one.made && !one.size)
			Sleep(PAST_MAKING_MS); /* (Windows's C library sets no folder's time) */
#endif
		bool good = list() == one.saves && (!one.made || list() == one.saves);
		for (int again = 0; !good && !one.made && again < 20; again++)
		{
			/* Refresh the folder's timestamp in case the test outlasts the wait for a new profile. */
			CreateDirectoryA("u:\\00000001\\now", NULL);
			RemoveDirectoryA("u:\\00000001\\now");
			good = list() == one.saves;
		}
		/* The name is free exactly when the old save is absent from the list. */
		if (one.made)
			good = good &&
				(XCreateSaveGame("u:\\", g_other_name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS)
					== !one.saves &&
				list() == 1;
		XDeleteSaveGame("u:\\", g_other_name);
		TEST_CHECK("XFindFirstSaveGame", one.what, good && (!one.made || list() == 0));
		DeleteFileA("u:\\00000001\\SaveImage.xbx");
		DeleteFileA("u:\\00000001\\SaveImage.xbx.port-whole");
		DeleteFileA("u:\\00000001\\savename.port");
		DeleteFileA("u:\\00000001\\profile");
		RemoveDirectoryA("u:\\00000001");
	}
}

#ifdef __ELF__
/* Checks the year that the game sees of saves from a PC whose clock was wrong. seconds is the start of that year.
   The folder's time is 40 days later, so that the local time is in the same year everywhere. */
static void strange_dates()
{
	char folder[256], host[1100];
	static const struct { const char *what; long long seconds; int year; } dates[] = {{"a save of 1970", 0, 1970},
		{"a save of 1960", -315619200, 1960}, {"a save of 2040", 2208988800ll, 2040}, {"a save of 2110", 4417977600ll, 2110}};
	for (const auto &date : dates)
	{
		XGAME_FIND_DATA data;
		SYSTEMTIME time;
		FILETIME local;
		memset(&time, 0, sizeof(time));
		XCreateSaveGame("u:\\", g_other_name, OPEN_ALWAYS, 0, folder, sizeof(folder));
		port_host_path(folder, host, sizeof(host));
		host_age(host, date.seconds + 40 * 86400);
		HANDLE find = XFindFirstSaveGame("u:\\", &data);
		TEST_CHECK("XFindFirstSaveGame", date.what, find != INVALID_HANDLE_VALUE &&
			FileTimeToLocalFileTime(&data.wfd.ftLastWriteTime, &local) && FileTimeToSystemTime(&local, &time) &&
			time.wYear == date.year);
		XFindClose(find);
	}
}
#endif

/* Checks that a search retries an interrupted rename's recovery after the first attempt
   to restore the old save's name fails. */
static void retry_name()
{
	CreateDirectoryA("u:\\00000001", NULL);
	make_console_file("u:\\00000001\\profile", "words", 5);
	make_console_file("u:\\00000001\\savename.old-00000002", g_name, sizeof(g_name));
	g_refuse_name = 1;
	const bool hidden = list() == 0;
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a scanner lets go of an interrupted rename after the first search",
		hidden && list() == 1);
	XDeleteSaveGame("u:\\", g_name);
}

/* Write a signed, numbered profile directly to the host path. */
static void make_signed_profile(const char *path, DWORD number)
{
	fill(number, PROFILE);
	sign(g_data, PROFILE, g_data + PROFILE);
	make_file(path, g_data, PROFILE + MARK);
}

/* Check that startup cleanup preserves a first profile while another program
   holds its signed replacement. Once the program lets go, a search must
   recover the signed profile in place of the empty file. */
static void waiting_profile()
{
	char host[1100];
	CreateDirectoryA("u:\\00000001", NULL);
	make_console_file("u:\\00000001\\savename.port", g_name, sizeof(g_name));
	port_host_path("u:\\00000001\\profile", host, sizeof(host));
	/* Keep the empty file's path as the base for its signed replacement. */
	make_file(host, "", 0);
	make_signed_profile(beside(host, g_other_suffix), 7);
#ifdef __ELF__
	port_host_path("u:\\00000001", host, sizeof(host));
	host_age(host, OLD_SAVE_TIME);
#else
	Sleep(PAST_MAKING_MS);
#endif
	g_scanned_until = seconds_now() + SCANNER_HOLD_SECONDS;
	port_saves_start();
	g_scanned_until = 0;
	TEST_CHECK("XFindFirstSaveGame", "a first profile waiting beside an empty file survives cleanup",
		list() == 1 && read_back("u:\\00000001\\profile", PROFILE) == 7);
	XDeleteSaveGame("u:\\", g_name);
}

/* Make the two saves left by an interrupted rename. Leave the second
   profile's final path in host even if its signed file still has a suffix. */
static void make_interrupted_rename(const char *suffix, char (&host)[1100])
{
	CreateDirectoryA("u:\\00000001", NULL);
	CreateDirectoryA("u:\\00000002", NULL);
	make_console_file("u:\\00000001\\savename.old-00000002", g_name, sizeof(g_name));
	make_console_file("u:\\00000002\\savename.port", g_other_name, sizeof(g_other_name));
	port_host_path("u:\\00000001\\profile", host, sizeof(host));
	make_signed_profile(host, 1);
	port_host_path("u:\\00000002\\profile", host, sizeof(host));
	make_signed_profile(beside(host, suffix), 2);
}

/* Return true if the search lists one save, the new profile reads back and the old folder is gone. */
static bool only_new_save_remains()
{
	return list() == 1 && read_back("u:\\00000002\\profile", PROFILE) == 2 && !is_there("u:\\00000001");
}

/* An interrupted rename leaves the new profile full of zeros and its signed
   replacement beside it. Recover the replacement before choosing which save to keep. */
static void waiting_name()
{
	char host[1100];
	make_interrupted_rename(g_other_suffix, host);
	memset(g_data, 0, PROFILE + MARK);
	make_file(host, g_data, PROFILE + MARK);
	other_drive();
	TEST_CHECK("XFindFirstSaveGame", "a new name whose file waits beside zeros is the one that counts",
		only_new_save_remains());
	XDeleteSaveGame("u:\\", g_other_name);
}

/* An interrupted rename whose new file is whole but cannot be read when the next search retries recovery.
   Neither save may go for that. */
static void held_name()
{
	char host[1100];
	make_interrupted_rename("", host);
	other_drive();
	g_held_suffix = "/00000002/profile";
	list();
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a new name whose file another program holds: both saves stay until it can be read",
		read_back("u:\\00000001\\profile", PROFILE) == 1 && read_back("u:\\00000002\\profile", PROFILE) == 2);
	TEST_CHECK("XFindFirstSaveGame", "and then the new one counts", only_new_save_remains());
	XDeleteSaveGame("u:\\", g_other_name);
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
