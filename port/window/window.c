/* port/window/window.c: the port's window, the part both hosts share. The
   graphics device hands each presented frame to port_window_present
   (window.h); with HALO2_PORT_WINDOW=1 the first frame opens a window of
   its size (times HALO2_PORT_WINDOW_SCALE) through the host's backend
   (Linux, window_library.c: the window library, loaded at run time;
   Windows, window_system.c: the system's own window calls), and the
   keyboard and mouse are plugged into the game as a gamepad through the
   runtime's slots (port/runtime/host_input.h). Without the switch nothing is
   loaded and the call returns at once; without the library or without a
   display one line on the standard error says so and the run goes on as
   before. Either way the window's state at the first frame also goes to
   the file HALO2_PORT_WINDOW_STATE_FILE names, when one is named, so a
   script that runs the game (demo.py) can tell at once whether the window
   opened (port_window_state_write).

   The keyboard and mouse as a gamepad. The game reads a gamepad's state
   in its own terms (port/runtime/README.md, "Gamepads"): eight analog
   buttons 0-255 (A, B, X, Y, black, white, the triggers), eight digital
   bits (the pad's four directions, start, back, the two stick presses)
   and two sticks, -32768 to 32767, up and right positive. A map names,
   for each of the gamepad's elements, the keys and mouse inputs that
   drive it (README.md, "The map"): a key or button held is the analog
   button at 255, the bit set, or a stick half at its end; the mouse's
   motion is the right stick, its speed scaled by HALO2_PORT_WINDOW_MOUSE
   and started past the game's own dead zone (9000 on each axis:
   input_gamepads.cpp's input_thumbstick_dead_zone), so the slowest motion
   already turns. With HALO2_PORT_WINDOW_MOUSE_AIM=1 the motion is no stick
   but an angle that the view turns by (port_window_mouse_turn, for
   mouse_look.cpp). One more element is the window's own, since a key has
   no part push: walk, a key that while held makes the left stick's keys
   push it part of the way (HALO2_PORT_WINDOW_WALK, half the travel the
   game sees by default; left shift in the default map), so a player can
   walk as well as run. The state goes to the runtime just before each of the
   game's reads of the window's port (port_gamepad_port_calls, a call for
   that port alone, so a gamepad backend's own call stays in place) and
   after each frame's events. A key or button pressed and let go again
   between two hand-overs still reads as held at the next one, so a tap
   shorter than a frame reaches the game, and the second of two at the read
   after the next (port_window_pressed); and in a level what a read had is
   kept until one of the game's updates has seen it, as a picture may have
   none (port_window_kept). A
   gamepad script of the runtime's keeps its port: the window takes the
   next one (port_window_script_port: the runtime's
   port_gamepad_script_port, whose port its port_gamepad_claim leaves
   free).

   The picture. The window can be resized by the player and switched to
   full screen (HALO2_PORT_WINDOW_FULLSCREEN=1 at the start; the key F11,
   HALO2_PORT_WINDOW_FULLSCREEN_KEY, or Alt+Enter at any time). The frame
   keeps its shape (or the shape HALO2_PORT_WINDOW_ASPECT names): it is
   drawn as the largest picture of that shape the window's inside holds
   (HALO2_PORT_WINDOW_FIT=whole: the largest whole multiple of the frame),
   centred, by the nearest pixel, with black bars round it
   (port_window_fit, port_window_draw); HALO2_PORT_WINDOW_FILTER=linear or
   sharp blends the frame's pixels where the picture is not a whole
   multiple of the frame (port_window_smoothing, port_window_draw_smooth).
   A change of the window's size seen in a frame's events shows that frame
   again at once. HALO2_PORT_WINDOW_VSYNC=1 asks the backend to wait for
   the display's refresh as it hands each drawn frame over (README.md,
   "Waiting for the display's refresh"): the library's renderer can, the
   window's surface and the system's own calls cannot (each says so once);
   the time of that hand-over is counted apart (port_window_on_waited).

   Threads. The backends' calls are made on the thread that presents (the
   window belongs to it). The runtime's call before a read may come on
   another thread: it then gives the state the last frame's events made;
   on the presenting thread it takes the waiting events first. On Windows
   the window has a thread of its own (window_system.c,
   HALO2_PORT_WINDOW_THREAD): its events then come from that thread as they
   happen, under the lock, and the frames and the reads find them made.

   The window's own cost. The time spent inside the window's calls is
   added up by part (opening, showing a frame, a frame's events, the call
   before a read), so a frame rate measurement can leave the window out:
   port_window_read_status gives the sums, and HALO2_PORT_WINDOW_COUNTS=N
   prints them every N frames (README.md, "The window's own cost"), with
   a line that tells the frame itself: when it came, how many of its
   pixels are not black and a checksum of its colours, so a run's log
   shows which screen the game was at and two runs' frames can be
   compared without a picture kept (port_window_frame_summary); and a
   line that tells how long the window went unanswered: the longest
   stretch between two takings of its events, and the stretches of half
   a second or more (README.md, "Answered within a long frame").

   A scripted keyboard and mouse. HALO2_PORT_WINDOW_KEY_SCRIPT names a
   file of timed key and mouse steps, which the window plays through the
   calls its backends make for real keys, so a run with nobody at the
   keyboard still goes through the map, the taps and the window's port
   (port_window_key_script_run; README.md, "A scripted keyboard and
   mouse"). */

#ifdef _WIN32
#include <pthread.h> /* the runtime's host layer (port/runtime/windows) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#else
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#endif

#include "window.h"
#include "window_backend.h"
#include "../runtime/host_input.h"
#include "../runtime/host_faults.h"
#include "../runtime/host_player.h"

/* player.c's; null in a program that has the window without that file */
extern __typeof__(port_host_player_no_window) port_host_player_no_window __attribute__((weak));
/* input.c's: the ports (a bit each) whose gamepad the player is away from,
   read as plugged in with nothing held and the motors still; null in a
   runtime without it */
void PORT_HOST_CALL port_gamepad_away(unsigned ports) __attribute__((weak));
/* input.c's; null in a runtime without it */
extern __typeof__(port_gamepad_forgotten) port_gamepad_forgotten __attribute__((weak));
extern __typeof__(port_gamepad_lend) port_gamepad_lend __attribute__((weak));

/* ---- settings ---- */

const char *port_window_setting(const char *name)
{
	const char *value = getenv(name);
	return value && *value ? value : NULL;
}

/* ---- notes ---- */

static pthread_mutex_t port_window_note_lock = PTHREAD_MUTEX_INITIALIZER;

void port_window_note(const char *text)
{
	/* each different text once. The last 32 are kept: a map can bring any
	   number of its own, and a text said for each frame must still be known
	   after them */
	static const char *said[32];
	static unsigned count;
	unsigned i;
	int again = 0;
	if (!text)
		return;
	pthread_mutex_lock(&port_window_note_lock);
	for (i = 0; i < 32 && said[i]; i++)
		if (said[i] == text || strcmp(said[i], text) == 0)
			again = 1;
	if (!again)
		said[count++ % 32] = text;
	pthread_mutex_unlock(&port_window_note_lock);
	if (!again)
	{
		fprintf(stderr, "port window: %s\n", text);
		fflush(stderr);
	}
}

/* ---- the map ---- */

/* the gamepad's elements, in the names of the gamepad map lines of the
   runtime's backend (port/runtime/README.md, "Maps for pads with another
   layout"); rightshoulder is black and leftshoulder white, as there */
enum
{
	PORT_WINDOW_A, PORT_WINDOW_B, PORT_WINDOW_X, PORT_WINDOW_Y, PORT_WINDOW_BLACK, PORT_WINDOW_WHITE,
	PORT_WINDOW_LEFT_TRIGGER, PORT_WINDOW_RIGHT_TRIGGER, /* analog buttons 0-7 */
	PORT_WINDOW_DPAD_UP, PORT_WINDOW_DPAD_DOWN, PORT_WINDOW_DPAD_LEFT, PORT_WINDOW_DPAD_RIGHT, PORT_WINDOW_START,
	PORT_WINDOW_BACK, PORT_WINDOW_LEFT_THUMB, PORT_WINDOW_RIGHT_THUMB, /* digital bits 0x01-0x80 */
	PORT_WINDOW_HALVES, /* +leftx, -leftx, +lefty, -lefty, +rightx, -rightx, +righty, -righty */
	PORT_WINDOW_AXES = PORT_WINDOW_HALVES + 8, /* leftx, lefty, rightx, righty */
	PORT_WINDOW_RIGHT_STICK = PORT_WINDOW_AXES + 2,
	/* the window's own element, which a gamepad line has not: a key that,
	   while held, makes the left stick's keys push it part of the way */
	PORT_WINDOW_WALK = PORT_WINDOW_AXES + 4,
	PORT_WINDOW_ELEMENTS
};

static const char *const port_window_elements[PORT_WINDOW_ELEMENTS] = {
	"a", "b", "x", "y", "rightshoulder", "leftshoulder", "lefttrigger", "righttrigger",
	"dpup", "dpdown", "dpleft", "dpright", "start", "back", "leftstick", "rightstick",
	"+leftx", "-leftx", "+lefty", "-lefty", "+rightx", "-rightx", "+righty", "-righty",
	"leftx", "lefty", "rightx", "righty", "walk"};

enum { PORT_WINDOW_KEY, PORT_WINDOW_BUTTON, PORT_WINDOW_WHEEL, PORT_WINDOW_MOTION };

/* what the game's reads had last, kept until an update has seen it
   (port_window_kept) */
struct port_window_keep
{
	unsigned char shown; /* down or up; the wheel's direction */
	unsigned char reads; /* how many reads had it, two at most; 0: none yet */
	unsigned tick;       /* the game's time at the last of the two */
	double since;        /* when the first had it */
};

/* a key's or mouse button's presses (port_window_pressed) */
struct port_window_press
{
	struct port_window_keep keep;
	unsigned let_go;       /* the system's time when it last came up, where */
	unsigned char timed;   /* that is known */
	unsigned char held;    /* as the player has it now */
	unsigned char waiting; /* presses the game has not had yet, two at most */
	unsigned char given;   /* as the game's last read had it */
	unsigned char shown;   /* as the last hand-over has it */
	unsigned char paid;    /* that hand-over shows a waiting press */
};

struct port_window_binding
{
	unsigned char element;
	unsigned char kind;
	unsigned short code;   /* the key's position; the button 1-5; the wheel 1 up, 2 down; the axis 0 x, 1 y */
	unsigned char reversed;
};

#define PORT_WINDOW_BINDINGS 128

/* the keys by name: the USB HID keyboard usage of each */
struct port_window_key_name
{
	const char *name;
	unsigned short key;
};

static const struct port_window_key_name port_window_key_names[] = {
	{"enter", 40}, {"return", 40}, {"escape", 41}, {"backspace", 42}, {"tab", 43}, {"space", 44},
	{"minus", 45}, {"equals", 46}, {"leftbracket", 47}, {"rightbracket", 48}, {"backslash", 49},
	{"semicolon", 51}, {"apostrophe", 52}, {"grave", 53}, {"comma", 54}, {"period", 55}, {"slash", 56},
	{"capslock", 57}, {"printscreen", 70}, {"scrolllock", 71}, {"pause", 72}, {"insert", 73},
	{"home", 74}, {"pageup", 75}, {"delete", 76}, {"end", 77}, {"pagedown", 78}, {"right", 79},
	{"left", 80}, {"down", 81}, {"up", 82}, {"numlock", 83}, {"kp_divide", 84}, {"kp_multiply", 85},
	{"kp_minus", 86}, {"kp_plus", 87}, {"kp_enter", 88}, {"kp_period", 99}, {"lctrl", 224},
	{"lshift", 225}, {"lalt", 226}, {"lgui", 227}, {"rctrl", 228}, {"rshift", 229}, {"ralt", 230},
	{"rgui", 231}};

/* the default map, in the map's own form (README.md shows it) */
static const char port_window_default_map[] =
	"keyboard,default,"
	"a:space,a:enter,b:q,b:backspace,x:e,x:r,y:1,y:wheelup,y:wheeldown,"
	"rightshoulder:g,leftshoulder:f,lefttrigger:mouseright,righttrigger:mouseleft,"
	"dpup:up,dpdown:down,dpleft:left,dpright:right,start:escape,back:tab,"
	"leftstick:lctrl,leftstick:c,rightstick:mousemiddle,rightstick:z,"
	"-lefty:w,+lefty:s,-leftx:a,+leftx:d,walk:lshift,"
	"rightx:mousex,righty:mousey,-righty:i,+righty:k,-rightx:j,+rightx:l,";

static int port_window_lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

/* the length of text before its first character among stops (or its
   end); the Windows host layer has no strcspn */
static size_t port_window_until(const char *text, const char *stops)
{
	size_t length = 0;
	while (text[length] && !strchr(stops, text[length]))
		length++;
	return length;
}

/* text equal to a name, without regard to case */
static int port_window_named(const char *text, size_t length, const char *name)
{
	size_t i;
	for (i = 0; i < length; i++)
		if (!name[i] || port_window_lower((unsigned char)text[i]) != name[i])
			return 0;
	return name[length] == 0;
}

static int port_window_number(const char *text, size_t length, unsigned limit, unsigned *out)
{
	unsigned value = 0;
	size_t i;
	if (!length || length > 4)
		return 0;
	for (i = 0; i < length; i++)
	{
		if (text[i] < '0' || text[i] > '9')
			return 0;
		value = value * 10 + (unsigned)(text[i] - '0');
	}
	if (value >= limit)
		return 0;
	*out = value;
	return 1;
}

/* a binding's source from its text: 1, or 0 when the text names none */
static int port_window_source(const char *text, size_t length, struct port_window_binding *out)
{
	size_t i;
	unsigned value;
	out->reversed = 0;
	if (length > 1 && text[length - 1] == '~')
	{
		out->reversed = 1;
		length--;
	}
	if (port_window_named(text, length, "mousex") || port_window_named(text, length, "mousey"))
	{
		out->kind = PORT_WINDOW_MOTION;
		out->code = port_window_lower((unsigned char)text[5]) == 'x' ? 0 : 1;
		return 1;
	}
	if (out->reversed)
		return 0; /* only an axis turns round */
	if (port_window_named(text, length, "wheelup") || port_window_named(text, length, "wheeldown"))
	{
		out->kind = PORT_WINDOW_WHEEL;
		out->code = port_window_lower((unsigned char)text[5]) == 'u' ? 1 : 2;
		return 1;
	}
	out->kind = PORT_WINDOW_BUTTON;
	if (port_window_named(text, length, "mouseleft"))
		return out->code = 1, 1;
	if (port_window_named(text, length, "mousemiddle"))
		return out->code = 2, 1;
	if (port_window_named(text, length, "mouseright"))
		return out->code = 3, 1;
	if (length == 6 && port_window_named(text, 5, "mouse") && (text[5] == '4' || text[5] == '5'))
		return out->code = (unsigned short)(text[5] - '0'), 1;
	out->kind = PORT_WINDOW_KEY;
	if (length == 1)
	{
		int c = port_window_lower((unsigned char)text[0]);
		if (c >= 'a' && c <= 'z')
			return out->code = (unsigned short)(4 + c - 'a'), 1;
		if (c >= '1' && c <= '9')
			return out->code = (unsigned short)(30 + c - '1'), 1;
		if (c == '0')
			return out->code = 39, 1;
	}
	if ((length == 2 || length == 3) && port_window_lower((unsigned char)text[0]) == 'f' &&
		port_window_number(text + 1, length - 1, 13, &value) && value >= 1)
		return out->code = (unsigned short)(58 + value - 1), 1;
	if (length == 3 && port_window_named(text, 2, "kp") && text[2] >= '0' && text[2] <= '9')
		return out->code = (unsigned short)(text[2] == '0' ? 98 : 89 + text[2] - '1'), 1;
	if (length > 3 && port_window_named(text, 3, "key") && port_window_number(text + 3, length - 3, PORT_WINDOW_KEYS, &value))
		return out->code = (unsigned short)value, 1;
	for (i = 0; i < sizeof(port_window_key_names) / sizeof(port_window_key_names[0]); i++)
		if (port_window_named(text, length, port_window_key_names[i].name))
			return out->code = port_window_key_names[i].key, 1;
	return 0;
}

/* one map line's bindings: the number read, or -1 when the line is not
   a keyboard line for this host (left alone, as a gamepad line is) */
static int port_window_parse_line(const char *line, struct port_window_binding *bindings, char *name, size_t room,
	int report)
{
	const char *at = line, *end;
	int field = 0, count = 0;
	char note[200];
	/* the mark some editors put at the start of a file (UTF-8's) */
	if (strncmp(at, "\xef\xbb\xbf", 3) == 0)
		at += 3;
	while (*at == ' ' || *at == '\t')
		at++;
	if (*at == '#' || *at == 0)
		return -1;
	/* the platform first: a line for another host is not this host's */
	{
		const char *platform = strstr(line, "platform:");
		if (platform)
		{
			const char *value = platform + 9;
			size_t length = port_window_until(value, ",\r\n");
#ifdef _WIN32
			if (!port_window_named(value, length, "windows"))
#else
			if (!port_window_named(value, length, "linux"))
#endif
				return -1;
		}
	}
	for (;; at = end + 1, field++)
	{
		size_t length;
		const char *colon;
		end = at + port_window_until(at, ",\r\n");
		length = (size_t)(end - at);
		while (length && (at[0] == ' ' || at[0] == '\t'))
			at++, length--;
		while (length && (at[length - 1] == ' ' || at[length - 1] == '\t'))
			length--;
		if (field == 0)
		{
			if (!port_window_named(at, length, "keyboard"))
				return -1;
		}
		else if (field == 1)
		{
			size_t take = length < room - 1 ? length : room - 1;
			memcpy(name, at, take);
			name[take] = 0;
		}
		else if (length)
		{
			struct port_window_binding binding;
			unsigned element;
			colon = at;
			while (colon < at + length && *colon != ':')
				colon++;
			if (colon == at + length)
			{
				if (report)
				{
					snprintf(note, sizeof(note), "map: \"%.*s\" has no colon; left out. Write element:key, as in a:space",
						(int)length, at);
					port_window_note(strdup(note));
				}
			}
			else if (port_window_named(at, (size_t)(colon - at), "platform"))
				;
			else
			{
				size_t element_length = (size_t)(colon - at);
				for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
					if (port_window_named(at, element_length, port_window_elements[element]))
						break;
				if (element == PORT_WINDOW_ELEMENTS ||
					!port_window_source(colon + 1, length - element_length - 1, &binding) ||
					(element >= PORT_WINDOW_AXES && element < PORT_WINDOW_WALK) != (binding.kind == PORT_WINDOW_MOTION))
				{
					/* an element the console's pad has not (guide, paddles,
					   touchpad), a source not known, or a key on a whole axis
					   (its halves take keys) or the mouse's motion on a button */
					if (report)
					{
						snprintf(note, sizeof(note), "map: \"%.*s\" binds nothing the window knows; left out. "
							"port/window/README.md lists the names",
							(int)length, at);
						port_window_note(strdup(note));
					}
				}
				else if (count < PORT_WINDOW_BINDINGS)
				{
					binding.element = (unsigned char)element;
					bindings[count++] = binding;
				}
			}
		}
		if (*end != ',')
			break;
	}
	return count;
}

/* ---- the state ---- */

#ifdef _WIN32
typedef unsigned long port_window_thread;
static port_window_thread port_window_this_thread(void)
{
	return port_host_thread_id();
}
static int port_window_same_thread(port_window_thread a, port_window_thread b)
{
	return a == b;
}
#else
typedef pthread_t port_window_thread;
static port_window_thread port_window_this_thread(void)
{
	return pthread_self();
}
static int port_window_same_thread(port_window_thread a, port_window_thread b)
{
	return pthread_equal(a, b);
}
#endif

static pthread_mutex_t port_window_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	int asked, wanted, state;
	const struct port_window_backend *backend;
	port_window_thread thread;
	unsigned scale, frame_width, frame_height;
	/* HALO2_PORT_WINDOW_SCALE=auto; the first frame's size while the
	   window opens; the free room the backend told (0 when not known) */
	int scale_auto;
	unsigned opening_width, opening_height, free_width, free_height;
	/* the picture: the fit (0 any size, 1 whole multiples), the shape asked
	   for (0 the frame's own), the last picture, full screen, the window's
	   key for it, a switch asked for by a key, a redraw asked for by the
	   window's events, and the counts */
	int fit_whole, fullscreen, fullscreen_at_start, switch_asked, redraw;
	/* HALO2_PORT_WINDOW_FILTER: PORT_WINDOW_NEAREST, _LINEAR or _SHARP */
	int filter;
	/* HALO2_PORT_WINDOW_VSYNC: the wait for the display's refresh asked
	   for; the backend's drawing waits now (port_window_on_refresh_wait),
	   at the rate in hertz it told (0: not known) */
	int refresh_wanted, refresh_wait, refresh_hertz;
	unsigned aspect_width, aspect_height, fullscreen_key;
	struct port_window_picture picture;
	unsigned long switches, redraws, refits;
	int port, script_port, beside, hook, focused, had_focus, capture_wanted, captured, capture_on;
	unsigned long counts_every;
	double hook_seen;
	unsigned long frames, events, reads;
	/* frames the backend did not draw while the window was open: hidden
	   or minimised (or a drawing that failed) */
	unsigned long undrawn;
	/* seconds inside the window's calls: the open, the frames' showing,
	   the frames' events, the calls before reads; the longest frame (its
	   showing and events); and the sums at the last line of counts */
	double open_time, show_time, events_time, read_time, worst_frame;
	double counted_show, counted_events, counted_read;
	/* seconds of the showing spent in hand-overs that wait for the
	   display's refresh (port_window_on_waited: the wait, and the drawing
	   a renderer leaves to its hand-over), and at the last line */
	double wait_time, counted_wait;
	/* seconds of the showing by its part (port_window_on_part:
	   the frame's copy, the drawing, the hand-over), and at the last line */
	double part_time[PORT_WINDOW_PARTS], counted_part[PORT_WINDOW_PARTS];
	unsigned long counted_frames, counted_reads;
	/* when the last line of counts was written (before the first one,
	   when the window opened): the line's frame rate is counted from it;
	   and when the window opened, for the frame's line */
	double counted_at, opened_at;
	/* each key's and mouse button's presses, as the game is to see them */
	struct port_window_press key_presses[PORT_WINDOW_KEYS], button_presses[8];
	/* the last hand-over was one the game read at once; and when the game
	   was last known to read */
	int given_to_read;
	/* how often the runtime had forgotten the presses that were over
	   (port_gamepad_forgotten), at the last hand-over */
	unsigned forgotten;
	double read_at;
	/* the system's time of the message under way, once the backend has told
	   one (port_window_on_message_time) */
	unsigned message_time;
	int message_timed;
	/* keys held down that the window took for itself (the full-screen key,
	   Enter with Alt): they never reach the gamepad, and nor does their
	   release */
	unsigned char key_taken[PORT_WINDOW_KEYS];
	/* the wheel: notches waiting (up positive), and the one being given:
	   its direction, the hand-overs left with its button down and then up */
	int wheel_waiting, wheel_direction, wheel_down_left, wheel_up_left;
	struct port_window_keep wheel_keep;
	/* the mouse: motion since the last sample, the sample's time, and the
	   speed then, as a fraction of the stick's travel (y down) */
	double motion_x, motion_y, sampled, mouse_x, mouse_y, sensitivity;
	/* HALO2_PORT_WINDOW_MOUSE_AIM: the mouse turns the view itself and is
	   no stick. The motion since the game's last read, and that read's
	   turn, in the same pixels, until the game has taken it */
	int mouse_aims;
	double moved_x, moved_y, turn_x, turn_y;
	/* HALO2_PORT_WINDOW_WALK: how far the left stick's keys push it while
	   the map's walk key is held, as the part of the stick's travel the
	   game sees past its own dead zone (above 0, up to 1) */
	double walk;
	struct port_window_binding bindings[PORT_WINDOW_BINDINGS];
	int binding_count;
	char map_name[64];
	char describe[96];
	/* HALO2_PORT_WINDOW_TITLE_RATE: the game's frame rate in the title,
	   once a second (port_window_title_rate): asked for; when the title
	   was last given a rate (before the first, when the window opened) and
	   the frames handed to the window by then; the times it was given one,
	   the last rate's frames and seconds, and the title as last set */
	int title_wanted;
	double title_at;
	/* README.md "While the game loads": the title says that it loads; when
	   the last frame came; the title could not be set */
	int title_loads, title_fails;
	double presented_at;
	/* and how many frames in a row were black, and when the first came */
	unsigned dark_frames;
	double dark_at;
	/* README.md "Where the events' time goes": the rates whose
	   text the title already read, so the system was not asked */
	unsigned long title_same;
	unsigned long title_frames_at, title_updates, title_frames;
	double title_seconds;
	char title[128];
	/* the player's close hid the window (the backend's hide said yes) */
	int hidden_at_close;
	/* port_window_answer: when the events were last taken (by a frame, a
	   read or an answer), the answers that took them, and their time */
	double pumped_at;
	unsigned long answers;
	double answer_time;
	/* the events' seconds by where they were taken (a frame, a
	   read, an answer) and by part (window.h, PORT_WINDOW_EVENT_...), the
	   takings, and the messages taken from the queue by kind; at the last
	   line of counts too. taking: the taking under way (presenting thread) */
	double event_part[PORT_WINDOW_SOURCES][PORT_WINDOW_EVENT_PARTS];
	double counted_event_part[PORT_WINDOW_SOURCES][PORT_WINDOW_EVENT_PARTS];
	unsigned long takings[PORT_WINDOW_SOURCES], counted_takings[PORT_WINDOW_SOURCES];
	unsigned long messages[PORT_WINDOW_SOURCES][PORT_WINDOW_MESSAGE_KINDS];
	unsigned long counted_messages[PORT_WINDOW_SOURCES][PORT_WINDOW_MESSAGE_KINDS];
	int taking;
	/* a read took the events since the last frame's events
	   (presenting thread), and the frames whose taking was left to the
	   next read (the queue empty, the game reading every frame) */
	int read_took;
	unsigned long left_to_read, counted_left;
	/* README.md "Answered within a long frame": when the
	   backend's events were last taken in fact (a frame left to the read is
	   not a taking), the longest stretch between two takings in the run and
	   since the last line of counts, and the stretches of half a second or
	   more, in the run and at the last line */
	double taken_at, unanswered_longest, unanswered_since;
	unsigned long unanswered_halves, counted_halves;
	/* README.md "Held by its title bar":
	   the window has a thread of its own; the messages that took, by kind,
	   and their handling's seconds; and the system's own loops: one under
	   way and since when, those begun, their seconds, and the frames shown
	   meanwhile; at the last line of counts too */
	int own_thread, looping;
	unsigned long thread_messages[PORT_WINDOW_MESSAGE_KINDS], counted_thread_messages;
	double thread_time, counted_thread_time;
	double loop_began, loop_time, loop_time_seen;
	unsigned long loops, loop_frames;
} port_window;

/* 1 while the window is open, set and
   cleared with the state (under the lock) and read by port_window_answer
   before anything else, so that with no window (off, failed, closed) an
   answer costs one load: no clock read and no lock */
static int port_window_answerable;

static double port_window_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)now.tv_sec + (double)now.tv_nsec * 1e-9;
}

/* the game's thumbstick dead zone (input_gamepads.cpp), on each axis */
#define PORT_WINDOW_DEAD_ZONE 9000
/* mouse speed, in pixels a second, that takes the stick to its end at
   sensitivity 1 */
#define PORT_WINDOW_FULL_SPEED 1000.0
/* what a read had is kept for an update no longer than this (seconds): the
   updates come 30 times a second, and a game that has none for longer is
   doing something else */
#define PORT_WINDOW_KEEP 0.1
/* what a pixel of the mouse's motion turns the view by at sensitivity 1,
   where the mouse aims itself: a twentieth of a degree, in radians */
#define PORT_WINDOW_TURN (0.05 * 3.14159265358979 / 180.0)
/* the shortest time a mouse speed is taken over */
#define PORT_WINDOW_SAMPLE 0.008
/* a runtime call before reads not heard of for this long: the frame's
   events give the state instead */
#define PORT_WINDOW_HOOK_QUIET 0.5
/* a game that read nothing for longer than this was not in a long frame but
   away (a level's loading) */
#define PORT_WINDOW_AWAY 1.0
/* port_window_answer takes the events at most this often (seconds) */
#define PORT_WINDOW_ANSWER_EVERY 0.050

/* a stick's axis from its two halves' keys and the mouse's speed there.
   part: how far a held half pushes the stick, as the part of its travel
   the game sees past its own dead zone: 1 is the end, as a key gives it;
   less (the walk key held) is placed past the dead zone as the mouse's
   speed is, so the game's own dead zone gives the game that part */
static short port_window_stick(int plus, int minus, double mouse, double part)
{
	double magnitude;
	if (plus != minus)
	{
		if (part >= 1.0)
			return plus ? 32767 : -32768;
		mouse = plus ? part : -part;
	}
	if (mouse > 1.0)
		mouse = 1.0;
	if (mouse < -1.0)
		mouse = -1.0;
	magnitude = mouse < 0 ? -mouse : mouse;
	if (magnitude < 1e-6)
		return 0;
	magnitude = PORT_WINDOW_DEAD_ZONE + magnitude * (32767 - PORT_WINDOW_DEAD_ZONE);
	return (short)(mouse < 0 ? -magnitude : magnitude);
}

/* a key or mouse button goes down or comes up (lock held). A press counts
   for itself, so one that is over before the next hand-over still reaches
   the game, and so does the second of two. The game is owed the press it
   has not seen and one more, no longer a row. A release shorter than a frame
   of the console's 30 a second is none (a worn contact does that while the
   key is held), where the system says when it was: not by the moment it is
   handled, as a busy PC has a release and the next press handled at once.
   scripted: a step of the key script, which has no time */
#define PORT_WINDOW_GAP 33 /* milliseconds */

/* the game has read the last hand-over: what that showed is over (lock
   held). A second call changes nothing */
static void port_window_press_read(struct port_window_press *press)
{
	press->given = press->shown;
	press->waiting -= press->paid;
	press->paid = 0;
}

static void port_window_pressed(struct port_window_press *press, int down, int scripted)
{
	const int timed = port_window.message_timed && !scripted;
	const int again = down && !press->held;
	if (port_window.port >= 0 && (port_window.given_to_read || port_gamepad_state_read(port_window.port)))
		port_window_press_read(press);
	if (!down && press->held)
	{
		press->let_go = port_window.message_time;
		press->timed = (unsigned char)timed;
	}
	press->held = (unsigned char)(down != 0);
	if (!again || press->waiting >= (press->given ? 1 : 2))
		return;
	if (timed && press->timed && (press->given || press->waiting) && port_window.message_time - press->let_go < PORT_WINDOW_GAP)
		return;
	press->waiting++;
}

/* the game's time for one hand-over: whether it runs, and its updates so
   far */
struct port_window_ticks
{
	int runs;
	unsigned count;
	double now;
};

/* Whether what the game's reads had last has to stay as it is (lock held).
   The game reads its gamepads once a picture and acts on them in its
   updates, 30 a second: a picture may have no update, and a press that was
   over by the next read did nothing. So down stays down, and up stays up,
   until an update has seen it. Two reads must have had it, as the game takes
   an analog button's press at the read after the one that brought it. A key
   held longer than that goes down and comes up when it does, with nothing
   added */
static int port_window_kept(const struct port_window_keep *keep, const struct port_window_ticks *ticks)
{
	return ticks->runs && keep->reads && (keep->reads < 2 || keep->tick == ticks->count) &&
		ticks->now - keep->since < PORT_WINDOW_KEEP;
}

/* a read has this now (lock held) */
static void port_window_keep_note(struct port_window_keep *keep, int shown, const struct port_window_ticks *ticks)
{
	if (!keep->reads || keep->shown != shown)
	{
		keep->shown = (unsigned char)shown;
		keep->reads = 1;
		keep->since = ticks->now;
		keep->tick = ticks->count;
	}
	else if (keep->reads < 2)
	{
		keep->reads = 2;
		keep->tick = ticks->count;
	}
}

/* whether a key or button is shown as held at this hand-over (lock held).
   seen: the game has read the last one, so what that showed is over; away:
   the game had read nothing for over a second before that (a level's
   loading), and of all that was pressed one press is left.

   With no press owed the key is shown as it is. A press owed is shown until
   the game has read it, unless the game's last read had the key down: it
   would take the second press for the first one still held, so the key is
   shown let go for one read first, as it was. ticks: null for a hand-over
   that is not a read's */
static int port_window_shown(struct port_window_press *press, int seen, int away, const struct port_window_ticks *ticks)
{
	if (seen)
		port_window_press_read(press);
	if (away && press->waiting > 1)
		press->waiting = 1;
	if (ticks && port_window_kept(&press->keep, ticks))
	{
		press->paid = 0;
		press->shown = press->keep.shown;
	}
	else
	{
		press->paid = press->waiting && !press->given;
		press->shown = press->waiting ? press->paid : press->held;
	}
	if (ticks)
		port_window_keep_note(&press->keep, press->shown, ticks);
	return press->shown;
}

/* A film has begun, or the loading behind one is over: the presses that were
   over by then are none (host_input.h, port_gamepad_film), here as in the
   runtime. A key still held is held. Lock held */
static void port_window_forget(void)
{
	const unsigned forgotten = port_gamepad_forgotten ? port_gamepad_forgotten() : 0;
	int i;
	if (forgotten == port_window.forgotten)
		return;
	port_window.forgotten = forgotten;
	for (i = 0; i < PORT_WINDOW_KEYS + 8; i++)
	{
		struct port_window_press *press = i < PORT_WINDOW_KEYS ? &port_window.key_presses[i] :
			&port_window.button_presses[i - PORT_WINDOW_KEYS];
		press->waiting = press->paid = 0;
		press->keep.reads = 0;
	}
	port_window.wheel_waiting = port_window.wheel_down_left = port_window.wheel_up_left = 0;
	port_window.wheel_keep.reads = 0;
}

/* the gamepad state from the keys, buttons, wheel and mouse (lock held);
   each call is one hand-over to the runtime (the wheel's notch counts
   them). from_read: the hand-over is the one just before a read of the
   game's, which takes the state at once; otherwise it follows a frame's
   events and the state stays in the runtime until the next hand-over.

   A press (port_window_pressed) must reach one read of the game's. What a
   hand-over shows holds until the game has read it: at once for a read's own
   hand-over, later for a frame's (port_gamepad_state_read). In a frame of
   more than half a second the events are taken again and again
   (port_window_answer), and a tap that ended at the second of these
   hand-overs never reached the game. The wheel's notch waits for the reads
   the same way, so three notches in such a frame are three presses. */
static void PORT_HOST_CALL port_window_before_read(int port);
static void port_window_give_state(int from_read)
{
	int down[PORT_WINDOW_AXES];
	double axis[4] = {0, 0, 0, 0}, turn[2] = {0, 0};
	unsigned short buttons = 0;
	unsigned char analog[8];
	unsigned char keys[PORT_WINDOW_KEYS], held[8];
	int i, wheel = 0, walk = 0, seen, away, wheel_kept;
	const double now = port_window_now();
	struct port_window_ticks clock = {0, 0, now};
	const struct port_window_ticks *ticks = from_read ? &clock : NULL;
	if (port_window.port < 0)
		return;
	clock.runs = port_window_level_ticks(&clock.count);
	port_window_forget();
	/* whether the game has read what it was given last */
	seen = port_window.given_to_read || port_gamepad_state_read(port_window.port);
	port_window.given_to_read = from_read;
	away = port_window.read_at > 0 && now - port_window.read_at > PORT_WINDOW_AWAY;
	if (seen || from_read)
		port_window.read_at = now;
	for (i = 0; i < PORT_WINDOW_KEYS; i++)
		keys[i] = (unsigned char)port_window_shown(&port_window.key_presses[i], seen, away, ticks);
	for (i = 0; i < 8; i++)
		held[i] = (unsigned char)port_window_shown(&port_window.button_presses[i], seen, away, ticks);
	wheel_kept = ticks && port_window_kept(&port_window.wheel_keep, ticks);
	if (seen && port_window.wheel_down_left)
	{
		if (port_window.wheel_down_left > 1 || !wheel_kept)
			port_window.wheel_down_left--;
		if (port_window.wheel_down_left == 0)
			port_window.wheel_up_left = 1;
	}
	else if (seen && port_window.wheel_up_left && !wheel_kept)
		port_window.wheel_up_left--;
	if (!port_window.wheel_down_left && !port_window.wheel_up_left && port_window.wheel_waiting)
	{
		port_window.wheel_direction = port_window.wheel_waiting > 0 ? 1 : 2;
		port_window.wheel_waiting += port_window.wheel_waiting > 0 ? -1 : 1;
		port_window.wheel_down_left = 2;
	}
	if (port_window.wheel_down_left)
		wheel = port_window.wheel_direction;
	if (ticks)
		port_window_keep_note(&port_window.wheel_keep, wheel, ticks);
	memset(down, 0, sizeof(down));
	for (i = 0; i < port_window.binding_count; i++)
	{
		const struct port_window_binding *b = &port_window.bindings[i];
		int on = 0;
		switch (b->kind)
		{
		case PORT_WINDOW_KEY:
			on = keys[b->code];
			break;
		case PORT_WINDOW_BUTTON:
			on = held[b->code & 7];
			break;
		case PORT_WINDOW_WHEEL:
			on = wheel == b->code;
			break;
		case PORT_WINDOW_MOTION:
			if (port_window.mouse_aims && b->element >= PORT_WINDOW_RIGHT_STICK)
				turn[b->element - PORT_WINDOW_RIGHT_STICK] += (b->code ? port_window.moved_y : port_window.moved_x) *
					(b->reversed ? -1.0 : 1.0);
			else
				axis[b->element - PORT_WINDOW_AXES] += (b->code ? port_window.mouse_y : port_window.mouse_x) *
					(b->reversed ? -1.0 : 1.0);
			break;
		}
		if (on && b->element < PORT_WINDOW_AXES)
			down[b->element] = 1;
		else if (on && b->element == PORT_WINDOW_WALK)
			walk = 1;
	}
	/* a turn the game did not take is over: it was in a menu, or loading,
	   and the view must not jump when it plays again */
	if (from_read)
	{
		port_window.turn_x = turn[0];
		port_window.turn_y = turn[1];
		port_window.moved_x = port_window.moved_y = 0;
	}
	for (i = 0; i < 8; i++)
		analog[i] = down[i] ? 255 : 0;
	for (i = 0; i < 8; i++)
		if (down[PORT_WINDOW_DPAD_UP + i])
			buttons |= (unsigned short)(1u << i);
	/* the lines' y is down positive, as on the device; the game's is up.
	   The walk key is the left stick's alone: the right stick's keys keep
	   its end (the mouse gives it its part pushes) */
	{
		double left = walk ? port_window.walk : 1.0;
		short lx = port_window_stick(down[PORT_WINDOW_HALVES + 0], down[PORT_WINDOW_HALVES + 1], axis[0], left);
		short ly = port_window_stick(down[PORT_WINDOW_HALVES + 3], down[PORT_WINDOW_HALVES + 2], -axis[1], left);
		short rx = port_window_stick(down[PORT_WINDOW_HALVES + 4], down[PORT_WINDOW_HALVES + 5], axis[2], 1.0);
		short ry = port_window_stick(down[PORT_WINDOW_HALVES + 7], down[PORT_WINDOW_HALVES + 6], -axis[3], 1.0);
		/* a player of its own, until all four ports are taken and one more
		   gamepad comes: that one shares the keyboard's port */
		if (!port_window.beside && !port_gamepad_lend)
			port_gamepad_set_state(port_window.port, buttons, analog, lx, ly, rx, ry);
		else if (!port_window.beside && port_gamepad_lend(port_window.port, buttons, analog, lx, ly, rx, ry))
		{
			port_window.beside = 1;
			port_window_note("four gamepads are plugged in: the last one and the keyboard are one player's");
		}
		if (port_window.beside)
		{
			/* beside the first gamepad. When that one was pulled out the
			   game asks for it, and a key held now is the player's answer:
			   the keyboard is in again, and the game reads the key. The
			   mouse moved without a button is no answer: a bumped desk
			   does that */
			int held = 0;
			for (i = 0; i < PORT_WINDOW_AXES; i++)
				held = held || down[i];
			if (held && !port_gamepad_beside_there(port_window.port))
				port_gamepad_port_calls(port_window.port, port_window_before_read);
			if (held || port_gamepad_beside_there(port_window.port))
				port_gamepad_beside(port_window.port, buttons, analog, lx, ly, rx, ry);
		}
	}
}

/* the mouse's speed over the motion since the last sample, once that is
   long enough to measure (lock held) */
static void port_window_sample(double now)
{
	double elapsed = now - port_window.sampled;
	if (elapsed < PORT_WINDOW_SAMPLE)
		return;
	port_window.mouse_x = port_window.motion_x / elapsed * port_window.sensitivity / PORT_WINDOW_FULL_SPEED;
	port_window.mouse_y = port_window.motion_y / elapsed * port_window.sensitivity / PORT_WINDOW_FULL_SPEED;
	port_window.motion_x = port_window.motion_y = 0;
	port_window.sampled = now;
}

/* the backend's events: its pump, then the speed's sample; the state goes
   to the runtime when the runtime's call before reads is not ours or has
   gone quiet (otherwise the read takes it). source: where they are taken
   (PORT_WINDOW_AT_..., window.h), for the events' parts */
static void port_window_switch(int on);
static int port_window_key_script_run(double at);

/* a stretch this long between two takings of the events is counted
   (seconds): a window unanswered for some seconds is what a desktop calls
   not responding */
#define PORT_WINDOW_UNANSWERED 0.5

static void port_window_events(int source)
{
	double now, state_from;
	int switches, pump = 1;
	port_window.taking = source;
	/* README.md "Where the events' time goes": a frame's
	   events left to the game's next read, when the game reads the
	   window's port every frame (a read took them since the last frame)
	   and the system's queue holds nothing now: the pump would take
	   nothing, and the read's own taking comes within the next frame. The
	   mouse's speed is sampled all the same, so the read's sample covers
	   the same time as before and every read's answer is unchanged */
	if (source == PORT_WINDOW_AT_FRAME && port_window.read_took && port_window.backend->waiting)
	{
		double asked = port_window_now();
		pump = port_window.backend->waiting();
		port_window_on_event_part(PORT_WINDOW_EVENT_EMPTY, port_window_now() - asked);
	}
	if (source == PORT_WINDOW_AT_FRAME)
		port_window.read_took = 0;
	else if (source == PORT_WINDOW_AT_READ)
		port_window.read_took = 1;
	if (pump)
		port_window.backend->pump();
	/* the scripted keyboard and mouse: its steps come after the backend's
	   own events, through the same calls. Its mouse is given up to the
	   very instant the speed is sampled at below, so a turn of the
	   processor taken between the two (a busy host) changes no speed */
	now = state_from = port_window_now();
	if (port_window_key_script_run(now))
		state_from = port_window_now();
	pthread_mutex_lock(&port_window_lock);
	if (pump)
	{
		port_window.takings[source]++;
		/* a window with a thread of its own is answered by that thread */
		if (port_window.taken_at > 0 && !port_window.own_thread)
		{
			double stretch = now - port_window.taken_at;
			if (stretch > port_window.unanswered_longest)
				port_window.unanswered_longest = stretch;
			if (stretch > port_window.unanswered_since)
				port_window.unanswered_since = stretch;
			if (stretch >= PORT_WINDOW_UNANSWERED)
				port_window.unanswered_halves++;
		}
		port_window.taken_at = now;
	}
	else
		port_window.left_to_read++;
	port_window.pumped_at = now;
	/* not within a long frame: the game reads the speed of the last sample
	   alone, so the way the mouse had made before it would be lost. The
	   sample of the frame's end, or of the read, then has all of it */
	if (source != PORT_WINDOW_AT_ANSWER)
		port_window_sample(now);
	if (source != PORT_WINDOW_AT_READ && (!port_window.hook || now - port_window.hook_seen > PORT_WINDOW_HOOK_QUIET ||
		(port_window.beside && !port_gamepad_beside_there(port_window.port))))
		port_window_give_state(0);
	port_window.event_part[source][PORT_WINDOW_EVENT_STATE] += port_window_now() - state_from;
	switches = port_window.state == PORT_WINDOW_CLOSED ? 0 : port_window.switch_asked;
	port_window.switch_asked = 0;
	pthread_mutex_unlock(&port_window_lock);
	/* the full-screen key pressed: once each time (an even number of
	   presses in one turn of the events leaves the window as it was) */
	if (switches % 2)
		port_window_switch(!port_window.fullscreen);
}

/* the same for the window's own thread, after a message of its */
void port_window_on_switch(void)
{
	int switches, on;
	pthread_mutex_lock(&port_window_lock);
	switches = port_window.state == PORT_WINDOW_OPEN ? port_window.switch_asked : 0;
	on = !port_window.fullscreen;
	if (switches)
		port_window.switch_asked = 0;
	pthread_mutex_unlock(&port_window_lock);
	if (switches % 2)
		port_window_switch(on);
}

/* the runtime's call just before the game reads a port */
static void PORT_HOST_CALL port_window_before_read(int port)
{
	int pump;
	double began = port_window_now(), ended;
	pthread_mutex_lock(&port_window_lock);
	pump = port == port_window.port && port_window.state == PORT_WINDOW_OPEN &&
		port_window_same_thread(port_window.thread, port_window_this_thread());
	pthread_mutex_unlock(&port_window_lock);
	if (pump)
		port_window_events(PORT_WINDOW_AT_READ);
	pthread_mutex_lock(&port_window_lock);
	if (port == port_window.port)
	{
		double giving = port_window_now();
		port_window.reads++;
		port_window_give_state(1);
		ended = port_window_now();
		port_window.event_part[PORT_WINDOW_AT_READ][PORT_WINDOW_EVENT_STATE] += ended - giving;
		port_window.hook_seen = ended;
		port_window.read_time += ended - began;
	}
	pthread_mutex_unlock(&port_window_lock);
}

/* ---- the backends' events (presenting thread) ----

   After the player's close (port_window_on_close) the input events left
   in the same turn of the queue, and a focus the hidden window gets or
   loses, change nothing: the gamepad stays with nothing held, the mouse
   is not captured again and the window not switched to full screen */

void port_window_on_event(void)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.events++;
	pthread_mutex_unlock(&port_window_lock);
}

/* the keys the window takes for itself: Enter and the keypad's Enter
   (with Alt), and the two Alt keys (USB HID usages) */
#define PORT_WINDOW_ENTER 40
#define PORT_WINDOW_KEYPAD_ENTER 88
#define PORT_WINDOW_LEFT_ALT 226
#define PORT_WINDOW_RIGHT_ALT 230

void port_window_on_message_time(unsigned milliseconds)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.message_time = milliseconds;
	port_window.message_timed = 1;
	pthread_mutex_unlock(&port_window_lock);
}

static void port_window_key(unsigned key, int down, int scripted)
{
	if (key >= PORT_WINDOW_KEYS)
		return;
	pthread_mutex_lock(&port_window_lock);
	if (port_window.state == PORT_WINDOW_CLOSED)
		;
	else if (down && (key == port_window.fullscreen_key ||
		((key == PORT_WINDOW_ENTER || key == PORT_WINDOW_KEYPAD_ENTER) &&
			(port_window.key_presses[PORT_WINDOW_LEFT_ALT].held || port_window.key_presses[PORT_WINDOW_RIGHT_ALT].held))))
	{
		/* the full-screen switch: made after the events (port_window_events);
		   the key is the window's until it comes up */
		port_window.key_taken[key] = 1;
		port_window.switch_asked++;
	}
	else if (port_window.key_taken[key])
	{
		if (!down)
			port_window.key_taken[key] = 0;
	}
	else
		port_window_pressed(&port_window.key_presses[key], down, scripted);
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_on_key(unsigned key, int down)
{
	port_window_key(key, down, 0);
}

void port_window_on_resize(void)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.redraw = 1;
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_on_refit(void)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.refits++;
	port_window.redraw = 1;
	pthread_mutex_unlock(&port_window_lock);
}

static void port_window_capture(int on);

/* whether the mouse is the window's now (lock held): only while the window
   has the focus. A window system also sends the motion and the wheel of a
   pointer that merely crosses a window in the background, and some presses
   there; the player is then at another window, and the game must not turn
   its view or change its weapon. (The keys come with the focus alone.)
   scripted: a step of the key script, which counts with or without the
   focus. It is told with the step and not kept beside it, as the player's
   mouse may come on the window's own thread at the same moment */
static int port_window_mouse_counts(int scripted)
{
	return port_window.state != PORT_WINDOW_CLOSED && (port_window.focused || scripted);
}

static void port_window_button(unsigned button, int down, int scripted)
{
	int again;
	if (button >= 8)
		return;
	pthread_mutex_lock(&port_window_lock);
	if (port_window.state == PORT_WINDOW_CLOSED || (down && !port_window_mouse_counts(scripted)))
	{
		pthread_mutex_unlock(&port_window_lock);
		return;
	}
	port_window_pressed(&port_window.button_presses[button], down, scripted);
	/* a click in a focused window whose capture was let go or refused
	   asks for it again */
	again = down && port_window.focused && port_window.capture_on && !port_window.captured;
	pthread_mutex_unlock(&port_window_lock);
	if (again)
		port_window_capture(1);
}

void port_window_on_button(unsigned button, int down)
{
	port_window_button(button, down, 0);
}

static void port_window_moved(double dx, double dy, int scripted)
{
	pthread_mutex_lock(&port_window_lock);
	if (port_window_mouse_counts(scripted))
	{
		port_window.motion_x += dx;
		port_window.motion_y += dy;
		port_window.moved_x += dx;
		port_window.moved_y += dy;
	}
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_on_motion(int dx, int dy)
{
	port_window_moved(dx, dy, 0);
}

int PORT_WINDOW_CALL port_window_mouse_aims(int port)
{
	int aims;
	pthread_mutex_lock(&port_window_lock);
	aims = port_window.mouse_aims && port_window.state == PORT_WINDOW_OPEN && port == port_window.port;
	pthread_mutex_unlock(&port_window_lock);
	return aims;
}

void PORT_WINDOW_CALL port_window_mouse_turn(float *right, float *down)
{
	pthread_mutex_lock(&port_window_lock);
	*right = (float)(port_window.turn_x * port_window.sensitivity * PORT_WINDOW_TURN);
	*down = (float)(port_window.turn_y * port_window.sensitivity * PORT_WINDOW_TURN);
	port_window.turn_x = port_window.turn_y = 0;
	pthread_mutex_unlock(&port_window_lock);
}

static void port_window_wheel(int steps, int scripted)
{
	pthread_mutex_lock(&port_window_lock);
	if (!port_window_mouse_counts(scripted))
		steps = 0;
	port_window.wheel_waiting += steps;
	if (port_window.wheel_waiting > 4)
		port_window.wheel_waiting = 4;
	if (port_window.wheel_waiting < -4)
		port_window.wheel_waiting = -4;
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_on_wheel(int steps)
{
	port_window_wheel(steps, 0);
}

/* the capture follows the focus (HALO2_PORT_WINDOW_CAPTURE=0 never
   captures) */
static void port_window_capture(int on)
{
	int done;
	pthread_mutex_lock(&port_window_lock);
	on = on && port_window.capture_on;
	port_window.capture_wanted = on;
	pthread_mutex_unlock(&port_window_lock);
	done = port_window.backend->capture(on);
	pthread_mutex_lock(&port_window_lock);
	port_window.captured = on && done;
	pthread_mutex_unlock(&port_window_lock);
	if (on && !done)
		port_window_note("the window library cannot capture the mouse here; its motion still reaches the "
			"game while the pointer is over the window");
}

/* every key, button and mouse motion let go (lock held) */
static void port_window_let_go(void)
{
	int i;
	for (i = 0; i < PORT_WINDOW_KEYS + 8; i++)
	{
		/* (what the last hand-over showed stays: the game may read it yet) */
		struct port_window_press *press = i < PORT_WINDOW_KEYS ? &port_window.key_presses[i] :
			&port_window.button_presses[i - PORT_WINDOW_KEYS];
		press->held = press->waiting = press->paid = 0;
		press->keep.reads = 0;
	}
	memset(port_window.key_taken, 0, sizeof(port_window.key_taken));
	port_window.wheel_waiting = 0;
	port_window.wheel_keep.reads = 0;
	port_window.motion_x = port_window.motion_y = 0;
	port_window.mouse_x = port_window.mouse_y = 0;
	port_window.moved_x = port_window.moved_y = 0;
	port_window.turn_x = port_window.turn_y = 0;
}

/* the system's own loop begins or ends (window_backend.h) */
void port_window_on_loop(int begins)
{
	double now = port_window_now();
	pthread_mutex_lock(&port_window_lock);
	if (port_window.state != PORT_WINDOW_CLOSED)
		port_window_let_go();
	if (begins)
	{
		port_window.loops++;
		port_window.loop_began = now;
	}
	else if (port_window.looping)
		port_window.loop_time += now - port_window.loop_began;
	port_window.looping = begins;
	pthread_mutex_unlock(&port_window_lock);
}

/* The gamepads while the window has not the focus: a gamepad reaches every
   program there is, and what its buttons do in the one in front must not be
   done in the game too. The window's own port is left out, as its keys are
   let go here and its script goes on. Not before the first focus: where no
   window ever gets one (a desktop with no keyboard at all) the gamepad is
   all the player has */
static void port_window_pads(int away)
{
	unsigned ports = 0;
	pthread_mutex_lock(&port_window_lock);
	if (away && port_window.had_focus)
		ports = 15u & ~(port_window.port >= 0 && !port_window.beside ? 1u << port_window.port : 0);
	pthread_mutex_unlock(&port_window_lock);
	if (port_gamepad_away)
		port_gamepad_away(ports);
}

void port_window_on_focus(int gained)
{
	pthread_mutex_lock(&port_window_lock);
	if (port_window.state == PORT_WINDOW_CLOSED)
	{
		pthread_mutex_unlock(&port_window_lock);
		return;
	}
	port_window.focused = gained != 0;
	port_window.had_focus |= gained != 0;
	/* keys let go elsewhere never come back up here: nothing stays held */
	if (!gained)
		port_window_let_go();
	pthread_mutex_unlock(&port_window_lock);
	port_window_pads(!gained);
	port_window_capture(gained);
}

/* the player closed the window: the run ends as Ctrl+C ends it, through
   the runtime's port_host_interrupt (host_faults.h): on Linux the
   interrupt signal, with its default action while the port sets no
   handler for it (port/link/start.cpp, port/runtime/README.md), or the
   program's own handler if it sets one (the call then returns);
   on Windows the start-up's Ctrl+C way (exit on a thread of its own, the
   status the system's default gives, the exit-time functions run while
   the game's threads go on). Since the program may so go on for a while
   after the close, the window is done with first: the mouse let go, the
   window hidden at once, and its gamepad left plugged in with nothing
   held (every key, button, the wheel and the mouse's motion let go, the
   state handed to the runtime now), which it reads until the end, since
   no event is taken and no frame shown after the close */
void port_window_end(void)
{
	int hidden;
	pthread_mutex_lock(&port_window_lock);
	if (port_window.state == PORT_WINDOW_CLOSED)
	{
		pthread_mutex_unlock(&port_window_lock);
		return;
	}
	port_window.state = PORT_WINDOW_CLOSED;
	__atomic_store_n(&port_window_answerable, 0, __ATOMIC_RELEASE);
	port_window.focused = 0;
	port_window_let_go();
	port_window.wheel_down_left = port_window.wheel_up_left = 0;
	port_window_give_state(0);
	pthread_mutex_unlock(&port_window_lock);
	port_window_pads(1);
	port_window_capture(0);
	hidden = port_window.backend->hide();
	pthread_mutex_lock(&port_window_lock);
	port_window.hidden_at_close = hidden;
	pthread_mutex_unlock(&port_window_lock);
#ifdef _WIN32
	fputs("port window: the window was closed; the program ends through exit, as at Ctrl+C\n", stderr);
#else
	fputs("port window: the window was closed; the program ends as at Ctrl+C (the interrupt signal)\n", stderr);
#endif
	fflush(stderr);
	port_host_interrupt();
}

/* the player's close (the title bar's cross, Alt and F4, the desktop's
   menu): a campaign level is left first, which saves it, and so is a
   session with other machines, so that they are told (window_room.c,
   README.md "Closed in a campaign level"); a second close, and one anywhere
   else, ends the run at once */
void port_window_on_close(void)
{
	if (!port_window_close_waits(port_window_now()))
		port_window_end();
}

/* ---- the scripted keyboard and mouse ----

   HALO2_PORT_WINDOW_KEY_SCRIPT names a plain-text file of timed key and
   mouse steps (README.md, "A scripted keyboard and mouse"), in the form of
   the runtime's gamepad script (port/runtime/README.md, "A scripted
   gamepad") with the map's key and mouse names in the buttons' place. It
   is for a run with nobody at the keyboard (a headless run, a test) whose
   input must still come the keyboard's way: through the map, the taps, the
   mouse's speed and the window's own port. The steps are made on the
   presenting thread at each taking of the window's events, after the
   backend's own, through the calls a backend makes for a real key, button,
   motion or wheel notch. One step a line, `#` starts a comment:

       TIME press NAME [HOLD]   down at TIME, up HOLD later (default 0.5 s)
       TIME down NAME           held from TIME
       TIME up NAME
       TIME tap NAME            down and up at once: one read of the game's
       TIME mouse X Y           the mouse moving at X, Y pixels a second
                                (right and down positive) until told again
       TIME wheel up|down       a notch of the wheel
       TIME release             every key and button up, the mouse still
       TIME close               the window closed, as by its title bar

   TIME is seconds after the window opened (`30`, `12.5`), or after the
   step before when it starts with `+`; with an `r` after a whole number
   it counts the game's reads of the window's port (`600r`: made just
   before the read that follows the 600th, so that read sees it first;
   `+3r`: three reads after the step before). HOLD is seconds or reads the
   same way (`press space 4r`: down for exactly four reads). The steps are
   made in the file's order, each when its time has come and the step
   before it is made. A tap waits until the tap before it has been read
   and let go (two reads), so two taps are two presses. */

#define PORT_WINDOW_SCRIPT_STEPS 2048
#define PORT_WINDOW_SCRIPT_HELD 32

enum
{
	PORT_WINDOW_STEP_PRESS, PORT_WINDOW_STEP_DOWN, PORT_WINDOW_STEP_UP, PORT_WINDOW_STEP_TAP,
	PORT_WINDOW_STEP_MOUSE, PORT_WINDOW_STEP_WHEEL, PORT_WINDOW_STEP_RELEASE, PORT_WINDOW_STEP_CLOSE
};

struct port_window_step
{
	unsigned char action, kind, relative, in_reads, hold_in_reads;
	unsigned short code, line;
	double at, hold, x, y;
	char name[16];
};

struct port_window_held
{
	unsigned char kind, in_reads;
	unsigned short code, line;
	double at;
	char name[16];
};

static struct
{
	struct port_window_step *steps;
	int count, next, state; /* state: 0 not asked, 1 read, -1 the file not read */
	/* followed (HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW=1): the file kept open,
	   the lines read, when it was last looked at, and the steps made and
	   forgotten to give new ones their place */
	FILE *file;
	int lines, before;
	double looked_at;
	unsigned long made, refused;
	/* when the last step was made: seconds after the window opened, and
	   the game's reads of the window's port by then */
	double made_at;
	unsigned long made_read;
	/* the presses whose release is still to come */
	struct port_window_held held[PORT_WINDOW_SCRIPT_HELD];
	int held_count;
	/* the reads when the last tap was made */
	int tapped;
	unsigned long tap_read;
	/* the mouse's speed, and when its motion was last given */
	double speed_x, speed_y, moved_at;
} port_window_key_script;

/* a number at the start of text, with an optional sign and fraction: the
   characters it takes, 0 when there is none (the Windows host layer has
   no strtod) */
static size_t port_window_decimal(const char *text, double *out)
{
	size_t at = 0, digits = 0;
	double value = 0, place = 0.1;
	int negative = 0;
	if (text[at] == '-' || text[at] == '+')
		negative = text[at++] == '-';
	for (; text[at] >= '0' && text[at] <= '9'; at++, digits++)
		value = value * 10 + (text[at] - '0');
	if (text[at] == '.')
		for (at++; text[at] >= '0' && text[at] <= '9'; at++, digits++, place /= 10)
			value += (text[at] - '0') * place;
	if (!digits)
		return 0;
	*out = negative ? -value : value;
	return at;
}

/* a time or a hold: seconds ("12.5"), or the game's reads ("600r", a
   whole number); 1 when the word is one */
static int port_window_script_time(const char *word, double *value, unsigned char *in_reads)
{
	size_t used = port_window_decimal(word, value);
	if (!used || *value < 0 || word[0] == '+' || word[0] == '-')
		return 0;
	*in_reads = 0;
	if (word[used] == 'r' && word[used + 1] == 0)
	{
		if (*value > 4294967295.0 || *value != (double)(unsigned long)*value)
			return 0;
		*in_reads = 1;
		return 1;
	}
	return word[used] == 0;
}

/* one line of the script: 1 a step, 0 nothing (empty, a comment), -1 a
   line that cannot be read (why says what) */
static int port_window_script_line(char *line, int number, struct port_window_step *step, const char **why)
{
	char *words[6];
	int count = 0;
	char *at = line;
	struct port_window_binding source;
	memset(step, 0, sizeof(*step));
	step->line = (unsigned short)number;
	while (count < 6)
	{
		while (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n')
			at++;
		if (!*at || *at == '#')
			break;
		words[count++] = at;
		while (*at && *at != ' ' && *at != '\t' && *at != '\r' && *at != '\n' && *at != '#')
			at++;
		if (*at == '#')
		{
			*at = 0;
			break;
		}
		if (*at)
			*at++ = 0;
	}
	if (!count)
		return 0;
	*why = "the line needs a time and an action";
	if (count < 2)
		return -1;
	*why = "the time is not seconds (12.5), reads (600r) or one of them after a +";
	if (words[0][0] == '+')
	{
		step->relative = 1;
		words[0]++;
	}
	if (!port_window_script_time(words[0], &step->at, &step->in_reads))
		return -1;
	*why = "the action is not press, down, up, tap, mouse, wheel, release or close";
	if (strcmp(words[1], "press") == 0)
		step->action = PORT_WINDOW_STEP_PRESS;
	else if (strcmp(words[1], "down") == 0)
		step->action = PORT_WINDOW_STEP_DOWN;
	else if (strcmp(words[1], "up") == 0)
		step->action = PORT_WINDOW_STEP_UP;
	else if (strcmp(words[1], "tap") == 0)
		step->action = PORT_WINDOW_STEP_TAP;
	else if (strcmp(words[1], "mouse") == 0)
		step->action = PORT_WINDOW_STEP_MOUSE;
	else if (strcmp(words[1], "wheel") == 0)
		step->action = PORT_WINDOW_STEP_WHEEL;
	else if (strcmp(words[1], "release") == 0)
		step->action = PORT_WINDOW_STEP_RELEASE;
	else if (strcmp(words[1], "close") == 0)
		step->action = PORT_WINDOW_STEP_CLOSE;
	else
		return -1;
	switch (step->action)
	{
	case PORT_WINDOW_STEP_RELEASE:
	case PORT_WINDOW_STEP_CLOSE:
		*why = "release and close take no more words";
		return count == 2 ? 1 : -1;
	case PORT_WINDOW_STEP_WHEEL:
		*why = "wheel takes up or down";
		if (count != 3 || (strcmp(words[2], "up") != 0 && strcmp(words[2], "down") != 0))
			return -1;
		step->code = words[2][0] == 'u' ? 1 : 2;
		return 1;
	case PORT_WINDOW_STEP_MOUSE:
	{
		size_t used;
		*why = "mouse takes two speeds in pixels a second, right and down";
		if (count != 4)
			return -1;
		used = port_window_decimal(words[2], &step->x);
		if (!used || words[2][used])
			return -1;
		used = port_window_decimal(words[3], &step->y);
		if (!used || words[3][used])
			return -1;
		return 1;
	}
	default:
		break;
	}
	*why = "the action needs the name of a key or of a mouse button, as the map names them";
	if (count < 3 || !port_window_source(words[2], strlen(words[2]), &source) ||
		(source.kind != PORT_WINDOW_KEY && source.kind != PORT_WINDOW_BUTTON))
		return -1;
	step->kind = source.kind;
	step->code = source.code;
	snprintf(step->name, sizeof(step->name), "%s", words[2]);
	step->hold = 0.5;
	if (step->action == PORT_WINDOW_STEP_PRESS && count == 4)
	{
		*why = "the hold is not seconds (3) or reads (4r), more than none";
		if (!port_window_script_time(words[3], &step->hold, &step->hold_in_reads) || step->hold <= 0)
			return -1;
		return 1;
	}
	*why = "too many words";
	return count == 3 ? 1 : -1;
}

/* the file's whole lines from where it was left. A line without its end is
   taken at the end of a file read once; in a followed one somebody is still
   writing it, and it is read when it is whole */
static void port_window_key_script_lines(int follow)
{
	static char line[512];
	for (;;)
	{
		struct port_window_step step;
		const char *why = "";
		const long at = follow ? ftell(port_window_key_script.file) : 0;
		int kind;
		if (!fgets(line, sizeof(line), port_window_key_script.file))
			break;
		if (follow && !strchr(line, '\n') && strlen(line) + 1 < sizeof(line))
		{
			fseek(port_window_key_script.file, at, SEEK_SET);
			break;
		}
		kind = port_window_script_line(line, ++port_window_key_script.lines, &step, &why);
		if (kind > 0 && port_window_key_script.count == PORT_WINDOW_SCRIPT_STEPS)
		{
			kind = -1;
			why = "the script holds no more steps";
		}
		if (kind > 0)
			port_window_key_script.steps[port_window_key_script.count++] = step;
		else if (kind < 0)
		{
			port_window_key_script.refused++;
			fprintf(stderr, "port window: key script: line %d left out: %s\n", port_window_key_script.lines, why);
		}
	}
	/* (a move forgets that the end was met: what is written after it is seen
	   at the next look) */
	fseek(port_window_key_script.file, ftell(port_window_key_script.file), SEEK_SET);
}

/* a followed file's new lines, looked for twenty times a second. The steps
   are read into the places of those made, once all of them are */
static void port_window_key_script_more(double now)
{
	if (!port_window_key_script.file || now - port_window_key_script.looked_at < 0.05)
		return;
	port_window_key_script.looked_at = now;
	if (port_window_key_script.next == port_window_key_script.count)
	{
		port_window_key_script.before += port_window_key_script.count;
		port_window_key_script.count = port_window_key_script.next = 0;
	}
	port_window_key_script_lines(1);
	fflush(stderr);
}

/* the script's file read, once, as the window opens */
static void port_window_key_script_read(void)
{
	const char *path = port_window_setting("HALO2_PORT_WINDOW_KEY_SCRIPT");
	const char *follow = port_window_setting("HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW");
	char note[240];
	FILE *file;
	if (!path || port_window_key_script.state)
		return;
	file = fopen(path, "rb"); /* (the bytes as they are: a place in the file is asked for again) */
	port_window_key_script.steps = file ? (struct port_window_step *)calloc(PORT_WINDOW_SCRIPT_STEPS,
		sizeof(struct port_window_step)) : NULL;
	if (!port_window_key_script.steps)
	{
		if (file)
			fclose(file);
		port_window_key_script.state = -1;
		snprintf(note, sizeof(note), "key script: the file %.100s cannot be read; no key is scripted", path);
		port_window_note(strdup(note));
		return;
	}
	port_window_key_script.state = 1;
	port_window_key_script.file = file;
	port_window_key_script_lines(follow && strcmp(follow, "1") == 0);
	if (!follow || strcmp(follow, "1") != 0)
	{
		fclose(file);
		port_window_key_script.file = NULL;
	}
	fprintf(stderr, "port window: key script: %d steps read, %lu lines left out%s\n", port_window_key_script.count,
		port_window_key_script.refused, port_window_key_script.file ? "; the file is followed" : "");
	fflush(stderr);
}

static void port_window_script_input(int kind, unsigned code, int down)
{
	if (kind == PORT_WINDOW_KEY)
		port_window_key(code, down, 1);
	else
		port_window_button(code, down, 1);
}

static void port_window_script_said(const struct port_window_step *step, int line, const char *name,
	const char *what, double now, unsigned long reads)
{
	(void)step;
	fprintf(stderr, "port window: key script: %.2f s (line %d, read %lu): %s%s%s\n", now, line, reads, name,
		*name ? " " : "", what);
	fflush(stderr);
}

/* the steps whose time has come (presenting thread, no lock held). at: the
   instant this turn of the events samples the mouse's speed at; nonzero
   when a script is running */
static int port_window_key_script_run(double at)
{
	double now;
	unsigned long reads;
	int i;
	if (port_window_key_script.state != 1)
		return 0;
	now = at - port_window.opened_at;
	port_window_key_script_more(now);
	if (!port_window_key_script.count && !port_window_key_script.before)
		return 0;
	pthread_mutex_lock(&port_window_lock);
	reads = port_window.reads;
	i = port_window.state == PORT_WINDOW_CLOSED;
	pthread_mutex_unlock(&port_window_lock);
	if (i)
		return 0;
	/* the mouse's motion since it was last given, as the backend's motion
	   events add it up (in parts of a pixel too, so the speed the window
	   measures is the script's and not a rounding of it) */
	if (port_window_key_script.speed_x != 0 || port_window_key_script.speed_y != 0)
	{
		double elapsed = now - port_window_key_script.moved_at;
		port_window_moved(port_window_key_script.speed_x * elapsed, port_window_key_script.speed_y * elapsed, 1);
	}
	port_window_key_script.moved_at = now;
	for (;;)
	{
		int made = 0;
		for (i = 0; i < port_window_key_script.held_count;)
		{
			struct port_window_held *held = &port_window_key_script.held[i];
			if (held->in_reads ? (double)reads >= held->at : now >= held->at)
			{
				port_window_script_input(held->kind, held->code, 0);
				port_window_script_said(NULL, held->line, held->name, "up", now, reads);
				*held = port_window_key_script.held[--port_window_key_script.held_count];
				made = 1;
			}
			else
				i++;
		}
		if (port_window_key_script.next < port_window_key_script.count)
		{
			const struct port_window_step *step = &port_window_key_script.steps[port_window_key_script.next];
			int due = step->in_reads ?
				(double)reads >= (step->relative ? (double)port_window_key_script.made_read : 0.0) + step->at :
				now >= (step->relative ? port_window_key_script.made_at : 0.0) + step->at;
			/* a tap waits for the last tap's read and its release's */
			if (due && step->action == PORT_WINDOW_STEP_TAP && port_window_key_script.tapped &&
				reads < port_window_key_script.tap_read + 2)
				due = 0;
			if (due && step->action == PORT_WINDOW_STEP_PRESS &&
				port_window_key_script.held_count == PORT_WINDOW_SCRIPT_HELD)
				due = 0;
			if (due)
			{
				switch (step->action)
				{
				case PORT_WINDOW_STEP_PRESS:
				{
					struct port_window_held *held = &port_window_key_script.held[port_window_key_script.held_count++];
					held->kind = step->kind;
					held->code = step->code;
					held->line = step->line;
					held->in_reads = step->hold_in_reads;
					held->at = (step->hold_in_reads ? (double)reads : now) + step->hold;
					memcpy(held->name, step->name, sizeof(held->name));
					port_window_script_input(step->kind, step->code, 1);
					port_window_script_said(step, step->line, step->name, "down", now, reads);
					break;
				}
				case PORT_WINDOW_STEP_DOWN:
					port_window_script_input(step->kind, step->code, 1);
					port_window_script_said(step, step->line, step->name, "down (held)", now, reads);
					break;
				case PORT_WINDOW_STEP_UP:
					for (i = 0; i < port_window_key_script.held_count;)
						if (port_window_key_script.held[i].kind == step->kind &&
							port_window_key_script.held[i].code == step->code)
							port_window_key_script.held[i] = port_window_key_script.held[--port_window_key_script.held_count];
						else
							i++;
					port_window_script_input(step->kind, step->code, 0);
					port_window_script_said(step, step->line, step->name, "up", now, reads);
					break;
				case PORT_WINDOW_STEP_TAP:
					port_window_script_input(step->kind, step->code, 1);
					port_window_script_input(step->kind, step->code, 0);
					port_window_key_script.tapped = 1;
					port_window_key_script.tap_read = reads;
					port_window_script_said(step, step->line, step->name, "tap (down for one read)", now, reads);
					break;
				case PORT_WINDOW_STEP_MOUSE:
					port_window_key_script.speed_x = step->x;
					port_window_key_script.speed_y = step->y;
					{
						char what[96];
						snprintf(what, sizeof(what), "the mouse at %.0f, %.0f pixels a second", step->x, step->y);
						port_window_script_said(step, step->line, "", what, now, reads);
					}
					break;
				case PORT_WINDOW_STEP_WHEEL:
					port_window_wheel(step->code == 1 ? 1 : -1, 1);
					port_window_script_said(step, step->line, "", step->code == 1 ? "the wheel up a notch" :
						"the wheel down a notch", now, reads);
					break;
				case PORT_WINDOW_STEP_CLOSE:
					port_window_script_said(step, step->line, "", "the window closed", now, reads);
					port_window_on_close();
					break;
				default:
					pthread_mutex_lock(&port_window_lock);
					port_window_let_go();
					pthread_mutex_unlock(&port_window_lock);
					port_window_key_script.held_count = 0;
					port_window_key_script.speed_x = port_window_key_script.speed_y = 0;
					port_window_script_said(step, step->line, "", "every key and button up, the mouse still", now,
						reads);
					break;
				}
				port_window_key_script.made_at = now;
				port_window_key_script.made_read = reads;
				port_window_key_script.next++;
				pthread_mutex_lock(&port_window_lock);
				port_window_key_script.made++;
				pthread_mutex_unlock(&port_window_lock);
				made = 1;
				if (port_window_key_script.next == port_window_key_script.count && !port_window_key_script.file)
				{
					fprintf(stderr, "port window: key script: %.2f s: the last step is made (%d steps)\n", now,
						port_window_key_script.count);
					fflush(stderr);
				}
			}
		}
		if (!made)
			break;
	}
	return 1;
}

/* ---- the picture ---- */

/* the shape the frame is shown at: HALO2_PORT_WINDOW_ASPECT, or the
   frame's own (square pixels) */
static void port_window_shape(unsigned frame_width, unsigned frame_height, unsigned *across, unsigned *down)
{
	*across = port_window.aspect_width ? port_window.aspect_width : frame_width;
	*down = port_window.aspect_width ? port_window.aspect_height : frame_height;
}

/* the width of a picture of the shape across:down and the given height,
   to the nearest pixel */
static unsigned port_window_width_for(unsigned height, unsigned across, unsigned down)
{
	return (unsigned)(((unsigned long long)height * across * 2 + down) / (2ull * down));
}

void port_window_fit(unsigned frame_width, unsigned frame_height, unsigned area_width, unsigned area_height,
	struct port_window_picture *picture)
{
	unsigned across, down, width = 0, height = 0;
	picture->area_width = area_width;
	picture->area_height = area_height;
	picture->x = picture->y = picture->width = picture->height = 0;
	if (!frame_width || !frame_height || !area_width || !area_height)
		return;
	port_window_shape(frame_width, frame_height, &across, &down);
	if (port_window.fit_whole)
	{
		/* the frame's height times the largest whole factor whose picture
		   fits; none fits (an area smaller than the frame): any size */
		unsigned factor = area_height / frame_height;
		while (factor >= 1 && port_window_width_for(frame_height * factor, across, down) > area_width)
			factor--;
		if (factor >= 1)
		{
			height = frame_height * factor;
			width = port_window_width_for(height, across, down);
		}
	}
	if (!height)
	{
		if ((unsigned long long)area_width * down <= (unsigned long long)area_height * across)
		{
			/* the area is narrower than the shape: bars above and below */
			width = area_width;
			height = (unsigned)(((unsigned long long)area_width * down * 2 + across) / (2ull * across));
		}
		else
		{
			/* wider: bars at the sides */
			height = area_height;
			width = port_window_width_for(area_height, across, down);
		}
	}
	if (width < 1)
		width = 1;
	if (height < 1)
		height = 1;
	if (width > area_width)
		width = area_width;
	if (height > area_height)
		height = area_height;
	picture->x = (area_width - width) / 2;
	picture->y = (area_height - height) / 2;
	picture->width = width;
	picture->height = height;
}

/* each column of the picture: the byte offset of its frame pixel in a
   row (kept from one frame to the next while the sizes stay). The sizes
   are at most 8192 frame pixels and 16384 picture pixels, so the sums
   stay within 32 bits */
static const unsigned *port_window_columns(unsigned frame_width, unsigned picture_width)
{
	static unsigned *columns;
	static unsigned room, made_frame, made_picture;
	unsigned i;
	if (columns && made_frame == frame_width && made_picture == picture_width)
		return columns;
	if (picture_width > room)
	{
		unsigned *more = realloc(columns, picture_width * sizeof(unsigned));
		if (!more)
			return NULL;
		columns = more;
		room = picture_width;
	}
	for (i = 0; i < picture_width; i++)
		columns[i] = 4 * (((2 * i + 1) * frame_width) / (2 * picture_width));
	made_frame = frame_width;
	made_picture = picture_width;
	return columns;
}

#define PORT_WINDOW_BLACK 0xff000000u
/* a frame pixel as the window's: blue, green and red as they are, the
   fourth byte opaque. Read as one 32-bit word with its top
   byte set, the same bytes as putting the three together one by one
   (README.md "How it is built"): the hosts are little-endian (the
   lowest byte in memory is the word's lowest), so a row of the frame at
   its own size is a plain copy with one bit-or a pixel, which the
   compiler does several pixels at a time where it optimises loops */
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#define PORT_WINDOW_PIXEL(p) ((unsigned)(p)[0] | (unsigned)(p)[1] << 8 | (unsigned)(p)[2] << 16 | PORT_WINDOW_BLACK)
#else
static inline unsigned port_window_pixel(const unsigned char *p)
{
	unsigned word;
	memcpy(&word, p, 4);
	return word | PORT_WINDOW_BLACK;
}
#define PORT_WINDOW_PIXEL(p) port_window_pixel(p)
#endif

/* ---- the wait for the display's refresh (HALO2_PORT_WINDOW_VSYNC) ---- */

int port_window_refresh_wanted(void)
{
	return port_window.refresh_wanted;
}

void port_window_on_refresh_wait(int waits, int hertz)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.refresh_wait = waits ? 1 : 0;
	port_window.refresh_hertz = waits && hertz > 0 ? hertz : 0;
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_on_waited(double seconds)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.wait_time += seconds;
	pthread_mutex_unlock(&port_window_lock);
}

/* a part of a frame's showing (window_backend.h); the backend
   tells it on the presenting thread, inside the showing's time */
void port_window_on_part(int part, double seconds)
{
	if (part < 0 || part >= PORT_WINDOW_PARTS || !(seconds > 0))
		return;
	pthread_mutex_lock(&port_window_lock);
	port_window.part_time[part] += seconds;
	pthread_mutex_unlock(&port_window_lock);
}

/* the events' parts and the messages' kinds (window_backend.h), for the
   taking under way; from the backend's pump on the presenting thread */
void port_window_on_event_part(int part, double seconds)
{
	if (part < 0 || part >= PORT_WINDOW_EVENT_PARTS || !(seconds > 0))
		return;
	pthread_mutex_lock(&port_window_lock);
	port_window.event_part[port_window.taking][part] += seconds;
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_on_message(int kind)
{
	if (kind < 0 || kind >= PORT_WINDOW_MESSAGE_KINDS)
		kind = PORT_WINDOW_MESSAGE_OTHER;
	pthread_mutex_lock(&port_window_lock);
	port_window.messages[port_window.taking][kind]++;
	pthread_mutex_unlock(&port_window_lock);
}

/* the window's own thread (window_backend.h) */
void port_window_on_thread(void)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.own_thread = 1;
	pthread_mutex_unlock(&port_window_lock);
}

/* the time the system's own loops took is not the handling's: a loop runs
   inside the handling of the message that began it, and the messages it
   hands on are inside it too */
void port_window_on_thread_message(int kind, double seconds)
{
	if (kind < 0 || kind >= PORT_WINDOW_MESSAGE_KINDS)
		kind = PORT_WINDOW_MESSAGE_OTHER;
	pthread_mutex_lock(&port_window_lock);
	port_window.thread_messages[kind]++;
	seconds -= port_window.loop_time - port_window.loop_time_seen;
	port_window.loop_time_seen = port_window.loop_time;
	if (seconds > 0)
		port_window.thread_time += seconds;
	pthread_mutex_unlock(&port_window_lock);
}

double port_window_clock(void)
{
	return port_window_now();
}

/* ---- the filter (HALO2_PORT_WINDOW_FILTER) ---- */

const char *port_window_filter_name(void)
{
	return port_window.filter == PORT_WINDOW_SHARP ? "sharp" :
		port_window.filter == PORT_WINDOW_LINEAR ? "linear" : "nearest";
}

int port_window_smoothing(unsigned frame_width, unsigned frame_height, unsigned picture_width,
	unsigned picture_height, unsigned *factor_x, unsigned *factor_y)
{
	unsigned across, down;
	*factor_x = *factor_y = 1;
	if (!frame_width || !frame_height || !picture_width || !picture_height || port_window.filter == PORT_WINDOW_NEAREST)
		return PORT_WINDOW_NEAREST;
	if (port_window.filter == PORT_WINDOW_LINEAR)
		return picture_width == frame_width && picture_height == frame_height ? PORT_WINDOW_NEAREST :
			PORT_WINDOW_LINEAR;
	/* sharp: the largest whole factor each way that the picture holds (1
	   where the picture is smaller than the frame) */
	across = picture_width / frame_width;
	down = picture_height / frame_height;
	if (!across)
		across = 1;
	if (!down)
		down = 1;
	if (across * frame_width == picture_width && down * frame_height == picture_height)
		return PORT_WINDOW_NEAREST;
	if (across == 1 && down == 1)
		return PORT_WINDOW_LINEAR;
	*factor_x = across;
	*factor_y = down;
	return PORT_WINDOW_SHARP;
}

/* one picture pixel along an axis: the two frame pixels it is blended
   from (their numbers along the axis) and the second one's weight in
   256ths (0: the first alone) */
struct port_window_tap
{
	unsigned first, second, weight;
};

/* the taps of an axis: count picture pixels from size frame pixels, each
   frame pixel first repeated factor times (sharp; 1 for linear). A
   picture pixel's centre i + 1/2 falls at (i + 1/2) * size * factor /
   count in the magnified frame, whose pixels' centres are at j + 1/2: it
   is blended from the two magnified pixels whose centres are either side
   of it, by its distance from each (the place rounded to a 256th of a
   magnified pixel); before the first centre and after the last, the edge
   pixel alone. The magnified pixel j is the frame's j / factor. The sums
   need 64 bits (a picture of 16384 from a magnified frame of 16384) */
static void port_window_taps(unsigned size, unsigned factor, unsigned count, struct port_window_tap *taps)
{
	unsigned long long magnified = (unsigned long long)size * factor;
	unsigned i;
	for (i = 0; i < count; i++)
	{
		long long at = (long long)(((2ull * i + 1) * magnified * 256 + count) / (2ull * count)) - 128;
		unsigned long long first = at < 0 ? 0 : (unsigned long long)at >> 8;
		unsigned weight = at < 0 ? 0 : (unsigned)(at & 255);
		unsigned long long second = first + 1;
		if (first >= magnified - 1)
		{
			first = second = magnified - 1;
			weight = 0;
		}
		taps[i].first = (unsigned)(first / factor);
		taps[i].second = (unsigned)(second / factor);
		taps[i].weight = taps[i].first == taps[i].second ? 0 : weight;
	}
}

/* the blended drawing's tables, kept from one frame to the next while
   the sizes stay: the columns' and rows' taps (each made for a size, a
   factor and a count), and two lines of a frame row blended across, each
   tagged with the frame row it holds during one drawing. A line holds two
   words a picture pixel: blue and red at 256 times their value (0 to
   65280) in the low and high halves of the first, green so in the second;
   blue and red are blended together in one word, as neither half can
   reach the other */
static struct
{
	struct port_window_tap *columns, *rows;
	unsigned column_room, row_room;
	unsigned column_made[3], row_made[3];
	unsigned *lines[2];
	unsigned line_room, line_row[2];
} port_window_smooth;

static const struct port_window_tap *port_window_smooth_taps(struct port_window_tap **taps, unsigned *room,
	unsigned made[3], unsigned size, unsigned factor, unsigned count)
{
	if (*taps && made[0] == size && made[1] == factor && made[2] == count)
		return *taps;
	if (count > *room)
	{
		struct port_window_tap *more = realloc(*taps, count * sizeof(**taps));
		if (!more)
			return NULL;
		*taps = more;
		*room = count;
	}
	port_window_taps(size, factor, count, *taps);
	made[0] = size;
	made[1] = factor;
	made[2] = count;
	return *taps;
}

/* the frame's row blended across into one of the two lines (the one that
   does not hold the row keep, which the drawing still needs) */
static const unsigned *port_window_smooth_line(const unsigned char *pixels, unsigned pitch, unsigned row,
	unsigned keep, unsigned across)
{
	const struct port_window_tap *columns = port_window_smooth.columns;
	const unsigned char *from = pixels + (size_t)row * pitch;
	unsigned *line;
	unsigned slot, x;
	if (port_window_smooth.line_row[0] == row)
		return port_window_smooth.lines[0];
	if (port_window_smooth.line_row[1] == row)
		return port_window_smooth.lines[1];
	slot = port_window_smooth.line_row[0] == keep ? 1 : 0;
	line = port_window_smooth.lines[slot];
	for (x = 0; x < across; x++)
	{
		const unsigned char *a = from + 4 * columns[x].first;
		const unsigned weight = columns[x].weight;
		const unsigned first_br = (unsigned)a[0] | (unsigned)a[2] << 16;
		if (!weight)
		{
			line[2 * x] = first_br << 8;
			line[2 * x + 1] = (unsigned)a[1] << 8;
		}
		else
		{
			const unsigned char *b = from + 4 * columns[x].second;
			const unsigned second_br = (unsigned)b[0] | (unsigned)b[2] << 16;
			line[2 * x] = first_br * (256 - weight) + second_br * weight;
			line[2 * x + 1] = (unsigned)a[1] * (256 - weight) + (unsigned)b[1] * weight;
		}
	}
	port_window_smooth.line_row[slot] = row;
	return line;
}

/* the picture blended (port_window_smoothing's linear or sharp, with its
   factors) into the area, the bars black: each picture row from the two
   frame rows its taps name, each blended across once per drawing. 0 when
   the tables cannot be had (the nearest pixel then draws) */
static int port_window_draw_smooth(unsigned char *area, size_t area_pitch, const unsigned char *pixels,
	unsigned width, unsigned height, unsigned pitch, const struct port_window_picture *picture, unsigned factor_x,
	unsigned factor_y)
{
	const unsigned area_width = picture->area_width, area_height = picture->area_height;
	const unsigned left = picture->x, top = picture->y, across = picture->width, down = picture->height;
	const unsigned right = left + across, bottom = top + down;
	const struct port_window_tap *columns, *rows;
	unsigned y, x;
	columns = port_window_smooth_taps(&port_window_smooth.columns, &port_window_smooth.column_room,
		port_window_smooth.column_made, width, factor_x, across);
	rows = port_window_smooth_taps(&port_window_smooth.rows, &port_window_smooth.row_room,
		port_window_smooth.row_made, height, factor_y, down);
	if (!columns || !rows)
		return 0;
	if (across > port_window_smooth.line_room)
	{
		unsigned *first = realloc(port_window_smooth.lines[0], (size_t)across * 2 * sizeof(unsigned));
		unsigned *second;
		if (!first)
			return 0;
		port_window_smooth.lines[0] = first;
		second = realloc(port_window_smooth.lines[1], (size_t)across * 2 * sizeof(unsigned));
		if (!second)
			return 0;
		port_window_smooth.lines[1] = second;
		port_window_smooth.line_room = across;
	}
	/* a new frame: no line holds a row of it yet */
	port_window_smooth.line_row[0] = port_window_smooth.line_row[1] = ~0u;
	for (y = 0; y < area_height; y++)
	{
		unsigned *row = (unsigned *)(area + y * area_pitch);
		const unsigned *upper, *lower;
		unsigned weight;
		if (y < top || y >= bottom)
		{
			for (x = 0; x < area_width; x++)
				row[x] = PORT_WINDOW_BLACK;
			continue;
		}
		weight = rows[y - top].weight;
		upper = port_window_smooth_line(pixels, pitch, rows[y - top].first, rows[y - top].second, across);
		for (x = 0; x < left; x++)
			row[x] = PORT_WINDOW_BLACK;
		if (!weight)
			/* each half rounded to its byte: (v + 128) / 256 */
			for (x = 0; x < across; x++)
			{
				const unsigned br = upper[2 * x] + 0x00800080u;
				row[left + x] = (br >> 8 & 0xffu) | (br >> 8 & 0xff0000u) | ((upper[2 * x + 1] + 128) & 0xff00u) |
					PORT_WINDOW_BLACK;
			}
		else
		{
			const unsigned other = 256 - weight;
			lower = port_window_smooth_line(pixels, pitch, rows[y - top].second, rows[y - top].first, across);
			for (x = 0; x < across; x++)
			{
				const unsigned up = upper[2 * x], down = lower[2 * x];
				const unsigned blue = ((up & 0xffffu) * other + (down & 0xffffu) * weight + 32768) >> 16;
				const unsigned red = ((up >> 16) * other + (down >> 16) * weight + 32768) >> 16;
				const unsigned green = (upper[2 * x + 1] * other + lower[2 * x + 1] * weight + 32768) >> 16;
				row[left + x] = blue | green << 8 | red << 16 | PORT_WINDOW_BLACK;
			}
		}
		for (x = right; x < area_width; x++)
			row[x] = PORT_WINDOW_BLACK;
	}
	return 1;
}

void port_window_draw(unsigned char *area, size_t area_pitch, const unsigned char *pixels, unsigned width,
	unsigned height, unsigned pitch, const struct port_window_picture *picture)
{
	/* the picture's numbers in locals: the stores below could otherwise
	   be taken to change them */
	const unsigned area_width = picture->area_width, area_height = picture->area_height;
	const unsigned left = picture->x, top = picture->y, across = picture->width, down = picture->height;
	const unsigned right = left + across, bottom = top + down;
	/* a whole factor across (the window's first size, and any whole
	   multiple): each frame pixel made once and repeated; otherwise the
	   column table */
	const unsigned factor = width && across % width == 0 ? across / width : 0;
	const unsigned *columns;
	unsigned y, x, last = 0, factor_x, factor_y;
	int any = 0;
	/* blended by the filter where the nearest pixel does not give the
	   picture (and the tables can be had) */
	if (port_window_smoothing(width, height, across, down, &factor_x, &factor_y) != PORT_WINDOW_NEAREST &&
		port_window_draw_smooth(area, area_pitch, pixels, width, height, pitch, picture, factor_x, factor_y))
		return;
	columns = factor ? NULL : port_window_columns(width, across);
	for (y = 0; y < area_height; y++)
	{
		unsigned *row = (unsigned *)(area + y * area_pitch);
		const unsigned char *from;
		unsigned *to, source;
		if (y < top || y >= bottom || (!factor && !columns))
		{
			for (x = 0; x < area_width; x++)
				row[x] = PORT_WINDOW_BLACK;
			continue;
		}
		/* the frame's row nearest this row's centre; a row the same as the
		   last one is copied */
		source = ((2 * (y - top) + 1) * height) / (2 * down);
		if (any && source == last)
		{
			memcpy(row, area + (y - 1) * area_pitch, (size_t)area_width * 4);
			continue;
		}
		any = 1;
		last = source;
		for (x = 0; x < left; x++)
			row[x] = PORT_WINDOW_BLACK;
		from = pixels + (size_t)source * pitch;
		to = row + left;
		if (factor == 1)
			for (x = 0; x < width; x++)
				to[x] = PORT_WINDOW_PIXEL(from + 4 * x);
		else if (factor == 2)
			for (x = 0; x < width; x++)
				to[2 * x] = to[2 * x + 1] = PORT_WINDOW_PIXEL(from + 4 * x);
		/* scales 3 and 4 written out as 2 is (a 1440p and a 4K
		   display's whole scale for the game's frame), not by the general
		   loop below: the same pixels, in about two thirds of its time */
		else if (factor == 3)
			for (x = 0; x < width; x++)
				to[3 * x] = to[3 * x + 1] = to[3 * x + 2] = PORT_WINDOW_PIXEL(from + 4 * x);
		else if (factor == 4)
			for (x = 0; x < width; x++)
				to[4 * x] = to[4 * x + 1] = to[4 * x + 2] = to[4 * x + 3] = PORT_WINDOW_PIXEL(from + 4 * x);
		else if (factor)
			for (x = 0; x < width; x++)
			{
				unsigned pixel = PORT_WINDOW_PIXEL(from + 4 * x), k;
				for (k = 0; k < factor; k++)
					*to++ = pixel;
			}
		else
			for (x = 0; x < across; x++)
				to[x] = PORT_WINDOW_PIXEL(from + columns[x]);
		for (x = right; x < area_width; x++)
			row[x] = PORT_WINDOW_BLACK;
	}
}

/* the window's size for frames of this size when the player has not
   given it another: the frame's height times the scale, its width that
   of the shape */
static void port_window_natural(unsigned frame_width, unsigned frame_height, unsigned *width, unsigned *height)
{
	unsigned across, down;
	port_window_shape(frame_width, frame_height, &across, &down);
	*height = frame_height * port_window.scale;
	*width = port_window_width_for(*height, across, down);
}

/* full screen on or off (the backend's call, on the presenting thread) */
static void port_window_switch(int on)
{
	int done = port_window.backend->fullscreen(on);
	pthread_mutex_lock(&port_window_lock);
	if (done)
	{
		port_window.fullscreen = on;
		port_window.switches++;
		port_window.redraw = 1;
	}
	pthread_mutex_unlock(&port_window_lock);
	if (!done)
		port_window_note(on ? "full screen cannot be had here; the window stays as it is. Maximise it instead"
						: "full screen cannot be left here");
}

/* ---- opening ---- */

/* the map's lines: HALO2_PORT_WINDOW_MAP_FILE (a file), then
   HALO2_PORT_WINDOW_MAP (lines); the last keyboard line wins, and with
   none the default map stands (a file or lines without one are said, or a
   word mistyped at a line's start would leave the player without a hint) */
static void port_window_read_map(void)
{
	static char line[4096];
	const char *path = port_window_setting("HALO2_PORT_WINDOW_MAP_FILE");
	const char *lines = port_window_setting("HALO2_PORT_WINDOW_MAP");
	struct port_window_binding scratch[PORT_WINDOW_BINDINGS];
	char name[64], note[260];
	int found = 0, count;
	if (path)
	{
		FILE *file = fopen(path, "r");
		if (!file)
		{
			snprintf(note, sizeof(note), "map: the file %.100s cannot be read; the default map stands. "
				"See whether it is there under that name", path);
			port_window_note(strdup(note));
		}
		else
		{
			while (fgets(line, sizeof(line), file))
			{
				count = port_window_parse_line(line, scratch, name, sizeof(name), 1);
				if (count >= 0)
				{
					memcpy(port_window.bindings, scratch, sizeof(scratch));
					port_window.binding_count = count;
					memcpy(port_window.map_name, name, sizeof(name));
					found = 1;
				}
			}
			fclose(file);
			if (!found)
			{
				snprintf(note, sizeof(note), "map: the file %.100s has no keyboard line for this host: "
					"one begins with keyboard,", path);
				port_window_note(strdup(note));
			}
		}
	}
	if (lines)
	{
		const char *at = lines;
		int here = 0;
		while (*at)
		{
			size_t length = port_window_until(at, "\n");
			if (length >= sizeof(line))
				length = sizeof(line) - 1;
			memcpy(line, at, length);
			line[length] = 0;
			count = port_window_parse_line(line, scratch, name, sizeof(name), 1);
			if (count >= 0)
			{
				memcpy(port_window.bindings, scratch, sizeof(scratch));
				port_window.binding_count = count;
				memcpy(port_window.map_name, name, sizeof(name));
				found = here = 1;
			}
			at += length;
			if (*at == '\n')
				at++;
		}
		if (!here)
			port_window_note("map: HALO2_PORT_WINDOW_MAP has no keyboard line for this host: one begins with keyboard,");
	}
	if (!found)
	{
		port_window.binding_count = port_window_parse_line(port_window_default_map, port_window.bindings,
			port_window.map_name, sizeof(port_window.map_name), 1);
	}
}

/* the settings, read once */
static void port_window_ask(void)
{
	const char *value;
	if (port_window.asked)
		return;
	port_window.asked = 1;
	port_window.port = port_window.script_port = -1;
	value = port_window_setting("HALO2_PORT_WINDOW");
#ifdef __ANDROID__
	port_window.wanted = !value || strcmp(value, "0") != 0;
#else
	port_window.wanted = value && strcmp(value, "1") == 0;
#endif
	port_window.scale = 1;
	value = port_window_setting("HALO2_PORT_WINDOW_SCALE");
	if (value && strcmp(value, "auto") == 0)
		port_window.scale_auto = 1;
	else if (value)
	{
		char *end;
		long scale = strtol(value, &end, 10);
		if (*end || scale < 1 || scale > 16)
			port_window_note("HALO2_PORT_WINDOW_SCALE is not auto or a whole number from 1 to 16; the scale is 1");
		else
			port_window.scale = (unsigned)scale;
	}
	port_window.sensitivity = 1.0;
	value = port_window_setting("HALO2_PORT_WINDOW_MOUSE");
	if (value)
	{
		char *end;
		double sensitivity = strtod(value, &end);
		if (*end || !(sensitivity >= 0.0 && sensitivity <= 100.0))
			port_window_note("HALO2_PORT_WINDOW_MOUSE is not a number from 0 to 100; the mouse's sensitivity is 1");
		else
			port_window.sensitivity = sensitivity;
	}
	value = port_window_setting("HALO2_PORT_WINDOW_MOUSE_AIM");
	port_window.mouse_aims = value && strcmp(value, "1") == 0;
	if (value && !port_window.mouse_aims && strcmp(value, "0") != 0)
		port_window_note("HALO2_PORT_WINDOW_MOUSE_AIM is not 0 or 1; the mouse is the right stick");
	/* the walk key: how far the left stick's keys then push it */
	port_window.walk = 0.5;
	value = port_window_setting("HALO2_PORT_WINDOW_WALK");
	if (value)
	{
		double part = 0;
		size_t used = port_window_decimal(value, &part);
		if (!used || value[used] || !(part > 0.0 && part <= 1.0))
			port_window_note("HALO2_PORT_WINDOW_WALK is not a number above 0 and up to 1; the walk key pushes the "
				"left stick half way");
		else
			port_window.walk = part;
	}
	value = port_window_setting("HALO2_PORT_WINDOW_CAPTURE");
#ifdef __ANDROID__
	port_window.capture_on = 0;
#else
	port_window.capture_on = !(value && strcmp(value, "0") == 0);
#endif
	/* the picture: full screen at the start, the key for it, the fit, the
	   shape */
	value = port_window_setting("HALO2_PORT_WINDOW_FULLSCREEN");
	port_window.fullscreen_at_start = value && strcmp(value, "1") == 0;
	port_window.fullscreen_key = 68; /* F11 */
	value = port_window_setting("HALO2_PORT_WINDOW_FULLSCREEN_KEY");
	if (value)
	{
		struct port_window_binding key;
		if (port_window_named(value, strlen(value), "none"))
			port_window.fullscreen_key = PORT_WINDOW_KEYS; /* no key (Alt+Enter still switches) */
		else if (port_window_source(value, strlen(value), &key) && key.kind == PORT_WINDOW_KEY)
			port_window.fullscreen_key = key.code;
		else
			port_window_note("HALO2_PORT_WINDOW_FULLSCREEN_KEY names no key (a key's name as in a map, or none); "
				"the key is F11");
	}
	value = port_window_setting("HALO2_PORT_WINDOW_FIT");
	port_window.fit_whole = value && strcmp(value, "whole") == 0;
	if (value && !port_window.fit_whole && strcmp(value, "any") != 0)
		port_window_note("HALO2_PORT_WINDOW_FIT is not any or whole; the picture is as large as the window holds");
	value = port_window_setting("HALO2_PORT_WINDOW_FILTER");
#ifdef __ANDROID__
	/* A phone's display is hardly ever a whole multiple of the frame. */
	if (!value)
		value = "sharp";
#endif
	port_window.filter = PORT_WINDOW_NEAREST;
	if (value && strcmp(value, "linear") == 0)
		port_window.filter = PORT_WINDOW_LINEAR;
	else if (value && strcmp(value, "sharp") == 0)
		port_window.filter = PORT_WINDOW_SHARP;
	else if (value && strcmp(value, "nearest") != 0)
		port_window_note("HALO2_PORT_WINDOW_FILTER is not nearest, linear or sharp; the nearest pixel");
	value = port_window_setting("HALO2_PORT_WINDOW_VSYNC");
	port_window.refresh_wanted = value && strcmp(value, "1") == 0;
	if (value && !port_window.refresh_wanted && strcmp(value, "0") != 0)
		port_window_note("HALO2_PORT_WINDOW_VSYNC is not 0 or 1; no wait for the display's refresh");
	value = port_window_setting("HALO2_PORT_WINDOW_TITLE_RATE");
	port_window.title_wanted = value && strcmp(value, "1") == 0;
	if (value && !port_window.title_wanted && strcmp(value, "0") != 0)
		port_window_note("HALO2_PORT_WINDOW_TITLE_RATE is not 0 or 1; the title shows no frame rate");
	value = port_window_setting("HALO2_PORT_WINDOW_ASPECT");
	if (value)
	{
		char *end;
		unsigned long across = strtoul(value, &end, 10), down = 0;
		if (*end == ':')
			down = strtoul(end + 1, &end, 10);
		if (*end || across < 1 || down < 1 || across > 100 || down > 100)
			port_window_note("HALO2_PORT_WINDOW_ASPECT is not two whole numbers from 1 to 100 as W:H; the frame's "
				"own shape stands");
		else
		{
			port_window.aspect_width = (unsigned)across;
			port_window.aspect_height = (unsigned)down;
		}
	}
	/* a line of counts every N frames shown, for a run's log */
	value = port_window_setting("HALO2_PORT_WINDOW_COUNTS");
	port_window.counts_every = value ? strtoul(value, NULL, 10) : 0;
}

int PORT_WINDOW_CALL port_window_wanted(void)
{
	int wanted;
	pthread_mutex_lock(&port_window_lock);
	port_window_ask();
	wanted = port_window.wanted && (port_window.state == PORT_WINDOW_OFF || port_window.state == PORT_WINDOW_OPEN);
	pthread_mutex_unlock(&port_window_lock);
	return wanted;
}

/* the largest scale up to the one asked for that keeps the window's
   natural size for this frame within 8192 pixels each way */
static void port_window_limit_scale(unsigned width, unsigned height)
{
	unsigned window_width, window_height;
	for (;;)
	{
		port_window_natural(width, height, &window_width, &window_height);
		if (port_window.scale <= 1 || (window_width <= 8192 && window_height <= 8192))
			return;
		port_window.scale--;
	}
}

/* the window's first size (a backend's open asks, with the display's
   free room): the first frame's size times the scale; with auto, the
   largest scale up to 16 whose window fits the free room (1 when the room
   is not known) */
void port_window_first_size(unsigned free_width, unsigned free_height, unsigned *width, unsigned *height)
{
	unsigned frame_width = port_window.opening_width, frame_height = port_window.opening_height;
	port_window.free_width = free_width;
	port_window.free_height = free_height;
	if (port_window.scale_auto)
	{
		port_window.scale = free_width && free_height ? 16 : 1;
		port_window_limit_scale(frame_width, frame_height);
		for (;;)
		{
			port_window_natural(frame_width, frame_height, width, height);
			if (port_window.scale <= 1 || (*width <= free_width && *height <= free_height))
				break;
			port_window.scale--;
		}
	}
	port_window_limit_scale(frame_width, frame_height);
	port_window_natural(frame_width, frame_height, width, height);
}

/* the port the runtime's scripted gamepad takes (HALO2_PORT_GAMEPAD_SCRIPT,
   port/runtime/gamepad_script.c): its first port, plugged in at the game's
   input start, which in a whole-game run comes after the first frame;
   -1 when no script is set or its file cannot be read (the script then
   plugs nothing in). The runtime's own call gives it (host_input.h), so
   the rule is the script's alone */
static int port_window_script_port(void)
{
	return port_gamepad_script_port();
}

/* the window's state at its opening, for a script that runs the game and
   cannot read its standard error while it runs (HALO2_PORT_WINDOW_STATE_FILE,
   which demo.py sets: README.md, "Whether the window opened"): one line,
   "open: " and the opening line's words, or "none: " and why there is no
   window. Written once, at the first frame, whether the window opened or
   not; with the window off (no HALO2_PORT_WINDOW=1) never */
static void port_window_state_write(const char *kind, const char *text)
{
	const char *name = port_window_setting("HALO2_PORT_WINDOW_STATE_FILE");
	FILE *file;
	int written;
	if (!name)
		return;
	file = fopen(name, "w");
	written = file != NULL && fprintf(file, "%s: %s\n", kind, text) > 0;
	if (file && fclose(file) != 0)
		written = 0;
	if (!written)
		port_window_note("the file HALO2_PORT_WINDOW_STATE_FILE names could not be written; the window's state is "
			"on the standard error alone");
}

static int port_window_open(unsigned width, unsigned height)
{
	char why[200], text[480], room[120], refresh[64];
	int seen = 1;
	unsigned window_width, window_height;
	const char *library = port_window_setting("HALO2_PORT_WINDOW_LIBRARY");
	int system = library && strcmp(library, "system") == 0, opened = 0;
	port_window.opening_width = width;
	port_window.opening_height = height;
	why[0] = 0;
#ifdef _WIN32
	if (library && !system)
		port_window_note("HALO2_PORT_WINDOW_LIBRARY is for Linux; here Windows's own calls open the window");
	port_window.backend = &port_window_system_backend;
	opened = port_window.backend->open(why, sizeof(why));
#else
	if (!system)
	{
		port_window.backend = &port_window_library_backend;
		opened = port_window.backend->open(why, sizeof(why));
	}
#endif
	if (!opened)
	{
		if (!port_window.backend)
			snprintf(why, sizeof(why), "HALO2_PORT_WINDOW_LIBRARY=system is for Windows alone");
		snprintf(text, sizeof(text), "no window (%s); the run goes on without one", why[0] ? why : "no reason given");
		port_window_note(strdup(text));
		port_window_state_write("none", why[0] ? why : "no reason given");
		/* the player is told, and where nobody could see the game it ends
		   here (host_player.h) */
		if (port_host_player_no_window)
			port_host_player_no_window(why[0] ? why : "no reason given");
		return 0;
	}
#ifndef _WIN32
	if (port_host_player_no_window && port_window_library_unseen())
	{
		/* a window nobody can see is none to a player; a test's run goes on */
		snprintf(why, sizeof(why), "no display: the window library can only draw unseen here (its driver \"%s\")",
			port_window_library_unseen());
		/* the script that reads the state is told so too: it ends the run */
		port_window_state_write("none", why);
		seen = 0;
		port_host_player_no_window(why);
	}
#endif
	/* from here on with the lock: another thread may read the status, or
	   the window's port as soon as that is taken */
	pthread_mutex_lock(&port_window_lock);
	port_window.frame_width = width;
	port_window.frame_height = height;
	port_window_natural(width, height, &window_width, &window_height);
	port_window_fit(width, height, window_width, window_height, &port_window.picture);
	port_window.thread = port_window_this_thread();
	port_window.backend->describe(port_window.describe, sizeof(port_window.describe));
#ifndef __ANDROID__
	port_window_read_map();
	port_window_key_script_read();
	/* the keyboard and mouse as a gamepad in the lowest free port; with a
	   gamepad script, never in the script's: that port is plugged in here
	   for the script, whose own plug-in at the game's input start then
	   finds it plugged and keeps it, so the state the window gives after
	   every frame never covers the script's presses (README.md, "A
	   gamepad script beside the window"). The runtime's call before
	   each read of the window's port (one call per port, so the gamepad
	   backends keep their own call and their stop at exit) */
	port_window.script_port = port_window_script_port();
	if (port_window.script_port >= 0)
		port_gamepad_connect(port_window.script_port);
	/* HALO2_PORT_WINDOW_PLAYER=first: the first gamepad's player has the
	   keyboard too (unless a script plays the gamepads); otherwise the
	   keyboard is a player of its own, in a port of its own */
	{
		const char *player = port_window_setting("HALO2_PORT_WINDOW_PLAYER");
		port_window.beside = port_window.script_port < 0 && player && strcmp(player, "first") == 0;
	}
	if (port_window.beside)
	{
		static const unsigned char nothing[8];
		port_window.port = 0;
		port_gamepad_beside(0, 0, nothing, 0, 0, 0, 0);
	}
	else
		port_window.port = port_gamepad_claim();
	port_window.hook = port_window.port >= 0;
	if (port_window.hook)
		port_gamepad_port_calls(port_window.port, port_window_before_read);
#endif
	port_window.sampled = port_window_now();
	pthread_mutex_unlock(&port_window_lock);
	room[0] = 0;
	if (port_window.scale_auto && port_window.free_width && port_window.free_height)
		snprintf(room, sizeof(room), ", the largest that fits the display's free %u x %u",
			port_window.free_width, port_window.free_height);
	else if (port_window.scale_auto)
		snprintf(room, sizeof(room), ", as the display's free room is not known");
	/* the wait for the display's refresh, when the backend's drawing has
	   it (asked for and not had: the backend said why) */
	refresh[0] = 0;
	if (port_window.refresh_wait && port_window.refresh_hertz)
		snprintf(refresh, sizeof(refresh), ", waiting for the display's refresh (%d Hz)", port_window.refresh_hertz);
	else if (port_window.refresh_wait)
		snprintf(refresh, sizeof(refresh), ", waiting for the display's refresh");
#ifdef __ANDROID__
	snprintf(text, sizeof(text), "%u x %u, %s", width, height, port_window.describe);
#else
	snprintf(text, sizeof(text), "%u x %u (scale %u%s%s), %s%s%s%s%s; keyboard and mouse map \"%s\" (%d bindings) %s",
		window_width, window_height, port_window.scale, room,
		port_window.fullscreen_at_start ? ", full screen next" : "", port_window.describe,
		port_window.filter != PORT_WINDOW_NEAREST ? ", filter " : "",
		port_window.filter != PORT_WINDOW_NEAREST ? port_window_filter_name() : "", refresh,
		port_window.title_wanted ? ", the game's frame rate in its title" : "", port_window.map_name,
		port_window.binding_count, port_window.port >= 0 ? "as a gamepad" : "unplugged: the four gamepad ports are taken");
	if (port_window.port >= 0)
		snprintf(text + strlen(text), sizeof(text) - strlen(text), " in port %d", port_window.port);
	if (port_window.script_port >= 0)
		snprintf(text + strlen(text), sizeof(text) - strlen(text), " (port %d left to the gamepad script)",
			port_window.script_port);
#endif
	port_window_note(strdup(text));
	if (seen)
		port_window_state_write("open", text);
	return 1;
}

/* ---- the frame ---- */

/* what a line of counts tells of the frame just shown: the pixels whose
   three colour bytes are not all zero, and a checksum of every pixel's
   colour bytes in the order of the rows (blue, green, red; the fourth
   byte left out, as the window leaves it out): the 32-bit FNV-1a sum,
   which starts at 2166136261 and for each byte is xor-ed with it and then
   multiplied by 16777619. Two frames with the same sum are the same
   picture for every purpose here */
struct port_window_summary
{
	unsigned width, height;
	unsigned long lit, checksum;
};

static void port_window_frame_summary(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_summary *summary)
{
	unsigned long sum = 2166136261ul, lit = 0;
	unsigned x, y;
	for (y = 0; y < height; y++)
	{
		const unsigned char *pixel = pixels + (size_t)y * pitch;
		for (x = 0; x < width; x++, pixel += 4)
		{
			lit += (pixel[0] | pixel[1] | pixel[2]) != 0;
			sum = ((sum ^ pixel[0]) * 16777619ul) & 0xfffffffful;
			sum = ((sum ^ pixel[1]) * 16777619ul) & 0xfffffffful;
			sum = ((sum ^ pixel[2]) * 16777619ul) & 0xfffffffful;
		}
	}
	summary->width = width;
	summary->height = height;
	summary->lit = lit;
	summary->checksum = sum;
}

/* the line of counts (HALO2_PORT_WINDOW_COUNTS=N, every N frames shown;
   lock held): the totals, with the frames shown a second since the last
   line (before the first one, since the window opened: the rate the game
   presents at, the wait between frames included), then the window's own
   time since the last line,
   as milliseconds a frame for the showing and the events and microseconds
   a read for the call before reads, and the longest frame of the run;
   then the last picture's place in the window's inside, full screen or
   not, the switches, the frames shown again, the times full screen was
   put over its display again and the frames not drawn (the window hidden
   or minimised); then the frame itself (its summary, and
   the seconds since the window opened) */
/* the events' parts since the last line of counts (lock held): at the
   frames in milliseconds a frame, at the reads in microseconds a read,
   and the messages taken there by kind (README.md "Where the events' time
   goes") */
static void port_window_event_counts(unsigned long frames, unsigned long reads)
{
	double part[PORT_WINDOW_SOURCES][PORT_WINDOW_EVENT_PARTS];
	unsigned long kinds[PORT_WINDOW_SOURCES][PORT_WINDOW_MESSAGE_KINDS];
	int source, i;
	for (source = 0; source < PORT_WINDOW_SOURCES; source++)
	{
		unsigned long per = source == PORT_WINDOW_AT_READ ? reads : frames;
		double unit = source == PORT_WINDOW_AT_READ ? 1e6 : 1e3;
		for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
			part[source][i] = per ? (port_window.event_part[source][i] - port_window.counted_event_part[source][i]) *
				unit / per : 0.0;
		for (i = 0; i < PORT_WINDOW_MESSAGE_KINDS; i++)
			kinds[source][i] = port_window.messages[source][i] - port_window.counted_messages[source][i];
	}
	fprintf(stderr, "port window: the events by part since the last line: at the frames (%lu takings, %lu left to the "
		"next read) the queue asked "
		"%.3f, found empty %.3f, messages handled %.3f, the window kept %.3f, the gamepad state %.3f, the title "
		"%.3f ms a frame (messages %lu input, %lu window, %lu other); at the reads (%lu takings) the queue asked %.1f, "
		"found empty %.1f, messages handled %.1f, the window kept %.1f, the gamepad state %.1f us a read (messages "
		"%lu input, %lu window, %lu other)\n",
		port_window.takings[PORT_WINDOW_AT_FRAME] - port_window.counted_takings[PORT_WINDOW_AT_FRAME],
		port_window.left_to_read - port_window.counted_left, part[0][PORT_WINDOW_EVENT_ASK], part[0][PORT_WINDOW_EVENT_EMPTY], part[0][PORT_WINDOW_EVENT_HANDLE],
		part[0][PORT_WINDOW_EVENT_KEEP], part[0][PORT_WINDOW_EVENT_STATE], part[0][PORT_WINDOW_EVENT_TITLE],
		kinds[0][PORT_WINDOW_MESSAGE_INPUT], kinds[0][PORT_WINDOW_MESSAGE_WINDOW], kinds[0][PORT_WINDOW_MESSAGE_OTHER],
		port_window.takings[PORT_WINDOW_AT_READ] - port_window.counted_takings[PORT_WINDOW_AT_READ],
		part[1][PORT_WINDOW_EVENT_ASK], part[1][PORT_WINDOW_EVENT_EMPTY], part[1][PORT_WINDOW_EVENT_HANDLE],
		part[1][PORT_WINDOW_EVENT_KEEP], part[1][PORT_WINDOW_EVENT_STATE],
		kinds[1][PORT_WINDOW_MESSAGE_INPUT], kinds[1][PORT_WINDOW_MESSAGE_WINDOW], kinds[1][PORT_WINDOW_MESSAGE_OTHER]);
	memcpy(port_window.counted_event_part, port_window.event_part, sizeof(port_window.counted_event_part));
	memcpy(port_window.counted_messages, port_window.messages, sizeof(port_window.counted_messages));
	memcpy(port_window.counted_takings, port_window.takings, sizeof(port_window.counted_takings));
	port_window.counted_left = port_window.left_to_read;
}

static void port_window_counts(const struct port_window_summary *summary)
{
	unsigned long frames = port_window.frames - port_window.counted_frames;
	unsigned long reads = port_window.reads - port_window.counted_reads;
	double now = port_window_now();
	double since = now - port_window.counted_at;
	char waiting[120];
	/* with the wait for the display's refresh asked for: the part of the
	   showing spent in hand-overs that wait for it (the wait, and the
	   drawing a renderer leaves to its hand-over) */
	waiting[0] = 0;
	if (port_window.refresh_wanted)
		snprintf(waiting, sizeof(waiting), "; of the showing, the hand-over that waits for the display's refresh "
			"%.3f ms a frame",
			frames ? (port_window.wait_time - port_window.counted_wait) * 1e3 / frames : 0.0);
	fprintf(stderr, "port window: %lu frames shown (%.2f a second over the last %lu), %lu events, %lu reads of "
		"port %d; the window's own time: "
		"showing %.3f ms a frame (the frame's copy %.3f, drawing %.3f, hand-over %.3f), events %.3f ms a frame, "
		"before reads %.1f us a read (%lu reads), longest frame %.3f ms; %.3f s in all%s\n",
		port_window.frames, since > 0 ? frames / since : 0.0, frames, port_window.events, port_window.reads,
		port_window.port,
		frames ? (port_window.show_time - port_window.counted_show) * 1e3 / frames : 0.0,
		frames ? (port_window.part_time[PORT_WINDOW_PART_COPY] - port_window.counted_part[PORT_WINDOW_PART_COPY]) *
			1e3 / frames : 0.0,
		frames ? (port_window.part_time[PORT_WINDOW_PART_DRAW] - port_window.counted_part[PORT_WINDOW_PART_DRAW]) *
			1e3 / frames : 0.0,
		frames ? (port_window.part_time[PORT_WINDOW_PART_HANDOVER] -
			port_window.counted_part[PORT_WINDOW_PART_HANDOVER]) * 1e3 / frames : 0.0,
		frames ? (port_window.events_time - port_window.counted_events) * 1e3 / frames : 0.0,
		reads ? (port_window.read_time - port_window.counted_read) * 1e6 / reads : 0.0, reads,
		port_window.worst_frame * 1e3,
		port_window.open_time + port_window.show_time + port_window.events_time + port_window.read_time, waiting);
	port_window_event_counts(frames, reads);
	/* how long the window went unanswered (the stretches
	   between two takings of its events), since the last line and in the
	   run, and the answers within frames so far */
	fprintf(stderr, "port window: unanswered: the longest stretch between two takings of the events %.3f s since the "
		"last line (%.3f s in the run); stretches of half a second or more %lu since the last line (%lu in the run); "
		"%lu answers within frames so far (%.3f s in them)\n", port_window.unanswered_since,
		port_window.unanswered_longest, port_window.unanswered_halves - port_window.counted_halves,
		port_window.unanswered_halves, port_window.answers, port_window.answer_time);
	port_window.unanswered_since = 0;
	port_window.counted_halves = port_window.unanswered_halves;
	/* what the window's own thread did, and
	   the system's own loops, once there is anything to tell */
	if (port_window.own_thread || port_window.loops)
	{
		unsigned long taken = port_window.thread_messages[0] + port_window.thread_messages[1] +
			port_window.thread_messages[2];
		fprintf(stderr, "port window: %s: %lu messages since the last line, %.3f ms in them; held by its title bar, a "
			"border or its menu %lu times so far, %.3f s, %lu frames shown meanwhile%s\n",
			port_window.own_thread ? "the window's own thread" : "no thread of the window's own",
			taken - port_window.counted_thread_messages,
			(port_window.thread_time - port_window.counted_thread_time) * 1e3, port_window.loops,
			port_window.loop_time + (port_window.looping ? now - port_window.loop_began : 0.0),
			port_window.loop_frames, port_window.looping ? " (held now)" : "");
		port_window.counted_thread_messages = taken;
		port_window.counted_thread_time = port_window.thread_time;
	}
	fprintf(stderr, "port window: the picture %u x %u at %u, %u in the window's %u x %u%s; full-screen switches %lu, "
		"frames shown again %lu, full screen fitted to its display again %lu, frames not drawn %lu\n",
		port_window.picture.width, port_window.picture.height, port_window.picture.x, port_window.picture.y,
		port_window.picture.area_width, port_window.picture.area_height, port_window.fullscreen ? " (full screen)" : "",
		port_window.switches, port_window.redraws, port_window.refits, port_window.undrawn);
	fprintf(stderr, "port window: frame %lu, %.2f s after the window opened: %u x %u, %lu of %lu pixels not black, "
		"checksum %08lx\n", port_window.frames, now - port_window.opened_at, summary->width, summary->height,
		summary->lit, (unsigned long)summary->width * summary->height, summary->checksum);
	port_window.counted_at = now;
	port_window.counted_frames = port_window.frames;
	port_window.counted_reads = port_window.reads;
	port_window.counted_show = port_window.show_time;
	port_window.counted_events = port_window.events_time;
	port_window.counted_read = port_window.read_time;
	port_window.counted_wait = port_window.wait_time;
	memcpy(port_window.counted_part, port_window.part_time, sizeof(port_window.counted_part));
}

/* the game's frame rate in the window's title (HALO2_PORT_WINDOW_TITLE_RATE=1,
   README.md "The frame rate in the title"): once at least a second has
   gone by the window's clock since the title was last given a rate (or
   since the window opened), the frames handed to the window since then
   (this one too), drawn or not (a hidden window still counts the game's
   frames), over that time. On the presenting thread, after the frame's
   events; a backend that cannot set the title ends it (its note says
   why).

   README.md "Where the events' time goes": a rate whose text
   the title already reads is given without asking the system: the title
   is right as it is, and a title call is the slowest part of the events
   under Wine's own desktop (Wine draws the window's caption again, tens
   of milliseconds on a busy machine). source: where it is set
   (PORT_WINDOW_AT_..., window.h), for the events' parts */
static void port_window_title_rate(int source)
{
	const int presenting = source == PORT_WINDOW_AT_FRAME;
	unsigned long handed = port_window.frames + port_window.undrawn + (presenting ? 1u : 0u);
	double now = port_window_now(), since = now - port_window.title_at;
	char text[sizeof(port_window.title)];
	int given, same;
	if (since < 1.0 || port_window_closing() || port_window.title_loads)
		return;
	snprintf(text, sizeof(text), "%s, %.1f frames a second", PORT_WINDOW_TITLE,
		(handed - port_window.title_frames_at) / since);
	pthread_mutex_lock(&port_window_lock);
	same = strcmp(text, port_window.title) == 0;
	pthread_mutex_unlock(&port_window_lock);
	given = same || port_window.backend->title(text);
	pthread_mutex_lock(&port_window_lock);
	if (given)
	{
		memcpy(port_window.title, text, sizeof(text));
		port_window.title_updates++;
		port_window.title_same += same;
		port_window.title_frames = handed - port_window.title_frames_at;
		port_window.title_seconds = since;
	}
	else
		port_window.title_wanted = 0;
	port_window.event_part[source][PORT_WINDOW_EVENT_TITLE] += port_window_now() - now;
	pthread_mutex_unlock(&port_window_lock);
	port_window.title_at = now;
	port_window.title_frames_at = handed;
}

/* README.md "While the game loads": the title says that the game loads where
   the picture says nothing: once no frame has come for PORT_WINDOW_LOADS, or
   what came in that time was black and slow (a black picture at the game's
   own pace is the game's), until two frames that are not black come within
   half a second. The loads the game has a picture of its own for are left
   to that picture. The menus' map and a level run their time from their
   first frames on, which a slow PC still makes ready then: only a time of
   PORT_WINDOW_YOUNG updates or more is a game that is played, and does not
   load however slowly the PC draws it. On the presenting thread, after a
   frame's events or an answer's (source as port_window_title_rate's, which
   gives its rate again afterwards) */
#define PORT_WINDOW_LOADS 2.0
#define PORT_WINDOW_SLOW 10.0 /* black frames a second */
#define PORT_WINDOW_YOUNG 150

static void port_window_title_loading(int source)
{
	const double now = port_window_now(), since = now - port_window.presented_at;
	const char *words;
	unsigned updates;
	int loads = port_window.title_loads;
	if (port_window_level_ticks(&updates) && updates >= PORT_WINDOW_YOUNG)
		loads = 0;
	else if (source != PORT_WINDOW_AT_FRAME)
		loads |= since >= PORT_WINDOW_LOADS;
	else if (port_window.dark_frames)
	{
		const double dark = now - port_window.dark_at;
		loads |= dark >= PORT_WINDOW_LOADS && port_window.dark_frames < dark * PORT_WINDOW_SLOW;
	}
	else if (since <= 0.5)
		loads = 0;
	if (source == PORT_WINDOW_AT_FRAME)
		port_window.presented_at = now;
	if (loads == port_window.title_loads || port_window.title_fails || port_window_closing())
		return;
	words = loads ? PORT_WINDOW_TITLE ": loading, please wait" : PORT_WINDOW_TITLE;
	if (!port_window.backend->title(words))
	{
		port_window.title_fails = 1;
		return;
	}
	pthread_mutex_lock(&port_window_lock);
	port_window.title_loads = loads;
	snprintf(port_window.title, sizeof(port_window.title), "%s", words);
	pthread_mutex_unlock(&port_window_lock);
	port_window.title_at = now;
	port_window.title_frames_at = port_window.frames + port_window.undrawn;
}

/* the title says that the level is saved, or the other players' game left,
   before the program ends: at once, also while the game stands in a call of
   the driver, where the picture says nothing. On the presenting thread */
static void port_window_title_closing(void)
{
	static int given;
	const char *words = port_window_closing_words();
	char text[sizeof(port_window.title)];
	if (!words || given)
		return;
	given = 1;
	snprintf(text, sizeof(text), "%s: %s", PORT_WINDOW_TITLE, words);
	port_window.backend->title(text);
}

/* whether a frame has anything in it: every pixel of every eighth row, which
   no picture of the game's slips through (its smallest letters are higher) */
static int port_window_frame_lit(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch)
{
	unsigned x, y;
	for (y = 0; y < height; y += 8)
		for (x = 0; x < width; x++)
			if (pixels[y * pitch + x * 4] | pixels[y * pitch + x * 4 + 1] | pixels[y * pitch + x * 4 + 2])
				return 1;
	return 0;
}

int PORT_WINDOW_CALL port_window_present(const void *pixels, unsigned width, unsigned height, unsigned pitch,
	unsigned format)
{
	int shown, state, redraw, counts, closed;
	double before_show, after_show, after_events, redraw_time = 0;
	struct port_window_picture picture;
	struct port_window_summary summary;
	if (!port_window_wanted())
		return 0;
	if (format != PORT_WINDOW_FORMAT_LINEAR_A && format != PORT_WINDOW_FORMAT_LINEAR_B)
	{
		port_window_note("a frame of a format the window does not show (only the device's linear 32-bit colour "
			"formats) was left out");
		return 0;
	}
	if (!pixels || !width || !height || width > 8192 || height > 8192 || pitch < width * 4)
		return 0;
	pthread_mutex_lock(&port_window_lock);
	state = port_window.state;
	pthread_mutex_unlock(&port_window_lock);
	if (state == PORT_WINDOW_OFF)
	{
		double began = port_window_now();
		int opened = port_window_open(width, height);
		pthread_mutex_lock(&port_window_lock);
		if (port_window.state == PORT_WINDOW_CLOSED)
			opened = 0; /* closed while it opened */
		else
			port_window.state = opened ? PORT_WINDOW_OPEN : PORT_WINDOW_FAILED;
		__atomic_store_n(&port_window_answerable, opened ? 1 : 0, __ATOMIC_RELEASE);
		pthread_mutex_unlock(&port_window_lock);
		if (!opened)
			return 0;
		if (port_window.backend->query_focus())
			port_window_on_focus(1);
		if (port_window.fullscreen_at_start)
			port_window_switch(1);
		pthread_mutex_lock(&port_window_lock);
		port_window.open_time = port_window_now() - began;
		port_window.counted_at = port_window.opened_at = began + port_window.open_time;
		port_window.title_at = port_window.presented_at = port_window.opened_at;
		snprintf(port_window.title, sizeof(port_window.title), "%s", PORT_WINDOW_TITLE);
		pthread_mutex_unlock(&port_window_lock);
	}
	else if (state != PORT_WINDOW_OPEN)
		return 0;
	if (width != port_window.frame_width || height != port_window.frame_height)
	{
		/* the window follows the frames' size while it still has the size
		   the last frames gave it: not after the player gave it another,
		   nor in full screen (the picture is fitted there instead) */
		unsigned old_width, old_height, new_width, new_height, now_width = 0, now_height = 0;
		port_window_natural(port_window.frame_width, port_window.frame_height, &old_width, &old_height);
		port_window.backend->size(&now_width, &now_height);
		if (!port_window.fullscreen && now_width == old_width && now_height == old_height)
		{
			port_window_limit_scale(width, height);
			port_window_natural(width, height, &new_width, &new_height);
			if (new_width != old_width || new_height != old_height)
				port_window.backend->resize(new_width, new_height);
		}
		/* a window with no inside now (minimised on Windows) cannot say
		   whether the size it had was the frames': asked again at the next
		   frame, until it is shown */
		if (port_window.fullscreen || (now_width && now_height))
		{
			pthread_mutex_lock(&port_window_lock);
			port_window.frame_width = width;
			port_window.frame_height = height;
			pthread_mutex_unlock(&port_window_lock);
		}
	}
	before_show = port_window_now();
	shown = port_window.backend->show((const unsigned char *)pixels, width, height, pitch, &picture);
	after_show = port_window_now();
	port_window_events(PORT_WINDOW_AT_FRAME);
	/* the player closed the window in these events: it is hidden, and
	   nothing more is drawn in it or set on it */
	pthread_mutex_lock(&port_window_lock);
	closed = port_window.state == PORT_WINDOW_CLOSED;
	pthread_mutex_unlock(&port_window_lock);
	if (port_window_frame_lit((const unsigned char *)pixels, width, height, pitch))
		port_window.dark_frames = 0;
	else if (!port_window.dark_frames++)
		port_window.dark_at = after_show;
	if (!closed)
		port_window_title_loading(PORT_WINDOW_AT_FRAME);
	if (port_window.title_wanted && !closed)
		port_window_title_rate(PORT_WINDOW_AT_FRAME);
	after_events = port_window_now();
	/* the window's size changed in these events (the player, or the
	   full-screen key), or a part of it was uncovered: the same frame
	   again, so the window does not wait for the next one */
	pthread_mutex_lock(&port_window_lock);
	redraw = port_window.redraw && !closed;
	port_window.redraw = 0;
	pthread_mutex_unlock(&port_window_lock);
	if (redraw && shown)
	{
		shown = port_window.backend->show((const unsigned char *)pixels, width, height, pitch, &picture);
		redraw_time = port_window_now() - after_events;
		after_events += redraw_time;
	}
	/* a line of counts is due with this frame (the frames are counted on
	   this thread alone): its summary, made outside the lock and outside
	   the window's own time */
	counts = shown && port_window.counts_every && (port_window.frames + 1) % port_window.counts_every == 0;
	if (counts)
		port_window_frame_summary((const unsigned char *)pixels, width, height, pitch, &summary);
	pthread_mutex_lock(&port_window_lock);
	if (shown)
	{
		port_window.frames++;
		port_window.picture = picture;
		if (redraw)
			port_window.redraws++;
		if (port_window.looping)
			port_window.loop_frames++;
	}
	else
		port_window.undrawn++;
	port_window.show_time += after_show - before_show + redraw_time;
	port_window.events_time += after_events - after_show - redraw_time;
	if (after_events - before_show > port_window.worst_frame)
		port_window.worst_frame = after_events - before_show;
	if (counts)
		port_window_counts(&summary);
	pthread_mutex_unlock(&port_window_lock);
	if (!closed)
	{
		port_window_title_closing();
		port_window_room_step(after_events);
	}
	return shown;
}

/* the window answered within a long frame (window.h): the events taken
   as a frame's are, on the presenting thread, while the window is open,
   at most every PORT_WINDOW_ANSWER_EVERY; the title's rate too, with no
   frame at hand. Nothing is drawn. With no window open the flag alone is
   read: no clock, no lock */
int PORT_WINDOW_CALL port_window_answer(void)
{
	double began, ended;
	int answer, closed;
	if (!__atomic_load_n(&port_window_answerable, __ATOMIC_ACQUIRE))
		return 0;
	began = port_window_now();
	pthread_mutex_lock(&port_window_lock);
	answer = port_window.state == PORT_WINDOW_OPEN &&
		port_window_same_thread(port_window.thread, port_window_this_thread()) &&
		began - port_window.pumped_at >= PORT_WINDOW_ANSWER_EVERY;
	pthread_mutex_unlock(&port_window_lock);
	if (!answer)
		return 0;
	port_window_events(PORT_WINDOW_AT_ANSWER);
	pthread_mutex_lock(&port_window_lock);
	closed = port_window.state == PORT_WINDOW_CLOSED;
	pthread_mutex_unlock(&port_window_lock);
	if (!closed)
	{
		port_window_title_closing();
		port_window_title_loading(PORT_WINDOW_AT_ANSWER);
	}
	if (port_window.title_wanted && !closed)
		port_window_title_rate(PORT_WINDOW_AT_ANSWER);
	ended = port_window_now();
	pthread_mutex_lock(&port_window_lock);
	port_window.answers++;
	port_window.answer_time += ended - began;
	pthread_mutex_unlock(&port_window_lock);
	return 1;
}

/* a sum of seconds as a whole number of parts of a second (1e6, 1e9),
   modulo 2 to the 32nd where a long holds no more: a sum of microseconds
   passes that after 71 minutes of a part, and a conversion straight to the
   status's 32 bits gives a number that has nothing to do with it from then
   on (2 to the 31st, the same at every reading) */
static unsigned long port_window_whole(double seconds, double parts)
{
	return (unsigned long)(unsigned long long)(seconds * parts);
}

void PORT_WINDOW_CALL port_window_read_status(struct port_window_status *status)
{
	memset(status, 0, sizeof(*status));
	pthread_mutex_lock(&port_window_lock);
	port_window_ask();
	status->state = port_window.state;
	status->scale = port_window.scale;
	status->width = port_window.picture.area_width;
	status->height = port_window.picture.area_height;
	status->frame_width = port_window.frame_width;
	status->frame_height = port_window.frame_height;
	status->picture_x = port_window.picture.x;
	status->picture_y = port_window.picture.y;
	status->picture_width = port_window.picture.width;
	status->picture_height = port_window.picture.height;
	status->fullscreen = port_window.fullscreen;
	status->switches = port_window.switches;
	status->redraws = port_window.redraws;
	status->refits = port_window.refits;
	if (port_window.state == PORT_WINDOW_OPEN || port_window.state == PORT_WINDOW_CLOSED)
	{
		unsigned width, height;
		port_window_natural(port_window.frame_width, port_window.frame_height, &width, &height);
		status->player_sized = !port_window.fullscreen && (port_window.picture.area_width != width ||
			port_window.picture.area_height != height);
	}
	status->port = port_window.port;
	status->script_port = port_window.script_port;
	status->focused = port_window.focused;
	status->capture_wanted = port_window.capture_wanted;
	status->captured = port_window.captured;
	status->before_read = port_window.hook;
	status->frames = port_window.frames;
	status->events = port_window.events;
	status->reads = port_window.reads;
	status->open_microseconds = port_window_whole(port_window.open_time, 1e6);
	status->show_microseconds = port_window_whole(port_window.show_time, 1e6);
	status->events_microseconds = port_window_whole(port_window.events_time, 1e6);
	status->read_microseconds = port_window_whole(port_window.read_time, 1e6);
	status->worst_frame_microseconds = port_window_whole(port_window.worst_frame, 1e6);
	memcpy(status->backend, port_window.describe, sizeof(status->backend));
	status->backend[sizeof(status->backend) - 1] = 0;
	status->hidden_at_close = port_window.hidden_at_close;
	status->answers = port_window.answers;
	status->answer_microseconds = port_window_whole(port_window.answer_time, 1e6);
	status->undrawn = port_window.undrawn;
	status->refresh_wait = port_window.refresh_wait;
	status->refresh_hertz = port_window.refresh_hertz;
	status->wait_microseconds = port_window_whole(port_window.wait_time, 1e6);
	status->copy_microseconds = port_window_whole(port_window.part_time[PORT_WINDOW_PART_COPY], 1e6);
	status->draw_microseconds = port_window_whole(port_window.part_time[PORT_WINDOW_PART_DRAW], 1e6);
	status->handover_microseconds = port_window_whole(port_window.part_time[PORT_WINDOW_PART_HANDOVER], 1e6);
	{
		int source, part;
		for (source = 0; source < PORT_WINDOW_SOURCES; source++)
		{
			for (part = 0; part < PORT_WINDOW_EVENT_PARTS; part++)
			{
				status->event_part_microseconds[source][part] =
					port_window_whole(port_window.event_part[source][part], 1e6);
				status->event_part_nanoseconds[source][part] =
					port_window_whole(port_window.event_part[source][part], 1e9);
			}
			for (part = 0; part < PORT_WINDOW_MESSAGE_KINDS; part++)
				status->messages[source][part] = port_window.messages[source][part];
			status->takings[source] = port_window.takings[source];
		}
		status->left_to_read = port_window.left_to_read;
	}
	status->own_thread = port_window.own_thread;
	memcpy(status->thread_messages, port_window.thread_messages, sizeof(status->thread_messages));
	status->thread_microseconds = port_window_whole(port_window.thread_time, 1e6);
	status->looping = port_window.looping;
	status->loops = port_window.loops;
	status->loop_microseconds = port_window_whole(port_window.loop_time, 1e6);
	status->loop_frames = port_window.loop_frames;
	status->unanswered_longest_microseconds = port_window_whole(port_window.unanswered_longest, 1e6);
	status->unanswered_half_seconds = port_window.unanswered_halves;
	status->key_script_steps = port_window_key_script.state < 0 ? -1 :
		port_window_key_script.before + port_window_key_script.count;
	status->key_script_made = port_window_key_script.made;
	status->key_script_refused = port_window_key_script.refused;
	status->title_rate = port_window.title_wanted;
	status->title_updates = port_window.title_updates;
	status->title_same = port_window.title_same;
	status->title_frames = port_window.title_frames;
	status->title_microseconds = port_window_whole(port_window.title_seconds, 1e6);
	memcpy(status->title, port_window.title, sizeof(status->title));
	status->title[sizeof(status->title) - 1] = 0;
	pthread_mutex_unlock(&port_window_lock);
	if (status->state == PORT_WINDOW_OPEN || status->state == PORT_WINDOW_CLOSED)
		status->window_id = port_window.backend->window_id();
}
