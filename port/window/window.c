/* port/window/window.c: the port's window on every system: its life from the
   first frame to the close, the frames shown in it, and the player's keyboard
   and mouse on their way into the game. Three subjects have files of their own:
   which key drives what (window_map.c), the picture's place and its drawing
   (window_draw.c) and keys played by a script (window_script.c). README.md says
   what a player sees of all of it.

   The window. The graphics device hands each presented frame to
   port_window_present (window.h). With HALO2_PORT_WINDOW=1 the first one opens a
   window of the frame's size times HALO2_PORT_WINDOW_SCALE through the system's
   backend (window_backend.h): window_library.c on Linux, window_system.c on
   Windows. Without the setting nothing is loaded and the call returns at once.
   With no library or no display one line of the log says so, and the run goes on
   without a window. The file of HALO2_PORT_WINDOW_STATE_FILE tells a script that
   runs the game which of the two it was (port_window_state_write).

   The keyboard and the mouse are a gamepad in a port of the runtime's
   (port/runtime/host_input.h), since the game reads nothing else. Its state goes
   to the runtime just before each of the game's reads of that port, and after a
   frame's events where the game does not read (port_window_give_state):

   - a key held is a button at its end, a bit, or a stick pushed to one side;
   - the mouse's speed is the right stick, from just past the game's own dead
     zone on (9000 on each axis: input_gamepads.cpp's input_thumbstick_dead_zone),
     so the slowest motion already turns; or, with HALO2_PORT_WINDOW_MOUSE_AIM=1,
     its motion is an angle that the view turns by (port_window_mouse_turn, for
     mouse_look.cpp);
   - a tap shorter than a frame still reaches one read, and the second of two the
     read after the next (port_window_pressed);
   - in a level, what a read had stays until one of the game's updates has seen
     it, since a picture may have none (port_window_kept).

   A gamepad script of the runtime's keeps its port, and the window takes the
   next one (port_gamepad_script_port).

   Threads. The backends' calls are made on the thread that presents, since the
   window belongs to it. A read on that thread takes the waiting events first; on
   another one it gives the state that the last frame's events made. On Windows
   the window has a thread of its own (window_system.c, HALO2_PORT_WINDOW_THREAD):
   its events come from there as they happen, under the lock.

   The window's own cost is added up by part, so that a measurement of the
   frame rate can leave the window out: port_window_read_status gives the sums,
   and HALO2_PORT_WINDOW_COUNTS=N prints them every N frames (README.md, "The
   window's own cost"). */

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
#include "window_parts.h"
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

int port_window_setting_is_on(const char *name, const char *otherwise)
{
	const char *value = port_window_setting(name);
	char note[160];
	if (value && strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
	{
		snprintf(note, sizeof(note), "%s is not 0 or 1; %s", name, otherwise);
		port_window_note(note);
	}
	return value && strcmp(value, "1") == 0;
}

/* ---- notes ---- */

static pthread_mutex_t port_window_note_lock = PTHREAD_MUTEX_INITIALIZER;

void port_window_note(const char *text)
{
	/* each different text once. The last 32 are kept: a map can bring any
	   number of its own, and a text said for each frame must still be known
	   after them */
	static char *said[32];
	static unsigned count;
	unsigned i;
	int again = 0;
	pthread_mutex_lock(&port_window_note_lock);
	for (i = 0; i < 32 && said[i]; i++)
		again |= strcmp(said[i], text) == 0;
	if (!again)
	{
		free(said[count % 32]);
		said[count++ % 32] = strdup(text);
	}
	pthread_mutex_unlock(&port_window_note_lock);
	if (!again)
	{
		fprintf(stderr, "port window: %s\n", text);
		fflush(stderr);
	}
}

/* ---- the state ---- */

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
	/* full screen, the window's key for it, a switch asked for by a key, a
	   redraw asked for by the window's events, the last picture's place, and
	   the counts */
	int fullscreen, fullscreen_at_start, switch_asked, redraw;
	/* HALO2_PORT_WINDOW_VSYNC: the wait for the display's refresh asked
	   for; the backend's drawing waits now (port_window_on_refresh_wait),
	   at the rate in hertz it told (0: not known) */
	int refresh_wanted, refresh_wait, refresh_hertz;
	unsigned fullscreen_key;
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
	struct port_window_map map;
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

/* the keys the window takes for itself (USB HID usages): F11, which a setting
   can change, and Enter and the keypad's Enter with one of the two Alt keys */
#define PORT_WINDOW_F11 68
#define PORT_WINDOW_ENTER 40
#define PORT_WINDOW_KEYPAD_ENTER 88
#define PORT_WINDOW_LEFT_ALT 226
#define PORT_WINDOW_RIGHT_ALT 230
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

/* whether a key or button is shown as held at this hand-over, in its press
   (lock held).
   seen: the game has read the last one, so what that showed is over; away:
   the game had read nothing for over a second before that (a level's
   loading), and of all that was pressed one press is left.

   With no press owed the key is shown as it is. A press owed is shown until
   the game has read it, unless the game's last read had the key down: it
   would take the second press for the first one still held, so the key is
   shown let go for one read first, as it was. ticks: null for a hand-over
   that is not a read's */
static void port_window_shown(struct port_window_press *press, int seen, int away, const struct port_window_ticks *ticks)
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

/* the wheel at this hand-over: 1 a notch up, 2 a notch down, 0 at rest (lock
   held). A notch is down for two of the game's reads and up for one; seen and
   ticks as port_window_shown has them */
static int port_window_wheel_shown(int seen, const struct port_window_ticks *ticks)
{
	const int kept = ticks && port_window_kept(&port_window.wheel_keep, ticks);
	int wheel = 0;
	if (seen && port_window.wheel_down_left)
	{
		if (port_window.wheel_down_left > 1 || !kept)
			port_window.wheel_down_left--;
		if (port_window.wheel_down_left == 0)
			port_window.wheel_up_left = 1;
	}
	else if (seen && port_window.wheel_up_left && !kept)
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
	return wheel;
}

/* what the map makes of the keys, the mouse and the wheel at a hand-over */
struct port_window_pad
{
	int down[PORT_WINDOW_ELEMENTS]; /* the buttons, the sticks' sides, the walk key */
	double axis[4];                 /* the mouse as a stick, y down */
	double turn[2];                 /* and as a turn of the view itself, right and down */
};

/* one of the map's bindings (lock held) */
static void port_window_bind(const struct port_window_binding *binding, int wheel, struct port_window_pad *pad)
{
	const struct port_window_input *input = &binding->input;
	const double way = input->reversed ? -1.0 : 1.0;
	switch (input->kind)
	{
	case PORT_WINDOW_KEY:
		pad->down[binding->element] |= port_window.key_presses[input->code].shown;
		break;
	case PORT_WINDOW_BUTTON:
		pad->down[binding->element] |= port_window.button_presses[input->code].shown;
		break;
	case PORT_WINDOW_WHEEL:
		pad->down[binding->element] |= wheel == input->code;
		break;
	case PORT_WINDOW_MOTION:
		if (port_window.mouse_aims && binding->element >= PORT_WINDOW_RIGHT_STICK)
			pad->turn[binding->element - PORT_WINDOW_RIGHT_STICK] += way * (input->code ? port_window.moved_y : port_window.moved_x);
		else
			pad->axis[binding->element - PORT_WINDOW_AXES] += way * (input->code ? port_window.mouse_y : port_window.mouse_x);
		break;
	}
}

static void PORT_HOST_CALL port_window_before_read(int port);

/* the pad to the runtime, in the game's own form (lock held) */
static void port_window_hand_over(const struct port_window_pad *pad)
{
	/* The walk key is the left stick's alone: the right one's keys push it to
	   its end, and the mouse gives it its part pushes. The game's y is up */
	const int *side = &pad->down[PORT_WINDOW_HALVES];
	const double walk = pad->down[PORT_WINDOW_WALK] ? port_window.walk : 1.0;
	const short left_x = port_window_stick(side[0], side[1], pad->axis[0], walk);
	const short left_y = port_window_stick(side[3], side[2], -pad->axis[1], walk);
	const short right_x = port_window_stick(side[4], side[5], pad->axis[2], 1.0);
	const short right_y = port_window_stick(side[7], side[6], -pad->axis[3], 1.0);
	const int port = port_window.port;
	unsigned short buttons = 0;
	unsigned char analog[8];
	int i, held = 0;
	for (i = 0; i < 8; i++)
	{
		analog[i] = pad->down[i] ? 255 : 0;
		if (pad->down[PORT_WINDOW_DPAD_UP + i])
			buttons |= (unsigned short)(1u << i);
	}
	for (i = 0; i < PORT_WINDOW_AXES; i++)
		held |= pad->down[i];
	/* a player of its own, until all four ports are taken and one more gamepad
	   comes: that one shares the keyboard's port */
	if (!port_window.beside && !port_gamepad_lend)
		port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
	else if (!port_window.beside && port_gamepad_lend(port, buttons, analog, left_x, left_y, right_x, right_y))
	{
		port_window.beside = 1;
		port_window_note("four gamepads are plugged in: the last one and the keyboard are one player's");
	}
	if (!port_window.beside)
		return;
	/* beside the first gamepad. When that one was pulled out the game asks for
	   it, and a key held now is the player's answer: the keyboard is in again,
	   and the game reads the key. The mouse moved without a button is no answer:
	   a bumped desk does that */
	if (held && !port_gamepad_beside_there(port))
		port_gamepad_port_calls(port, port_window_before_read);
	if (held || port_gamepad_beside_there(port))
		port_gamepad_beside(port, buttons, analog, left_x, left_y, right_x, right_y);
}

/* the gamepad state from the keys, buttons, wheel and mouse (lock held).
   from_read: the hand-over is the one just before a read of the game's, which
   takes the state at once; otherwise it follows a frame's events, and the state
   stays in the runtime until the next hand-over.

   A press (port_window_pressed) must reach one read of the game's. What a
   hand-over shows holds until the game has read it: at once for a read's own
   hand-over, later for a frame's (port_gamepad_state_read). In a frame of
   more than half a second the events are taken again and again
   (port_window_answer), and a tap that ended at the second of these
   hand-overs never reached the game. The wheel's notch waits for the reads
   the same way, so three notches in such a frame are three presses. */
static void port_window_give_state(int from_read)
{
	const double now = port_window_now();
	struct port_window_ticks clock = {0, 0, now};
	const struct port_window_ticks *ticks = from_read ? &clock : NULL;
	struct port_window_pad pad;
	int i, wheel, seen, away;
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
		port_window_shown(&port_window.key_presses[i], seen, away, ticks);
	for (i = 0; i < 8; i++)
		port_window_shown(&port_window.button_presses[i], seen, away, ticks);
	wheel = port_window_wheel_shown(seen, ticks);
	memset(&pad, 0, sizeof(pad));
	for (i = 0; i < port_window.map.count; i++)
		port_window_bind(&port_window.map.bindings[i], wheel, &pad);
	/* a turn the game did not take is over: it was in a menu, or loading,
	   and the view must not jump when it plays again */
	if (from_read)
	{
		port_window.turn_x = pad.turn[0];
		port_window.turn_y = pad.turn[1];
		port_window.moved_x = port_window.moved_y = 0;
	}
	port_window_hand_over(&pad);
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

/* a stretch this long between two takings of the events is counted
   (seconds): a window unanswered for some seconds is what a desktop calls
   not responding */
#define PORT_WINDOW_UNANSWERED 0.5

static void port_window_events(int source)
{
	double now, state_from;
	unsigned long reads;
	int switches, closed, pump = 1;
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
	pthread_mutex_lock(&port_window_lock);
	reads = port_window.reads;
	closed = port_window.state == PORT_WINDOW_CLOSED;
	pthread_mutex_unlock(&port_window_lock);
	if (!closed && port_window_script_run(now - port_window.opened_at, reads))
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

void port_window_on_message_time(unsigned milliseconds)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.message_time = milliseconds;
	port_window.message_timed = 1;
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_key(unsigned key, int down, int scripted)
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

void port_window_button(unsigned button, int down, int scripted)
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

void port_window_moved(double dx, double dy, int scripted)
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

void port_window_wheel(int steps, int scripted)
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

void port_window_all_up(void)
{
	pthread_mutex_lock(&port_window_lock);
	port_window_let_go();
	pthread_mutex_unlock(&port_window_lock);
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

/* the window's size in frames, or the largest that fits the display */
static void port_window_ask_scale(void)
{
	const char *value = port_window_setting("HALO2_PORT_WINDOW_SCALE");
	char *end;
	port_window.scale = 1;
	port_window.scale_auto = value && strcmp(value, "auto") == 0;
	if (value && !port_window.scale_auto)
	{
		const long scale = strtol(value, &end, 10);
		if (*end || scale < 1 || scale > 16)
			port_window_note("HALO2_PORT_WINDOW_SCALE is not auto or a whole number from 1 to 16; the scale is 1");
		else
			port_window.scale = (unsigned)scale;
	}
}

/* a number with or without a point, or USUAL where it is not set or not one
   from LOW to HIGH (WORDS then go to the log) */
static double port_window_ask_number(const char *name, double low, double high, double usual, const char *words)
{
	const char *value = port_window_setting(name);
	char *end;
	double number;
	if (!value)
		return usual;
	number = strtod(value, &end);
	if (!*end && number >= low && number <= high)
		return number;
	port_window_note(words);
	return usual;
}

/* full screen at the start, and the key for it */
static void port_window_ask_fullscreen(void)
{
	const char *value = port_window_setting("HALO2_PORT_WINDOW_FULLSCREEN");
	struct port_window_input key;
	port_window.fullscreen_at_start = value && strcmp(value, "1") == 0;
	port_window.fullscreen_key = PORT_WINDOW_F11;
	value = port_window_setting("HALO2_PORT_WINDOW_FULLSCREEN_KEY");
	if (!value)
		return;
	if (port_window_named(value, strlen(value), "none"))
		port_window.fullscreen_key = PORT_WINDOW_KEYS; /* no key (Alt+Enter still switches) */
	else if (port_window_input_named(value, strlen(value), &key) && key.kind == PORT_WINDOW_KEY)
		port_window.fullscreen_key = key.code;
	else
		port_window_note("HALO2_PORT_WINDOW_FULLSCREEN_KEY names no key (a key's name as in a map, or none); the key is F11");
}

/* the settings, read once */
static void port_window_ask(void)
{
	const char *wanted = port_window_setting("HALO2_PORT_WINDOW"), *value;
	if (port_window.asked)
		return;
	port_window.asked = 1;
	port_window.port = port_window.script_port = -1;
	value = port_window_setting("HALO2_PORT_WINDOW_CAPTURE");
#ifdef __ANDROID__
	port_window.wanted = !wanted || strcmp(wanted, "0") != 0;
	port_window.capture_on = 0;
#else
	port_window.wanted = wanted && strcmp(wanted, "1") == 0;
	port_window.capture_on = !(value && strcmp(value, "0") == 0);
#endif
	port_window_ask_scale();
	port_window_ask_fullscreen();
	port_window_draw_ask();
	port_window.sensitivity = port_window_ask_number("HALO2_PORT_WINDOW_MOUSE", 0.0, 100.0, 1.0,
		"HALO2_PORT_WINDOW_MOUSE is not a number from 0 to 100; the mouse's sensitivity is 1");
	port_window.mouse_aims = port_window_setting_is_on("HALO2_PORT_WINDOW_MOUSE_AIM", "the mouse is the right stick");
	port_window.walk = port_window_ask_number("HALO2_PORT_WINDOW_WALK", 1e-6, 1.0, 0.5,
		"HALO2_PORT_WINDOW_WALK is not a number above 0 and up to 1; the walk key pushes the left stick half way");
	port_window.refresh_wanted = port_window_setting_is_on("HALO2_PORT_WINDOW_VSYNC", "no wait for the display's refresh");
	port_window.title_wanted = port_window_setting_is_on("HALO2_PORT_WINDOW_TITLE_RATE", "the title shows no frame rate");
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
		port_window_natural_size(width, height, port_window.scale, &window_width, &window_height);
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
			port_window_natural_size(frame_width, frame_height, port_window.scale, width, height);
			if (port_window.scale <= 1 || (*width <= free_width && *height <= free_height))
				break;
			port_window.scale--;
		}
	}
	port_window_limit_scale(frame_width, frame_height);
	port_window_natural_size(frame_width, frame_height, port_window.scale, width, height);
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

/* the system's backend opens the window; 0 with WHY it cannot */
static int port_window_open_backend(char *why, size_t room)
{
	const char *library = port_window_setting("HALO2_PORT_WINDOW_LIBRARY");
	const int system = library && strcmp(library, "system") == 0;
	why[0] = 0;
#ifdef _WIN32
	if (library && !system)
		port_window_note("HALO2_PORT_WINDOW_LIBRARY is for Linux; here Windows's own calls open the window");
	port_window.backend = &port_window_system_backend;
#else
	if (system)
	{
		snprintf(why, room, "HALO2_PORT_WINDOW_LIBRARY=system is for Windows alone");
		return 0;
	}
	port_window.backend = &port_window_library_backend;
#endif
	if (port_window.backend->open(why, room))
		return 1;
	if (!why[0])
		snprintf(why, room, "no reason given");
	return 0;
}

/* there is no window, or none that anybody sees: the script that reads the
   state is told so, and the player, and where nobody could see the game it ends
   here (host_player.h) */
static void port_window_no_window(const char *why)
{
	port_window_state_write("none", why);
	if (port_host_player_no_window)
		port_host_player_no_window(why);
}

#ifndef __ANDROID__
/* the keyboard and mouse as a gamepad in the lowest free port (lock held); with
   a gamepad script, never in the script's: that port is plugged in here for the
   script, whose own plug-in at the game's input start then finds it plugged and
   keeps it, so the state the window gives after every frame never covers the
   script's presses (README.md, "A gamepad script beside the window"). With
   HALO2_PORT_WINDOW_PLAYER=first the first gamepad's player has the keyboard too,
   unless a script plays the gamepads. The runtime's call before each read of the
   window's port is one call per port, so the gamepad backends keep their own */
static void port_window_plug_in(void)
{
	static const unsigned char nothing[8];
	const char *player = port_window_setting("HALO2_PORT_WINDOW_PLAYER");
	port_window.script_port = port_gamepad_script_port();
	if (port_window.script_port >= 0)
		port_gamepad_connect(port_window.script_port);
	port_window.beside = port_window.script_port < 0 && player && strcmp(player, "first") == 0;
	port_window.port = port_window.beside ? 0 : port_gamepad_claim();
	if (port_window.beside)
		port_gamepad_beside(0, 0, nothing, 0, 0, 0, 0);
	port_window.hook = port_window.port >= 0;
	if (port_window.hook)
		port_gamepad_port_calls(port_window.port, port_window_before_read);
}
#endif

/* the opening line: the window's size, what draws it, the map and the port */
static void port_window_opening_line(char *text, size_t size)
{
#ifdef __ANDROID__
	snprintf(text, size, "%u x %u, %s", port_window.frame_width, port_window.frame_height, port_window.describe);
#else
	const struct port_window_picture *picture = &port_window.picture;
	char room[120] = "", filter[32] = "", refresh[64] = "";
	if (port_window.scale_auto && port_window.free_width && port_window.free_height)
		snprintf(room, sizeof(room), ", the largest that fits the display's free %u x %u", port_window.free_width,
			port_window.free_height);
	else if (port_window.scale_auto)
		snprintf(room, sizeof(room), ", as the display's free room is not known");
	if (strcmp(port_window_filter_name(), "nearest") != 0)
		snprintf(filter, sizeof(filter), ", filter %s", port_window_filter_name());
	/* the wait for the display's refresh, when the backend's drawing has it
	   (asked for and not had: the backend said why) */
	if (port_window.refresh_wait && port_window.refresh_hertz)
		snprintf(refresh, sizeof(refresh), ", waiting for the display's refresh (%d Hz)", port_window.refresh_hertz);
	else if (port_window.refresh_wait)
		snprintf(refresh, sizeof(refresh), ", waiting for the display's refresh");
	snprintf(text, size, "%u x %u (scale %u%s%s), %s%s%s%s; keyboard and mouse map \"%s\" (%d bindings) %s",
		picture->area_width, picture->area_height, port_window.scale, room,
		port_window.fullscreen_at_start ? ", full screen next" : "", port_window.describe, filter, refresh,
		port_window.title_wanted ? ", the game's frame rate in its title" : "", port_window.map.name,
		port_window.map.count, port_window.port >= 0 ? "as a gamepad" : "unplugged: the four gamepad ports are taken");
	if (port_window.port >= 0)
		snprintf(text + strlen(text), size - strlen(text), " in port %d", port_window.port);
	if (port_window.script_port >= 0)
		snprintf(text + strlen(text), size - strlen(text), " (port %d left to the gamepad script)", port_window.script_port);
#endif
}

/* the window opened for frames of this size, and all that belongs to it; 0 when
   there is none */
static int port_window_open(unsigned width, unsigned height)
{
	char why[200], text[480];
	const char *unseen = NULL;
	unsigned window_width, window_height;
	port_window.opening_width = width;
	port_window.opening_height = height;
	if (!port_window_open_backend(why, sizeof(why)))
	{
		snprintf(text, sizeof(text), "no window (%s); the run goes on without one", why);
		port_window_note(text);
		port_window_no_window(why);
		return 0;
	}
#ifndef _WIN32
	/* a window nobody can see is none to a player; a test's run goes on */
	unseen = port_host_player_no_window ? port_window_library_unseen() : NULL;
	if (unseen)
	{
		snprintf(why, sizeof(why), "no display: the window library can only draw unseen here (its driver \"%s\")", unseen);
		port_window_no_window(why);
	}
#endif
	/* from here on with the lock: another thread may read the status, or
	   the window's port as soon as that is taken */
	pthread_mutex_lock(&port_window_lock);
	port_window.frame_width = width;
	port_window.frame_height = height;
	port_window_natural_size(width, height, port_window.scale, &window_width, &window_height);
	port_window_fit(width, height, window_width, window_height, &port_window.picture);
	port_window.thread = port_window_this_thread();
	port_window.backend->describe(port_window.describe, sizeof(port_window.describe));
#ifndef __ANDROID__
	port_window_map_read(&port_window.map, port_window.fullscreen_key);
	port_window_script_read();
	port_window_plug_in();
#endif
	port_window.sampled = port_window_now();
	pthread_mutex_unlock(&port_window_lock);
	port_window_opening_line(text, sizeof(text));
	port_window_note(text);
	if (!unseen)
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

/* the first frame opens the window: whether there is one */
static int port_window_begin(unsigned width, unsigned height)
{
	const double began = port_window_now();
	int opened = port_window_open(width, height);
	pthread_mutex_lock(&port_window_lock);
	if (port_window.state == PORT_WINDOW_CLOSED)
		opened = 0; /* closed while it opened */
	else
		port_window.state = opened ? PORT_WINDOW_OPEN : PORT_WINDOW_FAILED;
	__atomic_store_n(&port_window_answerable, opened, __ATOMIC_RELEASE);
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
	return 1;
}

/* a frame of another size than the last: the window follows while it still has
   the size the frames gave it, not after the player gave it another, nor in full
   screen (the picture is fitted there instead) */
static void port_window_follow(unsigned width, unsigned height)
{
	unsigned old_width, old_height, new_width, new_height, now_width = 0, now_height = 0;
	port_window_natural_size(port_window.frame_width, port_window.frame_height, port_window.scale, &old_width, &old_height);
	port_window.backend->size(&now_width, &now_height);
	if (!port_window.fullscreen && now_width == old_width && now_height == old_height)
	{
		port_window_limit_scale(width, height);
		port_window_natural_size(width, height, port_window.scale, &new_width, &new_height);
		if (new_width != old_width || new_height != old_height)
			port_window.backend->resize(new_width, new_height);
	}
	/* a window with no inside now (minimised on Windows) cannot say whether the
	   size it had was the frames': asked again at the next frame, until it is
	   shown */
	if (port_window.fullscreen || (now_width && now_height))
	{
		pthread_mutex_lock(&port_window_lock);
		port_window.frame_width = width;
		port_window.frame_height = height;
		pthread_mutex_unlock(&port_window_lock);
	}
}

/* whether this thread's window has been closed, in the events just taken: it is
   hidden then, and nothing more is drawn in it or set on it */
static int port_window_is_closed(void)
{
	int closed;
	pthread_mutex_lock(&port_window_lock);
	closed = port_window.state == PORT_WINDOW_CLOSED;
	pthread_mutex_unlock(&port_window_lock);
	return closed;
}

int PORT_WINDOW_CALL port_window_present(const void *pixels, unsigned width, unsigned height, unsigned pitch,
	unsigned format)
{
	const unsigned char *frame = pixels;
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
	if (state == PORT_WINDOW_OFF ? !port_window_begin(width, height) : state != PORT_WINDOW_OPEN)
		return 0;
	if (width != port_window.frame_width || height != port_window.frame_height)
		port_window_follow(width, height);
	before_show = port_window_now();
	shown = port_window.backend->show(frame, width, height, pitch, &picture);
	after_show = port_window_now();
	port_window_events(PORT_WINDOW_AT_FRAME);
	closed = port_window_is_closed();
	if (port_window_frame_lit(frame, width, height, pitch))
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
		shown = port_window.backend->show(frame, width, height, pitch, &picture);
		redraw_time = port_window_now() - after_events;
		after_events += redraw_time;
	}
	/* a line of counts is due with this frame (the frames are counted on
	   this thread alone): its summary, made outside the lock and outside
	   the window's own time */
	counts = shown && port_window.counts_every && (port_window.frames + 1) % port_window.counts_every == 0;
	if (counts)
		port_window_frame_summary(frame, width, height, pitch, &summary);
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
	int answer;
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
	if (!port_window_is_closed())
	{
		port_window_title_closing();
		port_window_title_loading(PORT_WINDOW_AT_ANSWER);
		if (port_window.title_wanted)
			port_window_title_rate(PORT_WINDOW_AT_ANSWER);
	}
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
	struct port_window_script_counts script;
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
		port_window_natural_size(port_window.frame_width, port_window.frame_height, port_window.scale, &width, &height);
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
	port_window_script_counts(&script);
	status->key_script_steps = script.steps;
	status->key_script_made = script.made;
	status->key_script_refused = script.refused;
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
