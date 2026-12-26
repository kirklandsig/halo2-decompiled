/* port/window/window_system_input.c: the keys and the mouse of the window on
   Windows (window_system.h), on their way to window_player.c.

   A key comes by its scan code, its place on the keyboard, and is given on as
   the USB HID usage that a map uses. The mouse's motion is the system's raw
   input, which the pointer's speed settings do not touch. While the game has
   the mouse, the pointer is hidden and held inside the window.

   What Windows does beside that, and what is done about it here: README.md,
   "What a real Windows PC does". */

#ifdef _WIN32

#include <stdlib.h>
#include <string.h>

#include "window_system.h"

/* the flags of one of the system's helps for the keyboard: the player uses it; its shortcut works; it asks first */
#define PORT_SYSTEM_HELP_ON 1u
#define PORT_SYSTEM_HELP_SHORTCUT 4u
#define PORT_SYSTEM_HELP_ASKS 8u
/* raw input: for raw_data; a mouse's report; and its flags: a place and not a motion, 0 to 65535 across the main
   display or across all of them */
#define PORT_SYSTEM_RAW_INPUT_DATA 0x10000003u
#define PORT_SYSTEM_RAW_MOUSE 0u
#define PORT_SYSTEM_ABSOLUTE 1u
#define PORT_SYSTEM_WHOLE_DESKTOP 2u
/* for metric: the main display's size, and that of all the displays */
#define PORT_SYSTEM_DISPLAY_WIDTH 0
#define PORT_SYSTEM_DISPLAY_HEIGHT 1
#define PORT_SYSTEM_DESKTOP_WIDTH 78
#define PORT_SYSTEM_DESKTOP_HEIGHT 79
#define PORT_SYSTEM_SCAN_OF_KEY 4u /* for map_key: a virtual key to its scan code, 0xe0 above an extended one */
#define PORT_SYSTEM_WHEEL_NOTCH 120
#define PORT_SYSTEM_HOLD_MS 250u   /* the pointer's hold is looked at this often */

/* virtual keys: the first word of a key's message */
enum
{
	PORT_SYSTEM_MOUSE_LEFT = 1, PORT_SYSTEM_MOUSE_RIGHT = 2, PORT_SYSTEM_PAUSE_KEY = 0x13, PORT_SYSTEM_ALT = 0x12,
	PORT_SYSTEM_LEFT_SHIFT = 0xa0, PORT_SYSTEM_RIGHT_SHIFT = 0xa1, PORT_SYSTEM_TEXT_KEY = 0xe7,
	PORT_SYSTEM_OWN_KEY = 0x5b /* the left one; the right one comes next */
};

/* one of the system's helps for the keyboard (sticky keys, toggle keys,
   filter keys): its size, its flags, and for the last its four times */
struct port_system_help
{
	uint32_t size, flags, times[4];
};

/* a mouse's report, after its header */
struct port_system_raw_input
{
	uint32_t type, size;
	void *device;
	uintptr_t wparam;
	uint16_t flags, unused;
	uint16_t button_flags, button_data;
	uint32_t raw_buttons;
	int32_t dx, dy;
	uint32_t extra;
};

static struct
{
	uint32_t message_time;
	/* one of the system's own loops is under way: a move, a sizing, a menu */
	int looping;
	/* the keys held, by the window's own messages: the left and the right shift key,
	   the left and the right control key */
	int shifts[2], controls[2];
	unsigned buttons; /* the mouse's buttons held, a bit each */
	int wheel_part;   /* the part of a wheel's notch turned so far */
	/* the last place that a mouse gave which reports places, in 65,535ths of a pixel,
	   and whether across all the displays; known: there is one */
	int64_t place_x, place_y;
	int place_known, place_desktop;
	/* the pointer is held and hidden; when its hold was last looked at. frame_press: a
	   press on the window's frame made it active, and hold_waits: the hold that was
	   asked for waits for the end of that press or of the system's loop */
	int hidden, frame_press, hold_waits;
	uint32_t hold_seen;
} port_system_input;

void port_system_message_from(uint32_t time)
{
	port_system_input.message_time = time;
	port_window_on_message_time((unsigned)time);
}

int port_system_is_looping(void)
{
	return port_system_input.looping;
}

void port_system_frame_pressed(void)
{
	port_system_input.frame_press = 1;
}

int port_system_hold_waits(void)
{
	return port_system_input.frame_press || port_system_input.hold_waits;
}

/* ---- the keys ---- */

/* the keys that this file knows by themselves, by their USB HID usages */
enum
{
	PORT_SYSTEM_ESCAPE = 41, PORT_SYSTEM_KEY_LEFT_CONTROL = 224, PORT_SYSTEM_KEY_LEFT_SHIFT = 225,
	PORT_SYSTEM_KEY_RIGHT_CONTROL = 228, PORT_SYSTEM_KEY_RIGHT_SHIFT = 229
};

/* a key's scan code (set 1, as the key messages give it) to its USB HID usage */
static const unsigned char port_system_keys[0x5a] = {
	0, 41, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 45, 46, 42, 43,      /* 0x00: escape, 1-0, minus, equals, backspace, tab */
	20, 26, 8, 21, 23, 28, 24, 12, 18, 19, 47, 48, 40, 224, 4, 22,      /* 0x10: q-p, brackets, enter, left control, a, s */
	7, 9, 10, 11, 13, 14, 15, 51, 52, 53, 225, 49, 29, 27, 6, 25,       /* 0x20: d-l, semicolon, apostrophe, grave, left shift, backslash, z-v */
	5, 17, 16, 54, 55, 56, 229, 85, 226, 44, 57, 58, 59, 60, 61, 62,    /* 0x30: b, n, m, comma, period, slash, right shift, keypad *, left alt, space, caps lock, f1-f5 */
	63, 64, 65, 66, 67, 72, 71, 95, 96, 97, 86, 92, 93, 94, 87, 89,     /* 0x40: f6-f10, pause, scroll lock, keypad 7-9, -, 4-6, +, 1 */
	90, 91, 98, 99, 70, 0, 100, 68, 69, 103};                           /* 0x50: keypad 2, 3, 0, period, print screen with alt, the key by a short left shift, f11, f12, keypad = */

/* the same for a code with the extended bit */
static unsigned port_system_extended_key(unsigned code)
{
	switch (code)
	{
	case 0x1c: return 88;  /* keypad enter */
	case 0x1d: return 228; /* right control */
	case 0x35: return 84;  /* keypad divide */
	case 0x36: return 229; /* right shift, as some layouts send it */
	case 0x37: return 70;  /* print screen */
	case 0x38: return 230; /* right alt */
	case 0x45: return 83;  /* num lock (its plain code is pause's) */
	case 0x46: return 72;  /* pause with control */
	case 0x47: return 74;  /* home */
	case 0x48: return 82;  /* up */
	case 0x49: return 75;  /* page up */
	case 0x4b: return 80;  /* left */
	case 0x4d: return 79;  /* right */
	case 0x4f: return 77;  /* end */
	case 0x50: return 81;  /* down */
	case 0x51: return 78;  /* page down */
	case 0x52: return 73;  /* insert */
	case 0x53: return 76;  /* delete */
	case 0x5b: return 227; /* left system key */
	case 0x5c: return 231; /* right system key */
	case 0x5d: return 101; /* menu key */
	default: return 0;
	}
}

/* the keys past the table: F13 to F24, and the extra keys of
   Japanese, Brazilian and Korean keyboards, numbered as the window library
   numbers them (the USB keyboard usages), so a map means the same key by
   both */
static unsigned port_system_far_key(unsigned code)
{
	if (code >= 0x64 && code <= 0x6e)
		return code - 0x64 + 104; /* f13 to f23 */
	switch (code)
	{
	case 0x70: return 136; /* katakana, hiragana */
	case 0x73: return 135; /* the key by the right shift (Japanese backslash, Brazilian slash) */
	case 0x76: return 115; /* f24 */
	case 0x79: return 138; /* henkan */
	case 0x7b: return 139; /* muhenkan */
	case 0x7d: return 137; /* yen */
	case 0x7e: return 133; /* the keypad's comma */
	default: return 0;
	}
}

/* whether a key is down, by the keys the system has given this window's
   thread: it says so also of a shift key for whose release it sends no
   message (0 without the system's call, which only a test takes away) */
static int port_system_is_down(int key)
{
	return port_system.key_now && (port_system.key_now(key) & 0x8000) != 0;
}

/* Many keyboard layouts have a right alt key that types third signs. The
   system sends such a press as two: a left control key nobody pressed,
   then the right alt key, of the same time. The first is left out, or the
   key would press whatever the map gives the left control key. */
static int port_system_made_up_control(void)
{
	struct port_system_message next;
	return port_system.peek(&next, NULL, PORT_SYSTEM_KEYS_FIRST, PORT_SYSTEM_KEYS_LAST, 0) &&
		(next.message == PORT_SYSTEM_KEY_DOWN || next.message == PORT_SYSTEM_KEY_UP ||
			next.message == PORT_SYSTEM_ALT_KEY_DOWN || next.message == PORT_SYSTEM_ALT_KEY_UP) &&
		next.wparam == PORT_SYSTEM_ALT && (next.lparam & (1 << 24)) && next.time == port_system_input.message_time;
}

/* The two shift keys held at once: the system sends no message for the
   first of them let go, and one for the last. Once one of the two is up
   (at each turn of the events), or a release came, the state of the keys
   now decides. A release the keys' state does not show (a key made by
   another program) is taken as its message says. */
static void port_system_check_shifts(void)
{
	int left, right;
	if (!port_system_input.shifts[0] || !port_system_input.shifts[1])
		return;
	left = port_system_is_down(PORT_SYSTEM_LEFT_SHIFT);
	right = port_system_is_down(PORT_SYSTEM_RIGHT_SHIFT);
	if (left == right)
		return;
	port_system_input.shifts[left ? 1 : 0] = 0;
	port_window_on_event();
	port_window_on_key(left ? PORT_SYSTEM_KEY_RIGHT_SHIFT : PORT_SYSTEM_KEY_LEFT_SHIFT, 0);
}

/* the shift keys that are down as the window gets the keys (the focus
   gained, the system's loop over): the game has neither until its next
   press, but the system says nothing of the first of two let go, whichever
   of them the window saw pressed */
static void port_system_shifts_now(void)
{
	port_system_input.shifts[0] = port_system_is_down(PORT_SYSTEM_LEFT_SHIFT);
	port_system_input.shifts[1] = port_system_is_down(PORT_SYSTEM_RIGHT_SHIFT);
}

/* a key's message: LPARAM has the scan code, the extended bit, and whether it was down before */
static void port_system_key(uintptr_t virtual_key, intptr_t lparam, int down)
{
	unsigned code = (unsigned)(lparam >> 16) & 0xff, key;
	int extended = (lparam & (1 << 24)) != 0;
	if (down && (lparam & (1 << 30)))
		return; /* held: a repeat */
	if (down && port_system_input.looping)
		return; /* the loop's: its release may be the loop's too */
	if (down)
		port_system_player_is_here();
	if (virtual_key == PORT_SYSTEM_TEXT_KEY)
		return; /* a sign another program types: its code is the sign's */
	if (!code && virtual_key && port_system.map_key)
	{
		/* a key made with no scan code (a keyboard on the screen, a
		   remote desktop, a tool that gives a button a key) */
		unsigned full = port_system.map_key((uint32_t)virtual_key, PORT_SYSTEM_SCAN_OF_KEY);
		code = virtual_key == PORT_SYSTEM_PAUSE_KEY ? 0x45 : full & 0xff;
		extended = virtual_key != PORT_SYSTEM_PAUSE_KEY && (full >> 8) == 0xe0;
	}
	if (code == 0x1d && !extended && port_system_made_up_control())
		return;
	key = extended ? port_system_extended_key(code) : code < sizeof(port_system_keys) ? port_system_keys[code] :
		port_system_far_key(code);
	if (!key)
		return;
	port_window_on_key(key, down);
	if (key == PORT_SYSTEM_KEY_LEFT_SHIFT || key == PORT_SYSTEM_KEY_RIGHT_SHIFT)
		port_system_input.shifts[key == PORT_SYSTEM_KEY_RIGHT_SHIFT] = down;
	if (key == PORT_SYSTEM_KEY_LEFT_CONTROL || key == PORT_SYSTEM_KEY_RIGHT_CONTROL)
		port_system_input.controls[key == PORT_SYSTEM_KEY_RIGHT_CONTROL] = down;
}

/* ---- the system's shortcuts ---- */

/* The system's own shortcuts on keys the default map gives the game. Five
   presses of a shift key in a row (walk) bring the question whether to
   turn the sticky keys on, eight seconds of the right one or five of num
   lock those of the other two helps: the question takes the focus in the
   middle of a fight. While the window has the focus the shortcut of each
   help the player does not use is off, for this session alone (nothing is
   written to the player's profile), and it is put back as the focus goes
   or the program ends. A help that is on is the player's need: left as
   it is. */
static const struct
{
	uint32_t get, set, size;
} port_system_help_kinds[3] = {{0x3a, 0x3b, 8}, {0x34, 0x35, 8}, {0x32, 0x33, 24}};
static struct port_system_help port_system_help_before[3];
static int port_system_help_changed[3];

static void port_system_put_helps_back(void)
{
	int i;
	for (i = 0; i < 3; i++)
		if (__atomic_exchange_n(&port_system_help_changed[i], 0, __ATOMIC_ACQ_REL))
			port_system.parameter(port_system_help_kinds[i].set, port_system_help_kinds[i].size,
				&port_system_help_before[i], 0);
}

static void port_system_put_helps_away(void)
{
	static int at_exit;
	int i;
	for (i = 0; i < 3; i++)
	{
		struct port_system_help help;
		memset(&help, 0, sizeof(help));
		help.size = port_system_help_kinds[i].size;
		if (port_system_help_changed[i] || !port_system.parameter(port_system_help_kinds[i].get, help.size, &help, 0) ||
			(help.flags & PORT_SYSTEM_HELP_ON) || !(help.flags & PORT_SYSTEM_HELP_SHORTCUT))
			continue;
		port_system_help_before[i] = help;
		help.flags &= ~(PORT_SYSTEM_HELP_SHORTCUT | PORT_SYSTEM_HELP_ASKS);
		if (port_system.parameter(port_system_help_kinds[i].set, help.size, &help, 0))
			__atomic_store_n(&port_system_help_changed[i], 1, __ATOMIC_RELEASE);
	}
	if (!at_exit)
		at_exit = atexit(port_system_put_helps_back) == 0;
}

/* Control with escape opens the system's start menu, and no window hears
   of the escape: start pressed while crouched would leave the game
   running, without the player. What the window does see is that its focus
   goes while the control key is held. The game then gets the press of
   start that the system kept, and pauses behind the menu. Not with alt or
   the system's own key down: the player goes to another program. (No
   routine is asked for with every key of the desktop for this: a virus
   scanner may take a program that has one for a thief of passwords.) */
static int port_system_start_kept(void)
{
	return (port_system_input.controls[0] || port_system_input.controls[1]) && !port_system_input.looping &&
		!port_system_is_down(PORT_SYSTEM_ALT) && !port_system_is_down(PORT_SYSTEM_OWN_KEY) &&
		!port_system_is_down(PORT_SYSTEM_OWN_KEY + 1);
}

/* ---- the mouse ---- */

/* A mouse whose reports are places (a remote desktop, a virtual machine, a
   tablet): the motion is the way from the last place to this one, in the
   pixels of the displays they go across; what is less than a pixel waits
   for the next. */
static void port_system_absolute(const struct port_system_raw_input *input)
{
	int desktop = (input->flags & PORT_SYSTEM_WHOLE_DESKTOP) != 0, dx = 0, dy = 0;
	int width = port_system.metric(desktop ? PORT_SYSTEM_DESKTOP_WIDTH : PORT_SYSTEM_DISPLAY_WIDTH);
	int height = port_system.metric(desktop ? PORT_SYSTEM_DESKTOP_HEIGHT : PORT_SYSTEM_DISPLAY_HEIGHT);
	int64_t x = (int64_t)input->dx * width, y = (int64_t)input->dy * height;
	if (width <= 0 || height <= 0)
		return;
	if (port_system_input.place_known && desktop == port_system_input.place_desktop)
	{
		dx = (int)((x - port_system_input.place_x) / 65535);
		dy = (int)((y - port_system_input.place_y) / 65535);
		port_system_input.place_x += (int64_t)dx * 65535;
		port_system_input.place_y += (int64_t)dy * 65535;
	}
	else
	{
		port_system_input.place_x = x;
		port_system_input.place_y = y;
		port_system_input.place_known = 1;
		port_system_input.place_desktop = desktop;
	}
	if (dx || dy)
	{
		port_window_on_event();
		port_window_on_motion(dx, dy);
	}
}

/* the mouse's motion as raw input */
static void port_system_motion_came(void *handle)
{
	struct port_system_raw_input input;
	uint32_t size = sizeof(input);
	if (port_system.raw_data(handle, PORT_SYSTEM_RAW_INPUT_DATA, &input, &size, 16) == (uint32_t)-1 ||
		input.type != PORT_SYSTEM_RAW_MOUSE || port_system_input.looping)
		return;
	if (input.flags & PORT_SYSTEM_ABSOLUTE)
		port_system_absolute(&input);
	else if (input.dx || input.dy)
	{
		port_window_on_event();
		port_window_on_motion(input.dx, input.dy);
	}
}

/* A button of the mouse: while any is held the mouse's messages stay the
   window's wherever the pointer goes, so a release outside it is not lost
   (the pointer is not always held inside: HALO2_PORT_WINDOW_CAPTURE=0). */
static void port_system_button(unsigned button, int down)
{
	unsigned before = port_system_input.buttons;
	port_window_on_event();
	if (down && port_system_input.looping)
		return;
	if (down)
	{
		port_system_input.buttons |= 1u << button;
		port_system_player_is_here();
	}
	else
		port_system_input.buttons &= ~(1u << button);
	if (!before && port_system_input.buttons && port_system.take_mouse)
		port_system.take_mouse(port_system_window);
	else if (before && !port_system_input.buttons && port_system.leave_mouse)
		port_system.leave_mouse();
	port_window_on_button(button, down);
}

/* a fine wheel or a touch pad gives parts of a notch, which add up; a turn the other way
   starts again */
static void port_system_wheel_came(int turned)
{
	int steps;
	if ((turned > 0) != (port_system_input.wheel_part > 0))
		port_system_input.wheel_part = 0;
	port_system_input.wheel_part += turned;
	steps = port_system_input.wheel_part / PORT_SYSTEM_WHEEL_NOTCH;
	port_system_input.wheel_part -= steps * PORT_SYSTEM_WHEEL_NOTCH;
	if (steps)
		port_window_on_wheel(steps);
}

/* ---- the pointer's hold ---- */

/* The window's inside, on the desktop; 0 when it has none (minimised, or
   cut to its frame). */
static int port_system_inside(struct port_system_rect *rect)
{
	struct port_system_point corner[2];
	if (!port_system.client(port_system_window, rect) || rect->right <= rect->left || rect->bottom <= rect->top)
		return 0;
	corner[0].x = rect->left;
	corner[0].y = rect->top;
	corner[1].x = rect->right;
	corner[1].y = rect->bottom;
	port_system.to_screen(port_system_window, &corner[0]);
	port_system.to_screen(port_system_window, &corner[1]);
	rect->left = corner[0].x;
	rect->top = corner[0].y;
	rect->right = corner[1].x;
	rect->bottom = corner[1].y;
	return 1;
}

/* a window with no inside gives the pointer the whole desktop: held in no
   room at all it could not reach the window's frame to make it larger */
static void port_system_clip_to_window(void)
{
	struct port_system_rect rect;
	port_system.clip(port_system_inside(&rect) ? &rect : NULL);
}

void port_system_hold_follows(void)
{
	if (port_system_input.hidden)
		port_system_clip_to_window();
}

int port_system_hold(int on)
{
	/* the player has the window by its title bar or frame: the pointer
	   held inside now would pull the window along with it */
	port_system_input.hold_waits = on && (port_system_input.frame_press || port_system_input.looping);
	if (port_system_input.hold_waits)
		return 1;
	if (on)
	{
		port_system_clip_to_window();
		if (!port_system_input.hidden)
			port_system.show_cursor(0);
		port_system_input.hidden = 1;
	}
	else
	{
		port_system.clip(NULL);
		if (port_system_input.hidden)
			port_system.show_cursor(1);
		port_system_input.hidden = 0;
	}
	return 1;
}

/* The pointer has one room for all programs: another one's call, or the
   system's own when a window of its own came up, takes the window's hold
   off without a word. Looked at a few times a second, and put back. */
static void port_system_keep_hold(uint32_t now)
{
	struct port_system_rect held, wanted;
	if (!port_system_input.hidden || !port_system.clip_now || now - port_system_input.hold_seen < PORT_SYSTEM_HOLD_MS)
		return;
	port_system_input.hold_seen = now;
	if (port_system_inside(&wanted) && port_system.clip_now(&held) &&
		(held.left != wanted.left || held.top != wanted.top || held.right != wanted.right ||
			held.bottom != wanted.bottom))
		port_system.clip(&wanted);
}

/* The end of a press on the window's frame that made it active, or of the
   system's own loop: the pointer held now, if it was asked for
   meanwhile. */
static void port_system_end_frame_press(void)
{
	if ((!port_system_input.frame_press && !port_system_input.hold_waits) || port_system_input.looping ||
		port_system_is_down(PORT_SYSTEM_MOUSE_LEFT) || port_system_is_down(PORT_SYSTEM_MOUSE_RIGHT))
		return;
	port_system_input.frame_press = 0;
	if (port_system_input.hold_waits)
		port_system_hold(1);
}

/* ---- what the window tells ---- */

/* the focus gone: what was under way with it is over */
static void port_system_let_input_go(void)
{
	if (port_system_input.buttons && port_system.leave_mouse)
		port_system.leave_mouse();
	port_system_input.buttons = 0;
	port_system_input.shifts[0] = port_system_input.shifts[1] = 0;
	port_system_input.wheel_part = 0;
	port_system_input.place_known = 0;
	port_system_input.frame_press = 0;
}

/* the window got the keyboard's focus, or lost it. The start menu's key that was kept back
   (port_system_start_kept) is Escape to the game: it pauses behind the menu */
void port_system_focus_came(int gained)
{
	const int start = !gained && port_system_start_kept();
	if (gained)
	{
		port_system_shifts_now();
		port_system_put_helps_away();
	}
	else
	{
		port_system_let_input_go();
		port_system_put_helps_back();
	}
	port_window_on_focus(gained);
	port_system_input.controls[0] = port_system_input.controls[1] = 0;
	if (start)
	{
		port_window_on_key(PORT_SYSTEM_ESCAPE, 1);
		port_window_on_key(PORT_SYSTEM_ESCAPE, 0);
	}
}

/* The system's own loop begins or ends: the window held by its title bar
   or a border, or its system menu open. The loop takes the keys and the
   mouse for itself, and a release it took is never told, so the game's
   keys and buttons are let go as it begins and again as it ends (a key
   still down then counts from its next press); and the pointer is the
   player's until it ends. The mouse's messages are not given back here:
   the loop has them by now, and would end. */
void port_system_loop(int on)
{
	if (on == port_system_input.looping)
		return;
	if (on && port_system_input.hidden)
	{
		port_system_hold(0);
		port_system_input.hold_waits = 1;
	}
	port_system_input.looping = on;
	port_system_input.buttons = 0;
	port_system_input.shifts[0] = port_system_input.shifts[1] = 0;
	port_system_input.wheel_part = 0;
	port_system_input.place_known = 0;
	if (!on)
		port_system_shifts_now();
	port_window_on_loop(on);
}

/* a key's or the mouse's message: 1 with the answer to it in *ANSWER, or 0 when the
   system is to do its own part too */
int port_system_input_came(uint32_t message, uintptr_t wparam, intptr_t lparam, intptr_t *answer)
{
	*answer = 0;
	switch (message)
	{
	case PORT_SYSTEM_KEY_DOWN:
	case PORT_SYSTEM_KEY_UP:
		port_window_on_event();
		port_system_key(wparam, lparam, message == PORT_SYSTEM_KEY_DOWN);
		return 1;
	case PORT_SYSTEM_ALT_KEY_DOWN:
	case PORT_SYSTEM_ALT_KEY_UP:
		/* the key, then the system's own use of it (Alt+F4 closes) */
		port_window_on_event();
		port_system_key(wparam, lparam, message == PORT_SYSTEM_ALT_KEY_DOWN);
		return 0;
	case PORT_SYSTEM_INPUT:
		port_system_motion_came((void *)lparam);
		return 0;
	case PORT_SYSTEM_LEFT_DOWN:
	case PORT_SYSTEM_LEFT_UP:
		port_system_button(1, message == PORT_SYSTEM_LEFT_DOWN);
		return 1;
	case PORT_SYSTEM_MIDDLE_DOWN:
	case PORT_SYSTEM_MIDDLE_UP:
		port_system_button(2, message == PORT_SYSTEM_MIDDLE_DOWN);
		return 1;
	case PORT_SYSTEM_RIGHT_DOWN:
	case PORT_SYSTEM_RIGHT_UP:
		port_system_button(3, message == PORT_SYSTEM_RIGHT_DOWN);
		return 1;
	case PORT_SYSTEM_SIDE_DOWN:
	case PORT_SYSTEM_SIDE_UP:
		port_system_button(((wparam >> 16) & 0xffff) == 2 ? 5 : 4, message == PORT_SYSTEM_SIDE_DOWN);
		*answer = 1; /* (what the system asks for these two) */
		return 1;
	case PORT_SYSTEM_WHEEL:
		port_window_on_event();
		port_system_wheel_came((int16_t)((wparam >> 16) & 0xffff));
		return 1;
	}
	return 0;
}

void port_system_input_turn(void)
{
	port_system_check_shifts();
	port_system_end_frame_press();
	port_system_keep_hold(port_system_now());
}

#endif
