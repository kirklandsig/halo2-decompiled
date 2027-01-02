/* port/window/window_player.c: the player's keyboard and mouse on their way into
   the game. The keyboard and mouse act as one gamepad in a port of the runtime's
   (port/runtime/host_input.h). With direct mouse aiming, the game also reads the
   mouse's turn separately. Which key drives what on it is
   the map's (window_map.c); this file has what a key, a button, the wheel and the
   mouse do over time. It also takes the keys that switch the full screen, and it
   captures the mouse while the window has the focus, where the setting allows that.

   Start at port_window_give_state, which builds one state of the gamepad and gives it
   to the runtime. The input comes in at port_window_key, port_window_button,
   port_window_moved and port_window_wheel. The rules:

   - a key held is an analog button pressed all the way, a digital button, or a stick
     pushed to one side. The walk key limits how far keys push the left stick;
   - by default the mouse's speed sets the right stick's travel beyond the game's
     own dead zone. Very slow motion can round down to zero. With
     HALO2_PORT_WINDOW_MOUSE_AIM=1, motion mapped to the right stick gives
     a turn of the view (port_window_mouse_turn, for mouse_look.cpp);
   - a tap shorter than a frame can wait for a read. The window shows the
     key up between two queued presses. A short timed release can merge
     two taps (port_window_pressed). If the last known read was more than
     a second ago, port_window_show keeps at most one waiting press per key;
   - while game time runs, a button state stays for two reads and until the
     update count changes after the second read. A picture may have no update.
     The wait ends after 0.1 seconds even if no update comes (port_window_kept);
   - on losing the focus the keys and mouse are let go. Once the window has
     had focus it also asks the runtime to silence the PC's gamepads.

   The state goes to the runtime just before reads of the window's port.
   After frame events or an answer it can also go to the runtime when reads
   fall quiet or a shared gamepad is removed (port_window_give_state).
   The window's event thread takes real keys. Scripted keys come on the
   presenting thread and reads on the game's. This file's lock protects
   the state they share. */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window_parts.h"
#include "crouch.h"

/* what a runtime may be without: null there */
extern __typeof__(port_gamepad_away) port_gamepad_away __attribute__((weak));
extern __typeof__(port_gamepad_forgotten) port_gamepad_forgotten __attribute__((weak));
extern __typeof__(port_gamepad_lend) port_gamepad_lend __attribute__((weak));
extern __typeof__(port_gamepad_release_keys) port_gamepad_release_keys __attribute__((weak));
extern __typeof__(port_gamepad_seat) port_gamepad_seat __attribute__((weak));

/* keys the window takes for itself (USB HID usages). The optional look key
   takes precedence over the full-screen key (normally F11) and Alt with
   Enter or the keypad's Enter. */
#define PORT_WINDOW_F11 68
#define PORT_WINDOW_ENTER 40
#define PORT_WINDOW_ESCAPE 41
#define PORT_WINDOW_KEYPAD_ENTER 88
#define PORT_WINDOW_LEFT_ALT 226
#define PORT_WINDOW_RIGHT_ALT 230
/* Mouse buttons follow the keys in the presses array. */
#define PORT_WINDOW_BUTTONS 8
#define PORT_WINDOW_PRESSES (PORT_WINDOW_KEYS + PORT_WINDOW_BUTTONS)
#define PORT_WINDOW_WHEEL_LIMIT 4 /* most notches waiting in either direction */
#define PORT_WINDOW_MIN_STICK 1e-6 /* smallest fraction of travel accepted for walking or mouse motion */
/* the mouse's speed, in reported units per second, that takes the stick to its
   end at sensitivity 1, and the shortest time a speed is taken over (seconds).
   The Windows backend passes on raw relative counts and converts absolute positions to motion in pixels. */
#define PORT_WINDOW_FULL_SPEED 1000.0
#define PORT_WINDOW_SAMPLE 0.008
/* the turn per reported unit of mouse motion at sensitivity 1, where the mouse
   aims itself, before the game scales it. A twentieth of a degree, in radians. */
#define PORT_WINDOW_TURN (0.05 * 3.14159265358979 / 180.0)
/* Ignore a shorter release between timed presses if the previous press still
   counts or waits (milliseconds, port_window_pressed). */
#define PORT_WINDOW_GAP 33
/* the longest wait for an update after the first read of a state (seconds) */
#define PORT_WINDOW_KEEP 0.1
/* with no read for this long (seconds) the frames give the state in its place */
#define PORT_WINDOW_READS_QUIET 0.5
/* After this gap between known reads, keep at most one waiting press per key (seconds). */
#define PORT_WINDOW_AWAY 1.0
/* Play reports after the read of its picture, so the read after a slow picture comes before
   the report is due. So many late reads in a row mean that play is over. */
#define PORT_WINDOW_LATE_READS 3
#define PORT_WINDOW_FOURTH 3 /* the port of the fourth gamepad */
#define PORT_WINDOW_ALL_PORTS ((1u << (PORT_WINDOW_FOURTH + 1)) - 1u)
static const char port_window_shares[] = "four gamepads are plugged in: the last one and the keyboard are one player's";

/* What the game's last reads had of a key, a mouse button or the wheel.
   port_window_kept limits the wait for an update. In this file a hand-over
   gives the runtime a gamepad state for the game to read. */
struct port_window_keep
{
	unsigned char shown; /* down or up; the wheel's direction */
	unsigned char reads; /* reads counted, capped at two. 0 means none yet */
	unsigned tick;       /* update count at the first read, replaced at the second */
	double since;        /* when the first had it */
};

/* a key's or a mouse button's presses (port_window_pressed) */
struct port_window_press
{
	struct port_window_keep keep;
	unsigned let_go;       /* the system's time when it last came up (milliseconds) */
	unsigned char timed;   /* whether let_go is known */
	unsigned char held;    /* as the player has it now */
	unsigned char blocked; /* held across a change of map, until released */
	unsigned char waiting; /* presses the game has not had yet, two at most */
	unsigned char given;   /* as the game's last read had it */
	unsigned char shown;   /* as the last hand-over has it */
	unsigned char consumes_waiting_press;
};

static pthread_mutex_t port_window_player_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	/* the settings: the map, the key for full screen, the mouse's sensitivity,
	   whether it may be captured and whether it aims itself, and how far the walk
	   key lets the left stick go (PORT_WINDOW_MIN_STICK to 1) */
	struct port_window_map map, menu;
	int screen;
	double play_until; /* a report of play expires after half a second, */
	unsigned late_reads; /* and not before PORT_WINDOW_LATE_READS reads after that */
	int uses_actions, actions_current;
	struct port_window_actions actions;
	int crouching; /* left stick button on the last read */
	unsigned fullscreen_key, look_key;
	int may_capture, mouse_aims;
	double sensitivity, zoom_factor, walk;
	int zoomed_controller; /* whose mouse pushes the right stick while zoomed, or -1 */
	/* the gamepad's port (-1: none), a gamepad script's port (-1: none), and
	   whether the keyboard shares its port with a gamepad of the PC, which need
	   not be plugged in */
	int port, script_port, beside;
	/* the window's focus, now and ever; the mouse's capture, asked for and had; and
	   whether the window is closed to further input */
	int focused, had_focus, capture_wanted, captured, ended;
	/* each key's and mouse button's presses; the keys held down that the window
	   took for itself, which reach no button, nor does their release; and the
	   switches of the full screen that they asked for */
	struct port_window_press presses[PORT_WINDOW_PRESSES];
	unsigned char key_taken[PORT_WINDOW_KEYS];
	int switches;
	/* the system's time of the message under way, once the backend has told one */
	unsigned message_time;
	int message_timed;
	/* the wheel: the notches waiting (up positive), and the one being given: its
	   direction, and the reads left with its button down and then up */
	int wheel_waiting, wheel_direction, wheel_reads_down, wheel_reads_up;
	struct port_window_keep wheel_keep;
	/* the mouse as a stick: its motion since the last sample, when that was, and
	   the speed then, as a part of the stick's travel (y down) */
	double motion_x, motion_y, sampled_at, speed_x, speed_y;
	/* and as a turn, in reported mouse units. Each before-read callback replaces
	   the turn with the accumulated motion. Taking the turn clears it.
	   Releasing all input clears both the motion and the turn. */
	double moved_x, moved_y, turn_x, turn_y;
	/* whether the last hand-over came from the before-read callback, when the
	   window last counted a read, when that callback last supplied this port's
	   state, and how often the runtime cleared pending presses (port_window_forget) */
	int given_to_read;
	double game_read_at, port_read_at;
	unsigned forgotten;
} port_window_player = {.port = -1, .script_port = -1, .screen = PORT_WINDOW_PLAY,
	.zoomed_controller = -1, .look_key = PORT_WINDOW_KEYS};

/* ---- settings ---- */

/* A number from LOW to HIGH, or USUAL if missing or invalid.
   Only an invalid setting sends WORDS to the log. */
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

static unsigned port_window_ask_key(const char *name, unsigned usual, const char *warning)
{
	const char *value = port_window_setting(name);
	struct port_window_input key;
	if (!value)
		return usual;
	if (port_window_named(value, strlen(value), "none"))
		return PORT_WINDOW_KEYS; /* no key has this number */
	if (port_window_input_named(value, strlen(value), &key) && key.kind == PORT_WINDOW_KEY)
		return key.code;
	port_window_note(warning);
	return usual;
}

/* Whether the window may hold the mouse's pointer. Android disables capture here. */
#ifdef __ANDROID__
static int port_window_ask_capture(void) { return 0; }
#else
static int port_window_ask_capture(void)
{
	const char *capture = port_window_setting("HALO2_PORT_WINDOW_CAPTURE");
	return !(capture && strcmp(capture, "0") == 0);
}
#endif

void port_window_player_ask(void)
{
	port_window_player.may_capture = port_window_ask_capture();
	port_window_player.fullscreen_key = port_window_ask_key("HALO2_PORT_WINDOW_FULLSCREEN_KEY", PORT_WINDOW_F11,
		"HALO2_PORT_WINDOW_FULLSCREEN_KEY names no key (a key's name as in a map, or none); the key is F11");
	port_window_player.look_key = port_window_ask_key("HALO2_PORT_LOOK_KEY", PORT_WINDOW_KEYS,
		"HALO2_PORT_LOOK_KEY names no keyboard key. Use a key name from the map, such as f9.");
	port_window_player.sensitivity = port_window_ask_number("HALO2_PORT_WINDOW_MOUSE", 0.0, 100.0, 1.0,
		"HALO2_PORT_WINDOW_MOUSE is not a number from 0 to 100; the mouse's sensitivity is 1");
	port_window_player.zoom_factor = port_window_ask_number("HALO2_PORT_WINDOW_MOUSE_ZOOM", 0.1, 10.0, 1.0,
		"HALO2_PORT_WINDOW_MOUSE_ZOOM must be from 0.1 to 10. The zoom factor for the mouse is 1");
	port_window_player.mouse_aims = port_window_setting_is_on("HALO2_PORT_WINDOW_MOUSE_AIM", "the mouse is the right stick");
	port_window_player.walk = port_window_ask_number("HALO2_PORT_WINDOW_WALK", PORT_WINDOW_MIN_STICK, 1.0, 0.5,
		"HALO2_PORT_WINDOW_WALK is not a number above 0 and up to 1; the walk key pushes the left stick half way");
}

/* ---- presses (lock held) ---- */

/* Marks what the last hand-over showed as read by the game, and takes off the waiting
   press that it used up. A second call changes nothing */
static void port_window_press_read(struct port_window_press *press)
{
	press->given = press->shown;
	press->waiting -= press->consumes_waiting_press;
	press->consumes_waiting_press = 0;
}

/* Return 1 if the last state came from the before-read callback or the runtime
   reports it as read. The callback also runs when the runtime chooses player one. */
static inline __attribute__((always_inline)) int port_window_state_was_read(void)
{
	return port_window_player.given_to_read || port_gamepad_state_read(port_window_player.port);
}

/* Record a key or mouse button going down or coming up. A tap that ends
   before the next hand-over can still reach the game. Up to two presses
   can wait, or one if the game's last read already shows the button down.

   If the game still sees a press or one is waiting, ignore a timed release
   shorter than PORT_WINDOW_GAP milliseconds. A worn contact can cause
   one while the player holds the key. Use the system's event times when
   both are available. A busy PC can handle a release and the next press
   at the same instant. A scripted event has no system time. */
static void port_window_pressed(struct port_window_press *press, int down, int scripted)
{
	const int timed = port_window_player.message_timed && !scripted;
	const int newly_down = down && !press->held;
	if (press->blocked)
	{
		press->blocked = down != 0;
		return;
	}
	if (port_window_player.port >= 0 && port_window_state_was_read())
		port_window_press_read(press);
	if (!down && press->held)
	{
		press->let_go = port_window_player.message_time;
		press->timed = (unsigned char)timed;
	}
	press->held = (unsigned char)(down != 0);
	if (!newly_down || press->waiting >= (press->given ? 1 : 2))
		return;
	if (timed && press->timed && (press->given || press->waiting) &&
		port_window_player.message_time - press->let_go < PORT_WINDOW_GAP)
		return;
	press->waiting++;
}

/* the game's time at a read: whether it runs, and its updates so far */
struct port_window_ticks
{
	int runs;
	unsigned count;
	double now;
};

/* Return 1 if the next read must repeat the last state, whether down or up.
   The game normally reads its gamepads once per picture but acts on them in
   updates at 30 a second. A picture can have no update, so a short press can go unseen.
   The game also takes an analog button's press one read after it arrives.

   While game time runs, keep the state for two reads and until the update
   count changes after the second read. Stop waiting at PORT_WINDOW_KEEP
   seconds from the first read. A longer hold needs no extra time. */
static int port_window_kept(const struct port_window_keep *keep, const struct port_window_ticks *ticks)
{
	return ticks->runs && keep->reads && (keep->reads < 2 || keep->tick == ticks->count) &&
		ticks->now - keep->since < PORT_WINDOW_KEEP;
}

/* Record the first two reads of the same state and the update count at
   each. Start counting again when the state changes. Keep the time of
   the first read so port_window_kept can limit the wait. */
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

/* Set shown to the key or button state for this hand-over. Mark whether
   reading that state consumes a waiting press. If seen is true, the window
   counts the previous state as read. If away is true, more than a second has
   passed without a known read, as during loading. Keep at most one waiting
   press in that case. ticks is null outside a read.

   Once the previous state can change, show the actual state if no press
   waits. Otherwise show a press until the game reads it. If the last read
   already shows the key down, show it up first so the game can tell the
   two presses apart. */
static void port_window_show(struct port_window_press *press, int seen, int away, const struct port_window_ticks *ticks)
{
	if (seen)
		port_window_press_read(press);
	if (away && press->waiting > 1)
		press->waiting = 1;
	if (ticks && port_window_kept(&press->keep, ticks))
	{
		press->consumes_waiting_press = 0;
		press->shown = press->keep.shown;
	}
	else
	{
		press->consumes_waiting_press = press->waiting && !press->given;
		press->shown = press->waiting ? press->consumes_waiting_press : press->held;
	}
	if (ticks)
		port_window_keep_note(&press->keep, press->shown, ticks);
}

/* the wheel at this hand-over: 1 a notch up, 2 a notch down, 0 at rest. A notch is
   down for two of the game's reads and up for one, longer where an update must see
   it. seen and ticks as port_window_show has them */
static int port_window_show_wheel(int seen, const struct port_window_ticks *ticks)
{
	const int kept = ticks && port_window_kept(&port_window_player.wheel_keep, ticks);
	int wheel = 0;
	if (seen && port_window_player.wheel_reads_down)
	{
		if (port_window_player.wheel_reads_down > 1 || !kept)
			port_window_player.wheel_reads_down--;
		if (port_window_player.wheel_reads_down == 0)
			port_window_player.wheel_reads_up = 1;
	}
	else if (seen && port_window_player.wheel_reads_up && !kept)
		port_window_player.wheel_reads_up--;
	if (!port_window_player.wheel_reads_down && !port_window_player.wheel_reads_up && port_window_player.wheel_waiting)
	{
		port_window_player.wheel_direction =
			port_window_player.wheel_waiting > 0 ? PORT_WINDOW_WHEEL_UP : PORT_WINDOW_WHEEL_DOWN;
		port_window_player.wheel_waiting += port_window_player.wheel_waiting > 0 ? -1 : 1;
		port_window_player.wheel_reads_down = 2;
	}
	if (port_window_player.wheel_reads_down)
		wheel = port_window_player.wheel_direction;
	if (ticks)
		port_window_keep_note(&port_window_player.wheel_keep, wheel, ticks);
	return wheel;
}

/* Drop queued presses and notches and stop waiting for a game update to see the last state. */
static void port_window_drop_pending_input(void)
{
	int i;
	for (i = 0; i < PORT_WINDOW_PRESSES; i++)
	{
		struct port_window_press *press = &port_window_player.presses[i];
		press->waiting = press->consumes_waiting_press = 0;
		press->keep.reads = 0;
	}
	port_window_player.wheel_waiting = 0;
	port_window_player.wheel_keep.reads = 0;
}

/* Discard pending presses and wheel notches when the runtime forgets
   past input. Keep keys and buttons that the player still holds.
   The runtime does this when a film starts. During a film it also does
   this when a port is read more than a second after both the start of
   the film and the last read of that port (host_input.h, port_gamepad_film). */
static void port_window_forget(void)
{
	const unsigned forgotten = port_gamepad_forgotten ? port_gamepad_forgotten() : 0;
	if (forgotten == port_window_player.forgotten)
		return;
	port_window_player.forgotten = forgotten;
	port_window_player.play_until = 0;
	port_window_drop_pending_input();
	/* Unlike a loss of focus, a runtime reset also cancels the notch in progress. */
	port_window_player.wheel_reads_down = port_window_player.wheel_reads_up = 0;
}

static void port_window_stop_motion(void)
{
	port_window_player.motion_x = port_window_player.motion_y = 0;
	port_window_player.speed_x = port_window_player.speed_y = 0;
	port_window_player.moved_x = port_window_player.moved_y = 0;
	port_window_player.turn_x = port_window_player.turn_y = 0;
}

/* every key and button up, the mouse still. A wheel notch under way finishes.
   What the last hand-over showed stays, as the game may read it yet */
static void port_window_let_go(void)
{
	int i;
	port_window_drop_pending_input();
	for (i = 0; i < PORT_WINDOW_PRESSES; i++)
		port_window_player.presses[i].held = port_window_player.presses[i].blocked = 0;
	memset(port_window_player.key_taken, 0, sizeof(port_window_player.key_taken));
	port_window_stop_motion();
}

/* A held key must come up before it can do a different job. Discard
   short taps too, even when a game update has yet to see them. */
static void port_window_block(struct port_window_press *press)
{
	const int blocked = press->held || press->blocked;
	*press = (struct port_window_press){.blocked = blocked};
}

/* Cancel pending and active notches in the given direction, or both
   directions for zero. A notch in the other direction continues. */
static void port_window_cancel_wheel(int direction)
{
	int waiting = port_window_player.wheel_waiting;
	if (!direction || (direction == PORT_WINDOW_WHEEL_UP ? waiting > 0 : waiting < 0))
		port_window_player.wheel_waiting = 0;
	if (!direction || port_window_player.wheel_direction == direction)
	{
		port_window_player.wheel_reads_down = port_window_player.wheel_reads_up = 0;
		port_window_player.wheel_keep.reads = 0;
	}
}

static void port_window_change_screen(int screen)
{
	if (port_window_player.screen == screen)
		return;
	port_window_player.screen = screen;
	port_window_player.actions_current = 0;
	for (int i = 0; i < PORT_WINDOW_PRESSES; i++)
		port_window_block(&port_window_player.presses[i]);
	port_window_cancel_wheel(0);
	port_window_stop_motion();
}

/* Return the keyboard's current controller with the player lock held.
   The title can swap seats. Without a seat lookup, use the port number. */
static int port_window_keyboard_controller(void)
{
	const int port = port_window_player.port;
	return port_gamepad_seat ? port_gamepad_seat(port) : port;
}

/* Update the keyboard's input mode and return 1 when its player needs
   action bindings in play. Ignore other players' menus in split screen.
   After half a second and some reads without a play report, check the front menu again. */
int PORT_WINDOW_CALL port_window_report_input_mode(int controller, int menu_or_pause)
{
	int report_actions = 0;
	pthread_mutex_lock(&port_window_player_lock);
	if (port_window_player.port >= 0 && controller == port_window_keyboard_controller())
	{
		port_window_player.play_until = menu_or_pause ? 0 : port_window_clock() + 0.5;
		port_window_player.late_reads = 0;
		if (!menu_or_pause || port_window_player.screen == PORT_WINDOW_PLAY)
			port_window_change_screen(menu_or_pause ? PORT_WINDOW_MENU : PORT_WINDOW_PLAY);
		report_actions = !menu_or_pause && port_window_player.uses_actions;
	}
	pthread_mutex_unlock(&port_window_player_lock);
	return report_actions;
}

/* Change only the keys assigned to actions. For example, dropping a
   weapon must release its trigger while W can stay down. An inactive
   key held into a situation where it works needs a fresh press too. */
void PORT_WINDOW_CALL port_window_set_actions(const struct port_window_actions *actions)
{
	pthread_mutex_lock(&port_window_player_lock);
	if (!port_window_player.actions_current || memcmp(actions, &port_window_player.actions, sizeof(*actions)))
	{
		struct port_window_map *map = &port_window_player.map;
		port_window_player.actions = *actions;
		port_window_player.actions_current = 1;
		port_window_map_actions(map, actions);
		for (int i = 0; i < map->count; i++)
		{
			const struct port_window_binding *binding = &map->bindings[i];
			const struct port_window_input *input = &binding->input;
			if (binding->element < PORT_WINDOW_FIRST_ACTION)
				continue;
			if (input->kind == PORT_WINDOW_WHEEL)
				port_window_cancel_wheel(input->code);
			else
			{
				int base = input->kind == PORT_WINDOW_BUTTON ? PORT_WINDOW_KEYS : 0;
				port_window_block(&port_window_player.presses[base + input->code]);
			}
		}
	}
	pthread_mutex_unlock(&port_window_player_lock);
}

/* ---- the gamepad's state (lock held) ---- */

/* what the map makes of the keys, the mouse and the wheel at a hand-over */
struct port_window_pad
{
	int down[PORT_WINDOW_FIRST_ACTION]; /* the buttons, the sticks' sides, the walk key */
	double axis[4];                 /* the mouse as a stick, y down */
	double turn[2];                 /* and as a turn of the view itself, right and down */
};

/* Apply one binding to the gamepad state. Combine button presses and
   add mouse motion to a stick axis or directly to the turn of the view. */
static void port_window_bind(const struct port_window_binding *binding, int wheel, struct port_window_pad *pad)
{
	const struct port_window_input *input = &binding->input;
	const double way = input->reversed ? -1.0 : 1.0;
	const int vertical = input->code; /* the mouse's motion: 0 across, 1 down */
	int element = binding->element;
	if (element >= PORT_WINDOW_FIRST_ACTION)
	{
		if (port_window_player.screen != PORT_WINDOW_PLAY || !port_window_player.actions_current ||
			binding->action_button < 0 || binding->action_button >= PORT_WINDOW_STICK_SIDES)
			return;
		element = binding->action_button;
	}
	switch (input->kind)
	{
	case PORT_WINDOW_KEY:
		if (port_window_player.screen == PORT_WINDOW_TITLE_SCREEN && input->code == PORT_WINDOW_ESCAPE && !binding->by_player)
			pad->down[PORT_WINDOW_START] |= port_window_player.presses[input->code].shown;
		else
			pad->down[element] |= port_window_player.presses[input->code].shown;
		break;
	case PORT_WINDOW_BUTTON:
		pad->down[element] |= port_window_player.presses[PORT_WINDOW_KEYS + input->code].shown;
		break;
	case PORT_WINDOW_WHEEL:
		pad->down[element] |= wheel == input->code;
		break;
	case PORT_WINDOW_MOTION:
		if (port_window_player.mouse_aims && binding->element >= PORT_WINDOW_RIGHT_STICK)
			pad->turn[binding->element - PORT_WINDOW_RIGHT_STICK] +=
				way * (vertical ? port_window_player.moved_y : port_window_player.moved_x);
		else
			pad->axis[binding->element - PORT_WINDOW_AXES] +=
				way * (vertical ? port_window_player.speed_y : port_window_player.speed_x);
		break;
	}
}

/* a stick's axis from its two halves' keys and the mouse's speed there. part: how far
   a held half pushes the stick, as the part of its travel that the game sees past its
   own dead zone. 1 is the end, as a key gives it; less (the walk key held) is placed
   past the dead zone as the mouse's speed is, so the game gets that part */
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
	if (magnitude < PORT_WINDOW_MIN_STICK)
		return 0;
	magnitude = PORT_WINDOW_DEAD_ZONE + magnitude * (32767 - PORT_WINDOW_DEAD_ZONE);
	return (short)(mouse < 0 ? -magnitude : magnitude);
}

/* Gives the pad to the runtime in the game's own form. It goes in as a gamepad with
   a port of its own, or beside a real gamepad that shares the port */
static void port_window_hand_over(const struct port_window_pad *pad, int from_read)
{
	/* The walk key limits only the left stick. Keys push the right stick all
	   the way, and mouse speed sets its deflection. The game's y is up. */
	const int *down = pad->down;
	const int moving_by_key = down[PORT_WINDOW_LEFT_STICK_RIGHT] != down[PORT_WINDOW_LEFT_STICK_LEFT] ||
		down[PORT_WINDOW_LEFT_STICK_UP] != down[PORT_WINDOW_LEFT_STICK_DOWN];
	const double walk = down[PORT_WINDOW_WALK] ? port_window_player.walk : 1.0;
	short left_x = port_window_stick(down[PORT_WINDOW_LEFT_STICK_RIGHT], down[PORT_WINDOW_LEFT_STICK_LEFT],
		pad->axis[0], walk);
	short left_y = port_window_stick(down[PORT_WINDOW_LEFT_STICK_UP], down[PORT_WINDOW_LEFT_STICK_DOWN],
		-pad->axis[1], walk);
	const short right_x = port_window_stick(down[PORT_WINDOW_RIGHT_STICK_RIGHT], down[PORT_WINDOW_RIGHT_STICK_LEFT],
		pad->axis[2], 1.0);
	const short right_y = port_window_stick(down[PORT_WINDOW_RIGHT_STICK_UP], down[PORT_WINDOW_RIGHT_STICK_DOWN],
		-pad->axis[3], 1.0);
	const int port = port_window_player.port;
	unsigned short buttons = 0;
	unsigned char analog[8];
	int i, held = 0;
	/* Look for the edge of the mapped button, not of any one of its
	   keys. A frame that merely publishes the state cannot spend it. */
	if (moving_by_key && down[PORT_WINDOW_LEFT_THUMB] && !port_window_player.crouching &&
		port_window_player.screen == PORT_WINDOW_PLAY)
		port_crouch_stick(&left_x, &left_y);
	if (from_read)
		port_window_player.crouching = down[PORT_WINDOW_LEFT_THUMB];
	for (i = 0; i < 8; i++)
	{
		analog[i] = down[i] ? 255 : 0;
		if (down[PORT_WINDOW_DPAD_UP + i])
			buttons |= (unsigned short)(1u << i);
	}
	for (i = 0; i < PORT_WINDOW_AXES; i++)
		held |= down[i];
	/* a player of its own until a gamepad takes the keyboard's port:
	   that one shares it */
	if (!port_window_player.beside && !port_gamepad_lend)
		port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
	else if (!port_window_player.beside && port_gamepad_lend(port, buttons, analog, left_x, left_y, right_x, right_y))
	{
		port_window_player.beside = 1;
		port_window_note(port_window_shares);
	}
	if (!port_window_player.beside)
		return;
	/* After a shared gamepad is pulled out, a mapped button or stick-side
	   press brings the keyboard back. Mouse motion and the walk key alone
	   do not. */
	if (held && !port_gamepad_beside_there(port))
		port_gamepad_port_calls(port, port_window_before_read);
	if (held || port_gamepad_beside_there(port))
		port_gamepad_beside(port, buttons, analog, left_x, left_y, right_x, right_y);
}

#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
static void port_window_refresh_screen(int from_read, double now)
{
	(void)from_read;
	(void)now;
}
#else
/* window_menu.cpp's takes the place of this one. Standalone graphics tests link the window
   without the game's menus and keep the initial play map. On the Mac the game is a program of
   its own, and only a weak definition with a name of the game's leads there. */
int PORT_WINDOW_CALL __attribute__((weak)) port_window_menu_screen(void)
{
	return -1;
}

/* Check the front menu on the game thread once play reports stop.
   Keep any key already waiting at the first read, such as Start. */
static void port_window_refresh_screen(int from_read, double now)
{
	if (!from_read)
		return;
	if (port_window_player.play_until && (now <= port_window_player.play_until ||
		++port_window_player.late_reads < PORT_WINDOW_LATE_READS))
		return;
	const int screen = port_window_menu_screen();
	if (screen < 0)
		return;
	port_window_player.actions_current = 0;
	port_window_player.zoomed_controller = -1;
	if (!port_window_player.port_read_at)
		port_window_player.screen = screen;
	else
		port_window_change_screen(screen);
}
#endif

/* Build the gamepad state from the keys, buttons, wheel and mouse and
   send it to the runtime. Each such transfer is a hand-over.
   If from_read is true, the before-read callback supplies the state.
   The window counts it as read at once, even when the runtime only polls
   the port to choose player one. Other hand-overs follow events or clear
   the controls when the window closes. The state stays in the runtime
   until the next hand-over.

   A press (port_window_pressed) must reach one read of the game's. For a frame's
   hand-over, the window checks port_gamepad_state_read to learn whether the game
   has read it. In a frame of more than half a second,
   port_window_answer can take events several times before the game reads
   the port. A tap must survive those hand-overs even if the key comes up
   between them. Wheel notches also wait for reads, so three notches in
   such a frame give three presses. */
static void port_window_give_state(int from_read)
{
	const double now = port_window_clock();
	struct port_window_ticks clock = {0, 0, now};
	const struct port_window_ticks *ticks = from_read ? &clock : NULL;
	struct port_window_pad pad;
	const struct port_window_map *map;
	int i, wheel, seen, away;
	if (port_window_player.port < 0)
		return;
	clock.runs = port_window_level_ticks(&clock.count);
	port_window_forget();
	port_window_refresh_screen(from_read, now);
	seen = port_window_state_was_read();
	/* A removed pad cannot read a release before the next press. */
	if (port_window_player.beside && !port_gamepad_beside_there(port_window_player.port))
		for (i = 0; i < PORT_WINDOW_PRESSES; i++)
			port_window_player.presses[i].given = port_window_player.presses[i].shown = 0;
	port_window_player.given_to_read = from_read;
	away = port_window_player.game_read_at > 0 && now - port_window_player.game_read_at > PORT_WINDOW_AWAY;
	if (seen || from_read)
		port_window_player.game_read_at = now;
	for (i = 0; i < PORT_WINDOW_PRESSES; i++)
		port_window_show(&port_window_player.presses[i], seen, away, ticks);
	wheel = port_window_show_wheel(seen, ticks);
	memset(&pad, 0, sizeof(pad));
	/* The on-screen keyboard uses both triggers for cursor movement,
	   stick clicks for Shift and Start for Done. Keep its old bindings. */
	map = port_window_player.screen == PORT_WINDOW_PLAY || port_window_player.screen == PORT_WINDOW_TYPING ?
		&port_window_player.map : &port_window_player.menu;
	for (i = 0; i < map->count; i++)
		port_window_bind(&map->bindings[i], wheel, &pad);
	/* Scale only mouse motion mapped to look. Keys still take precedence
	   and port_window_stick limits each axis just as for a fast mouse. */
	if (port_window_player.zoomed_controller >= 0 && port_window_player.screen == PORT_WINDOW_PLAY &&
		port_window_player.zoomed_controller == port_window_keyboard_controller())
	{
		pad.axis[2] *= port_window_player.zoom_factor;
		pad.axis[3] *= port_window_player.zoom_factor;
	}
	/* Discard any unused turn so the view cannot jump after a menu or a load. */
	if (from_read)
	{
		port_window_player.turn_x = pad.turn[0];
		port_window_player.turn_y = pad.turn[1];
		port_window_player.moved_x = port_window_player.moved_y = 0;
	}
	port_window_hand_over(&pad, from_read);
}

/* the mouse's speed over its motion since the last sample, once that is long enough to
   measure */
static void port_window_sample(double now)
{
	const double elapsed = now - port_window_player.sampled_at;
	if (elapsed < PORT_WINDOW_SAMPLE)
		return;
	port_window_player.speed_x = port_window_player.motion_x / elapsed * port_window_player.sensitivity / PORT_WINDOW_FULL_SPEED;
	port_window_player.speed_y = port_window_player.motion_y / elapsed * port_window_player.sensitivity / PORT_WINDOW_FULL_SPEED;
	port_window_player.motion_x = port_window_player.motion_y = 0;
	port_window_player.sampled_at = now;
}

/* ---- the hand-overs ---- */

static void port_window_pads_away(void);

/* Unlocks after a hand-over. A gamepad that came into the keyboard's port with it (ALONE before)
   is silent too while another program is in front. */
static void port_window_given(int alone)
{
	const int joined = alone && port_window_player.beside;
	pthread_mutex_unlock(&port_window_player_lock);
	if (joined)
		port_window_pads_away();
}

void port_window_player_taken(int source, double now)
{
	int alone;
	pthread_mutex_lock(&port_window_player_lock);
	alone = !port_window_player.beside;
	/* not within a long frame: the game reads the speed of the last sample alone, so the
	   way the mouse had made before it would be lost. The sample of the frame's end, or of
	   the read, then has all of it */
	if (source != PORT_WINDOW_AT_ANSWER)
		port_window_sample(now);
	if (source != PORT_WINDOW_AT_READ && (now - port_window_player.port_read_at > PORT_WINDOW_READS_QUIET ||
		(port_window_player.beside && !port_gamepad_beside_there(port_window_player.port))))
		port_window_give_state(0);
	port_window_given(alone);
}

void port_window_player_read(void)
{
	int alone;
	pthread_mutex_lock(&port_window_player_lock);
	alone = !port_window_player.beside;
	port_window_give_state(1);
	port_window_player.port_read_at = port_window_clock();
	port_window_given(alone);
}

int port_window_player_port(void)
{
	int port;
	pthread_mutex_lock(&port_window_player_lock);
	port = port_window_player.port;
	pthread_mutex_unlock(&port_window_player_lock);
	return port;
}

int port_window_player_switches(void)
{
	int switches;
	pthread_mutex_lock(&port_window_player_lock);
	switches = port_window_player.switches;
	port_window_player.switches = 0;
	pthread_mutex_unlock(&port_window_player_lock);
	return switches;
}

/* The title can exchange controller numbers while the port stays put.
   Check the current assignment with the player lock held. */
static int port_window_has_mouse(int controller)
{
	return !port_window_player.ended && port_window_player.port >= 0 && controller == port_window_keyboard_controller();
}

int PORT_WINDOW_CALL port_window_mouse_aims(int port)
{
	int aims;
	pthread_mutex_lock(&port_window_player_lock);
	aims = port_window_player.mouse_aims && port_window_has_mouse(port);
	pthread_mutex_unlock(&port_window_player_lock);
	return aims;
}

int PORT_WINDOW_CALL port_window_mouse_turn(int controller, int zoomed, float *right, float *down)
{
	int aims = 0;
	pthread_mutex_lock(&port_window_player_lock);
	if (!port_window_player.mouse_aims)
	{
		/* The game has already read this picture's stick. */
		if (port_window_player.zoom_factor != 1.0 && port_window_has_mouse(controller))
			port_window_player.zoomed_controller = zoomed ? controller : -1;
	}
	else if (port_window_has_mouse(controller))
	{
		double sensitivity = port_window_player.sensitivity;
		if (zoomed && port_window_player.zoom_factor != 1.0)
			sensitivity *= port_window_player.zoom_factor;
		*right = (float)(port_window_player.turn_x * sensitivity * PORT_WINDOW_TURN);
		*down = (float)(port_window_player.turn_y * sensitivity * PORT_WINDOW_TURN);
		port_window_player.turn_x = port_window_player.turn_y = 0;
		aims = 1;
	}
	pthread_mutex_unlock(&port_window_player_lock);
	return aims;
}

/* ---- the focus and the capture ---- */

/* The two functions below pass the focus on to the backend and to the runtime, without the
   lock. On Windows it can change on the window's own thread during the call, and the calls
   for the old and the new focus can then arrive in either order. So each looks again after
   its call and repeats it until the last one fits the focus. */

/* the mouse held in the window while it has the focus, or let go */
static void port_window_capture(void)
{
	int on, done;
	pthread_mutex_lock(&port_window_player_lock);
	do
	{
		on = port_window_player.capture_wanted = port_window_player.focused && port_window_player.may_capture;
		pthread_mutex_unlock(&port_window_player_lock);
		done = port_window_backend_used()->capture(on);
		pthread_mutex_lock(&port_window_player_lock);
	}
	while (on != (port_window_player.focused && port_window_player.may_capture));
	port_window_player.captured = on && done;
	pthread_mutex_unlock(&port_window_player_lock);
	if (on && !done)
		port_window_note("the window library cannot capture the mouse here; its motion still reaches the "
			"game while the pointer is over the window");
}

/* the ports whose gamepads are to be silent now (lock held) */
static unsigned port_window_silent_ports(void)
{
	if (port_window_player.focused || !port_window_player.had_focus)
		return 0;
	return PORT_WINDOW_ALL_PORTS &
		~(port_window_player.port >= 0 && !port_window_player.beside ? 1u << port_window_player.port : 0);
}

/* Ask the runtime to silence the PC's gamepads when the window loses
   focus and restore them when it regains focus. A gamepad can reach
   several programs. Its buttons must act only in the one in front.
   Leave the window's own port out unless it shares a gamepad's port.
   This file releases the keys, and the key script keeps running.
   Keep the gamepads active until the window first gains focus. On a
   desktop without a keyboard, the window may never get focus and a
   gamepad may be the player's only control. */
static void port_window_pads_away(void)
{
	unsigned ports;
	if (!port_gamepad_away)
		return;
	pthread_mutex_lock(&port_window_player_lock);
	do
	{
		ports = port_window_silent_ports();
		pthread_mutex_unlock(&port_window_player_lock);
		port_gamepad_away(ports);
		pthread_mutex_lock(&port_window_player_lock);
	}
	while (ports != port_window_silent_ports());
	pthread_mutex_unlock(&port_window_player_lock);
}

void port_window_on_focus(int gained)
{
	int ended;
	pthread_mutex_lock(&port_window_player_lock);
	ended = port_window_player.ended;
	if (!ended)
	{
		port_window_player.focused = gained != 0;
		port_window_player.had_focus |= gained != 0;
		/* keys let go elsewhere never come back up here: nothing stays held */
		if (!gained)
		{
			port_window_let_go();
			memset(port_window_player.presses, 0, sizeof(port_window_player.presses));
			if (port_gamepad_release_keys)
				port_gamepad_release_keys(port_window_player.port);
		}
	}
	pthread_mutex_unlock(&port_window_player_lock);
	if (ended)
		return;
	port_window_pads_away();
	port_window_capture();
}

void port_window_player_end(void)
{
	pthread_mutex_lock(&port_window_player_lock);
	port_window_player.ended = 1;
	port_window_player.focused = 0;
	port_window_let_go();
	port_window_player.wheel_reads_down = port_window_player.wheel_reads_up = 0;
	port_window_give_state(0);
	pthread_mutex_unlock(&port_window_player_lock);
	port_window_pads_away();
	port_window_capture();
}

/* ---- the keys, the mouse and the wheel, as they come ---- */

void port_window_on_message_time(unsigned milliseconds)
{
	pthread_mutex_lock(&port_window_player_lock);
	port_window_player.message_time = milliseconds;
	port_window_player.message_timed = 1;
	pthread_mutex_unlock(&port_window_player_lock);
}

/* whether a key that goes down is the window's own, for the full screen (lock held) */
static int port_window_own_key(unsigned key)
{
	const struct port_window_press *presses = port_window_player.presses;
	return key == port_window_player.fullscreen_key || ((key == PORT_WINDOW_ENTER || key == PORT_WINDOW_KEYPAD_ENTER) &&
		(presses[PORT_WINDOW_LEFT_ALT].held || presses[PORT_WINDOW_RIGHT_ALT].held));
}

/* The window can be on a thread of its own. Only the count crosses to the device. */
static unsigned port_window_looks;

unsigned PORT_WINDOW_CALL port_window_look_presses(void)
{
	return __atomic_load_n(&port_window_looks, __ATOMIC_RELAXED);
}

void port_window_key(unsigned key, int down, int scripted)
{
	if (key >= PORT_WINDOW_KEYS)
		return;
	pthread_mutex_lock(&port_window_player_lock);
	if (!port_window_player.ended)
	{
		if (key == port_window_player.look_key)
		{
			if (down && !port_window_player.key_taken[key])
				__atomic_add_fetch(&port_window_looks, 1, __ATOMIC_RELAXED);
			port_window_player.key_taken[key] = down != 0;
		}
		else if (down && port_window_own_key(key))
		{
			/* port_window_on_switch checks for an odd number of requests after
			   events. The key is the window's until it comes up. */
			port_window_player.key_taken[key] = 1;
			port_window_player.switches++;
		}
		else if (port_window_player.key_taken[key])
		{
			if (!down)
				port_window_player.key_taken[key] = 0;
		}
		else
			port_window_pressed(&port_window_player.presses[key], down, scripted);
	}
	pthread_mutex_unlock(&port_window_player_lock);
}

/* whether the mouse is the window's now (lock held): only while the window has the
   focus. A window system also sends the motion and the wheel of a pointer that merely
   crosses a window in the background, and some presses there; the player is then at
   another window, and the game must not turn its view or change its weapon. (Keys
   normally come with the focus. The Windows backend simulates Escape if it
   thinks Ctrl+Escape took the focus.) scripted: a step of the key script, which counts with or
   without the focus. It is told with the step and not kept beside it, as the player's
   mouse may come on the window's own thread at the same moment */
static int port_window_mouse_counts(int scripted)
{
	return !port_window_player.ended && (port_window_player.focused || scripted);
}

void port_window_button(unsigned button, int down, int scripted)
{
	int recapture = 0;
	if (button >= PORT_WINDOW_BUTTONS)
		return;
	pthread_mutex_lock(&port_window_player_lock);
	/* (a button held as the focus went comes up without it) */
	if (!port_window_player.ended && (!down || port_window_mouse_counts(scripted)))
	{
		port_window_pressed(&port_window_player.presses[PORT_WINDOW_KEYS + button], down, scripted);
		/* a click in a focused window whose capture was let go or refused asks for it
		   again */
		recapture = down && port_window_player.focused && port_window_player.may_capture && !port_window_player.captured;
	}
	pthread_mutex_unlock(&port_window_player_lock);
	if (recapture)
		port_window_capture();
}

void port_window_moved(double dx, double dy, int scripted)
{
	pthread_mutex_lock(&port_window_player_lock);
	if (port_window_mouse_counts(scripted))
	{
		port_window_player.motion_x += dx;
		port_window_player.motion_y += dy;
		port_window_player.moved_x += dx;
		port_window_player.moved_y += dy;
	}
	pthread_mutex_unlock(&port_window_player_lock);
}

void port_window_wheel(int steps, int scripted)
{
	pthread_mutex_lock(&port_window_player_lock);
	if (port_window_mouse_counts(scripted))
	{
		steps += port_window_player.wheel_waiting;
		if (steps < -PORT_WINDOW_WHEEL_LIMIT)
			steps = -PORT_WINDOW_WHEEL_LIMIT;
		if (steps > PORT_WINDOW_WHEEL_LIMIT)
			steps = PORT_WINDOW_WHEEL_LIMIT;
		port_window_player.wheel_waiting = steps;
	}
	pthread_mutex_unlock(&port_window_player_lock);
}

void port_window_all_up(void)
{
	pthread_mutex_lock(&port_window_player_lock);
	port_window_let_go();
	pthread_mutex_unlock(&port_window_player_lock);
}

void port_window_on_key(unsigned key, int down)
{
	port_window_key(key, down, 0);
}

void port_window_on_button(unsigned button, int down)
{
	port_window_button(button, down, 0);
}

void port_window_on_motion(int dx, int dy)
{
	port_window_moved(dx, dy, 0);
}

void port_window_on_wheel(int steps)
{
	port_window_wheel(steps, 0);
}

/* ---- the opening, and what is told of it ---- */

#ifndef __ANDROID__
/* Connect the keyboard and mouse as a gamepad in the lowest free port.
   The caller holds the lock. If four gamepads are already connected,
   share the fourth port. HALO2_PORT_WINDOW_PLAYER=first asks to share
   the first port instead.

   A gamepad script takes precedence over both sharing rules. Connect
   its port here so the script finds it connected and keeps it when the
   game starts its input. Claim a free port for the keyboard or leave it
   disconnected if none is free. The runtime reserves the script's
   ports when the file opens. A port named later in a followed file
   may have to be shared (docs/scripts_and_counts.md,
   "A gamepad script beside the window").

   Register the window's call before a read for its port alone.
   The gamepad backends keep their own calls. */
static void port_window_plug_in(void)
{
	static const unsigned char nothing[8];
	const char *player = port_window_setting("HALO2_PORT_WINDOW_PLAYER");
	const int script_port = port_gamepad_script_port();
	port_window_player.script_port = script_port;
	if (script_port >= 0)
		port_gamepad_connect(script_port);
	port_window_player.beside = script_port < 0 && player && strcmp(player, "first") == 0;
	port_window_player.port = port_window_player.beside ? 0 : port_gamepad_claim();
	if (port_window_player.port < 0 && script_port < 0)
	{
		port_window_player.beside = 1;
		port_window_player.port = PORT_WINDOW_FOURTH;
		port_window_note(port_window_shares);
	}
	if (port_window_player.beside)
		port_gamepad_beside(port_window_player.port, 0, nothing, 0, 0, 0, 0);
	if (port_window_player.port >= 0)
		port_gamepad_port_calls(port_window_player.port, port_window_before_read);
}

/* Reads the maps and the script of keys, then tries to plug the window in as a gamepad. */
static void port_window_connect_controls(void)
{
	port_window_map_read(&port_window_player.map, &port_window_player.menu, port_window_player.fullscreen_key);
	for (int i = 0; i < port_window_player.map.count; i++)
		if (port_window_player.map.bindings[i].element >= PORT_WINDOW_FIRST_ACTION)
			port_window_player.uses_actions = 1;
	port_window_script_read();
	port_window_plug_in();
}
#else
/* Nothing to connect in the app: it hands on the pads, and there is no window that would be one. */
static void port_window_connect_controls(void) {}
#endif

void port_window_player_open(void)
{
	pthread_mutex_lock(&port_window_player_lock);
	port_window_connect_controls();
	port_window_player.sampled_at = port_window_clock();
	pthread_mutex_unlock(&port_window_player_lock);
	port_window_pads_away(); /* if the focus went before the port was known */
}

void port_window_player_status(struct port_window_status *status)
{
	pthread_mutex_lock(&port_window_player_lock);
	status->port = port_window_player.port;
	status->script_port = port_window_player.script_port;
	status->before_read = port_window_player.port >= 0;
	status->focused = port_window_player.focused;
	status->capture_wanted = port_window_player.capture_wanted;
	status->captured = port_window_player.captured;
	pthread_mutex_unlock(&port_window_player_lock);
}

void port_window_player_words(char *text, size_t room)
{
	const int port = port_window_player.port, script_port = port_window_player.script_port;
	char where[80] = "unplugged: the four gamepad ports are taken", script[60] = "";
	if (port >= 0)
		snprintf(where, sizeof(where), "as a gamepad in port %d", port + 1);
	if (script_port >= 0)
		snprintf(script, sizeof(script), " (port %d left to the gamepad script)", script_port + 1);
	snprintf(text, room, "keyboard and mouse map \"%s\" (%d bindings) %s%s", port_window_player.map.name,
		port_window_player.map.count, where, script);
}
