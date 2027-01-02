/* port/window/window_test_room.c tests how window_room.c ends the game
   when address space runs out or the player closes the window. It also
   tests the count of a level's updates (case_ticks).
   The game and clock are simulated. The address reservations are real,
   so each case runs in a fresh process.

   Some cases need a setting. ROOM_CASES in test_tools.py has the
   HALO2_PORT_WINDOW_ROOM of each case, where 0 turns the address checks
   off. test.py sets HALO2_PORT_WINDOW_CLOSE=now for close-now.

   Start at cases to find a test by name. main selects one case, starts
   a simulated campaign level and runs five seconds of frames before
   calling the test. */

#ifndef _WIN32
#define _GNU_SOURCE
#include <sys/mman.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "window.h"
#include "../platform/game_address.h"
#include "../compat/symbol_names.h"
#include "window_backend.h"
#include "window_test_game.h"

#ifdef _WIN32
enum { MEM_RESERVE = 0x2000, PAGE_NOACCESS = 1, MEM_RELEASE = 0x8000 };
__declspec(dllimport) void *__stdcall GetCurrentProcess(void);
__declspec(dllimport) void *__stdcall VirtualAllocEx(void *process, void *address, size_t size, unsigned long type,
	unsigned long protection);
__declspec(dllimport) int __stdcall VirtualFreeEx(void *process, void *address, size_t size, unsigned long type);
#endif

/* Offsets in the simulated game records read by window_room.c.
   The __asm__ names below are the game's own symbols. window_room.c reads
   and calls the game by these names, so it finds the test's stand-ins. */
enum
{
	COOPERATIVE_OFFSET = 0x134, SESSION_INITIALIZED_OFFSET = 0,
	SESSION_A_OFFSET = 0x34, SESSION_B_OFFSET = 0x3c, SESSION_STATE_OFFSET = 0x741c
};

/* window_room.c treats every nonzero session state as active.
   Exercise both a peer and the host (e_network_session_state). */
enum { SESSION_NONE = 0, SESSION_ESTABLISHED = 3, SESSION_HOSTING = 5 };

volatile port_game_address test_options __asm__("?g_current_game@@3PAUs_current_game@@A");
/* In time_record, byte 0 says the game clock is active, byte 1 says
   the game is paused, and the update count starts at offset 8. */
static unsigned char time_record[16];
volatile port_game_address test_level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A");
static int disk_away; /* the game waits for a disk */
int PORT_WINDOW_CALL port_host_disk_away(void) { return disk_away; }

/* The session manager holds two session addresses. join() sets up
   session_a. test_leave() records the request, and frames() clears
   the session and machine count after leave_takes seconds. */
unsigned char test_sessions[0x4000] __asm__("?g_session_lifecycle_state@@3Us_session_states@@A");
static struct { unsigned char rest[SESSION_STATE_OFFSET]; int state; } session_a, session_b;
static int machines, leave_requests, immediate_leave_requests;
static double leave_takes = 1.0, leave_requested_at;
int __attribute__((fastcall)) test_machines(void) __asm__("?session_party_machine_count@@Y" PORT_CC("I") "JXZ");
int __attribute__((fastcall)) test_machines(void) { return machines; }
void __attribute__((fastcall)) test_leave(_Bool at_once) __asm__("?session_lobby_leave_both@@Y" PORT_CC("I") "X_N@Z");

static int failed, closes, says, notes;
static int let_go, said_while_held; /* the mouse was let go; the last words came before that */
static char said[600];
static double now = 100.0;

static void check(int good, const char *what)
{
	printf("%s room %s\n", good ? "PASS" : "FAIL", what);
	failed += !good;
}

void port_window_end(void) { closes++; }
void port_window_player_end(void) { let_go = 1; }
void port_window_note(const char *text) { (void)text; notes++; }
void PORT_WINDOW_CALL port_player_say_end(const char *prefix, const char *text)
{
	(void)prefix;
	says++;
	said_while_held |= !let_go;
	snprintf(said, sizeof(said), "%s", text);
}

void __attribute__((fastcall)) test_leave(_Bool at_once)
{
	leave_requests++;
	immediate_leave_requests += at_once;
	leave_requested_at = now;
}

/* Put the player in a session in the given state with count machines.
   SESSION_NONE makes the session inactive. */
static void join(int state, int count)
{
	port_game_address a = PORT_STORE((unsigned char *)&session_a), b = PORT_STORE((unsigned char *)&session_b);
	test_sessions[SESSION_INITIALIZED_OFFSET] = 1;
	memcpy(test_sessions + SESSION_A_OFFSET, &a, sizeof(a));
	memcpy(test_sessions + SESSION_B_OFFSET, &b, sizeof(b));
	session_a.state = state;
	machines = count;
}

static void *take(unsigned megabytes)
{
#ifdef _WIN32
	return VirtualAllocEx(GetCurrentProcess(), NULL, (size_t)megabytes << 20, MEM_RESERVE, PAGE_NOACCESS);
#else
	void *piece = mmap(NULL, (size_t)megabytes << 20, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	return piece == MAP_FAILED ? NULL : piece;
#endif
}

static void give(void *piece, unsigned megabytes)
{
#ifdef _WIN32
	(void)megabytes;
	VirtualFreeEx(GetCurrentProcess(), piece, 0, MEM_RELEASE);
#else
	munmap(piece, (size_t)megabytes << 20);
#endif
}

/* Reserves blocks of the given size until none fits. Leaves them reserved
   and returns the number of blocks. */
static int eat(unsigned megabytes)
{
	int n = 0;
	while (take(megabytes))
		n++;
	return n;
}

/* Run this many seconds of frames, ten a second. After a request to leave
   the session, end it once leave_takes seconds have passed. */
static void frames(double seconds)
{
	int i, n = (int)(seconds * 10 + 0.5);
	for (i = 0; i < n; i++)
	{
		port_window_room_step(now += 0.1);
		if (leave_requests && session_a.state && now - leave_requested_at >= leave_takes)
			session_a.state = machines = 0;
	}
}

enum { DRIVER_BLOCK_MB = 96 };
static int asked[3], driver_fits = 1;
static void *driver_lets_go;

/* Simulate the driver's response to a request for address space.
   Count each request for a nonzero size. On a fit check, release the
   block in driver_lets_go, if any, because the driver can recreate it.
   Return driver_fits. On a fit check, a true result means the block
   fits. The caller ignores the result when it asks the driver to
   reserve or release a block. */
static int PORT_WINDOW_CALL driver(int what, unsigned megabytes)
{
	asked[what] += megabytes != 0;
	if (what == PORT_WINDOW_ROOM_FITS && driver_lets_go)
	{
		give(driver_lets_go, DRIVER_BLOCK_MB);
		driver_lets_go = NULL;
	}
	return driver_fits;
}

/* Each case runs for the life of one program and starts in a campaign
   level unless it says otherwise.

   Many cases stop before a time limit of window_room.c and then go past it.
   The game has 60 seconds to leave a solo campaign level when address space
   is short and 30 from the frame that handles a close. The window waits 6
   seconds after it sees the menus. It does not check that the save finished.
   Each frame counts at most a second toward these waits and the session wait.
   A session has 12 seconds to end. If it ends in time, its last message
   gets 0.5 seconds more.
   A second close within 0.5 seconds counts as the first.
   Until a frame has handled the first close, that time is 30 seconds,
   unless the game waits for a disk.

   The default check needs 48 MB of free address space. After the reserve
   is released, multiplayer needs a quarter of that plus 1 MB, or 13 MB.
   Reserving every available block of 4 MB or 12 MB leaves no block large
   enough for that check. */
enum { DEFAULT_CHECK_MB = 48, SPLIT_SCREEN_BLOCK_MB = 4, SESSION_BLOCK_MB = 12 };

static void case_ticks(void)
{
	unsigned seen = 7, at = 0x01020304;
	check(!port_window_level_ticks(&seen) && seen == 7, "without the game there is no time");
	test_level_time = PORT_STORE(time_record);
	check(!port_window_level_ticks(&seen), "nor with no map");
	time_record[0] = 1;
	memcpy(time_record + 8, &at, sizeof(at));
	check(port_window_level_ticks(&seen) && seen == at, "in a level its updates are counted");
	time_record[1] = 1;
	check(!port_window_level_ticks(&seen), "in a pause the time stands");
}

static void case_off(void)
{
	eat(16);
	frames(5);
	check(port_window_room() == PORT_WINDOW_ROOM_ENOUGH && !QUIT && !says, "0 turns the look off");
}

static void case_bad(void)
{
	check(notes == 1 && port_window_room() == PORT_WINDOW_ROOM_ENOUGH, "a setting that is no number is said, once");
	check(eat(DEFAULT_CHECK_MB) > 0 && (frames(2), QUIT), "and the usual room is kept");
}

/* Try the full reserve as soon as the driver is notified. Printing the
   shortage or a check result can grow the heap into that space first. */
static void *campaign_block;

static int PORT_WINDOW_CALL campaign_driver(int what, unsigned megabytes)
{
	if (what == PORT_WINDOW_ROOM_LET_GO && megabytes == DEFAULT_CHECK_MB)
		campaign_block = take(megabytes);
	return 1;
}

static void case_campaign(void)
{
	enum { MIN_INITIAL_BLOCKS = 21 }; /* at least 1008 MB after the reserve */
	port_window_room_driver(campaign_driver);
	check(port_window_room() == PORT_WINDOW_ROOM_ENOUGH && !QUIT && !says, "with room left nothing happens");
	check(eat(DEFAULT_CHECK_MB) >= MIN_INITIAL_BLOCKS, "the addresses are taken to the last piece of 48 MB");
	frames(2);
	check(port_window_room() == PORT_WINDOW_ROOM_SHORT && QUIT == 1,
		"the game is asked to leave the level as its quit does");
	check(campaign_block != NULL, "the driver can reserve 48 MB as soon as the window releases its block");
	check(!says && !closes, "and the game is not ended before it has left");
	QUIT = 0;
	frames(20);
	check(!QUIT && !closes, "it is asked once");
	set_game_mode(MENUS);
	frames(5);
	check(!closes, "the menus stand a while before the end: the save attempt has ended");
	frames(3);
	check(closes == 1 && says == 1 && strstr(said, "asked") && !strstr(said, "saved your campaign"), "the player is told, and the game closed");
	frames(30);
	check(closes == 1 && says == 1 && port_window_room() == PORT_WINDOW_ROOM_ENDED, "once");
	check(!said_while_held, "the mouse is free while the player reads the last words");
}

static void case_stuck(void)
{
	eat(DEFAULT_CHECK_MB);
	frames(50);
	check(QUIT && !closes, "a level that does not end is waited for");
	frames(15);
	check(closes == 1 && says == 1 && strstr(said, "before it could") &&
		!strstr(said, "asked") && !strstr(said, "save your campaign") && !strstr(said, "saved your campaign"),
		"after a minute the warning says nothing about a campaign save");
}

static void case_shared(void)
{
	set_game_mode(MULTIPLAYER);
	eat(DEFAULT_CHECK_MB);
	frames(120);
	check(port_window_room() == PORT_WINDOW_ROOM_SHORT && !closes && !QUIT,
		"a split screen game goes on in the piece given back");
	eat(SPLIT_SCREEN_BLOCK_MB);
	frames(2);
	check(closes == 1 && says == 1, "until that is needed too");
}

static void case_shared_end(void)
{
	set_game_mode(MULTIPLAYER);
	eat(DEFAULT_CHECK_MB);
	frames(30);
	set_game_mode(MENUS);
	frames(1);
	check(closes == 1 && says == 1, "after the game the menus do not begin another");
}

static void case_menu(void)
{
	set_game_mode(MENUS);
	eat(DEFAULT_CHECK_MB);
	frames(2);
	check(closes == 1 && says == 1 && !QUIT, "in the menus it ends at once");
}

static void case_refused(void)
{
	port_window_room_refused();
	frames(0.1);
	check(QUIT == 1 && port_window_room() == PORT_WINDOW_ROOM_SHORT,
		"a refused allocation counts as no room, at the next frame");
}

static void case_driver(void)
{
	port_window_room_driver(driver);
	check(asked[PORT_WINDOW_ROOM_HOLD] == 1, "the driver holds a piece of its own");
	frames(5);
	check(asked[PORT_WINDOW_ROOM_FITS] >= 4 && asked[PORT_WINDOW_ROOM_FITS] <= 6, "it is asked once a second");
	driver_fits = 0;
	frames(2);
	check(QUIT == 1 && asked[PORT_WINDOW_ROOM_LET_GO] == 1, "its no is enough, and its piece is let go");
}

static void case_driver_room(void)
{
	port_window_room_driver(driver);
	driver_lets_go = take(DRIVER_BLOCK_MB);
	eat(DEFAULT_CHECK_MB);
	frames(3);
	check(!driver_lets_go && port_window_room() == PORT_WINDOW_ROOM_ENOUGH && !QUIT,
		"no room by the system's word: the driver lets go what it can make again, and the game goes on");
	eat(DEFAULT_CHECK_MB);
	frames(2);
	check(QUIT == 1 && port_window_room() == PORT_WINDOW_ROOM_SHORT,
		"a driver that says yes and has let nothing go is not taken at its word");
}

static void case_driver_gone(void)
{
	int fit_checks_before;
	port_window_room_driver(driver);
	port_window_room_driver(NULL);
	fit_checks_before = asked[PORT_WINDOW_ROOM_FITS];
	driver_fits = 0;
	frames(5);
	check(asked[PORT_WINDOW_ROOM_FITS] == fit_checks_before && port_window_room() == PORT_WINDOW_ROOM_ENOUGH,
		"a driver that is gone (a card that was lost) is asked nothing, and its word is none");
	driver_fits = 1;
	port_window_room_driver(driver);
	frames(2);
	check(asked[PORT_WINDOW_ROOM_HOLD] == 2 && asked[PORT_WINDOW_ROOM_FITS] > fit_checks_before,
		"opened again it holds its piece and is asked");
}

static void case_sleep(void)
{
	/* the PC asleep for a night, twice: while the level is left, and while the menus stand before the end */
	eat(DEFAULT_CHECK_MB);
	frames(2);
	now += 8 * 3600;
	frames(20);
	check(QUIT && !closes, "a night's sleep while the level is left is no minute without an end");
	set_game_mode(MENUS);
	frames(1);
	now += 8 * 3600;
	frames(3);
	check(!closes, "nor the seconds that the menus stand");
	frames(4);
	check(closes == 1 && strstr(said, "asked") && !strstr(said, "saved your campaign"), "those are waited for after it");
}

static void case_close(void)
{
	check(port_window_close_waits(now) == 1 && port_window_closing() == PORT_WINDOW_CLOSING_ASKED,
		"closed in a campaign level: the close waits");
	check(port_window_close_waits(now) == 1, "the same close told twice is one");
	frames(0.1);
	check(QUIT == 1 && port_window_closing() == PORT_WINDOW_CLOSING_LEVEL && !closes,
		"the game is asked to leave the level as its quit does");
	QUIT = 0;
	frames(10);
	check(!QUIT && !closes, "once");
	set_game_mode(MENUS);
	frames(5);
	check(!closes, "the menus stand a while before the end: the save attempt has ended");
	frames(3);
	check(closes >= 1 && !says, "then the game ends, with nothing more to say");
}

static void case_close_hung(void)
{
	/* the game stands in a call of the driver: no frame comes, and the player closes the window again and again */
	check(port_window_close_waits(now) == 1, "closed while no frame comes: the close waits");
	check(port_window_closing_words() && strstr(port_window_closing_words(), "saving your campaign"),
		"the title has its words before the next frame");
	check(port_window_close_waits(now + 3) == 1 && port_window_close_waits(now + 25) == 1,
		"closed again before a frame has come: the same close, the save is not lost");
	now += 25;
	frames(0.1);
	check(QUIT == 1 && !closes, "with the next frame the level is left, which saves it");
	check(port_window_close_waits(now + 1) == 0, "closed again after it the game ends at once");
}

static void case_close_disk(void)
{
	/* a stick with the saves was pulled out: it may never come back, and no frame comes before it does */
	disk_away = 1;
	check(port_window_close_waits(now) == 1, "closed while the game waits for a disk: the disk may still come back");
	check(port_window_close_waits(now + 0.1) == 1, "the same close told twice is one");
	check(port_window_close_waits(now + 1) == 0, "closed again, the game ends at once");
}

static void case_close_hung_long(void)
{
	port_window_close_waits(now);
	check(port_window_close_waits(now + 31) == 0,
		"no frame for longer than a level is given to end: a close ends the game at once");
}

static void case_close_again(void)
{
	check(port_window_close_waits(now) == 1, "the first close waits");
	frames(2);
	check(port_window_close_waits(now) == 0, "the second ends the game at once");
}

static void case_close_menu(void)
{
	set_game_mode(MENUS);
	check(port_window_close_waits(now) == 0, "in the menus a close ends the game at once");
	set_game_mode(MULTIPLAYER);
	check(port_window_close_waits(now) == 0, "in a split screen game too: there is nothing to save");
	set_game_mode(CAMPAIGN);
	options[COOPERATIVE_OFFSET] = 1;
	check(port_window_close_waits(now) == 0, "and in a campaign level that two play, which the game never saves");
	options[COOPERATIVE_OFFSET] = 0;
	set_game_mode(BEFORE_PLAY);
	check(port_window_close_waits(now) == 0, "and before the game has begun");
	frames(2);
	check(!QUIT && !closes && port_window_closing() == 0, "nothing is asked of the game for it");
}

static void case_close_stuck(void)
{
	port_window_close_waits(now);
	frames(25);
	check(QUIT && !closes, "a level that does not end is waited for");
	now += 8 * 3600;
	frames(2);
	check(!closes, "a night's sleep is not counted");
	frames(10);
	check(closes >= 1, "after half a minute it ends all the same");
}

static void case_close_now(void)
{
	check(port_window_close_waits(now) == 0, "HALO2_PORT_WINDOW_CLOSE=now ends a campaign level at once");
	frames(2);
	check(!QUIT && !closes, "and asks nothing of the game");
	set_game_mode(MULTIPLAYER);
	join(SESSION_ESTABLISHED, 3);
	check(port_window_others_told(), "and an end by the system does not wait for the other machines");
}

static void case_close_off(void)
{
	port_window_close_waits(now);
	frames(1);
	check(QUIT == 1, "with the look at the addresses off the close waits all the same");
}

static void case_close_others(void)
{
	set_game_mode(MULTIPLAYER);
	join(SESSION_ESTABLISHED, 3);
	check(port_window_close_waits(now) == 1 && port_window_closing() == PORT_WINDOW_CLOSING_ASKED,
		"closed in a game with other machines: the close waits");
	frames(0.1);
	check(leave_requests == 1 && !immediate_leave_requests &&
		port_window_closing() == PORT_WINDOW_CLOSING_SESSION && !QUIT,
		"the session is left as the pause screen's quit leaves it, with the others told");
	frames(0.8);
	check(!closes, "the program waits while they are");
	frames(0.5);
	check(!closes, "and a moment more: the last message is on its way");
	frames(0.5);
	check(closes >= 1 && leave_requests == 1 && !says, "then it ends, with nothing more to say");
}

static void case_close_lobby(void)
{
	set_game_mode(MENUS);
	join(SESSION_HOSTING, 2);
	check(port_window_close_waits(now) == 1, "closed in a lobby with another machine: the close waits");
	frames(0.1);
	check(leave_requests == 1 && !immediate_leave_requests, "and the session is left");
	check(port_window_close_waits(now + 1) == 0, "a second close ends the game at once");
}

static void case_close_alone(void)
{
	set_game_mode(MENUS);
	join(SESSION_HOSTING, 1);
	check(port_window_close_waits(now) == 0, "in a lobby with nobody else there a close ends the game at once");
	set_game_mode(MULTIPLAYER);
	check(port_window_close_waits(now) == 0, "in a game with nobody else too");
	join(SESSION_NONE, 2);
	check(port_window_close_waits(now) == 0, "and with no session at all");
	frames(1);
	check(!leave_requests && !closes, "nothing is asked of the game for it");
}

static void case_close_deaf(void)
{
	set_game_mode(MULTIPLAYER);
	join(SESSION_HOSTING, 2);
	leave_takes = 1e9;
	port_window_close_waits(now);
	frames(10);
	check(leave_requests == 1 && !closes, "a session that does not end is waited for");
	now += 8 * 3600;
	frames(0.5);
	check(!closes, "a night's sleep is not counted");
	frames(3);
	check(closes >= 1, "after some seconds the program ends all the same");
}

/* the system ends the program: only a session with other machines is left first */
static void case_system_ends(void)
{
	set_game_mode(MULTIPLAYER);
	join(SESSION_ESTABLISHED, 3);
	check(!port_window_others_told(), "ended by the system in a game with other machines: the end waits");
	frames(0.1);
	check(leave_requests == 1 && !immediate_leave_requests && !QUIT, "the session is left as at the window's close");
	frames(1.2);
	check(!port_window_others_told(), "a moment more once it is left: the last message is on its way");
	frames(1);
	check(port_window_others_told(), "then nothing holds the end up");
	frames(5);
	check(port_window_others_told() && leave_requests == 1 && !closes && !says, "and that the program ends is not the window's doing");
}

static void case_system_ends_alone(void)
{
	check(port_window_others_told(), "ended by the system in a campaign level: at once");
	set_game_mode(MENUS);
	join(SESSION_HOSTING, 1);
	check(port_window_others_told(), "in a lobby with nobody else too");
	frames(1);
	check(!QUIT && !leave_requests, "and nothing is asked of the game");
	join(SESSION_HOSTING, 2);
	port_window_close_waits(now);
	check(port_window_others_told(), "while a close of the player's waits, the system's end does not");
}

static void case_others_room(void)
{
	set_game_mode(MULTIPLAYER);
	join(SESSION_HOSTING, 2);
	eat(DEFAULT_CHECK_MB);
	frames(2);
	check(!leave_requests && !closes, "with the piece held back given to the driver a game with other machines goes on");
	eat(SESSION_BLOCK_MB);
	frames(1.5);
	check(leave_requests == 1 && !closes && !says,
		"the addresses used up in a game with other machines: they are told first");
	frames(2);
	check(closes == 1 && says == 1 && strstr(said, "before it could"), "then the player, and the game is closed");
	frames(5);
	check(closes == 1 && says == 1 && leave_requests == 1, "once");
}

static const struct
{
	const char *name;
	void (*run)(void);
} cases[] = {
	{"ticks", case_ticks}, {"off", case_off}, {"bad", case_bad}, {"missing-fits", case_bad}, {"missing-held", case_bad},
	{"campaign", case_campaign}, {"stuck", case_stuck},
	{"shared", case_shared}, {"shared-end", case_shared_end}, {"menu", case_menu}, {"refused", case_refused},
	{"driver", case_driver}, {"driver-room", case_driver_room}, {"driver-gone", case_driver_gone},
	{"sleep", case_sleep}, {"close", case_close}, {"close-hung", case_close_hung},
	{"close-hung-long", case_close_hung_long}, {"close-disk", case_close_disk}, {"close-again", case_close_again},
	{"close-menu", case_close_menu}, {"close-stuck", case_close_stuck}, {"close-now", case_close_now}, {"close-off", case_close_off},
	{"close-others", case_close_others}, {"close-lobby", case_close_lobby}, {"close-alone", case_close_alone},
	{"close-deaf", case_close_deaf}, {"others-room", case_others_room},
	{"system-ends", case_system_ends}, {"system-ends-alone", case_system_ends_alone}};

int main(int count, char **words)
{
	const char *asked_for = count > 1 ? words[1] : "";
	size_t i = 0;
	while (i < sizeof(cases) / sizeof(cases[0]) && strcmp(cases[i].name, asked_for))
		i++;
	test_options = PORT_STORE(options);
	set_game_mode(CAMPAIGN);
	frames(5);
	if (i < sizeof(cases) / sizeof(cases[0]))
		cases[i].run();
	else
		check(0, "no such case");
	printf("done %d\n", failed);
	fflush(stdout);
	return failed != 0;
}
