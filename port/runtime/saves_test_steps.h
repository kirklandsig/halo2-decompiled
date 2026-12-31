/* port/runtime/saves_test_steps.h tests how a save survives repeated changes
   and failures in the steps mode of saves_test.cpp. Start with steps() at
   the end of this file for the order of the checks. Each check uses the
   save that the previous check leaves behind. */

#ifndef __ELF__
enum { SAVE_HOLD_MS = 400 };

static DWORD WINAPI let_go_later(void *held)
{
	Sleep(SAVE_HOLD_MS);
	NtClose(held);
	return 0;
}
#endif

enum { BYTES_PER_WRITER = 1024 };

/* Write BYTES_PER_WRITER bytes one at a time. Stop if a write fails or writes
   no byte. Both writers share one position in the save being rewritten in memory. */
static DWORD WINAPI write_bytes(void *file)
{
	DWORD done;
	for (int i = 0; i < BYTES_PER_WRITER; ++i)
		if (!WriteFile(file, "a", 1, &done, NULL) || done != 1)
			break;
	return 0;
}

/* the campaign that lies there: save_campaign wrote it with this number */
static DWORD g_number = 1;

/* A side file takes the name .port-whole first, then the save's final name (saves.c). */
enum { RENAMES_PER_SAVE = 2 };

static void two_saves()
{
	watch();
	bool good = save_campaign(g_number);
	TEST_CHECK("CloseHandle", "a first save is whole", good && campaign_is(g_number));
	TEST_CHECK("CloseHandle", "a first save is on the disk when its close is done", !g_writes_since_flush);
	watch();
	good = save_campaign(++g_number) && campaign_is(g_number);
	TEST_CHECK("CloseHandle", "a second save is whole", good);
	TEST_CHECK("CloseHandle", "it is on the disk before it is renamed, and then takes the first one's name",
		!g_writes_since_flush && g_renames == RENAMES_PER_SAVE && !g_renamed_not_flushed && !left_over());
}

/* Four writes copy the old save and one writes the blank header before the campaign body. */
enum { CAMPAIGN_BODY_WRITE = 6 };

static void failing_disk()
{
	watch();
	g_fail_write = CAMPAIGN_BODY_WRITE;
	const bool good = save_campaign(g_number + 1);
	unwatch();
	TEST_CHECK("WriteFile", "the disk is full in the middle: the game is told, the save before stays", !good && campaign_is(g_number) &&
		!left_over());
	watch();
	g_fail_flush = true;
	save_campaign(g_number + 1);
	unwatch();
	TEST_CHECK("CloseHandle", "the disk says only at the end that it failed: the save before stays", campaign_is(g_number) && !left_over());
}

static void empty_write()
{
	DWORD written = 1;
	watch();
	HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_EXISTING, 0);
	g_empty_write = true;
	const bool good = WriteFile(file, g_back, HEADER, &written, NULL) != 0;
	CloseHandle(file);
	TEST_CHECK("WriteFile", "a write of no bytes stops and keeps the old save",
		!g_empty_write && !good && !written && campaign_is(g_number) && !left_over());
	unwatch();
}

static void failed_flush()
{
	watch();
	HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_EXISTING, 0);
	const bool good = put(file, 0, g_data, HEADER);
	g_fail_flush = true;
	FlushFileBuffers(file);
	g_fail_flush = false;
	CloseHandle(file);
	unwatch();
	TEST_CHECK("FlushFileBuffers", "a disk error before the close keeps the old save even if the close succeeds",
		good && campaign_is(g_number) && !left_over());
}

static void no_room_for_a_name()
{
	static const WCHAR name[] = {'n', 'o', ' ', 'r', 'o', 'o', 'm', 0};
	char folder[260];
	const int before = list();
	watch();
	host_error(0);
	g_empty_write = true;
	const DWORD result = XCreateSaveGame("u:\\", name, CREATE_NEW, 0, folder, sizeof(folder));
	const bool refused = !g_empty_write && result == (HOST_ERROR_BIT | HOST_NO_ROOM);
	unwatch();
	TEST_CHECK("XCreateSaveGame", "no room for a new save's name: the game is told so, and nothing of the save stays",
		refused && list() == before && !left_over() &&
		XCreateSaveGame("u:\\", name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS && list() == before + 1);
	XDeleteSaveGame("u:\\", name);
}

static void two_writers()
{
	watch();
	g_room = 0;
	HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_EXISTING, 0);
	HANDLE thread = CreateThread(NULL, 0, write_bytes, file, 0, NULL);
	write_bytes(file);
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
	TEST_CHECK("WriteFile", "two writers in place advance the position once for each byte",
		SetFilePointer(file, 0, NULL, FROM_CURRENT_POSITION) == 2 * BYTES_PER_WRITER);
	/* The preceding campaign_is check leaves the original campaign in g_back. Undo both writers' changes. */
	put(file, 0, g_back, 2 * BYTES_PER_WRITER);
	CloseHandle(file);
	unwatch();
}

static void no_second_file()
{
	watch();
	g_room = 0;
	const bool good = save_campaign(++g_number);
	unwatch();
	TEST_CHECK("CreateFileA", "no room for a second file: the save is written in place", good && campaign_is(g_number) && !left_over());
}

/* the room kept for a second file: its name on the disk */
static const char *kept_room()
{
	static char room[1100];
	port_host_path("u:\\port~saves.room", room, sizeof(room));
	return room;
}

static void saves_with_kept_room()
{
	const char *room = kept_room();
	bool good = true;
	port_saves_start();
	TEST_CHECK("XMountSecondaryUtilityDrive", "the start keeps room for a second file", host_there(room));
	for (int i = 0; i < 3; i++)
	{
		watch();
		g_room = 0;
		good = good && save_campaign(++g_number) && g_renames == RENAMES_PER_SAVE &&
			campaign_is(g_number) && !left_over() && host_there(room);
		unwatch();
	}
	TEST_CHECK("CreateFileA", "a full disk with that room: the save is written beside the old one, again and again", good);
}

/* Checks when startup sets aside room for a campaign and when it gives that room back.
   The reserve must never cause the game's full disk warning at sign-in. */
static void how_much_is_kept()
{
	const char *room = kept_room();
	const unsigned long sign_in_bytes = 0x464000, initial_free_bytes = 0x7fff0000;
	const unsigned long kept = RESERVE_BYTES, some = 0x10000;
	static const struct { const char *what; unsigned long room; bool there, after; } rooms[] = {
		{"with the game's own room there is some to keep", sign_in_bytes + kept + some, false, true},
		{"a disk without both: the game has it", sign_in_bytes + kept - some, false, false},
		{"with too little for the game anyway, the save has it", sign_in_bytes - some, false, true},
		{"no room for either", kept - some, false, false},
		{"kept, and the game has its own beside it", sign_in_bytes + some, true, true},
		{"kept, and the game misses it: given back", sign_in_bytes - some, true, false},
		{"kept, and too little for the game with it", sign_in_bytes - kept - some, true, true}};
	g_disk_named = true;
	for (const auto &entry : rooms)
	{
		g_disk_room = initial_free_bytes;
		DeleteFileA("u:\\port~saves.room");
		if (entry.there)
			port_saves_start();
		const bool good = host_there(room) == entry.there;
		g_disk_room = entry.room;
		port_saves_start();
		TEST_CHECK("XMountSecondaryUtilityDrive", entry.what, good && host_there(room) == entry.after);
	}
	g_disk_named = false;
	port_saves_start();
}

static void first_save_with_kept_room()
{
	const char *room = kept_room();
	watch();
	g_room = 0;
	DeleteFileA(g_campaign);
	const bool good = host_there(room) && save_campaign(++g_number) && campaign_is(g_number);
	unwatch();
	TEST_CHECK("WriteFile", "and a campaign's first save has it too", good && !left_over());
	HOST_UNLINK(__real_)(room);
}

/* After the side file has been opened, the disk fills and there is no reserve to release. */
static void no_room_to_append()
{
	HOST_UNLINK(__real_)(kept_room());
	watch();
	const HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_EXISTING);
	g_filled = true;
	DWORD written = 1;
	const bool full = SetFilePointer(file, 0, NULL, FILE_END) == CAMPAIGN + MARK &&
		!WriteFile(file, "x", 1, &written, NULL) && !written && GetLastError() == (HOST_ERROR_BIT | HOST_NO_ROOM);
	CloseHandle(file);
	unwatch();
	TEST_CHECK("WriteFile", "a full disk with no reserve reports the write error and keeps the old save",
		full && campaign_is(g_number) && !left_over());
}

#ifdef __ELF__
/* The disk accepts the length but has no space for the extra byte. */
static void no_room_to_extend_a_save()
{
	const DWORD length = CAMPAIGN + MARK + 1;
	HOST_UNLINK(__real_)(kept_room());
	watch();
	const HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_EXISTING);
	g_filled = true;
	const bool full = SetFilePointer(file, length, NULL, FILE_BEGIN) == length &&
		!SetEndOfFile(file) && GetLastError() == (HOST_ERROR_BIT | HOST_NO_ROOM);
	CloseHandle(file);
	unwatch();
	TEST_CHECK("SetEndOfFile", "a full disk with no reserve refuses the new length and keeps the old save",
		full && campaign_is(g_number) && !left_over());
}
#endif

static void refused_names()
{
	watch();
	g_refuse_name = g_refuse_whole = 4;
	bool good = save_campaign(++g_number);
	TEST_CHECK("CloseHandle", "the names refused for a moment: the save is there", good &&
		g_renames == RENAMES_PER_SAVE && campaign_is(g_number) && !left_over());
	watch();
	g_refuse_name = -1;
	good = save_campaign(++g_number);
	unwatch();
	TEST_CHECK("CloseHandle", "the save's name refused for good: written in place, whole", good && campaign_is(g_number) && !left_over());
	watch();
	g_refuse_name = g_refuse_whole = -1;
	good = save_campaign(++g_number);
	unwatch();
	TEST_CHECK("CloseHandle", "both names refused for good: written in place, whole", good && campaign_is(g_number) && !left_over());
}

/* A save that cannot be read just now is written in place. When that fails with nothing written, the save must still be
   there. A file also counts as a save's when the runtime cannot tell whether savename.port lies beside it. It is then
   written beside the old one. */
static void save_held_from_reading()
{
	watch();
	g_held_suffix = "/auxilary.bin";
	g_held_from_reading = true;
	g_empty_write = true;
	const bool good = !save_campaign(g_number + 1) && !g_empty_write;
	unwatch();
	TEST_CHECK("CloseHandle", "a save that cannot be read, and then not be written: it stays as it was", good &&
		campaign_is(g_number) && !left_over());
	watch();
	g_refused_status_suffix = "/savename.port";
	const bool beside_it = save_campaign(++g_number) && g_renames == RENAMES_PER_SAVE;
	unwatch();
	TEST_CHECK("CloseHandle", "a file that may be a save's is written beside the old one", beside_it && campaign_is(g_number));
}

/* A newer save that an ended program left waits in a numbered file, and the game begins the next one without having seen
   it. Where that one fails, the newer save must still be there. */
static void next_save_beside_a_newer_one()
{
	bool good = save_campaign(g_number + 1) && HOST_RENAME(__real_)(g_campaign_host, beside(g_campaign_host, g_other_suffix)) == 0 &&
		save_campaign(g_number);
	host_age(g_campaign_host, OLD_SAVE_TIME);
	host_age(beside(g_campaign_host, g_other_suffix), OLD_SAVE_TIME + 100);
	watch();
	g_fail_write = CAMPAIGN_BODY_WRITE;
	good = good && !save_campaign(g_number + 2);
	unwatch();
	TEST_CHECK("CreateFileA", "a newer save that waits is there until the next one is whole", good && list() == 1 &&
		campaign_is(++g_number) && !left_over());
}

/* Checks that the new save stays readable when another program prevents both renaming
   and copying it over the old one at close, and that it takes its place once released. */
static void save_held_by_another()
{
	watch();
	HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_ALWAYS, 0);
	BYTE mark[MARK];
	fill(++g_number, CAMPAIGN);
	sign(g_data, CAMPAIGN, mark);
	const bool good = put(file, 0, g_data, CAMPAIGN) && put(file, CAMPAIGN, mark, MARK);
	g_refuse_name = -1;
	g_refuse_open = true;
	CloseHandle(file);
	TEST_CHECK("CreateFileA", "a save held by another program: the new one is kept beside it, and is what the game reads",
		good && host_there(beside(g_campaign_host, ".port-whole")) && campaign_is(g_number));
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "let go again, the new one is in its place", list() == 1 && !left_over() &&
		campaign_is(g_number));
}

/* Write the campaign and its signature under the name they have just before the final rename.
   As in read_back(), size excludes the signature. */
static void write_whole_campaign(const BYTE (&campaign)[CAMPAIGN + MARK], DWORD size = CAMPAIGN)
{
	make_file(beside(g_campaign_host, ".port-whole"), campaign, size + MARK);
}

/* Leave a complete copy beside a campaign cut short during a write in place. */
static void make_interrupted_save(const BYTE (&older)[CAMPAIGN + MARK])
{
	write_whole_campaign(older);
	make_file(g_campaign_host, "cut", 3);
}

static bool is_there(const char *path); /* saves_test_names.h */

/* Check how the runtime recovers a save from its complete .port-whole copy.
   The program can stop between the last steps of a save, or the system can
   remove the old name first. The copy must survive a failed write in place.
   It must never bring back an older save after a successful write or deletion. */
static void ended_between_its_steps()
{
	static BYTE older[CAMPAIGN + MARK];
	DWORD got = 0;
	HANDLE file = test_open(g_campaign, GENERIC_READ, OPEN_EXISTING, 0);
	ReadFile(file, older, sizeof(older), &got, NULL);
	CloseHandle(file);
	HOST_RENAME(__real_)(g_campaign_host, beside(g_campaign_host, ".port-whole"));
	TEST_CHECK("XFindFirstSaveGame", "a save under its second name alone is found", list() == 1 &&
		GetFileAttributesA(g_campaign) == FILE_ATTRIBUTE_NORMAL && campaign_is(g_number) && !left_over());
	make_interrupted_save(older);
	TEST_CHECK("XCreateSaveGame", "a save cut while it was written in place is whole again", open_save(OPEN_EXISTING) &&
		!left_over() && campaign_is(g_number));
	/* Refuse the rename and fail the flush of the in-place write. The waiting copy must survive. */
	make_interrupted_save(older);
	watch();
	g_room = 0;
	g_refuse_name = -1;
	g_fail_flush = true;
	const bool written = save_campaign(g_number + 1);
	unwatch();
	TEST_CHECK("CloseHandle", "a failed write in place leaves the waiting save intact",
		written && campaign_is(g_number) && !left_over());
	write_whole_campaign(older);
	watch();
	g_room = 0;
	g_refuse_name = -1;
	const bool good = save_campaign(++g_number);
	unwatch();
	list();
	TEST_CHECK("CreateFileA", "a save written in place is not replaced by an older one", good && campaign_is(g_number) && !left_over());
	write_whole_campaign(older);
	g_held_suffix = ".port-whole";
	g_block_rename_and_delete = true;
	TEST_CHECK("DeleteFileA", "a held replacement stops a delete", !DeleteFileA(g_campaign) &&
		host_there(g_campaign_host) && host_there(beside(g_campaign_host, ".port-whole")));
	unwatch();
	TEST_CHECK("DeleteFileA", "a file that is deleted does not come back", DeleteFileA(g_campaign) && list() == 1 &&
		!is_there(g_campaign) && !left_over());
	save_campaign(++g_number);
}

/* Checks that the save opens at its expected size and no empty file is made while the disk cannot tell whether a newer
   file waits beside it, as on a server that was away for a moment. Opens still work while status requests fail.
   The game opens a campaign to read with OPEN_ALWAYS, which makes the file where there is none. The next save still has
   to be written beside the old one. */
static void newer_file_not_told_of()
{
	watch();
	g_refused_status_suffix = ".port-whole";
	const HANDLE file = test_open(g_campaign, GENERIC_READ, OPEN_ALWAYS, 0);
	const bool read = file != INVALID_HANDLE_VALUE && GetFileSize(file, NULL) == CAMPAIGN + MARK;
	CloseHandle(file);
	const bool made = left_over() != 0;
	const bool beside_it = save_campaign(++g_number) && g_renames == RENAMES_PER_SAVE;
	unwatch();
	TEST_CHECK("CreateFileA", "a newer file that the disk cannot tell of just now: the save is read, and no empty one is made",
		read && !made);
	TEST_CHECK("CreateFileA", "and the next save is written beside the old one", beside_it && list() == 1 && !left_over() &&
		campaign_is(g_number));
}

static const char g_recent_suffix[] = ".port-new-00000abd";

/* The next save removes an old partial file but leaves a recent one that another program may still be writing. */
static void left_by_ended_programs()
{
	make_file(beside(g_campaign_host, g_other_suffix), "half", 4);
	host_age(beside(g_campaign_host, g_other_suffix), OLD_SAVE_TIME);
	make_file(beside(g_campaign_host, g_recent_suffix), "half", 4);
	const bool good = campaign_is(g_number) && save_campaign(++g_number) && campaign_is(g_number);
	TEST_CHECK("CloseHandle", "an old second file is of no account and goes at the next save, another program's stays", good &&
		!host_there(beside(g_campaign_host, g_other_suffix)) && host_there(beside(g_campaign_host, g_recent_suffix)));
}

#ifdef __ELF__
static void rights_and_links()
{
	char aim[1100], found[1100];
	/* access tells only whether this test's own user may write the new file, not which permission bits it has */
	chmod(g_campaign_host, 0640);
	bool good = save_campaign(++g_number) && campaign_is(g_number);
	TEST_CHECK("CloseHandle", "the user can still write the file", good && access(g_campaign_host, HOST_WRITE_ACCESS) == 0);
	test_copy(aim, beside(g_campaign_host, ".elsewhere"));
	HOST_RENAME(__real_)(g_campaign_host, aim);
	symlink(aim, g_campaign_host);
	good = save_campaign(++g_number) && campaign_is(g_number);
	const int length = readlink(g_campaign_host, found, sizeof(found));
	TEST_CHECK("CloseHandle", "a link to a file elsewhere stays one", good && length == (int)test_length(aim));
	HOST_UNLINK(__real_)(g_campaign_host);
	HOST_RENAME(__real_)(aim, g_campaign_host);
}
#else
/* Open the old save for reading with the other program's sharing rules. */
static void *hold_save(const unsigned short *wide, unsigned long share)
{
	return CreateFileW(wide, GENERIC_READ, share, NULL, OPEN_EXISTING, 0, NULL);
}

/* Tests saving while a second Windows handle holds the old save briefly or throughout the save.
   The handles allow both reads and writes, reads alone or neither. None allows the file to be renamed or deleted. */
static void save_open_elsewhere()
{
	static const struct { unsigned long share; bool good; const char *moment, *always; } others[] = {
		{FILE_SHARE_READ | HOST_SHARE_WRITE, true, "a save another program holds for a moment is replaced",
			"one it holds for good is written in place"},
		{FILE_SHARE_READ, true, "the same, held against writing", "held for good, the new one is what the game reads"},
		{0, false, "the same, held against all", "held for good, the game is told"}};
	unsigned short wide[1100];
	void *held, *thread;
	port_host_wide_name(g_campaign_host, wide, 1100);
	for (const auto &other : others)
	{
		held = hold_save(wide, other.share);
		thread = CreateThread(NULL, 0, let_go_later, held, 0, NULL);
		bool good = save_campaign(++g_number) && campaign_is(g_number);
		TEST_CHECK("CloseHandle", other.moment, good);
		WaitForSingleObject(thread, INFINITE);
		CloseHandle(thread);
		held = hold_save(wide, other.share);
		good = save_campaign(++g_number);
		TEST_CHECK("CloseHandle", other.always, good == other.good && (!good || campaign_is(g_number)));
		NtClose(held);
		if (!good)
			g_number--;
		TEST_CHECK("XFindFirstSaveGame", "and when that program has ended", list() == 1 && campaign_is(g_number) &&
			!host_there(beside(g_campaign_host, ".port-whole")));
	}
}
#endif

/* a save that came back from a backup with its files and folders marked against writing: the next one takes its place */
static void marked_save()
{
	char folder[sizeof(g_profile_host)];
	copy_save_host_folder(folder);
	chmod(g_campaign_host, 0444);
	bool good = save_campaign(++g_number) && campaign_is(g_number);
	TEST_CHECK("CloseHandle", "a save marked against writing, as from a backup, takes the next one", good);
	chmod(g_campaign_host, 0444);
	chmod(folder, 0555);
	other_drive();
	list();
	good = save_campaign(++g_number) && campaign_is(g_number);
	TEST_CHECK("CloseHandle", "the same with its folder marked too", good);
	chmod(folder, 0755);
	chmod(g_campaign_host, 0644);
}

static void profile()
{
	DWORD own = 1;
	const bool good = save_profile(own) && save_profile(++own) && read_back(g_profile, PROFILE) == own;
	TEST_CHECK("CloseHandle", "a profile is written in the same way", good);
}

/* Delete the unfinished save and return true if the original save is back with the profile and the campaign of these
   numbers. HOLD_NAMES: another program holds the old name meanwhile. */
static bool delete_unfinished_save(DWORD profile, DWORD campaign, bool hold_names)
{
	const bool renamed = rename_save(g_name, g_other_name, 0, true);
	g_hold_names = hold_names;
	XDeleteSaveGame("u:\\", g_other_name);
	g_hold_names = false;
	return renamed && list() == 1 && open_save(OPEN_EXISTING) &&
		read_back(g_profile, PROFILE) == profile && campaign_is(campaign);
}

/* Finish the new profile and check that the old profile disappears. */
static bool finish_rename(const wchar_t *to, DWORD number, const char *old)
{
	return open_save(OPEN_EXISTING, to) && save_profile(number) && !host_there(old);
}

static void new_name_for_a_save()
{
	const DWORD kept = g_number, last_profile = 4;
	bool good = rename_save(g_name, g_other_name, 3) && list() == 1 &&
		!open_save(OPEN_EXISTING) && open_save(OPEN_EXISTING, g_other_name) &&
		read_back(g_profile, PROFILE) == 3 && campaign_is(kept);
	TEST_CHECK("XDeleteSaveGame", "a save with a new name is there once, with its campaign", good);
#ifdef __ELF__
	TEST_CHECK("SetEndOfFile", "a length set takes its room on the disk", g_reserved > 0);
#endif

	/* Skip the final profile write. The old save must stay on disk but disappear from the list. */
	char old[1100];
	test_copy(old, g_profile_host);
	good = rename_save(g_other_name, g_name, 0, true);
	other_drive();
	good = good && list() == 1 && !open_save(OPEN_EXISTING, g_other_name) && host_there(old);
	TEST_CHECK("XDeleteSaveGame", "the old one stays on the disk until the new one's file is written, but not in the list", good);
	good = finish_rename(g_name, last_profile, old) && read_back(g_profile, PROFILE) == last_profile;
	TEST_CHECK("CloseHandle", "and goes then", good && list() == 1);
	TEST_CHECK("XDeleteSaveGame", "a new name that was never written goes: the old save is back",
		delete_unfinished_save(last_profile, kept, false));
	TEST_CHECK("XDeleteSaveGame", "the old name held for a moment then: it is back at the next search",
		delete_unfinished_save(last_profile, kept, true));
}

/* Interrupt a rename while the selected operation is blocked. Return true
   if the rename began and the old profile is still on disk. The save FROM
   must be the open one. OLD receives the host path of its profile and needs
   as much room as g_profile_host. */
static bool interrupt_rename(const wchar_t *from, const wchar_t *to, bool &blocked, char *old)
{
	test_copy(old, g_profile_host);
	blocked = true;
	const bool kept = rename_save(from, to, 0, true) && host_there(old);
	blocked = false;
	return kept;
}

/* Check that the old save stays until the new profile is complete and then
   disappears. Another program can hold the old name or the new file when
   the game asks to delete the old save. The disk can also refuse to list
   the new folder at that point. */
static void new_name_beside_a_hold()
{
	char old[1100];
	open_save(OPEN_EXISTING);
	bool good = interrupt_rename(g_name, g_other_name, g_old_name_held, old);
	good = good && finish_rename(g_other_name, 5, old) && list() == 1;
	TEST_CHECK("XDeleteSaveGame",
		"the old name held for a moment: the old save goes all the same, once the new one is whole", good);

	open_save(OPEN_EXISTING, g_other_name);
	good = interrupt_rename(g_other_name, g_name, g_new_file_held, old);
	/* Even after a failed check, try to leave this profile open for the next rename. */
	good = finish_rename(g_name, 4, old) && good;
	TEST_CHECK("XDeleteSaveGame", "the new file held for a moment: the old save stays until the new one is whole", good &&
		list() == 1 && read_back(g_profile, PROFILE) == 4);

	good = interrupt_rename(g_name, g_other_name, g_new_folder_unlisted, old);
	good = finish_rename(g_other_name, 5, old) && good && list() == 1 && read_back(g_profile, PROFILE) == 5;
	TEST_CHECK("XDeleteSaveGame", "the new folder not to be listed for a moment: the old save stays as long", good &&
		rename_save(g_other_name, g_name, 4));
}

/* Another program holds the old campaign as the game wants to copy it, and the game renames the save without it. The
   campaign has to come along before the old save goes. */
static void new_name_beside_a_held_campaign()
{
	char old[1100];
	const DWORD kept = g_number;
	open_save(OPEN_EXISTING);
	bool good = interrupt_rename(g_name, g_other_name, g_old_campaign_held, old);
	good = good && open_save(OPEN_EXISTING, g_other_name) && !is_there(g_campaign);
	good = finish_rename(g_other_name, 5, old) && good && list() == 1 && campaign_is(kept);
	TEST_CHECK("XDeleteSaveGame", "the old campaign held as the game copies it: it comes along", good);

	good = interrupt_rename(g_other_name, g_name, g_old_campaign_held, old);
	g_held_suffix = "/auxilary.bin";
	g_block_rename_and_delete = true;
	good = open_save(OPEN_EXISTING, g_name) && save_profile(4) && list() == 1 && host_there(old) && good;
	unwatch();
	CloseHandle(test_open(g_campaign, GENERIC_READ, OPEN_ALWAYS, 0)); /* (the game looks for one, and so makes an empty file) */
	good = good && list() == 1 && !host_there(old) && campaign_is(kept) && read_back(g_profile, PROFILE) == 4;
	TEST_CHECK("XFindFirstSaveGame", "held for longer: the old save stays until the campaign can come along", good);

	/* An older campaign can still be there under its second name, if another program held it while a later save took its
	   place. Now a program holds both as the game wants to copy the campaign. The newer one has to come along. */
	static BYTE older[CAMPAIGN + MARK];
	const DWORD size = HEADER + g_body;
	open_save(OPEN_EXISTING);
	fill(kept - 1, size);
	/* The game's variable-size memcpy calls port_memcpy, which this Linux test does not link. */
	__builtin_memcpy(older, g_data, size);
	sign(older, size, older + size);
	write_whole_campaign(older, size);
	host_age(beside(g_campaign_host, ".port-whole"), OLD_SAVE_TIME);
	g_second_held_suffix = "/auxilary.bin.port-whole";
	good = interrupt_rename(g_name, g_other_name, g_old_campaign_held, old);
	g_second_held_suffix = NULL;
	good = finish_rename(g_other_name, 5, old) && good && list() == 1 && campaign_is(kept);
	TEST_CHECK("XDeleteSaveGame", "an older campaign left beside the old one: the newer comes along", good);
	rename_save(g_other_name, g_name, 4);
}

/* Refuse the old folder's listing or the new file's name. In either case
   the host still allows deletion of the player's copy. */
static void new_name_with_a_players_file(bool unlisted)
{
	char folder[1100], old[1200];
	copy_save_host_folder(folder);
	test_copy(old, beside(g_profile_host, ".backup"));
	make_file(old, "copy", 4);
	const bool begun = rename_save(g_name, g_other_name, 0, true);
	const char *next = beside(g_profile_host, ".backup");
	if (unlisted)
		g_unlisted = folder;
	else
	{
		g_held_suffix = next;
		g_block_rename_and_delete = true;
	}
	const bool kept = begun && save_profile(5) && list() == 1 && host_there(old) && !host_there(next);
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", unlisted ? "the old folder could not be listed: the player's file comes along later" :
		"the new name of the player's file was held: the file stays until it can be moved",
		kept && list() == 1 && !host_there(folder) && host_there(next));
	rename_save(g_other_name, g_name, 4);
}

extern "C" void __cdecl port_save_file_done(const char *host_path); /* save_renames.c */

/* Checks that a rename is finished where the folder of all saves is a whole disk, as it can be on Windows. A save's folder is
   "E://00000002" then, and the path of the file that the game writes is "E:/00000002/profile": one has a slash more than the
   other. The test has no whole disk. It writes the profile on the host and calls port_save_file_done itself, and here the
   file's path is the one with the double slash. */
static void new_name_on_a_whole_disk()
{
	char old[1100], path[1200];
	open_save(OPEN_EXISTING);
	test_copy(old, g_profile_host);
	const bool begun = rename_save(g_name, g_other_name, 0, true) && host_there(old);
	const unsigned long root_length = test_length(g_profile_host) - test_length("/00000002/profile");
	fill(5, PROFILE);
	name_inside(g_data + offsetof(s_player_profile, name), g_open_name);
	sign(g_data, PROFILE, g_data + PROFILE);
	make_file(g_profile_host, g_data, PROFILE + MARK);
	test_copy(path, g_profile_host);
	path[root_length] = '/';
	test_copy(path + root_length + 1, g_profile_host + root_length);
	port_save_file_done(path);
	TEST_CHECK("CloseHandle", "a new name for a save on a whole disk: the old one goes", begun && !host_there(old) &&
		read_back(g_profile, PROFILE) == 5 && rename_save(g_other_name, g_name, 4));
}

/* Check that deleting a save to make room removes its files immediately.
   An empty profile in a new save beside it represents a write that fails. */
static void deleted_to_make_room()
{
	char folder[1100];
	XCreateSaveGame("u:\\", g_other_name, CREATE_NEW, 0, folder, sizeof(folder));
	test_copy(folder + test_length(folder), "profile");
	CloseHandle(test_open(folder, GENERIC_WRITE, CREATE_ALWAYS, 0));
	XDeleteSaveGame("u:\\", g_name);
	TEST_CHECK("XDeleteSaveGame", "a save deleted beside a new empty one goes at once", !host_there(g_profile_host) &&
		!host_there(g_campaign_host));
	XDeleteSaveGame("u:\\", g_other_name);
	open_save(CREATE_NEW);
	save_campaign(++g_number);
	create_empty_profile();
	save_profile(1);
}

static void deleted_save()
{
	make_file(beside(g_campaign_host, ".port-whole"), "half", 4);
	XDeleteSaveGame("u:\\", g_name);
	TEST_CHECK("XDeleteSaveGame", "a save is deleted with all of it", list() == 0 && !host_there(g_campaign_host) &&
		!host_there(beside(g_campaign_host, ".port-whole")) && !host_there(beside(g_campaign_host, g_recent_suffix)));
}

static void steps()
{
	two_saves();
	failing_disk();
	empty_write();
	failed_flush();
	no_room_for_a_name();
	two_writers();
	no_second_file();
	saves_with_kept_room();
	how_much_is_kept();
	first_save_with_kept_room();
	refused_names();
	save_held_from_reading();
	next_save_beside_a_newer_one();
	save_held_by_another();
	ended_between_its_steps();
	newer_file_not_told_of();
	left_by_ended_programs();
#ifdef __ELF__
	rights_and_links();
#else
	save_open_elsewhere();
#endif
	marked_save();
	profile();
	new_name_for_a_save();
	new_name_beside_a_hold();
	new_name_beside_a_held_campaign();
	new_name_with_a_players_file(false);
	new_name_with_a_players_file(true);
	new_name_on_a_whole_disk();
	deleted_to_make_room();
	no_room_to_append();
#ifdef __ELF__
	no_room_to_extend_a_save();
#endif
	deleted_save();
}
