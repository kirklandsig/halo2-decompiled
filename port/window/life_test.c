/* A player can always get back to a centered picture on a display that
   exists. A minimized window does no drawing. With capture on, the window
   holds the pointer once the desktop settles if focused and not dragging.
   A close either starts a wait or ends the game. Each frame counts at most
   one second toward the save timeout. The end releases the mouse and happens once.

   clang --target=x86_64-linux-gnu -O2 -w -Iport/platform port/window/life_test.c port/window/window_counts.c \
       port/window/window_draw.c port/window/window_map.c port/window/window_script.c \
       -Wl,--wrap=clock_gettime -pthread -ldl -lm -o build/life && build/life */
#define main walk_tests
#include "window_test_walk.c"
#undef main
#include "window_player.c"
#include "window_room.c"
#include "window_title.c"
#include "window_test_search.h"

enum action {
	away, back, put_away, fetch, f11, move_over, smaller, cable, hold, release, free_mouse,
	picture, menu, level, cross, half_second, sleep_pc, second, minimize_at_close
};
static const char *const names[] = {
	"away", "back", "minimize", "restore", "F11", "move", "shrink", "cable", "drag", "drop", "free",
	"frame", "menu", "level", "close", "half-second", "sleep", "second", "minimize"
};

/* The game clock advances only on explicit steps. The PC's message clock
   is the walk's, which advances 60 ms on each read. */
static unsigned half_seconds;
static int capture;
int __wrap_clock_gettime(clockid_t clock, struct timespec *time)
{
	time->tv_sec = half_seconds / 2;
	time->tv_nsec = half_seconds % 2 * 500000000;
	return 0;
}

static unsigned char game[512];
static unsigned char pixels[640 * 480 * 4] = {255};
static uint32_t start_ticks;
static __typeof__(port_system_front) start_front;
static __typeof__(pc) start_pc;
static __typeof__(wine) start_wine;
static __typeof__(port_window) start_window;
static __typeof__(port_window_player) start_player;
static __typeof__(port_window_title) start_title;
static __typeof__(port_system_input) start_input;
static __typeof__(port_system_sizes) start_sizes;

/* Hand over the same test picture, including when the window is minimized. */
static int show_frame(void)
{
	return port_window_present(pixels, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
}

/* The walks run on the presenting thread. Restore the first frame's
   state between paths. No other thread owns a message or a lock. */
static void restart(void)
{
	ticks = start_ticks;
	port_system_front = start_front;
	pc = start_pc;
	wine = start_wine;
	port_window = start_window;
	port_window_player = start_player;
	port_window_title = start_title;
	port_system_input = start_input;
	port_system_sizes = start_sizes;
	memset(&port_system_full, 0, sizeof port_system_full);
	memset(&port_close, 0, sizeof port_close);
	port_window_answerable = 1;
	port_system_hidden = 0;
	displays[1].there = 1;
	half_seconds = 200;
	port_room_clock.last = 100;
	port_room_clock.sum = 1;
	game[PORT_ROOM_STATE] = PORT_ROOM_CAMPAIGN;
	port_room_requests[PORT_ROOM_QUIT] = interrupts = 0;
}

/* Check the two possible limiting sides independently, including the
   odd pixel of a bar that cannot be divided evenly. */
static const char *frame_rule(void)
{
	rect_t r;
	if (show_frame() != !pc.minimized)
		return "wrong frame delivery";
	my_client(THE_WINDOW, &r);
	if (!pc.minimized)
	{
		const struct port_window_picture p = port_window.picture;
		int w = r.right, h = r.bottom;
		if (3 * w > 4 * h)
			w = (4 * h + 1) / 3;
		else
			h = (3 * w + 2) / 4;
		if ((int)p.width != w || (int)p.height != h || (int)p.x != (r.right - w) / 2 || (int)p.y != (r.bottom - h) / 2)
			return "picture has the wrong size or place";
	}
	return NULL;
}

/* Move to the other scale, or give the window a smaller, odd inside. */
static void place_window(int move)
{
	if (pc.minimized || !titled() || pc.looping)
		return;
	if (move)
	{
		if (!displays[1].there)
			return;
		my_place(THE_WINDOW, NULL, pc.at.left < 1280 ? 1600 : 80, 80, 0, 0, KEEP_SIZE);
	}
	else
	{
		int side, top;
		frame_of(pc.density, &side, &top);
		my_place(THE_WINDOW, NULL, 0, 0, 257 + 2 * side, 131 + side + top, KEEP_PLACE);
	}
}

/* One desktop change, followed by a turn to take the messages. */
static const char *desktop_step(enum action a)
{
	switch (a)
	{
	case away: set_focus(0); break;
	case back: if (!pc.minimized) set_focus(1); break;
	case put_away: if (!pc.looping) minimize_window(); break;
	case fetch: show_minimized_window(); break;
	case f11: if (!pc.looping) press_fullscreen_key(); break;
	case move_over: case smaller: place_window(a == move_over); break;
	case cable:
		if (displays[1].there)
			unplug();
		else
			plug_in();
		if (!pc.minimized)
			placed(0);
		tell(PORT_SYSTEM_DISPLAY_CHANGE, TEST_BITS_PER_PIXEL, 0);
		break;
	case hold: if (!pc.minimized && pc.focus && titled()) loop_begins(); break;
	case release: loop_ends(); break;
	case free_mouse: my_clip(NULL); break;
	case picture: return frame_rule();
	default: abort();
	}
	port_window_events(PORT_WINDOW_AT_READ);
	return NULL;
}

/* A free pointer is visible and can reach the whole desktop. A held
   pointer is hidden and confined to the inside of the window. */
static int pointer_matches(int held)
{
	rect_t room = desktop();
	if (held && !port_system_inside(&room))
		return 0;
	return pc.cursor == -held && port_system_same(&pc.room, &room);
}

/* Once the desktop settles, the next picture must be whole. */
static const char *desktop_order(struct path path, unsigned *key)
{
	int full = 0, original = -1;
	restart();
	for (int i = 0; i < path.length; i++)
	{
		enum action a = path.steps[i];
		if (a == f11 && pc.focus && !pc.looping && !pc.minimized)
		{
			full = !full;
			if (full)
				original = display_of(&pc.at, 1);
		}
		if (a == cable && original == 1)
			original = -1;
		const char *fault = desktop_step(a);
		if (fault)
			return fault;
		if (original >= 0 && display_of(&pc.at, 1) != original)
			return "left the original display";
		if (!full)
			original = -1;
	}
	if (!pc.minimized && full && !port_system_same(&pc.at, &displays[display_of(&pc.at, 1)].whole))
		return "first turn after display change missed refit";
	if (full != port_window.fullscreen || full == titled())
		return "missed full screen switch";
	rect_t all = desktop();
	if ((!capture || !pc.focus || pc.looping) && !pointer_matches(0))
		return "pointer not returned";
	const rect_t *small = full ? &port_system_full.outside : &pc.at;
	*key = pc.focus + 2 * pc.minimized + 4 * full + 8 * displays[1].there + 16 * pc.looping +
		32 * (small->left >= 1280) + 64 * (small->right - small->left < 500) + 128 * (pc.density != USUAL) +
		256 * port_system_full.waiting + 512 * port_system_same(&pc.room, &all) +
		1024 * (original + 1) + 3072 * port_system_full.changed;
	if (pc.minimized)
		show_minimized_window();
	ticks += 1000;
	port_system_turn();
	ticks += 1000;
	port_system_turn();
	if (full && !port_system_same(&pc.at, &displays[display_of(&pc.at, 1)].whole))
		return "full screen did not recover";
	if (display_of(&pc.at, 0) < 0)
		return "window on no display";
	if (!pointer_matches(capture && pc.focus && !pc.looping))
		return "pointer in the wrong place after the desktop settled";
	return frame_rule();
}

/* A close can arrive between frames. Count time between clicks in real
   half seconds, but give each frame at most two toward a save. */
static const char *close_order(struct path path, unsigned *key)
{
	int playing = 1, asked = 0, handled = 0, ended = 0, quit = 0;
	unsigned first = 0, last = 200, elapsed = 0, menus = 0;
	restart();
	for (int i = 0; i < path.length + 32; i++)
	{
		enum action a = picture;
		if (i < path.length)
			a = picture + path.steps[i];
		else
		{
			/* Record the state before checking the exact end of the
			   wait with one picture a second, even in a stuck level. */
			if (i == path.length)
			{
				unsigned gap = half_seconds - last, age = half_seconds - first;
				/* At this depth at most four pairs of time and frame steps
				   can follow the close and its first frame. */
				*key = 1 + playing + 2 * asked + 4 * handled + 8 * (age >= 1) + 16 * (age >= 60) +
					32 * pc.minimized + 64 * (gap > 2 ? 2 : gap) + 192 * elapsed + 1920 * menus;
			}
			if (!handled || half_seconds != last)
				return NULL; /* the frame step checks a pending close or time gap */
			half_seconds += 2;
		}
		switch (a)
		{
		case menu: case level:
			playing = a == level;
			game[PORT_ROOM_STATE] = playing ? PORT_ROOM_CAMPAIGN : 3;
			port_window_report_input_mode(0, !playing);
			break;
		case cross:
			tell(PORT_SYSTEM_CLOSE, 0, 0);
			if (!asked)
			{
				first = half_seconds;
				asked = playing;
				ended = !playing;
			}
			else if (half_seconds - first >= (handled ? 1 : 60))
				ended = 1;
			break;
		case minimize_at_close: minimize_window(); break;
		case half_second: half_seconds++; break;
		case sleep_pc: half_seconds += 7200; break;
		case second: half_seconds += 2; break;
		case picture:
			show_frame();
			if (asked && !handled)
			{
				handled = 1;
				quit = playing;
			}
			else if (handled)
				elapsed += half_seconds - last > 2 ? 2 : half_seconds - last;
			last = half_seconds;
			if (handled && !playing && !menus)
				menus = elapsed + 1;
			if (handled && (playing ? elapsed > 60 : elapsed + 1 >= menus + 12))
				ended = 1;
			break;
		default: abort();
		}
		if (interrupts != (unsigned)ended || port_window_wanted() == ended)
			return "wrong end";
		if (!pointer_matches(capture && pc.focus && !ended))
			return "wrong pointer hold during close";
		if (ended)
		{
			if (i < path.length)
				*key = 0;
			break;
		}
		if (port_room_requests[PORT_ROOM_QUIT] != quit || (handled && !strstr(port_window_title.text, "saving")))
			return "missing save or title";
		port_room_requests[PORT_ROOM_QUIT] = quit = 0; /* the game takes the request */
	}
	if (asked && !ended)
		return "close did not finish";
	if (interrupts)
	{
		tell(PORT_SYSTEM_CLOSE, 0, 0);
		set_focus(0);
		set_focus(1);
		if (interrupts != 1 || show_frame() || port_window_answer() || !pointer_matches(0))
			return "end repeated or window still active";
	}
	return NULL;
}

/* Save the starting state for this capture setting, then search desktop changes and closes. */
static int search_desktop_and_close(void)
{
	start_ticks = ticks;
	start_front = port_system_front;
	start_pc = pc;
	start_wine = wine;
	start_window = port_window;
	start_player = port_window_player;
	start_title = port_window_title;
	start_input = port_system_input;
	start_sizes = port_system_sizes;
	if (search(names, picture + 1, 9, desktop_order))
		return 1;
	return search(names + picture, minimize_at_close - picture + 1, 10, close_order);
}

int main(void)
{
	setenv("HALO2_PORT_WINDOW", "1", 1);
	setenv("HALO2_PORT_WINDOW_THREAD", "0", 1);
	setenv("HALO2_PORT_WINDOW_CAPTURE", "0", 1);
	half_seconds = 200;
	port_room_options = game;
	if (!show_frame())
		return 2;
	/* Each replay of a close would otherwise print the same log lines. */
	if (!freopen("/dev/null", "w", stderr))
		return 2;
	if (search_desktop_and_close())
		return 1;
	restart();
	setenv("HALO2_PORT_WINDOW_CAPTURE", "1", 1);
	port_window_player_ask();
	capture = 1;
	port_window_on_focus(1);
	return search_desktop_and_close();
}
