/* port/runtime/saves_test.cpp: a save on the disk, step by step (saves.c,
   save_folders.h): what is there when a step fails, is refused for a moment
   or for good, or is the program's last one. Its parts:

     saves_test_host.h     the host's calls by their names on each system
     saves_test_watch.h    what stands in their place, and counts or fails them
     saves_test_power.h    what is lost when the PC's power goes
     saves_test_game.h     the game's steps for a save
     saves_test_steps.h    the mode steps
     saves_test_scanner.h  the mode scanner
     saves_test_broken.h   the mode broken
     saves_test_names.h    the modes names and names ended
     saves_test_unread.h   the modes unread and long path
     saves_test_arrival.h  the mode arrival
     saves_test_taken.h    the mode taken

   The test makes the campaign's save and the player's profile with the
   game's own steps (signed_file_write_work and saved_game_file_write,
   saved_game_file_tasks.cpp).
   Start at main. It selects a test by HALO2_PORT_TEST_MODE. The cut, kill
   and pair modes call saves_there to report the previous saves or
   write the first ones. With host "full", port_saves_start runs first
   to reserve disk space. saves_test.py starts the program and reads its lines.
   The modes are:

   - steps: the checks, one after another in one program;
   - cut: looks at the save there is, as the game does at its start, then
     makes the next one and ends at the host call HALO2_PORT_TEST_STEP;
     HALO2_PORT_TEST_HOST says what the system does: "plain", "refused" (no
     file takes the name of the one there: another program holds it),
     "server" (none ever does, and there is no call that flushes, as in some
     servers' folders), "full" (no room for a second file but what the
     runtime keeps for that), "no room" (nor that) or "in the save" (the
     same, ended in the write into the save itself, whatever its number);
     "first": the campaign has no save yet; "copied": the save lies in a
     folder that Windows named as a copy; "power": the PC's power goes with
     the program, and a file that was not flushed is full of zeros; "power
     names": the changes of names that were not flushed are lost too; "first
     power": "first" and "power" together;
   - rename: looks at the save there is, which must be the only one listed,
     then gives it another name with the game's own steps
     (saved_game_file_copy_update) and ends at the host call
     HALO2_PORT_TEST_STEP; with the host "filled" the disk is full from that
     call on instead, and the program goes on; with "power" the PC's power
     goes with the program; with "copied" the save's folder first gets the
     name that Windows gives a copy; with "end" it makes the first save or only looks
     at what is there (saves_test.py ages the folders two days for the last look);
   - kill: looks at the save there is, then makes one after another and ends
     at a moment that HALO2_PORT_TEST_STEP (a seed) chooses;
   - pair: makes saves for a while beside another program that does the same;
   - record: makes, changes, renames and deletes a save and writes down what
     the disk is told on the way (the file HALO2_PORT_TEST_RECORD), for
     power_cut.py; during the rewrites before the rename, with the host
     "refused" no file takes the name of the one there, with "held" the new
     one gets no second name either;
   - after: starts on a disk that power_cut.py made of such a record, says
     what it finds, and makes the next save;
   - names: saves of one name, and saves whose two names differ;
   - names ended: looks at two saves that had one name when the program ended
     in the start that gives the second another, then makes the two again and
     ends at the host call HALO2_PORT_TEST_STEP of that start; with "power" and
     "power names" the PC's power goes with the program; with "filled" the disk
     is full from that call on instead, and the program goes on;
   - unread: each file and folder of the saves in turn out of reach at one
     start of the game, and what the next start makes of it, for a third of
     the states (HALO2_PORT_TEST_STEP: 0 to 2);
   - long path: newer files that wait for their names are still found where the
     folder of the saves has the longest path (HALO2_PORT_DRIVE_U);
   - arrival: a copied save whose files come one by one, as the game searches or
     starts;
   - taken: a save whose files go while the game uses it;
   - broken: what an end, a disk or a player's own copying can leave in the
     folder of the saves, and that a new profile can still be made there;
   - scanner: a new file that another program holds against reads and renames,
     for some seconds or past close, with a restart simulated here.

   The cut, kill and rename modes keep the numbers of the last save begun and
   the last one reported done in z:\told.bin. Record mode keeps them in the
   record. Pair mode does not record the numbers of its own writes. */

#include "test.h"
#include "test_root.h"
#include "host_paths.h"

extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl atoi(const char *text);
extern "C" int __cdecl fflush(void *stream);
extern "C" int __cdecl memcmp(const void *a, const void *b, unsigned int size);
extern "C" int __cdecl strcmp(const char *a, const char *b);
extern "C" char *__cdecl strstr(const char *text, const char *part);
extern "C" int __cdecl sprintf(char *text, const char *format, ...);
extern "C" void __cdecl port_saves_start(void); /* save_folders.c: the game's start */

/* Wait longer than PORT_SAVE_MAKING_MS in save_contents.c so the runtime
   no longer treats an empty save folder as one another program is filling. */
enum { PAST_MAKING_MS = 250 };

/* A numbered side file left by another program. */
static const char g_other_suffix[] = ".port-new-00000abc";

#include "saves_test_host.h"
#include "saves_test_watch.h"
#include "saves_test_game.h"
#include "saves_test_steps.h"
#include "saves_test_scanner.h"
#include "saves_test_broken.h"
#include "saves_test_names.h"
#include "saves_test_unread.h"
#include "saves_test_arrival.h"
#include "saves_test_taken.h"

/* Write the first campaign and profile in the open folder and record both as complete. */
static void write_initial_saves()
{
	create_empty_profile();
	save_campaign(1);
	save_profile(1);
	tell(CAMPAIGN_BEGUN, 1);
	tell(CAMPAIGN_DONE, 1);
	tell(PROFILE_BEGUN, 1);
	tell(PROFILE_DONE, 1);
}

/* Report what survived the previous run for both files. */
static void report_saves()
{
	look("campaign", g_campaign, CAMPAIGN, CAMPAIGN_BEGUN);
	look("profile", g_profile, PROFILE, PROFILE_BEGUN);
}

/* ---- a new name, ended at a call ---- */

/* Return the path of a player's extra file beside the open save's profile.
   The game does not know about this file. The next call overwrites the path. */
static const char *players_file()
{
	static char path[300];
	test_copy(path, g_profile);
	test_copy(path + test_length(path) - test_length("profile"), "auxilary - Copy.bin");
	return path;
}

/* Run one step of the rename test. Create the first save if none has been
   started. Otherwise report whether the previous run left one whole save
   and how many folders remain. Unless host is "end", try to give the save
   the other name and interrupt the operation as host and step specify. */
static int new_name(const char *host, int step)
{
	const bool filled = host && test_same(host, "filled"), end = host && test_same(host, "end");
	const wchar_t *from = g_name, *to = g_other_name;
	Sleep(PAST_MAKING_MS); /* (a save made a moment ago may be another program's) */
	port_saves_start();
	const int listed = list();
	if (!open_save(OPEN_EXISTING, from))
	{
		from = g_other_name;
		to = g_name;
	}
	told_open();
	if (!g_told[CAMPAIGN_BEGUN])
	{
		if (!open_save(CREATE_NEW, from))
			return 2;
		write_initial_saves();
		const HANDLE file = test_open(players_file(), GENERIC_WRITE, CREATE_NEW, 0);
		put(file, 0, g_data, 1);
		CloseHandle(file);
	}
	else
	{
		const char missing_drive = 'q';
		if (!open_save(OPEN_EXISTING, from))
			g_profile[0] = g_campaign[0] = missing_drive; /* no save has either name */
		report_saves();
		printf("LISTED %d of %d folders, with %d of the player's own files\n", listed, count_matches("u:\\0*"),
			count_matches(players_file()));
	}
	fflush(NULL);
	if (!end)
	{
		if (host && test_same(host, "copied") && !copied_by_windows())
			return 2;
		tell(PROFILE_BEGUN, g_told[PROFILE_BEGUN] + 1);
		watch();
		if (filled)
			g_fill_at = step;
		else
			g_last_call = step;
		g_power = host && test_same(host, "power");
		const bool good = rename_save(from, to, g_told[PROFILE_BEGUN]);
		if (good)
			tell(PROFILE_DONE, g_told[PROFILE_BEGUN]);
		unwatch();
		printf("CALLS %d, %s\n", g_calls, good ? "made" : "refused");
		if (g_power)
			power_goes();
	}
	printf("done ok\n");
	return 0;
}

/* ---- the power cut ---- */

/* Record the disk calls as the game creates, changes, renames and deletes a save.
   Start with an empty profile file, then write the profile and the campaign.
   Return true if the record opens and the checked save operations succeed.
   The result does not include the final deletion. */
static bool record(const char *path, bool refused, bool held)
{
	g_body = SMALL_BODY;
	port_host_path("u:\\", g_record_root, sizeof(g_record_root));
	for (unsigned long end = test_length(g_record_root); end && g_record_root[end - 1] == '/';)
		g_record_root[--end] = 0;
	g_record = HOST_OPEN(__real_)(path, HOST_NEW_FILE, 0644);
	if (g_record < 0)
		return false;
	tell(PROFILE_BEGUN, 1);
	bool good = open_save(CREATE_NEW);
	create_empty_profile();
	good = good && save_profile(1);
	tell(PROFILE_DONE, 1);
	for (DWORD number = 1; number <= 3; number++)
	{
		if ((refused || held) && number > 1)
			g_refuse_name = -1;
		g_refuse_whole = held && number > 1 ? -1 : 0;
		tell(CAMPAIGN_BEGUN, number);
		good = good && save_campaign(number);
		tell(CAMPAIGN_DONE, number);
	}
	tell(PROFILE_BEGUN, 2);
	good = good && save_profile(2);
	tell(PROFILE_DONE, 2);
	g_refuse_name = g_refuse_whole = 0;
	tell(PROFILE_BEGUN, 3);
	good = good && rename_save(g_name, g_other_name, 3);
	tell(PROFILE_DONE, 3);
	tell(CAMPAIGN_BEGUN, 4);
	good = good && open_save(OPEN_EXISTING, g_other_name) && save_campaign(4);
	tell(CAMPAIGN_DONE, 4);
	/* from here on nothing is promised: whole, or not there */
	tell(CAMPAIGN_DONE, 0);
	tell(PROFILE_DONE, 0);
	XDeleteSaveGame("u:\\", g_other_name);
	HOST_CLOSE(__real_)(g_record);
	g_record = -1;
	return good;
}

static void found(const char *what, const char *path, DWORD size)
{
	const DWORD number = read_back(path, size);
	printf("FOUND %s %s %lu\n", what, GetFileAttributesA(path) == 0xFFFFFFFF ? "none" : number ? "whole" : "broken", number);
}

/* Report what survives a power cut, then write and read back a new profile
   and campaign. HALO2_PORT_TEST_STEP supplies the save number for both. */
static void after(DWORD number)
{
	g_body = SMALL_BODY;
	g_disk_named = true; /* The disk reports no free room (g_disk_room is 0). So the runtime keeps none for a full disk, which it would write at each start. */
	port_saves_start();
	const int saves = list();
	const bool there = open_save(OPEN_EXISTING) || open_save(OPEN_EXISTING, g_other_name);
	printf("SAVES %d%s\n", saves, there == (saves > 0) ? "" : ", and none by its name");
	if (there)
	{
		found("campaign", g_campaign, HEADER + g_body);
		found("profile", g_profile, PROFILE);
	}
	else if (open_save(CREATE_NEW))
		create_empty_profile();
	const bool good = save_profile(number) && save_campaign(number) && campaign_is(number) && read_back(g_profile, PROFILE) == number;
	printf("NEXT %s, %d saves, %d files left\n", good ? "whole" : "broken", list(), left_over());
}

/* ---- the time, and the thread that ends the program in the mode kill ---- */

extern "C" int __stdcall QueryPerformanceCounter(unsigned __int64 *count);
extern "C" int __stdcall QueryPerformanceFrequency(unsigned __int64 *rate);

static double seconds_now()
{
	unsigned __int64 count = 0, rate = 1;
	QueryPerformanceCounter(&count);
	QueryPerformanceFrequency(&rate);
	return (double)count / (double)rate;
}

static double g_end_at;

static DWORD WINAPI ender(void *)
{
	while (seconds_now() < g_end_at)
		;
	host_end();
	return 0;
}

/* ---- the modes ---- */

static int done(bool good)
{
	printf("done %s\n", good ? "ok" : "with failures");
	return good ? 0 : 1;
}

/* steps or scanner, over one save made here */
static int over_a_save(void (*checks)())
{
	if (!open_save(CREATE_NEW) || !create_empty_profile())
		return 2;
	checks();
	return done(!test_failures);
}

/* List the saves as the game does at startup. Open or create the test save.
   Return false if that fails. Otherwise report the previous saves or write
   the initial ones, then return true. */
static bool saves_there()
{
	list();
	if (!open_save(OPEN_ALWAYS))
		return false;
	told_open();
	if (g_told[CAMPAIGN_BEGUN])
		report_saves();
	else
		write_initial_saves();
	fflush(NULL);
	return true;
}

/* Makes one more save of the campaign and ends the program at its host call
   number LAST_CALL. Zero selects no numbered call. With HOST "in the save",
   the program also ends at the first write into the save itself. HOST says
   what the system does meanwhile, as the first comment of this file lists. If the program is not ended it prints
   the number of calls. Returns the exit status, 2 where the folder could not
   get the name of a copy. */
static int cut_mode(const char *host, int last_call)
{
	if (host && test_same(host, "copied") && !copied_by_windows())
		return 2;
	if (host && strstr(host, "first"))
	{
		DeleteFileA(g_campaign);
		tell(CAMPAIGN_DONE, 0);
	}
	tell(CAMPAIGN_BEGUN, g_told[CAMPAIGN_BEGUN] + 1);
	watch();
	g_last_call = last_call;
	g_power = host && strstr(host, "power") != NULL;
	g_power_names = host && test_same(host, "power names");
	g_server = host && test_same(host, "server");
	if (g_server || (host && test_same(host, "refused")))
		g_refuse_name = -1;
	g_end_in_the_save = host && test_same(host, "in the save");
	if (g_end_in_the_save || (host && (test_same(host, "full") || test_same(host, "no room"))))
		g_room = 0;
	if (save_campaign(g_told[CAMPAIGN_BEGUN]))
		tell(CAMPAIGN_DONE, g_told[CAMPAIGN_BEGUN]);
	unwatch();
	printf("CALLS %d\ndone ok\n", g_calls);
	if (g_power)
		power_goes(); /* Cut power after the save attempt. If it succeeds, completion is already recorded. */
	return 0;
}

/* Advance the campaign number and record completion only if the write succeeds. */
static void save_next_campaign()
{
	tell(CAMPAIGN_BEGUN, g_told[CAMPAIGN_BEGUN] + 1);
	if (save_campaign(g_told[CAMPAIGN_BEGUN]))
		tell(CAMPAIGN_DONE, g_told[CAMPAIGN_BEGUN]);
}

/* saves without an end, until another thread ends the program at a moment that STEP chooses */
static int kill_mode(int step)
{
	/* One save is timed. The mixed bits of STEP choose a delay of less than 2.5 times that duration.
	   The other thread ends the program once the delay has passed. */
	const double begun = seconds_now();
	DWORD chosen = (DWORD)step * 2654435761u + 12345u;
	save_next_campaign();
	const double save_seconds = seconds_now() - begun;
	chosen = (chosen ^ (chosen >> 15)) * 2246822519u;
	chosen ^= chosen >> 13;
	g_end_at = seconds_now() + save_seconds * 2.5 * (chosen % 10007) / 10007.0;
	CreateThread(NULL, 0, ender, NULL, 0, NULL);
	for (;;)
	{
		tell(PROFILE_BEGUN, g_told[PROFILE_BEGUN] + 1);
		if (save_profile(g_told[PROFILE_BEGUN]))
			tell(PROFILE_DONE, g_told[PROFILE_BEGUN]);
		save_next_campaign();
	}
}

/* One of two programs that save side by side for three seconds. Their saves
   have the numbers from 1000 on. saves_test.py tells them by that from the
   ones made before. */
static int pair_mode()
{
	const double until = seconds_now() + 3;
	int pairs_tried = 0, wrong = 0;
	while (seconds_now() < until)
	{
		wrong += !save_campaign(1000 + pairs_tried);
		wrong += !save_profile(1000 + pairs_tried);
		pairs_tried++;
	}
	printf("PAIR %d made, %d failed\ndone ok\n", pairs_tried, wrong);
	return 0;
}

int main()
{
	const char *mode = getenv("HALO2_PORT_TEST_MODE"), *host = getenv("HALO2_PORT_TEST_HOST"), *step = getenv("HALO2_PORT_TEST_STEP");
	const int number = step ? atoi(step) : 0;
	test_own_root();
	unwatch();
	if (!mode)
		return 2;
	if (test_same(mode, "broken"))
	{
		broken();
		return done(!test_failures);
	}
	if (test_same(mode, "names"))
	{
		names();
		return done(!test_failures);
	}
	if (test_same(mode, "arrival"))
	{
		arrival(number);
		return done(!test_failures);
	}
	if (test_same(mode, "taken"))
	{
		taken();
		return done(!test_failures);
	}
	if (test_same(mode, "unread") || test_same(mode, "long path"))
	{
		if (test_same(mode, "unread"))
			unread(number);
		else
			longest_path();
		return done(!test_failures);
	}
	if (test_same(mode, "names ended"))
		return names_ended(host, number);
	if (test_same(mode, "steps"))
		return over_a_save(steps);
	if (test_same(mode, "scanner"))
		return over_a_save(scanner);
	if (test_same(mode, "rename"))
		return new_name(host, number);
	if (test_same(mode, "record"))
	{
		const char *path = getenv("HALO2_PORT_TEST_RECORD");
		return done(path && record(path, host && test_same(host, "refused"), host && test_same(host, "held")));
	}
	if (test_same(mode, "after"))
	{
		after(step ? (DWORD)number : 1);
		done(true);
		fflush(NULL);
		host_end(); /* (an end by itself waits a moment for the saves) */
	}
	if (host && test_same(host, "full"))
		port_saves_start(); /* the room kept */
	if (!saves_there())
		return 2;
	if (test_same(mode, "cut"))
		return cut_mode(host, number);
	if (test_same(mode, "kill"))
		return kill_mode(number);
	if (test_same(mode, "pair"))
		return pair_mode();
	return 2;
}
