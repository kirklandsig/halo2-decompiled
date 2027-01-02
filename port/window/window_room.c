/* port/window/window_room.c: handles the game's shutdown for window.c when address space runs low
   or the player closes the window. Both paths allow time to save a solo campaign or tell other
   machines that this one is leaving.

   The 32-bit game shares at most 4 GB of address space with the graphics driver.
   If the driver runs out, it can crash before the game saves. On the first
   frame the window tries to reserve a block. It normally tests once a second
   whether another block fits. A failed test or a reported allocation failure
   releases the reserve to give the game and driver room to finish.

   HALO2_PORT_WINDOW_ROOM=FITS[,HELD] sets the test and reserve sizes
   in MB (default 48,48). FITS=0 or a 64-bit build disables the checks.
   HELD=0 skips the reserve.

   On quitting a solo campaign, the game tries to restore the selected
   checkpoint and then tries to save the resulting state to the profile.
   The window requests the same quit as the pause screen and waits for
   the level to end, with extra time for the save. Under address pressure
   a multiplayer or cooperative game can continue while a smaller block
   still fits and no allocation failure is reported.
   HALO2_PORT_WINDOW_CLOSE=now skips the save or session wait on a
   player's close and the session wait on system exit.

   Start at port_window_room_step. A system exit takes precedence over
   a player's close, which in turn takes precedence over address checks.
   port_window_close_waits decides whether a player's close can wait
   for the next frame.

   The file also reads the game's clock. port_window_level_ticks tells
   window_player.c and window_title.c whether game time runs, and its
   updates so far.

   See docs/closing.md, "When the addresses run out" and "Closed in a campaign
   level". */

#ifndef _WIN32
#define _GNU_SOURCE
#include <sys/mman.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window.h"
#include "../platform/game_address.h"
#include "../compat/symbol_names.h"
#include "window_parts.h"

#ifdef _WIN32
/* Windows's calls for the reserve. VirtualAllocEx and VirtualFreeEx take a process.
   The calls of the same names without Ex are the runtime's own here
   (port/runtime/host_windows.h) */
__declspec(dllimport) void *__stdcall GetCurrentProcess(void);
__declspec(dllimport) void *__stdcall VirtualAllocEx(void *process, void *address, size_t size, unsigned long type,
	unsigned long protection);
__declspec(dllimport) int __stdcall VirtualFreeEx(void *process, void *address, size_t size, unsigned long type);
#endif

/* Read the game type (1 campaign, 2 multiplayer, 3 menus) from the
   current game. Set the main loop's quit byte to request a normal quit.
   The game's symbols override these weak definitions. They remain zero
   in programs linked without the game. See
   port/runtime/gamepad_script_levels.h for why these are definitions rather
   than weak references. */
volatile port_game_address port_room_options __asm__("?g_current_game@@3PAUs_current_game@@A")
	__attribute__((weak)) = 0;
unsigned char port_room_requests[0x54] __asm__("?main_globals@@3Us_main_globals@@A") __attribute__((weak)) = {0};
#define PORT_ROOM_STATE 8 /* offset of the game type in the current game */
#define PORT_ROOM_QUIT 0x49 /* offset of the quit byte in port_room_requests */
#define PORT_ROOM_CAMPAIGN 1
#define PORT_ROOM_SHARED 2 /* a game type: multiplayer */
#define PORT_ROOM_COOPERATIVE 0x134 /* offset in the current game of the byte that says whether the campaign is cooperative */

/* The game time record holds the active flag at byte 0, the pause flag
   at byte 1 and the tick count at byte 8. The menus have a map of their
   own, so game time runs there too.
   Linux merges this weak definition with gamepad_script_levels.h's. Windows
   rejects duplicates, so use the script's definition there. */
#ifdef _WIN32
extern volatile port_game_address port_room_level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A");
#else
volatile port_game_address port_room_level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A")
	__attribute__((weak)) = 0;
#endif

int port_window_level_ticks(unsigned *ticks)
{
	const unsigned char *time = PORT_LOAD(unsigned char *, port_room_level_time);
	if (!time || !time[0] || time[1])
		return 0;
	memcpy(ticks, time + 8, sizeof(*ticks));
	return 1;
}

/* The window checks the session manager's initialized flag and its party and match addresses.
   port_room_machines counts machines in the party. port_room_leave(0)
   starts a normal exit from both sessions, allowing time to notify peers
   and hand over hosting. Each session's state reaches 0 when it ends. */
unsigned char port_room_sessions[0x40] __asm__("?g_session_lifecycle_state@@3Us_session_states@@A")
	__attribute__((weak)) = {0};
int __attribute__((fastcall)) port_room_machines(void)
	__asm__("?session_party_machine_count@@Y" PORT_CC("I") "JXZ") __attribute__((weak));
int __attribute__((fastcall)) port_room_machines(void)
{
	return 0;
}
void __attribute__((fastcall)) port_room_leave(_Bool at_once)
	__asm__("?session_lobby_leave_both@@Y" PORT_CC("I") "X_N@Z") __attribute__((weak));
void __attribute__((fastcall)) port_room_leave(_Bool at_once)
{
	(void)at_once;
}
#define PORT_ROOM_SESSION_A 0x34 /* offset of the party session's address in port_room_sessions */
#define PORT_ROOM_SESSION_B 0x3c /* and of the match session's */
#define PORT_ROOM_SESSION_STATE 0x741c /* offset of the state in a session's own record */

/* Says the last words to the player as the game ends. In a program with the runtime
   its own call (port/runtime/runtime.h) takes the place of this one */
void PORT_WINDOW_CALL port_player_say_end(const char *prefix, const char *text) __attribute__((weak));
void PORT_WINDOW_CALL port_player_say_end(const char *prefix, const char *text)
{
	fprintf(stderr, "%s%s\n", prefix, text);
	fflush(stderr);
}

int PORT_WINDOW_CALL __attribute__((weak)) port_host_disk_away(void)
{
	return 0;
}

#define PORT_ROOM_MB (1u << 20)
#define PORT_ROOM_LEAVE 60.0 /* seconds the game has to leave a level at the most */
#define PORT_ROOM_SAVED 6.0  /* seconds the menus stand before the end. Their map loads after the save attempt */
#define PORT_CLOSE_LEAVE 30.0 /* seconds the game has to leave a level when the player closed the window and waits */
#define PORT_CLOSE_AGAIN 0.5 /* a close this soon after the first is the same one: one library tells it twice */
#define PORT_ROOM_TELL 12.0  /* seconds the game has to leave the others' session at the most */
#define PORT_ROOM_TOLD 0.5   /* extra seconds for the last message after the sessions end */

static struct
{
	int ready, off;
	unsigned fits, held;           /* MB */
	void *piece;                   /* the piece held back */
	double asked_at;               /* when the last check for room was made */
	int step;                      /* PORT_WINDOW_ROOM_... */
	int campaign;                  /* the game was asked to leave a campaign level */
	int ending;                    /* shutdown has begun and may be waiting for a session */
	double since, menu_since;      /* start of shortage or quit, and start of the save delay */
	port_window_room_call driver;  /* the graphics driver's own answer */
	int refused;                   /* a part's allocation was: set on any thread */
} port_room;

/* Count at most one second between frames. A suspended game or sleeping
   PC makes no progress toward leaving a level or writing a save, so a
   long gap must not consume the entire wait. */
static struct
{
	double last, sum;
} port_room_clock;

static double port_room_time(double now)
{
	double step = now - port_room_clock.last;
	port_room_clock.last = now;
	return port_room_clock.sum += step < 0 ? 0 : step > 1.0 ? 1.0 : step;
}

/* The leaving of a session with other machines (port_others_wait).
   THERE: not begun. TOLD: the game was asked to leave the session.
   LEFT: the session has ended, and the last message gets time to go out.
   DONE: nothing is left to wait for. since: when TOLD or LEFT began */
static struct
{
	enum { PORT_OTHERS_THERE, PORT_OTHERS_TOLD, PORT_OTHERS_LEFT, PORT_OTHERS_DONE } step;
	double since;
} port_others;

/* the player's close in a campaign level or with other machines */
static struct
{
	int asked;         /* the stage: 0, or PORT_WINDOW_CLOSING_...; any thread sets _ASKED, the next frame _LEVEL or _SESSION */
	double at;         /* the first close, by the caller's clock */
	double since, menu_since; /* when a frame took up the close and first saw the game outside solo play */
	const char *words; /* for the title */
} port_close;
static int port_system_ends; /* 1 when the system ends the program: the frames leave the session (port_window_others_told) */

#ifdef _WIN32
static void *port_room_take(unsigned megabytes)
{
	return VirtualAllocEx(GetCurrentProcess(), NULL, (size_t)megabytes * PORT_ROOM_MB,
		0x2000 /* reserve */, 1 /* no access */);
}

static void port_room_give(void *piece, unsigned megabytes)
{
	(void)megabytes;
	if (piece)
		VirtualFreeEx(GetCurrentProcess(), piece, 0, 0x8000 /* release */);
}
#else
static void *port_room_take(unsigned megabytes)
{
	void *piece = mmap(NULL, (size_t)megabytes * PORT_ROOM_MB, PROT_NONE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	return piece == MAP_FAILED ? NULL : piece;
}

static void port_room_give(void *piece, unsigned megabytes)
{
	if (piece)
		munmap(piece, (size_t)megabytes * PORT_ROOM_MB);
}
#endif

/* Checks whether the system and the driver, if present, have room for a block of the requested size.
   The driver can free resources it can recreate, so a failed system reservation gets another try
   if the driver reports enough room. */
static int port_room_fits(unsigned megabytes)
{
	void *piece = port_room_take(megabytes);
	const int had = piece != NULL;
	port_room_give(piece, megabytes);
	if (!port_room.driver)
		return had;
	if (!port_room.driver(PORT_WINDOW_ROOM_FITS, megabytes))
		return 0;
	if (had)
		return 1;
	piece = port_room_take(megabytes);
	port_room_give(piece, megabytes);
	return piece != NULL;
}

/* Returns the kind of game in play: PORT_ROOM_CAMPAIGN for a solo campaign,
   PORT_ROOM_SHARED for a multiplayer game or a cooperative campaign, 3 in the
   menus and 0 without the game. */
static int port_room_state(void)
{
	int state = 0;
	if (port_room_options)
		memcpy(&state, PORT_LOAD(unsigned char *, port_room_options) + PORT_ROOM_STATE, sizeof(state));
	/* main_perform_quit saves checkpoints only in solo campaigns.
	   Treat cooperative campaigns as multiplayer here. */
	if (state == PORT_ROOM_CAMPAIGN && PORT_LOAD(unsigned char *, port_room_options)[PORT_ROOM_COOPERATIVE])
		state = PORT_ROOM_SHARED;
	return state;
}

/* Is either session active? */
static int port_room_session(void)
{
	static const int sessions[2] = {PORT_ROOM_SESSION_A, PORT_ROOM_SESSION_B};
	int i, state = 0;
	for (i = 0; i < 2 && port_room_sessions[0] && !state; i++)
	{
		port_game_address session;
		memcpy(&session, port_room_sessions + sessions[i], sizeof(session));
		if (session)
			memcpy(&state, PORT_LOAD(unsigned char *, session) + PORT_ROOM_SESSION_STATE, sizeof(state));
	}
	return state != 0;
}

/* the leave of the others' session, a frame at a time: 1 while the end has
   to wait for it */
static int port_others_wait(double now)
{
	if (port_others.step == PORT_OTHERS_THERE)
	{
		/* (port_window_others_told reads the step on another thread: DONE only where it is) */
		const int there = port_room_session() && port_room_machines() >= 2;
		port_others.since = now;
		__atomic_store_n(&port_others.step, there ? PORT_OTHERS_TOLD : PORT_OTHERS_DONE, __ATOMIC_RELEASE);
		if (!there)
			return 0;
		port_room_leave(0);
	}
	if (port_others.step == PORT_OTHERS_TOLD)
	{
		if (now - port_others.since > PORT_ROOM_TELL)
		{
			fputs("port window: the session with the other machines did not end: they were perhaps not told\n", stderr);
			fflush(stderr);
			__atomic_store_n(&port_others.step, PORT_OTHERS_DONE, __ATOMIC_RELEASE);
		}
		else if (!port_room_session())
		{
			port_others.step = PORT_OTHERS_LEFT;
			port_others.since = now;
		}
	}
	if (port_others.step == PORT_OTHERS_LEFT && now - port_others.since >= PORT_ROOM_TOLD)
		__atomic_store_n(&port_others.step, PORT_OTHERS_DONE, __ATOMIC_RELEASE);
	return port_others.step != PORT_OTHERS_DONE;
}

/* Register the driver's callback for address space checks and reserves.
   If checks are already running and the game still has enough room,
   ask the driver to hold the configured reserve now, if any. */
void PORT_WINDOW_CALL port_window_room_driver(port_window_room_call call)
{
	port_room.driver = call;
	if (call && port_room.ready && !port_room.off && port_room.step == PORT_WINDOW_ROOM_ENOUGH && port_room.held)
		call(PORT_WINDOW_ROOM_HOLD, port_room.held);
}

void PORT_WINDOW_CALL port_window_room_refused(void)
{
	__atomic_store_n(&port_room.refused, 1, __ATOMIC_RELEASE);
}

int PORT_WINDOW_CALL port_window_room(void)
{
	return port_room.step;
}

static void port_room_start(void)
{
	const char *asked = getenv("HALO2_PORT_WINDOW_ROOM");
	char *end;
	port_room.ready = 1;
	port_room.fits = port_room.held = 48;
	/* A 64-bit program still handles close requests but skips address checks. */
	port_room.off = sizeof(void *) > 4;
	if (asked && *asked)
	{
		unsigned long fits = strtoul(asked, &end, 10);
		const char *reserve = end != asked && *end == ',' ? end + 1 : NULL;
		unsigned long held = reserve ? strtoul(reserve, &end, 10) : port_room.held;
		if (end == asked || end == reserve || *end || fits > 2048 || held > 2048)
			port_window_note("HALO2_PORT_WINDOW_ROOM is not FITS[,HELD] in MB: the usual room is kept");
		else
		{
			port_room.fits = (unsigned)fits;
			port_room.held = (unsigned)held;
			port_room.off |= !fits;
		}
	}
	if (port_room.off || !port_room.held)
		return;
	port_room.piece = port_room_take(port_room.held);
	if (port_room.driver)
		port_room.driver(PORT_WINDOW_ROOM_HOLD, port_room.held);
}

/* Ends the game when the addresses run short. It waits for a session with
   other machines to end or time out, a frame at a time.
   Then it says the last words to the player and closes the window */
static void port_room_end(double now)
{
	port_room.ending = 1;
	if (port_others_wait(now))
		return;
	port_room.step = PORT_WINDOW_ROOM_ENDED;
	port_window_player_end(); /* the player needs the pointer for the message */
	port_player_say_end("port window: room: ", port_room.campaign ?
		"The game was running out of memory addresses, of which a 32-bit program has 4 GB. The window asked the game to "
		"save your campaign before closing. Start it again and check your saved game." :
		"The game was running out of memory addresses, of which a 32-bit program has 4 GB, and has closed before it could "
		"crash. Your settings are saved. Start it again to go on.");
	port_window_end();
}

int port_window_closing(void)
{
	return __atomic_load_n(&port_close.asked, __ATOMIC_ACQUIRE);
}

const char *port_window_closing_words(void)
{
	return port_window_closing() ? port_close.words : NULL;
}

int port_window_close_waits(double now)
{
	const char *setting = getenv("HALO2_PORT_WINDOW_CLOSE"), *said;
	/* Until the next frame handles the first close, allow the full leave
	   timeout for a stalled driver. After that, or while the game waits for
	   a disk that is away and may never make another frame, ignore only
	   duplicate close events within PORT_CLOSE_AGAIN of the first. */
	if (port_window_closing())
		return now - port_close.at < (port_window_closing() == PORT_WINDOW_CLOSING_ASKED && !port_host_disk_away() ?
			PORT_CLOSE_LEAVE : PORT_CLOSE_AGAIN);
	if (setting && strcmp(setting, "now") == 0)
		return 0;
	if (port_room_state() == PORT_ROOM_CAMPAIGN)
		said = "port window: the window was closed in a campaign level: the level is left first, which saves it at its last "
			"checkpoint; closed once more, it ends at once\n";
	else if (port_room_session() && port_room_machines() > 1)
		said = "port window: the window was closed in a session with other machines: it is left first, so that they are told; "
			"closed once more, it ends at once\n";
	else
		return 0;
	port_close.at = now;
	port_close.words = port_room_state() == PORT_ROOM_CAMPAIGN ? "saving your campaign, then closing" :
		"leaving the other players' game, then closing";
	__atomic_store_n(&port_close.asked, PORT_WINDOW_CLOSING_ASKED, __ATOMIC_RELEASE);
	fputs(said, stderr);
	fflush(stderr);
	return 1;
}

/* A campaign level is not left here, since a save can take longer than the system waits. */
int PORT_WINDOW_CALL port_window_others_told(void)
{
	const char *setting = getenv("HALO2_PORT_WINDOW_CLOSE");
	if (!__atomic_load_n(&port_system_ends, __ATOMIC_ACQUIRE) && (!port_room.ready || port_window_closing() ||
		(setting && !strcmp(setting, "now")) || !port_room_session() || port_room_machines() < 2))
		return 1;
	__atomic_store_n(&port_system_ends, 1, __ATOMIC_RELEASE);
	return __atomic_load_n(&port_others.step, __ATOMIC_ACQUIRE) == PORT_OTHERS_DONE;
}

/* Advances the player's close by one frame. Returns 1 if it handles a pending
   close, even when it ends the run on this frame. Returns 0 if no close is pending. */
static int port_close_step(double now)
{
	const int asked = port_window_closing(), level = port_room_state() == PORT_ROOM_CAMPAIGN;
	if (!asked)
		return 0;
	if (asked == PORT_WINDOW_CLOSING_ASKED)
	{
		const int others = !level && port_room_session();
		__atomic_store_n(&port_close.asked,
			others ? PORT_WINDOW_CLOSING_SESSION : PORT_WINDOW_CLOSING_LEVEL, __ATOMIC_RELEASE);
		port_close.since = now;
		if (level)
			port_room_requests[PORT_ROOM_QUIT] = 1;
	}
	if (port_window_closing() == PORT_WINDOW_CLOSING_SESSION)
	{
		if (!port_others_wait(now))
			port_window_end();
		return 1;
	}
	if (level ? now - port_close.since > PORT_CLOSE_LEAVE : port_close.menu_since > 0 &&
		now - port_close.menu_since >= PORT_ROOM_SAVED)
	{
		if (level)
			fputs("port window: the level did not end in time: it closes without waiting for a save\n", stderr);
		port_window_end();
	}
	else if (!level && port_close.menu_since == 0)
		port_close.menu_since = now;
	return 1;
}

/* Returns whether the room for more addresses is gone. While it lasts, asks once a second whether a piece of the
   size asked for still fits. After a refused allocation it counts as gone at once, with no such look. The first
   time it is gone, gives the game what was held back and says so in the log. */
static int port_room_is_short(double now, int refused)
{
	if (port_room.step != PORT_WINDOW_ROOM_ENOUGH)
		return 1;
	if (!refused && now - port_room.asked_at < 1.0)
		return 0;
	port_room.asked_at = now;
	if (!refused && port_room_fits(port_room.fits))
		return 0;
	port_room_give(port_room.piece, port_room.held);
	port_room.piece = NULL;
	if (port_room.driver)
		port_room.driver(PORT_WINDOW_ROOM_LET_GO, port_room.held);
	__atomic_store_n(&port_room.refused, 0, __ATOMIC_RELEASE);
	port_room.step = PORT_WINDOW_ROOM_SHORT;
	port_room.since = now;
	fprintf(stderr, "port window: room: %s; the %u MB held back are given to it, and the game prepares to close\n",
		refused ? "an allocation was refused" : "no free piece of addresses of the size asked for is left",
		port_room.held);
	fflush(stderr);
	return 1;
}

/* Short of room in a solo campaign level: ask the game once to leave it and save.
   The game tries to restore the selected checkpoint before saving. */
static void port_room_leave_campaign(double now)
{
	if (!port_room.campaign)
	{
		port_room.campaign = 1;
		port_room.since = now;
		port_room_requests[PORT_ROOM_QUIT] = 1;
	}
	else if (now - port_room.since > PORT_ROOM_LEAVE)
	{
		port_room.campaign = 0; /* the level is still running. The save may have finished. */
		port_room_end(now);
	}
}

/* Short of room in a game with other players: end it on any reported allocation failure, even one that
   triggers the release of the reserve on this frame. Otherwise let play continue while the smaller block
   still fits. Check once a second. */
static void port_room_watch_shared(double now, int refused)
{
	if (!refused && now - port_room.asked_at < 1.0)
		return;
	port_room.asked_at = now;
	if (refused || !port_room_fits(port_room.fits / 4 + 1))
		port_room_end(now);
}

/* On system exit, handle only the session. Otherwise advance a pending
   close before checking address space or continuing a shutdown for lack of room.
   Call on the presenting thread with no lock held if still open after events. */
void port_window_room_step(double now)
{
	int state, refused;
	now = port_room_time(now);
	if (!port_room.ready)
		port_room_start();
	if (__atomic_load_n(&port_system_ends, __ATOMIC_ACQUIRE))
	{
		port_others_wait(now);
		return;
	}
	if (port_room.step == PORT_WINDOW_ROOM_ENDED || port_close_step(now) || port_room.off)
		return;
	if (port_room.ending)
	{
		port_room_end(now);
		return;
	}
	refused = __atomic_load_n(&port_room.refused, __ATOMIC_ACQUIRE);
	if (!port_room_is_short(now, refused))
		return;
	state = port_room_state();
	if (state == PORT_ROOM_CAMPAIGN)
		port_room_leave_campaign(now);
	else if (state == PORT_ROOM_SHARED)
		port_room_watch_shared(now, refused);
	/* In the menus, start shutdown at once unless the game leaves a solo campaign
	   to save it. In that case, wait PORT_ROOM_SAVED seconds in the menus before
	   shutdown. The menu map loads after the attempt to save. */
	else if (!port_room.campaign)
		port_room_end(now);
	else if (port_room.menu_since == 0)
		port_room.menu_since = now;
	else if (now - port_room.menu_since >= PORT_ROOM_SAVED)
		port_room_end(now);
}
