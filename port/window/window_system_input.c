/* port/window/window_system_input.c: turns Windows keyboard and mouse
   messages into input for window_player.c. Start at port_system_input_came
   for individual messages. port_system_focus_came handles changes of focus
   and the Windows accessibility shortcuts. port_system_input_turn checks
   for missed Shift releases and restores the pointer's hold when it can.
   window_system.h declares the calls shared with the other Windows files.

   A key comes by its scan code, its place on the keyboard, and is given on as
   a USB key number (HID usage) in the gamepad map. The mouse's motion is
   the system's raw input, which the pointer's speed settings do not touch.
   While the game has the mouse, the pointer is hidden and held inside the window.

   What Windows does beside that, and what is done about it here: docs/desktops.md,
   "What a real Windows PC does". */

#ifdef _WIN32

#include <stdlib.h>
#include <string.h>

#include "window_system.h"

/* A help is one of the accessibility features of Windows for the keyboard: sticky keys, toggle keys or filter keys.
   Its flags: the player uses it; its shortcut works; it asks first */
#define PORT_SYSTEM_HELP_ON 1u
#define PORT_SYSTEM_HELP_SHORTCUT 4u
#define PORT_SYSTEM_HELP_ASKS 8u
/* raw input: for raw_data; a mouse's report; and its flags: a place and not a motion, 0 to 65535 across the main
   display or across all of them */
#define PORT_SYSTEM_RAW_INPUT_DATA 0x10000003u
#define PORT_SYSTEM_RAW_MOUSE 0u
#define PORT_SYSTEM_ABSOLUTE 1u
#define PORT_SYSTEM_WHOLE_DESKTOP 2u
/* the second word of a key's message: an extended key; one that was down before */
#define PORT_SYSTEM_EXTENDED (1 << 24)
#define PORT_SYSTEM_WAS_DOWN (1 << 30)
#define PORT_SYSTEM_SCAN_OF_KEY 4u /* for map_key: a virtual key to its scan code, 0xe0 above an extended one */
#define PORT_SYSTEM_ABSOLUTE_MAX 65535 /* last position along either axis in an absolute mouse report */
#define PORT_SYSTEM_WHEEL_NOTCH 120
#define PORT_SYSTEM_HOLD_MS 250u   /* the pointer's hold is looked at this often */

/* virtual keys: the first word of a key's message */
enum
{
	PORT_SYSTEM_MOUSE_LEFT = 1, PORT_SYSTEM_MOUSE_RIGHT = 2, PORT_SYSTEM_PAUSE_KEY = 0x13, PORT_SYSTEM_ALT = 0x12,
	PORT_SYSTEM_LEFT_SHIFT = 0xa0, PORT_SYSTEM_RIGHT_SHIFT = 0xa1, PORT_SYSTEM_TEXT_KEY = 0xe7,
	PORT_SYSTEM_LEFT_WINDOWS_KEY = 0x5b /* the right Windows key comes next */
};

/* one of the system's helps for the keyboard (sticky keys, toggle keys,
   filter keys): its size, its flags, and for the last its four times */
struct port_system_help
{
	uint32_t size, flags, times[4];
};

/* A raw mouse report including its header. The mouse data starts at flags. */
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
	/* The left and right Shift and Ctrl keys held. The window tracks them by their messages.
	   It also checks both Shift keys with Windows. */
	int shifts[2], controls[2];
	unsigned buttons; /* the mouse's buttons held, a bit each */
	int wheel_part;   /* the part of a wheel's notch turned so far */
	/* For absolute motion, the position accounted for so far, in 1/65535 of a pixel.
	   place_known marks a valid position. place_desktop selects all displays or just the main one. */
	int64_t place_x, place_y;
	int place_known, place_desktop;
	/* the pointer is held and hidden; when its hold was last looked at. frame_press: a
	   press on the window's frame made it active, and hold_waits: the hold that was
	   asked for waits for the end of that press or of the system's loop */
	int hidden, frame_press, hold_waits;
	uint32_t hold_seen;
	/* under Wine: a change to full screen or back is under way, or the desktop still has PORT_SYSTEM_CHANGE_MS for
	   it. A hold waits for that too. CHANGED_AT: when the change ended, 0 while it goes on */
	int changing;
	uint32_t changed_at;
	/* under Wine, whether the desktop holds the pointer when it is asked to (port_system_motion_counts); the last
	   mouse report the filter sees, and when the pointer was last taken again */
	int surely_held;
	struct port_system_rect held_in; /* the window's inside at the last look */
	uint32_t moved_at, retaken_at;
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

/* and by their scan codes: a control key, the right one with the extended bit; pause,
   which with that bit is num lock */
#define PORT_SYSTEM_CONTROL_SCAN 0x1d
#define PORT_SYSTEM_PAUSE_SCAN 0x45

/* a key's scan code (set 1, as the key messages give it) to its USB HID usage */
static const unsigned char port_system_keys[0x5a] = {
	/* 0x00: unused, escape, 1-0, minus, equals, backspace, tab */
	0, 41, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 45, 46, 42, 43,
	/* 0x10: q-p, brackets, enter, left control, a, s */
	20, 26, 8, 21, 23, 28, 24, 12, 18, 19, 47, 48, 40, 224, 4, 22,
	/* 0x20: d-l, semicolon, apostrophe, grave, left shift, backslash, z-v */
	7, 9, 10, 11, 13, 14, 15, 51, 52, 53, 225, 49, 29, 27, 6, 25,
	/* 0x30: b, n, m, comma, period, slash, right shift, keypad *, left alt, space, caps lock, f1-f5 */
	5, 17, 16, 54, 55, 56, 229, 85, 226, 44, 57, 58, 59, 60, 61, 62,
	/* 0x40: f6-f10, pause, scroll lock, keypad 7-9, -, 4-6, +, 1 */
	63, 64, 65, 66, 67, 72, 71, 95, 96, 97, 86, 92, 93, 94, 87, 89,
	/* 0x50: keypad 2, 3, 0, period, alt+print screen, unused, key by a short left shift, f11, f12, keypad = */
	90, 91, 98, 99, 70, 0, 100, 68, 69, 103};

/* the same for a code with the extended bit */
static unsigned port_system_extended_key(unsigned code)
{
	switch (code)
	{
	case 0x1c: return 88;  /* keypad enter */
	case PORT_SYSTEM_CONTROL_SCAN: return PORT_SYSTEM_KEY_RIGHT_CONTROL;
	case 0x35: return 84;  /* keypad divide */
	case 0x36: return PORT_SYSTEM_KEY_RIGHT_SHIFT; /* on some layouts */
	case 0x37: return 70;  /* print screen */
	case 0x38: return 230; /* right alt */
	case PORT_SYSTEM_PAUSE_SCAN: return 83;  /* num lock (its plain code is pause's) */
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

/* the keys past the table: F13 to F24, and the extra keys of Japanese and
   Brazilian keyboards, numbered as the window library numbers them (the USB
   keyboard usages), so a map means the same key by both */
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

/* Return 1 if Windows reports the key down on this window's thread.
   Windows can report a Shift key up without sending a release message.
   Return 0 if the call is unavailable. Only a test removes it. */
static int port_system_is_down(int key)
{
	return port_system.key_now && (port_system.key_now(key) & 0x8000) != 0;
}

/* Detects the extra left Ctrl that Windows sends before right Alt on some
   keyboard layouts. Return 1 if the next keyboard message is for right Alt
   and has the same timestamp as the current Ctrl message. The caller skips
   that Ctrl message so it cannot trigger a game action. */
static int port_system_made_up_control(void)
{
	struct port_system_message next;
	return port_system.peek(&next, NULL, PORT_SYSTEM_KEYS_FIRST, PORT_SYSTEM_KEYS_LAST, PORT_SYSTEM_LEAVE) &&
		(next.message == PORT_SYSTEM_KEY_DOWN || next.message == PORT_SYSTEM_KEY_UP ||
			next.message == PORT_SYSTEM_ALT_KEY_DOWN || next.message == PORT_SYSTEM_ALT_KEY_UP) &&
		next.wparam == PORT_SYSTEM_ALT && (next.lparam & PORT_SYSTEM_EXTENDED) && next.time == port_system_input.message_time;
}

/* Sends the game the first Shift release that Windows can omit when both keys are down.
   The release is missing if the window still tracks both keys but Windows reports just one down.
   A release message from another program still counts even when the system's key state
   does not reflect it. */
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

/* Record which Shift keys Windows reports as down without sending
   presses to the game. Do this when the window gains focus or a Windows
   loop ends. The game waits for a new press. We need to track both keys
   because Windows can omit the first release when both are down, even
   if the window saw only one press. */
static void port_system_shifts_now(void)
{
	port_system_input.shifts[0] = port_system_is_down(PORT_SYSTEM_LEFT_SHIFT);
	port_system_input.shifts[1] = port_system_is_down(PORT_SYSTEM_RIGHT_SHIFT);
}

/* Translate a Windows key press or release to the key number the gamepad
   map uses and pass it to window_player.c. Keep track of Shift and Ctrl.
   LPARAM holds the scan code, the extended bit and the previous key state. */
static void port_system_key(uintptr_t virtual_key, intptr_t lparam, int down)
{
	unsigned code = (unsigned)(lparam >> 16) & 0xff, key;
	int extended = (lparam & PORT_SYSTEM_EXTENDED) != 0;
	if (down && (lparam & PORT_SYSTEM_WAS_DOWN))
		return; /* held: a repeat */
	if (down && port_system_input.looping)
		return; /* pressed during a system loop, which may take the release too */
	if (down)
		port_system_player_is_here();
	if (virtual_key == PORT_SYSTEM_TEXT_KEY)
		return; /* a character another program types: the code is the character's, not a key's */
	if (!code && virtual_key && port_system.map_key)
	{
		/* a key made with no scan code (a keyboard on the screen, a
		   remote desktop, a tool that gives a button a key) */
		unsigned full = port_system.map_key((uint32_t)virtual_key, PORT_SYSTEM_SCAN_OF_KEY);
		code = virtual_key == PORT_SYSTEM_PAUSE_KEY ? PORT_SYSTEM_PAUSE_SCAN : full & 0xff;
		extended = virtual_key != PORT_SYSTEM_PAUSE_KEY && (full >> 8) == 0xe0;
	}
	if (code == PORT_SYSTEM_CONTROL_SCAN && !extended && port_system_made_up_control())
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

/* Five presses of Shift (walk), holding right Shift for eight seconds or
   holding Num Lock for five can open a prompt that takes the game's focus.
   While the window has focus, disable the shortcuts for accessibility
   features that are off. Leave enabled features alone. Restore the
   shortcuts on focus loss or exit without changing the player's profile.
   For each of the three (sticky, toggle and filter keys): what parameter is
   asked for to read and to write it, and the size of what it reads. */
static const struct
{
	uint32_t get, set, size;
} port_system_help_kinds[] = {
	{0x3a, 0x3b, offsetof(struct port_system_help, times)}, /* sticky keys */
	{0x34, 0x35, offsetof(struct port_system_help, times)}, /* toggle keys */
	{0x32, 0x33, sizeof(struct port_system_help)}           /* filter keys */
};
enum { PORT_SYSTEM_HELP_COUNT = sizeof(port_system_help_kinds) / sizeof(port_system_help_kinds[0]) };
static struct port_system_help port_system_help_before[PORT_SYSTEM_HELP_COUNT];
static int port_system_help_changed[PORT_SYSTEM_HELP_COUNT];

/* Restore each saved setting once, even if focus loss and exit coincide. */
static void port_system_restore_shortcuts(void)
{
	int i;
	for (i = 0; i < PORT_SYSTEM_HELP_COUNT; i++)
		if (__atomic_exchange_n(&port_system_help_changed[i], 0, __ATOMIC_ACQ_REL))
			port_system.parameter(port_system_help_kinds[i].set, port_system_help_kinds[i].size,
				&port_system_help_before[i], 0);
}

/* Save and disable active shortcuts only for features the player has turned off. */
static void port_system_disable_unused_shortcuts(void)
{
	static int at_exit;
	int i;
	for (i = 0; i < PORT_SYSTEM_HELP_COUNT; i++)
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
		at_exit = atexit(port_system_restore_shortcuts) == 0;
}

/* Infers from focus loss with Ctrl held whether Windows took Escape for its Start menu.
   The game needs Escape to pause behind the menu. This excludes move, resize and menu loops
   and switches with Alt or a Windows key, and avoids monitoring keystrokes in other programs.
   A virus scanner can mistake a desktop-wide keyboard hook for a keylogger. */
static int port_system_start_kept(void)
{
	return (port_system_input.controls[0] || port_system_input.controls[1]) && !port_system_input.looping &&
		!port_system_is_down(PORT_SYSTEM_ALT) && !port_system_is_down(PORT_SYSTEM_LEFT_WINDOWS_KEY) &&
		!port_system_is_down(PORT_SYSTEM_LEFT_WINDOWS_KEY + 1);
}

/* ---- the mouse ---- */

/* Count and pass on one event only when the mouse moved. */
static void port_system_report_motion(int dx, int dy)
{
	if (dx || dy)
	{
		port_window_on_event();
		port_window_on_motion(dx, dy);
	}
}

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
		dx = (int)((x - port_system_input.place_x) / PORT_SYSTEM_ABSOLUTE_MAX);
		dy = (int)((y - port_system_input.place_y) / PORT_SYSTEM_ABSOLUTE_MAX);
		port_system_input.place_x += (int64_t)dx * PORT_SYSTEM_ABSOLUTE_MAX;
		port_system_input.place_y += (int64_t)dy * PORT_SYSTEM_ABSOLUTE_MAX;
	}
	else
	{
		port_system_input.place_x = x;
		port_system_input.place_y = y;
		port_system_input.place_known = 1;
		port_system_input.place_desktop = desktop;
	}
	port_system_report_motion(dx, dy);
}

static int port_system_motion_counts(const struct port_system_raw_input *input);

/* Read a raw mouse report and pass its motion to the game. Ignore other
   devices, reports during a Windows loop and motion that fails the Wine
   check. Convert absolute positions to motion before passing them on. */
static void port_system_motion_came(void *handle)
{
	struct port_system_raw_input input;
	uint32_t size = sizeof(input);
	if (port_system.raw_data(handle, PORT_SYSTEM_RAW_INPUT_DATA, &input, &size,
			offsetof(struct port_system_raw_input, flags)) == (uint32_t)-1 ||
		input.type != PORT_SYSTEM_RAW_MOUSE || port_system_input.looping || !port_system_motion_counts(&input))
		return;
	if (input.flags & PORT_SYSTEM_ABSOLUTE)
		port_system_absolute(&input);
	else
		port_system_report_motion(input.dx, input.dy);
}

/* Windows numbers the side buttons separately. The gamepad map numbers
   all mouse buttons together, as in window_backend.h. */
#define PORT_SYSTEM_SECOND_SIDE_BUTTON 2
enum
{
	PORT_SYSTEM_MAP_LEFT = 1, PORT_SYSTEM_MAP_MIDDLE, PORT_SYSTEM_MAP_RIGHT,
	PORT_SYSTEM_MAP_FIRST_SIDE, PORT_SYSTEM_MAP_SECOND_SIDE
};

/* Pass a mouse button's press or release to window_player.c. Leave out a
   press during a system loop.
   While any button is held the mouse's messages stay the window's wherever
   the pointer goes, so a release outside it is not lost (the pointer is not
   always held inside: HALO2_PORT_WINDOW_CAPTURE=0). */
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

/* Pass whole notches of the wheel to window_player.c. A fine wheel or a touch pad gives
   parts of a notch, which add up. A turn the other way starts again. */
static void port_system_wheel_came(int turned)
{
	int steps;
	if (port_system_input.looping)
		return; /* Ignore wheel turns during a Windows loop, just as we ignore key and button presses. */
	if ((turned > 0) != (port_system_input.wheel_part > 0))
		port_system_input.wheel_part = 0;
	port_system_input.wheel_part += turned;
	steps = port_system_input.wheel_part / PORT_SYSTEM_WHEEL_NOTCH;
	port_system_input.wheel_part -= steps * PORT_SYSTEM_WHEEL_NOTCH;
	if (steps)
		port_window_on_wheel(steps);
}

/* ---- the pointer's hold ---- */

/* The window's inside, on the desktop; 0 when it has none (minimized, or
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
	/* Wine takes the room of a whole display for no hold at all */
	if (port_system.wine_version && rect->right - rect->left > 1)
		rect->right--;
	return 1;
}

/* Confine the pointer to the inside of the window.
   If there is no room inside, let the pointer move across the desktop
   so the player can reach the frame and enlarge the window. */
static void port_system_clip_to_window(void)
{
	struct port_system_rect rect;
	port_system.clip(port_system_inside(&rect) ? &rect : NULL);
}

void port_system_doubt_hold(void)
{
	port_system_input.surely_held = 0;
}

void port_system_hold_follows(void)
{
	struct port_system_rect inside = {0, 0, 0, 0}; /* as long as it is minimized */
	port_system_inside(&inside);
	if (!port_system_same(&inside, &port_system_input.held_in))
		port_system_doubt_hold();
	port_system_input.held_in = inside;
	if (port_system_input.hidden)
		port_system_clip_to_window();
}

#define PORT_SYSTEM_CLIP_MS 60u /* for Wine to confine the pointer */
int port_system_hold(int on)
{
	/* Return 1 even when capture must wait for a frame press, a Windows loop
	   or a change of the window under Wine to end. Clipping the pointer during
	   a drag would move the window. */
	port_system_input.hold_waits = on && (port_system_input.frame_press || port_system_input.looping ||
		port_system_input.changing);
	if (port_system_input.hold_waits)
		return 1;
	if (on)
	{
		port_system_clip_to_window();
		if (!port_system_input.hidden)
		{
			/* the X server under Wine locks the pointer in its place only if it is hidden once it has been confined */
			if (port_system.wine_version)
				port_system_wait(PORT_SYSTEM_CLIP_MS);
			port_system.show_cursor(0);
		}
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

/* Lets the pointer go until what holds it back is over (port_system_end_hold_waits). */
static void port_system_let_go_for_now(void)
{
	port_system_hold(0);
	port_system_input.hold_waits = 1;
}

/* Check the pointer's bounds a few times a second and restore them if
   they change while the game holds the pointer. All programs share
   these bounds. Another program or a window that Windows opens can
   change them without telling the game. */
static void port_system_keep_hold(uint32_t now)
{
	struct port_system_rect held, wanted;
	if (!port_system_input.hidden || !port_system.clip_now || now - port_system_input.hold_seen < PORT_SYSTEM_HOLD_MS)
		return;
	port_system_input.hold_seen = now;
	if (port_system_inside(&wanted) && port_system.clip_now(&held) && !port_system_same(&held, &wanted))
		port_system.clip(&wanted);
}

/* Under Wine, lets the pointer go before a change to full screen or back, at the center of the window's
   current or saved windowed bounds. The pointer is held again once the desktop has had time for all of the change.
   The reason: on a Linux desktop the window under Wine is another program's to place. GNOME moves the
   pointer that a window holds as far as the window's corner moves, but the other way. It can end outside
   the window, and the mouse then turns nothing.
   The pointer is put in its place while it is still hidden, since the desktop moves only a hidden one. The
   move counts once the pointer is shown again. */
#define PORT_SYSTEM_LET_GO_MS 100u /* for the desktop to free the pointer */
#define PORT_SYSTEM_CHANGE_MS 300u /* for the desktop to place the window */

/* Lets the held pointer go in the middle of PLACE. The hold then waits to be taken again. */
static void port_system_let_go_in(const struct port_system_rect *place)
{
	port_system.put_pointer(place->left + (place->right - place->left) / 2, place->top + (place->bottom - place->top) / 2);
	port_system_let_go_for_now();
	port_system_wait(PORT_SYSTEM_LET_GO_MS);
}

void port_system_change_begins(const struct port_system_rect *small)
{
	if (!port_system.wine_version)
		return;
	port_system_input.changing = 1;
	port_system_input.changed_at = 0;
	if (port_system_input.hidden)
		port_system_let_go_in(small);
}

void port_system_change_ends(void)
{
	port_system_input.changed_at = port_system_now();
}

/* Resume pointer confinement if the game requested it and the wait is over.
   Wait for the press that activated the window's frame, the Windows loop
   and any window change under Wine to end. Both the left and right mouse
   buttons must be up. */
static void port_system_end_hold_waits(void)
{
	if (port_system_input.changing && port_system_input.changed_at &&
		port_system_now() - port_system_input.changed_at >= PORT_SYSTEM_CHANGE_MS)
		port_system_input.changing = 0;
	if (!port_system_hold_waits() || port_system_input.looping || port_system_input.changing ||
		port_system_is_down(PORT_SYSTEM_MOUSE_LEFT) || port_system_is_down(PORT_SYSTEM_MOUSE_RIGHT))
		return;
	port_system_input.frame_press = 0;
	if (port_system_input.hold_waits)
		port_system_hold(1);
}

/* Return 1 if the caller should process this mouse report. Only Wine on
   Wayland needs this filter.
   Wayland confines the pointer for an X window only if the pointer has
   been over that window and the mouse is present when confinement starts.
   Moving or resizing the window can silently release the pointer. It can
   then leave the window and the view stops turning.
   Renew confinement when the player starts moving the mouse after the
   window opens, moves or changes size, or an input device comes or goes.
   Wait for two mouse reports less than 100 ms apart before renewing
   it. A report can count even if the mouse does not move. Entering the
   window can produce a single motion of hundreds of pixels, and Wine
   generates a motion when the window gains focus.
   Discard a large relative motion after a pause. Ignore all motion for
   a short time after renewing confinement. */
#define PORT_SYSTEM_DEVICES "\\\\?\\unix/dev/input" /* Linux's folder of input devices, by Wine's name for it */
#define PORT_SYSTEM_PAUSE_MS 100u /* without a mouse report: the next one starts a new row, and a mouse may be new */
#define PORT_SYSTEM_RETAKEN_MS 100u
#define PORT_SYSTEM_LEAP 50 /* more than a hand's first motion after a rest */
static int port_system_motion_counts(const struct port_system_raw_input *input)
{
	const uint32_t now = port_system_now();
	const int first = now - port_system_input.moved_at >= PORT_SYSTEM_PAUSE_MS;
	struct port_system_rect inside;
	if (!port_system.wine_version || !getenv("WAYLAND_DISPLAY")) /* (Wine hands Linux's variables on) */
		return 1;
	port_system_input.moved_at = now;
	if (first && port_window_devices_changed(PORT_SYSTEM_DEVICES))
		port_system_input.surely_held = 0;
	if (!port_system_input.surely_held && port_system_input.hidden)
	{
		if (first || !port_system_inside(&inside))
			return 0;
		port_system_input.surely_held = 1;
		port_system_let_go_in(&inside);
		if (port_system_input.hold_waits) /* unless the game let the pointer go meanwhile */
			port_system_hold(1);
		port_system_input.retaken_at = port_system_now();
	}
	if (first && !(input->flags & PORT_SYSTEM_ABSOLUTE) &&
		(abs(input->dx) > PORT_SYSTEM_LEAP || abs(input->dy) > PORT_SYSTEM_LEAP))
		return 0;
	return port_system_now() - port_system_input.retaken_at >= PORT_SYSTEM_RETAKEN_MS;
}

/* ---- what the window tells ---- */

/* Forget held buttons, Shift keys, partial wheel turns and the last absolute mouse position. */
static void port_system_clear_input(void)
{
	port_system_input.buttons = 0;
	port_system_input.shifts[0] = port_system_input.shifts[1] = 0;
	port_system_input.wheel_part = 0;
	port_system_input.place_known = 0;
}

/* Release mouse capture on focus loss if a button is held. Clear the
   saved input state and forget any press on the window's frame. */
static void port_system_let_input_go(void)
{
	if (port_system_input.buttons && port_system.leave_mouse)
		port_system.leave_mouse();
	port_system_clear_input();
	port_system_input.frame_press = 0;
}

/* The window got the keyboard's focus (1) or lost it (0). If it seems lost to Ctrl+Escape,
   which opens the Start menu (port_system_start_kept), give the game a press of Escape.
   With the default keys, Escape presses Start and can pause the game behind the menu. */
void port_system_focus_came(int gained)
{
	const int start = !gained && port_system_start_kept();
	if (gained)
	{
		port_system_shifts_now();
		port_system_disable_unused_shortcuts();
	}
	else
	{
		port_system_let_input_go();
		port_system_restore_shortcuts();
	}
	port_window_on_focus(gained);
	port_system_input.controls[0] = port_system_input.controls[1] = 0;
	if (start)
	{
		port_window_on_key(PORT_SYSTEM_ESCAPE, 1);
		port_window_on_key(PORT_SYSTEM_ESCAPE, 0);
	}
}

/* Clears the game's input at both ends of a Windows move, resize or menu loop,
   which can consume key and button releases. Frees the pointer during the loop
   but leaves mouse capture to Windows because releasing it here would end the loop. */
void port_system_loop(int on)
{
	if (on == port_system_input.looping)
		return;
	if (on && port_system_input.hidden)
		port_system_let_go_for_now();
	port_system_input.looping = on;
	port_system_clear_input();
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
		port_system_button(PORT_SYSTEM_MAP_LEFT, message == PORT_SYSTEM_LEFT_DOWN);
		return 1;
	case PORT_SYSTEM_MIDDLE_DOWN:
	case PORT_SYSTEM_MIDDLE_UP:
		port_system_button(PORT_SYSTEM_MAP_MIDDLE, message == PORT_SYSTEM_MIDDLE_DOWN);
		return 1;
	case PORT_SYSTEM_RIGHT_DOWN:
	case PORT_SYSTEM_RIGHT_UP:
		port_system_button(PORT_SYSTEM_MAP_RIGHT, message == PORT_SYSTEM_RIGHT_DOWN);
		return 1;
	case PORT_SYSTEM_SIDE_DOWN:
	case PORT_SYSTEM_SIDE_UP:
		port_system_button(((wparam >> 16) & 0xffff) == PORT_SYSTEM_SECOND_SIDE_BUTTON ?
			PORT_SYSTEM_MAP_SECOND_SIDE : PORT_SYSTEM_MAP_FIRST_SIDE, message == PORT_SYSTEM_SIDE_DOWN);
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
	port_system_end_hold_waits();
	port_system_keep_hold(port_system_now());
}

#endif
