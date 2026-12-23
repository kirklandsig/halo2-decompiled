/* port/window/window_test_room.c: window_room.c alone, with a made-up game
   and a clock of the test's own. The addresses are really taken, down to
   the last piece, as a driver's memory takes them: a case a program, since
   each begins with a program's whole room. */

#ifndef _WIN32
#define _GNU_SOURCE
#include <sys/mman.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "window.h"
#include "window_backend.h"

#ifdef _WIN32
__declspec(dllimport) void *__stdcall VirtualAlloc(void *address, size_t size, unsigned long type, unsigned long protection);
#endif

/* the game's own: its options (what is played at 8) and the main loop's requests */
static unsigned char options[64];
unsigned char *volatile test_options __asm__("?g_4e6948@@3PAUs_game_options_view@@A") = options;
unsigned char test_requests[0x54] __asm__("?main_globals@@3Us_main_globals@@A");
#define QUIT test_requests[0x49]

static int failed, closes, says, notes;
static char said[600];
static double now = 100.0;

static void check(int good, const char *what)
{
	printf("%s room %s\n", good ? "PASS" : "FAIL", what);
	failed += !good;
}

void port_window_on_close(void) { closes++; }
void port_window_note(const char *text) { (void)text; notes++; }
void PORT_WINDOW_CALL port_host_player_say(const char *prefix, const char *text)
{
	(void)prefix;
	says++;
	snprintf(said, sizeof(said), "%s", text);
}

static void *take(unsigned megabytes)
{
#ifdef _WIN32
	return VirtualAlloc(NULL, (size_t)megabytes << 20, 0x2000, 1);
#else
	void *piece = mmap(NULL, (size_t)megabytes << 20, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	return piece == MAP_FAILED ? NULL : piece;
#endif
}

/* every piece of so many MB there is; how many */
static int eat(unsigned megabytes)
{
	int n = 0;
	while (take(megabytes))
		n++;
	return n;
}

static void play(int state) { memcpy(options + 8, &state, sizeof(state)); }

/* so many seconds of frames, ten a second */
static void frames(double seconds)
{
	int i, n = (int)(seconds * 10 + 0.5);
	for (i = 0; i < n; i++)
		port_window_room_step(now += 0.1);
}

static int asked[3], driver_fits = 1;
static int PORT_WINDOW_CALL driver(int what, unsigned megabytes)
{
	asked[what] += megabytes != 0;
	return driver_fits;
}

int main(int count, char **words)
{
	const char *mode = count > 1 ? words[1] : "";
	play(1);
	frames(5);
	if (!strcmp(mode, "off"))
	{
		eat(16);
		frames(5);
		check(port_window_room() == PORT_WINDOW_ROOM_ENOUGH && !QUIT && !says, "0 turns the look off");
	}
	else if (!strcmp(mode, "bad"))
	{
		check(notes == 1 && port_window_room() == PORT_WINDOW_ROOM_ENOUGH, "a setting that is no number is said, once");
		check(eat(48) > 0 && (frames(2), QUIT), "and the usual room is kept");
	}
	else if (!strcmp(mode, "campaign"))
	{
		check(port_window_room() == PORT_WINDOW_ROOM_ENOUGH && !QUIT && !says, "with room left nothing happens");
		check(eat(48) > 20, "the addresses are taken to the last piece of 48 MB");
		frames(2);
		check(port_window_room() == PORT_WINDOW_ROOM_SHORT && QUIT == 1, "the game is asked to leave the level as its quit does");
		check(take(48) != NULL, "the piece held back is free for the driver");
		check(!says && !closes, "and the game is not ended before it has left");
		QUIT = 0;
		frames(20);
		check(!QUIT && !closes, "it is asked once");
		play(3);
		frames(5);
		check(!closes, "the menus stand a while: the save is written behind them");
		frames(3);
		check(closes == 1 && says == 1 && strstr(said, "saved your campaign"), "the player is told, and the game closed");
		frames(30);
		check(closes == 1 && says == 1 && port_window_room() == PORT_WINDOW_ROOM_ENDED, "once");
	}
	else if (!strcmp(mode, "stuck"))
	{
		eat(48);
		frames(50);
		check(QUIT && !closes, "a level that does not end is waited for");
		frames(15);
		check(closes == 1 && says == 1 && !strstr(said, "saved your campaign"),
			"a minute at the most, and nobody is told it was saved");
	}
	else if (!strcmp(mode, "shared"))
	{
		play(2);
		eat(48);
		frames(120);
		check(port_window_room() == PORT_WINDOW_ROOM_SHORT && !closes && !QUIT, "a split screen game goes on in the piece given back");
		eat(4);
		frames(2);
		check(closes == 1 && says == 1, "until that is needed too");
	}
	else if (!strcmp(mode, "shared-end"))
	{
		play(2);
		eat(48);
		frames(30);
		play(3);
		frames(1);
		check(closes == 1 && says == 1, "after the game the menus do not begin another");
	}
	else if (!strcmp(mode, "menu"))
	{
		play(3);
		eat(48);
		frames(2);
		check(closes == 1 && says == 1 && !QUIT, "in the menus it ends at once");
	}
	else if (!strcmp(mode, "refused"))
	{
		port_window_room_refused();
		frames(0.1);
		check(QUIT == 1 && port_window_room() == PORT_WINDOW_ROOM_SHORT, "a refused allocation counts as no room, at the next frame");
	}
	else if (!strcmp(mode, "driver"))
	{
		port_window_room_driver(driver);
		check(asked[PORT_WINDOW_ROOM_HOLD] == 1, "the driver holds a piece of its own");
		frames(5);
		check(asked[PORT_WINDOW_ROOM_FITS] >= 4 && asked[PORT_WINDOW_ROOM_FITS] <= 6, "it is asked once a second");
		driver_fits = 0;
		frames(2);
		check(QUIT == 1 && asked[PORT_WINDOW_ROOM_LET_GO] == 1, "its no is enough, and its piece is let go");
	}
	else
		check(0, "no such case");
	printf("done %d\n", failed);
	fflush(stdout);
	return failed != 0;
}
