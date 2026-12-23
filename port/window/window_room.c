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
     there is nothing to wait for.

   HALO2_PORT_WINDOW_ROOM=FITS[,HELD]: the piece asked for and the piece
   held, in MB (default 48,48); 0 turns all of this off. */

#ifndef _WIN32
#define _GNU_SOURCE
#include <sys/mman.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window.h"
#include "window_backend.h"

#ifdef _WIN32
__declspec(dllimport) void *__stdcall VirtualAlloc(void *address, size_t size, unsigned long type, unsigned long protection);
__declspec(dllimport) int __stdcall VirtualFree(void *address, size_t size, unsigned long type);
#endif

/* The game's own words for it: its options (what is played: 1 a campaign
   level, 2 a game of several players, 3 the menus) and the main loop's
   requests, of which the pause screen's quit is one byte. Named by the
   game's symbols and defined here weakly, null, as the runtime's gamepad
   script names the game's time (its comment says why): in the game's image
   the game's own take their place, and a program without the game has
   nothing to save. */
unsigned char *volatile port_room_options __asm__("?g_4e6948@@3PAUs_game_options_view@@A") __attribute__((weak)) = NULL;
unsigned char port_room_requests[0x54] __asm__("?main_globals@@3Us_main_globals@@A") __attribute__((weak)) = {0};
#define PORT_ROOM_STATE 8
#define PORT_ROOM_QUIT 0x49
#define PORT_ROOM_CAMPAIGN 1
#define PORT_ROOM_SHARED 2

/* the runtime's line for the player (port/runtime/host_player.h), where it
   has one; this one until then */
void PORT_WINDOW_CALL port_host_player_say(const char *prefix, const char *text) __attribute__((weak));
void PORT_WINDOW_CALL port_host_player_say(const char *prefix, const char *text)
{
	fprintf(stderr, "%s%s\n", prefix, text);
	fflush(stderr);
}
#ifndef _WIN32
/* (window.c asks it when no window opens: somebody reads the lines) */
int PORT_WINDOW_CALL port_host_player_unread(void) __attribute__((weak));
int PORT_WINDOW_CALL port_host_player_unread(void)
{
	return 0;
}
#endif

#define PORT_ROOM_MB (1u << 20)
#define PORT_ROOM_LEAVE 60.0 /* seconds the game has to leave a level at the most */
#define PORT_ROOM_SAVED 6.0  /* and the menus stand before the end: the save is written behind them */

static struct
{
	int ready, off;
	unsigned fits, held;           /* MB */
	void *piece;                   /* the piece held back */
	double asked_at;               /* the last question */
	int step;                      /* PORT_WINDOW_ROOM_... */
	int campaign;                  /* a campaign level was left for it */
	double since, menu_since;
	port_window_room_call driver;  /* the graphics driver's own answer */
	int refused;                   /* a part's allocation was: set on any thread */
} port_room;

static void *port_room_take(unsigned megabytes)
{
#ifdef _WIN32
	return VirtualAlloc(NULL, (size_t)megabytes * PORT_ROOM_MB, 0x2000 /* reserve */, 1 /* no access */);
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
	VirtualFree(piece, 0, 0x8000 /* release */);
#else
	munmap(piece, (size_t)megabytes * PORT_ROOM_MB);
#endif
}

static int port_room_fits(unsigned megabytes)
{
	void *piece = port_room_take(megabytes);
	port_room_give(piece, megabytes);
	return piece && (!port_room.driver || port_room.driver(PORT_WINDOW_ROOM_FITS, megabytes));
}

static int port_room_state(void)
{
	int state = 0;
	if (port_room_options)
		memcpy(&state, port_room_options + PORT_ROOM_STATE, sizeof(state));
	return state;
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

/* the last word, then the end the window's close gives */
static void port_room_end(void)
{
	port_room.step = PORT_WINDOW_ROOM_ENDED;
	port_host_player_say("port window: room: ", port_room.campaign ?
		"The game was running out of memory addresses, of which a 32-bit program has 4 GB. It has saved your campaign at "
		"its last checkpoint and closed. Start it again and choose the saved game to go on." :
		"The game was running out of memory addresses, of which a 32-bit program has 4 GB, and has closed before it could "
		"crash. Your settings are saved. Start it again to go on.");
	port_window_on_close();
}

/* once a presented frame, on the presenting thread, no lock held */
void port_window_room_step(double now)
{
	int state, refused;
	if (!port_room.ready)
		port_room_start();
	if (port_room.off || port_room.step == PORT_WINDOW_ROOM_ENDED)
		return;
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
			port_room_end();
		}
	}
	else if (state == PORT_ROOM_SHARED)
	{
		/* the game played goes on, while there is room for the little it takes */
		if (refused || (now - port_room.asked_at >= 1.0 && (port_room.asked_at = now, !port_room_fits(port_room.fits / 4 + 1))))
			port_room_end();
	}
	else if (!port_room.campaign)
		port_room_end();
	else if (port_room.menu_since == 0)
		port_room.menu_since = now;
	else if (now - port_room.menu_since >= PORT_ROOM_SAVED)
		port_room_end();
}
