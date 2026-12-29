/* port/runtime/saves_test_scanner.h: part of the test of the saves
   (saves_test.cpp): a virus scanner that looks at the new file of a save as
   soon as it is closed. */

/* Keep the scanner active until the test explicitly releases the file. */
enum { SCANNER_HOLD_SECONDS = 3600 };

/* Gives the new campaign file the number of another program, as if an ended program had left it.
   Returns true if the file was there and got that name. */
static bool leave_new_file()
{
	WIN32_FIND_DATA data;
	char pattern[300], from[1200];
	test_copy(pattern, g_campaign);
	test_copy(pattern + test_length(pattern), ".port-new-*");
	HANDLE find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(find);
	test_copy(from, g_campaign_host);
	test_copy(from + test_length(from) - test_length("auxilary.bin"), data.cFileName);
	return HOST_RENAME(__real_)(from, beside(g_campaign_host, g_other_suffix)) == 0;
}

/* Hold the new file through close and return whether the campaign writes succeeded. */
static bool save_while_scanned(DWORD number)
{
	g_scanned_until = seconds_now() + SCANNER_HOLD_SECONDS;
	const bool good = save_campaign(number);
	g_scanned_until = 0;
	return good;
}

/* Save the campaign while the scanner holds the new file through close.
   After release, change its suffix to simulate a restart.
   Return true if the campaign writes and the rename succeed. */
static bool leave_campaign_for_restart(DWORD number)
{
	return save_while_scanned(number) && leave_new_file();
}

/* Tests recovery when a virus scanner holds the new campaign file against reads and renames.
   Opening the campaign checks this program's .port-new file.
   Listing saves also finds files left by other programs. */
static void scanner()
{
	DWORD number = 1;
	bool good = save_campaign(number);
	g_scanned_until = seconds_now() + 3;
	good = save_campaign(++number) && good;
	TEST_CHECK("CloseHandle", "the new file held for three seconds: the save is there",
		good && campaign_is(number) && !left_over());

	good = save_while_scanned(++number);
	TEST_CHECK("CreateFileA", "released after close, the new save can be read without restarting",
		good && campaign_is(number) && !left_over());

	g_scanned_until = seconds_now() + SCANNER_HOLD_SECONDS;
	good = save_campaign(++number);
	/* The held file may be the newest save, so the next one is written in place. The runtime collects its writes in memory,
	   and they succeed. The write at close takes no bytes and fails, which save_campaign() does not report. */
	g_empty_write = true;
	good = good && save_campaign(number + 1) && !g_empty_write;
	g_scanned_until = 0;
	TEST_CHECK("CreateFileA", "still held when the next save begins, which fails: the held one is there", good &&
		campaign_is(number) && !left_over());

	good = leave_campaign_for_restart(++number) && campaign_is(number - 1);
	TEST_CHECK("CloseHandle", "held for good: the save before is there, and the new one beside it", good);
	host_age(g_campaign_host, OLD_SAVE_TIME);
	host_age(beside(g_campaign_host, g_other_suffix), OLD_SAVE_TIME);
	TEST_CHECK("XFindFirstSaveGame", "at the next start the new one wins even in the same clock tick",
		list() == 1 && campaign_is(number) && !left_over());

	good = leave_campaign_for_restart(++number);
	host_age(beside(g_campaign_host, g_other_suffix), EARLIER_SAVE_TIME);
	TEST_CHECK("XFindFirstSaveGame", "one older than the save there does not",
		good && list() == 1 && campaign_is(number - 1));
	HOST_UNLINK(__real_)(beside(g_campaign_host, g_other_suffix));

	/* Simulate a power cut that leaves the destination empty during a copy. */
	good = leave_campaign_for_restart(++number);
	make_file(g_campaign_host, "", 0);
	TEST_CHECK("XFindFirstSaveGame", "the save there cut to nothing: the new one takes its place", good && list() == 1 &&
		campaign_is(number) && !left_over());

	DeleteFileA(g_campaign);
	good = leave_campaign_for_restart(++number) && !host_there(g_campaign_host);
	TEST_CHECK("XFindFirstSaveGame", "a campaign's first save held for good is there at the next start",
		good && list() == 1 && campaign_is(number) && !left_over());

	good = save_while_scanned(++number);
	DeleteFileA(g_campaign);
	TEST_CHECK("DeleteFileA", "a save that is deleted goes with its new file", good && !left_over() && list() == 1 &&
		!host_there(g_campaign_host));
}
