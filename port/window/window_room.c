/* port/window/window_room.c: a word and a clean end when the program runs
   out of addresses.

   The game is a 32-bit program: 4 GB of addresses for everything, the
   graphics driver in its process too. A driver that finds none left may
   fault on a thread of its own, and the game is gone with no word and the
   campaign's progress since the last quit with it (README.md, "When the
   addresses run out"). So the window, which every frame passes through on
   the game's own thread:

   - holds a piece of addresses back from its opening on;
   - asks once a second whether one more piece would fit;
   - when none does, or a part of the port says that an allocation was
     refused (port_window_room_refused), gives the held piece back, so that
     the driver has room for the seconds that follow, tells the player, and
     ends the game where nothing is lost: a campaign level is left as the
     pause screen's quit leaves it, which saves it; a split screen game goes
     on to its end, or until the last of the room is needed; in the menus
     there is nothing to wait for. Other machines are told first.

   HALO2_PORT_WINDOW_ROOM=FITS[,HELD]: the piece asked for and the piece
   held, in MB (default 48,48); 0 turns all of this off.

   The player's close goes the same way (README.md, "Closed in a campaign
   level"): the game keeps a level's checkpoints in memory and writes them
   to the profile only as the level is left, so a window closed in the
   middle of one would throw them away. And a machine that leaves a system
   link lobby or game has to say so: one that only falls silent stands in
   the others' game until they give it up. So with other machines in the
   session the game leaves it first, as the pause screen's quit does, by
   both ways to the end: the player's close and the want of addresses.
   HALO2_PORT_WINDOW_CLOSE=now ends the game at once. */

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
#include "window_backend.h"

#ifdef _WIN32
/* the two calls with a process: the plain ones are the runtime's own here
   (port/runtime/host_windows.h) */
__declspec(dllimport) void *__stdcall GetCurrentProcess(void);
__declspec(dllimport) void *__stdcall VirtualAllocEx(void *process, void *address, size_t size, unsigned long type,
	unsigned long protection);
__declspec(dllimport) int __stdcall VirtualFreeEx(void *process, void *address, size_t size, unsigned long type);
#endif

/* The game's own words for it: its options (what is played: 1 a campaign
   level, 2 a game of several players, 3 the menus) and the main loop's
   requests, of which the pause screen's quit is one byte. Named by the
   game's symbols and defined here weakly, null, as the runtime's gamepad
   script names the game's time (its comment says why): in the game's image
   the game's own take their place, and a program without the game has
   nothing to save. */
volatile port_game_address port_room_options __asm__("?g_current_game_options@@3PAUs_game_options_view@@A") __attribute__((weak)) = 0;
unsigned char port_room_requests[0x54] __asm__("?main_globals@@3Us_main_globals@@A") __attribute__((weak)) = {0};
#define PORT_ROOM_STATE 8
#define PORT_ROOM_QUIT 0x49
#define PORT_ROOM_CAMPAIGN 1
#define PORT_ROOM_SHARED 2
#define PORT_ROOM_TWO 0x134 /* whether two play the campaign on this copy */

/* The game's time: a map is there (a level, or the menus' own), it stands
   still (a pause), and at +8 its updates so far. The runtime's gamepad script names it too, by a weak
   definition of its own: two of those are one on Linux, and on Windows an
   error, so there the script's is this one's as well */
#ifdef _WIN32
extern volatile port_game_address port_room_level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A");
#else
volatile port_game_address port_room_level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A") __attribute__((weak)) = 0;
#endif

int port_window_level_ticks(unsigned *ticks)
{
	const unsigned char *time = PORT_LOAD(unsigned char *, port_room_level_time);
	if (!time || !time[0] || time[1])
		return 0;
	memcpy(ticks, time + 8, sizeof(*ticks));
	return 1;
}

/* And its sessions with other machines: the manager's record (a byte that
   says it is there, and the two sessions' addresses), the count of the
   machines in the session, and the leave of both sessions, the call of the
   pause screen's quit: with 0 the others are told, and a machine that led
   the session hands it on, over the frames that follow; the session's
   state is 0 when that is done. */
unsigned char port_room_sessions[0x40] __asm__("?g_session_lifecycle_state@@3Us_session_states@@A") __attribute__((weak)) = {0};
int __attribute__((fastcall)) port_room_machines(void) __asm__("?session_party_machine_count@@Y" PORT_CC("I") "JXZ") __attribute__((weak));
int __attribute__((fastcall)) port_room_machines(void)
{
	return 0;
}
void __attribute__((fastcall)) port_room_leave(_Bool at_once) __asm__("?session_lobby_leave_both@@Y" PORT_CC("I") "X_N@Z") __attribute__((weak));
void __attribute__((fastcall)) port_room_leave(_Bool at_once)
{
	(void)at_once;
}
#define PORT_ROOM_SESSION_A 0x34
#define PORT_ROOM_SESSION_B 0x3c
#define PORT_ROOM_SESSION_STATE 0x741c /* in a session */

/* the runtime's line for the player (port/runtime/host_player.h), where it
   has one; this one until then */
void PORT_WINDOW_CALL port_host_player_say(const char *prefix, const char *text) __attribute__((weak));
void PORT_WINDOW_CALL port_host_player_say(const char *prefix, const char *text)
{
	fprintf(stderr, "%s%s\n", prefix, text);
	fflush(stderr);
}
#define PORT_ROOM_MB (1u << 20)
#define PORT_ROOM_LEAVE 60.0 /* seconds the game has to leave a level at the most */
#define PORT_ROOM_SAVED 6.0  /* and the menus stand before the end: the save is written behind them */
#define PORT_CLOSE_LEAVE 30.0 /* the same for a player who closed the window and waits */
#define PORT_CLOSE_AGAIN 0.5 /* a close this soon after the first is the same one: one library tells it twice */
#define PORT_ROOM_TELL 12.0  /* seconds the game has to leave the others' session at the most */
#define PORT_ROOM_TOLD 0.5   /* and the frames after it: the last message is on its way */

static struct
{
	int ready, off;
	unsigned fits, held;           /* MB */
	void *piece;                   /* the piece held back */
	double asked_at;               /* the last question */
	int step;                      /* PORT_WINDOW_ROOM_... */
	int campaign;                  /* a campaign level was left for it */
	int ending;                    /* the end is decided: the others are told first */
	double since, menu_since;
	port_window_room_call driver;  /* the graphics driver's own answer */
	int refused;                   /* a part's allocation was: set on any thread */
} port_room;

/* The seconds the game was there: the clock's, but no more than one from
   frame to frame. A PC that sleeps stands still while the clock of Windows
   goes on, and a program that is stopped does so everywhere: hours past
   between two frames are not a minute in which a level did not end, nor the
   seconds the menus stand while the save is written. */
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

/* the other machines of the session, told that this one goes */
static struct
{
	enum { PORT_OTHERS_THERE, PORT_OTHERS_TOLD, PORT_OTHERS_LEFT, PORT_OTHERS_DONE } step;
	double since;
} port_others;

/* the player's close in a campaign level or with other machines */
static struct
{
	int asked;         /* set on any thread; once the game was asked to leave, PORT_WINDOW_CLOSING_... */
	double at;         /* the first close, by the caller's clock */
	double since, menu_since;
	const char *words; /* for the title */
} port_close;

static void *port_room_take(unsigned megabytes)
{
#ifdef _WIN32
	return VirtualAllocEx(GetCurrentProcess(), NULL, (size_t)megabytes * PORT_ROOM_MB, 0x2000 /* reserve */, 1 /* no access */);
#else
	void *piece = mmap(NULL, (size_t)megabytes * PORT_ROOM_MB, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	return piece == MAP_FAILED ? NULL : piece;
#endif
}

static void port_room_give(void *piece, unsigned megabytes)
{
	if (!piece)
		return;
#ifdef _WIN32
	(void)megabytes;
	VirtualFreeEx(GetCurrentProcess(), piece, 0, 0x8000 /* release */);
#else
	munmap(piece, (size_t)megabytes * PORT_ROOM_MB);
#endif
}

/* whether a piece fits: the system's word, and where there is one the
   driver's. A driver asked for room lets go what it can make again (the
   textures of a level left behind) before it says no, so where the system
   has none the driver is asked too, and then the system once more */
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

static int port_room_state(void)
{
	int state = 0;
	if (port_room_options)
		memcpy(&state, PORT_LOAD(unsigned char *, port_room_options) + PORT_ROOM_STATE, sizeof(state));
	/* the game never saves a campaign level that two play (main_perform_quit asks the same byte): nothing to leave it for */
	if (state == PORT_ROOM_CAMPAIGN && PORT_LOAD(unsigned char *, port_room_options)[PORT_ROOM_TWO])
		state = PORT_ROOM_SHARED;
	return state;
}

/* whether a session with another machine is on */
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
		port_others.step = PORT_OTHERS_DONE;
		if (!port_room_session() || port_room_machines() < 2)
			return 0;
		port_others.step = PORT_OTHERS_TOLD;
		port_others.since = now;
		port_room_leave(0);
	}
	if (port_others.step == PORT_OTHERS_TOLD)
	{
		if (now - port_others.since > PORT_ROOM_TELL)
		{
			fputs("port window: the session with the other machines did not end: they were perhaps not told\n", stderr);
			fflush(stderr);
			port_others.step = PORT_OTHERS_DONE;
		}
		else if (!port_room_session())
		{
			port_others.step = PORT_OTHERS_LEFT;
			port_others.since = now;
		}
	}
	if (port_others.step == PORT_OTHERS_LEFT && now - port_others.since >= PORT_ROOM_TOLD)
		port_others.step = PORT_OTHERS_DONE;
	return port_others.step != PORT_OTHERS_DONE;
}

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
	/* (a 64-bit program, the tests' tools among them, never gets there) */
	port_room.off = sizeof(void *) > 4;
	if (asked && *asked)
	{
		unsigned long fits = strtoul(asked, &end, 10), held = *end == ',' ? strtoul(end + 1, &end, 10) : port_room.held;
		if (end == asked || *end || fits > 2048 || held > 2048)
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

/* the others told, the last word, then the end the window's close gives */
static void port_room_end(double now)
{
	port_room.ending = 1;
	if (port_others_wait(now))
		return;
	port_room.step = PORT_WINDOW_ROOM_ENDED;
	port_host_player_say("port window: room: ", port_room.campaign ?
		"The game was running out of memory addresses, of which a 32-bit program has 4 GB. It has saved your campaign at "
		"its last checkpoint and closed. Start it again and choose the saved game to go on." :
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
	/* No frame of the game's since the first close: it stands in a call of the
	   driver, for seconds on a slow PC's first start, and the player closes the
	   window again because nothing happens. That is the same close, or the
	   level's save would be lost, for as long as a level is given to end */
	if (port_window_closing())
		return now - port_close.at < (port_window_closing() == PORT_WINDOW_CLOSING_ASKED ? PORT_CLOSE_LEAVE : PORT_CLOSE_AGAIN);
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

/* the close on its way, a frame at a time: 1 while there is one */
static int port_close_step(double now)
{
	const int asked = port_window_closing(), level = port_room_state() == PORT_ROOM_CAMPAIGN;
	if (!asked)
		return 0;
	if (asked == PORT_WINDOW_CLOSING_ASKED)
	{
		const int others = !level && port_room_session();
		__atomic_store_n(&port_close.asked, others ? PORT_WINDOW_CLOSING_SESSION : PORT_WINDOW_CLOSING_LEVEL, __ATOMIC_RELEASE);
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
			fputs("port window: the level did not end: it closes without a save\n", stderr);
		port_window_end();
	}
	else if (!level && port_close.menu_since == 0)
		port_close.menu_since = now;
	return 1;
}

/* once a presented frame, on the presenting thread, no lock held */
void port_window_room_step(double now)
{
	int state, refused;
	now = port_room_time(now);
	if (!port_room.ready)
		port_room_start();
	if (port_room.step == PORT_WINDOW_ROOM_ENDED || port_close_step(now) || port_room.off)
		return;
	if (port_room.ending)
	{
		port_room_end(now);
		return;
	}
	refused = __atomic_load_n(&port_room.refused, __ATOMIC_ACQUIRE);
	state = port_room_state();
	if (port_room.step == PORT_WINDOW_ROOM_ENOUGH)
	{
		if (!refused && now - port_room.asked_at < 1.0)
			return;
		port_room.asked_at = now;
		if (!refused && port_room_fits(port_room.fits))
			return;
		port_room_give(port_room.piece, port_room.held);
		port_room.piece = NULL;
		if (port_room.driver)
			port_room.driver(PORT_WINDOW_ROOM_LET_GO, port_room.held);
		__atomic_store_n(&port_room.refused, 0, __ATOMIC_RELEASE);
		port_room.step = PORT_WINDOW_ROOM_SHORT;
		port_room.since = now;
		fprintf(stderr, "port window: room: %s; the %u MB held back are given to it, and the game is ended where nothing is "
			"lost\n", refused ? "an allocation was refused" : "no free piece of addresses of the size asked for is left",
			port_room.held);
		fflush(stderr);
	}
	if (state == PORT_ROOM_CAMPAIGN)
	{
		if (!port_room.campaign)
		{
			port_room.campaign = 1;
			port_room.since = now;
			port_room_requests[PORT_ROOM_QUIT] = 1;
		}
		else if (now - port_room.since > PORT_ROOM_LEAVE)
		{
			port_room.campaign = 0; /* it did not leave: nothing was saved */
			port_room_end(now);
		}
	}
	else if (state == PORT_ROOM_SHARED)
	{
		/* the game played goes on, while there is room for the little it takes */
		if (refused || (now - port_room.asked_at >= 1.0 && (port_room.asked_at = now, !port_room_fits(port_room.fits / 4 + 1))))
			port_room_end(now);
	}
	else if (!port_room.campaign)
		port_room_end(now);
	else if (port_room.menu_since == 0)
		port_room.menu_since = now;
	else if (now - port_room.menu_since >= PORT_ROOM_SAVED)
		port_room_end(now);
}
