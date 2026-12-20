/* port/window/window_system.c: the window through Windows's own window
   calls, for a Windows build with no window library DLL beside it (or
   with HALO2_PORT_WINDOW_LIBRARY=system). The calls are loaded at run time
   from the system's user and graphics libraries by name (the runtime's
   host layer gives dlopen and dlsym over the loader), so the program
   imports none of them; their structures and numbers are declared below
   in the port's own words, from Windows's public documentation. On Linux
   this file is empty.

   What it does: one window class and window of the frame's size (its
   first size chosen by window.c from the main display's work area, the
   desktop less its task bar, less the window's frame; the window centred
   in the work area), with a frame the player can drag to resize it, each frame stretched into it by
   the graphics library's device-independent bitmap call (the picture
   fitted with black bars round it, window.c; with the linear or sharp
   filter, HALO2_PORT_WINDOW_FILTER, the picture blended by window.c's own
   drawing at its size and handed over by the same call at one to one), the window's messages taken
   on the presenting thread: the keys by their scan codes (turned into the
   USB HID usages the map uses), the mouse's buttons and wheel, its
   motion from the system's raw input (relative, unaffected by the
   pointer's speed settings), the focus, changes of size and parts to
   paint again, and the close (the window then hidden at once, window.c).
   Full screen is the window without its frame
   over the whole of the display it is on (the display's mode unchanged),
   kept there: a display size that differs from the window's and holds
   for a quarter of a second, or a change of the display's settings the
   system tells of, puts it over the display again (port_system_keep_full);
   off, the window gets its frame, size and place back. The system's menu
   is not entered from the keyboard (Alt or F10 alone would otherwise hold
   the window's messages in the menu's own loop); Alt+F4 still closes.
   The process is marked aware of the display's density before the
   window's size is chosen (sizes in the display's own pixels, the
   picture not enlarged by the system), and the display is kept on while
   the window is open (the system's execution state, on the presenting
   thread, which lives as long as the run).
   The capture holds the pointer inside the window and hides it. No wait
   for the display's refresh is added (HALO2_PORT_WINDOW_VSYNC: one note):
   the desktop's compositor shows the picture whole. test.py compiles it for
   Windows and, with --wine, runs it under Wine on a desktop that has no
   display driver (window_test_windows.c): the window, its frames read
   back, the keys, buttons, wheel, focus and close, the player's resizing,
   full screen by F11 and Alt+Enter, Alt alone, full screen kept over the
   display. The raw mouse motion and a real display are not reached there
   (nor the system's display list: Wine's desktop without a display driver
   names no display for the window, so full screen there takes the main
   display's place from the desktop window's rectangle). The calls that
   read the display's place and the free room can be handed to a test's
   stand-ins (port_window_system_stand_in), which make one reading fail
   at a time, or name a display for the window, so each step of the
   display's rule is reached there too.
   A size the window asks for itself (at its opening, at its own resize,
   on its way back from full screen) that the system cuts while the
   display reads no size (under Wine, for a moment while another program
   of the prefix starts: the window is left with no inside, and nothing it
   is given is shown) is asked for again at a later frame's events, once
   the display reads a size (port_system_check_asked). */

#ifdef _WIN32

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window_backend.h"

#define PORT_SYSTEM_CALL __attribute__((stdcall))

/* ---- the system's structures and numbers, in the port's words ---- */

struct port_system_class
{
	uint32_t size, style;
	intptr_t (PORT_SYSTEM_CALL *procedure)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
	int class_extra, window_extra;
	void *instance, *icon, *cursor, *background;
	const char *menu, *name;
	void *small_icon;
};

struct port_system_message
{
	void *window;
	uint32_t message;
	uintptr_t wparam;
	intptr_t lparam;
	uint32_t time;
	int32_t x, y;
	uint32_t reserved;
};

struct port_system_rect
{
	int32_t left, top, right, bottom;
};

struct port_system_point
{
	int32_t x, y;
};

/* a display's place on the desktop, and the part of it windows use */
struct port_system_monitor
{
	uint32_t size;
	struct port_system_rect whole, work;
	uint32_t flags;
};

/* a device-independent bitmap's header; a negative height is rows top first */
struct port_system_bitmap
{
	uint32_t size;
	int32_t width, height;
	uint16_t planes, bits;
	uint32_t compression, image_size;
	int32_t x_per_metre, y_per_metre;
	uint32_t colours_used, colours_important;
	uint32_t colours[4];
};

/* raw input: a device asked for, and a mouse's report after its header */
struct port_system_raw_device
{
	uint16_t usage_page, usage;
	uint32_t flags;
	void *target;
};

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

#define PORT_SYSTEM_STYLE 0x00cf0000u           /* overlapped: a caption, the system menu, a sizing frame, minimise, maximise */
#define PORT_SYSTEM_POPUP 0x80000000u           /* no frame at all: full screen */
#define PORT_SYSTEM_VISIBLE 0x10000000u
#define PORT_SYSTEM_STYLE_INDEX (-16)            /* the window's style, for the set-long call */
#define PORT_SYSTEM_NEAREST_MONITOR 2u
#define PORT_SYSTEM_FRAME_CHANGED 0x0220u       /* the frame changed; the owner's order kept */
#define PORT_SYSTEM_KEEP_ORDER 0x0004u
#define PORT_SYSTEM_BLACKNESS 0x00000042u
#define PORT_SYSTEM_KEY_MENU 0xf100u            /* the system command that opens the menu from the keyboard */
#define PORT_SYSTEM_DEFAULT_PLACE ((int)0x80000000u)
#define PORT_SYSTEM_SHOW 5
#define PORT_SYSTEM_HIDE 0                     /* the show call's word for hidden (the player's close) */
#define PORT_SYSTEM_WORK_AREA 0x30u             /* the system parameter: the main display's work area */
#define PORT_SYSTEM_NO_ACTIVATE 0x0010u
#define PORT_SYSTEM_SETTLE_MS 250u               /* a display size held this long is the display's (README.md) */
#define PORT_SYSTEM_KEEP_DISPLAY_ON 0x80000002u  /* the execution state: from now on (continuous), the display required */
#define PORT_SYSTEM_REMOVE 1                   /* take a message off the queue */
#define PORT_SYSTEM_ARROW ((const char *)(uintptr_t)32512)
#define PORT_SYSTEM_SIZE_ONLY 0x16u              /* keep the place, the order and the activation */
#define PORT_SYSTEM_RAW_INPUT_DATA 0x10000003u
#define PORT_SYSTEM_RAW_MOUSE 0u
#define PORT_SYSTEM_ABSOLUTE 1u
#define PORT_SYSTEM_COPY 0x00cc0020u
#define PORT_SYSTEM_COLOUR_ON_COLOUR 3

enum
{
	PORT_SYSTEM_MOVE = 0x3, PORT_SYSTEM_SIZE = 0x5, PORT_SYSTEM_PAINT = 0xf, PORT_SYSTEM_COMMAND = 0x112,
	PORT_SYSTEM_SET_FOCUS = 0x7, PORT_SYSTEM_KILL_FOCUS = 0x8, PORT_SYSTEM_CLOSE = 0x10,
	PORT_SYSTEM_INPUT = 0xff, PORT_SYSTEM_KEY_DOWN = 0x100, PORT_SYSTEM_KEY_UP = 0x101,
	PORT_SYSTEM_ALT_KEY_DOWN = 0x104, PORT_SYSTEM_ALT_KEY_UP = 0x105, PORT_SYSTEM_LEFT_DOWN = 0x201,
	PORT_SYSTEM_LEFT_UP = 0x202, PORT_SYSTEM_RIGHT_DOWN = 0x204, PORT_SYSTEM_RIGHT_UP = 0x205,
	PORT_SYSTEM_MIDDLE_DOWN = 0x207, PORT_SYSTEM_MIDDLE_UP = 0x208, PORT_SYSTEM_WHEEL = 0x20a,
	PORT_SYSTEM_SIDE_DOWN = 0x20b, PORT_SYSTEM_SIDE_UP = 0x20c, PORT_SYSTEM_DISPLAY_CHANGE = 0x7e
};

/* ---- the calls ---- */

static void *port_system_user, *port_system_graphics, *port_system_kernel;
static void *port_system_window;
static int port_system_hidden, port_system_full;
static struct port_system_rect port_system_before_full;
/* full screen kept over its display: the display's size that differs from
   the window's, since when (the system's milliseconds), and a change of
   the display's settings told by the system */
static int port_system_waiting, port_system_display_changed;
static struct port_system_rect port_system_waiting_rect;
static uint32_t port_system_waiting_since;
/* the last display reading that gave a size, for a moment when none does */
static int port_system_display_known;
static struct port_system_rect port_system_last_display;
/* the inside the window should have: the one it last asked the system
   for (at its opening, at its own resize, on its way back from full
   screen), or the player's last resizing; whether the system gave less
   than that while the display read no size, or with room for it, and is
   to be asked again (at most PORT_SYSTEM_ASK_TRIES times for one size);
   and whether a placing of the window's own is under way (its size
   messages are not the player's) */
#define PORT_SYSTEM_ASK_TRIES 3
static unsigned port_system_asked_width, port_system_asked_height;
static int port_system_asking, port_system_short, port_system_tries;
static unsigned long port_system_asked_again;
static void port_system_on_size(uintptr_t kind);

static void *(PORT_SYSTEM_CALL *port_system_module)(const char *name);
static uint16_t (PORT_SYSTEM_CALL *port_system_register)(const struct port_system_class *window_class);
static void *(PORT_SYSTEM_CALL *port_system_create)(uint32_t extended, const char *class_name, const char *title,
	uint32_t style, int x, int y, int width, int height, void *parent, void *menu, void *instance, void *parameter);
static int (PORT_SYSTEM_CALL *port_system_show_window)(void *window, int how);
static int (PORT_SYSTEM_CALL *port_system_peek)(struct port_system_message *message, void *window, uint32_t first,
	uint32_t last, uint32_t remove);
static intptr_t (PORT_SYSTEM_CALL *port_system_dispatch)(const struct port_system_message *message);
static intptr_t (PORT_SYSTEM_CALL *port_system_default)(void *window, uint32_t message, uintptr_t wparam,
	intptr_t lparam);
static int (PORT_SYSTEM_CALL *port_system_adjust)(struct port_system_rect *rect, uint32_t style, int menu,
	uint32_t extended);
static int (PORT_SYSTEM_CALL *port_system_place)(void *window, void *after, int x, int y, int width, int height,
	uint32_t flags);
static void *(PORT_SYSTEM_CALL *port_system_get_dc)(void *window);
static int (PORT_SYSTEM_CALL *port_system_release_dc)(void *window, void *dc);
static void *(PORT_SYSTEM_CALL *port_system_load_cursor)(void *instance, const char *name);
static int (PORT_SYSTEM_CALL *port_system_clip)(const struct port_system_rect *rect);
static int (PORT_SYSTEM_CALL *port_system_client)(void *window, struct port_system_rect *rect);
static int (PORT_SYSTEM_CALL *port_system_to_screen)(void *window, struct port_system_point *point);
static int (PORT_SYSTEM_CALL *port_system_show_cursor)(int show);
static void *(PORT_SYSTEM_CALL *port_system_focus)(void);
static int (PORT_SYSTEM_CALL *port_system_register_raw)(const struct port_system_raw_device *devices, uint32_t count,
	uint32_t size);
static uint32_t (PORT_SYSTEM_CALL *port_system_raw_data)(void *input, uint32_t command, void *data, uint32_t *size,
	uint32_t header_size);
static int (PORT_SYSTEM_CALL *port_system_stretch)(void *dc, int x, int y, int width, int height, int from_x,
	int from_y, int from_width, int from_height, const void *bits, const struct port_system_bitmap *header,
	uint32_t usage, uint32_t operation);
static int (PORT_SYSTEM_CALL *port_system_stretch_mode)(void *dc, int mode);
static int32_t (PORT_SYSTEM_CALL *port_system_set_long)(void *window, int index, int32_t value);
static int (PORT_SYSTEM_CALL *port_system_window_rect)(void *window, struct port_system_rect *rect);
static void *(PORT_SYSTEM_CALL *port_system_monitor_of)(void *window, uint32_t flags);
static int (PORT_SYSTEM_CALL *port_system_monitor_info)(void *monitor, struct port_system_monitor *info);
static int (PORT_SYSTEM_CALL *port_system_fill)(void *dc, int x, int y, int width, int height, uint32_t operation);
static int (PORT_SYSTEM_CALL *port_system_metric)(int index);
static int (PORT_SYSTEM_CALL *port_system_parameter)(uint32_t what, uint32_t number, void *value, uint32_t update);
static void *(PORT_SYSTEM_CALL *port_system_desktop)(void);
static int (PORT_SYSTEM_CALL *port_system_iconic)(void *window);
static int (PORT_SYSTEM_CALL *port_system_density_aware)(void);
static uint32_t (PORT_SYSTEM_CALL *port_system_execution_state)(uint32_t state);
static uint32_t (PORT_SYSTEM_CALL *port_system_ticks)(void);
static int (PORT_SYSTEM_CALL *port_system_set_text)(void *window, const char *text); /* optional: the title */
/* optional (round 342): the kinds of message the thread's queue holds now */
static uint32_t (PORT_SYSTEM_CALL *port_system_queue_status)(uint32_t kinds);

/* the calls the display's place and the free room are read with, which a
   test may hand to stand-ins of its own (port_window_system_stand_in), so
   that one reading fails or gives a size of the test's; and the call that
   sets the title (round 342: a slow stand-in for the title's spacing,
   README.md "Where the events' time goes"): their names in the system's
   library, the pointers they fill, and the stand-ins given (NULL: the
   system's own) */
static struct
{
	const char *name;
	void **call;
	void *stand_in;
} port_system_display_calls[] = {
	{"MonitorFromWindow", (void **)&port_system_monitor_of, NULL},
	{"GetMonitorInfoA", (void **)&port_system_monitor_info, NULL},
	{"GetWindowRect", (void **)&port_system_window_rect, NULL},
	{"GetSystemMetrics", (void **)&port_system_metric, NULL},
	{"SystemParametersInfoA", (void **)&port_system_parameter, NULL},
	{"SetWindowTextA", (void **)&port_system_set_text, NULL},
};
#define PORT_SYSTEM_DISPLAY_CALLS (sizeof(port_system_display_calls) / sizeof(port_system_display_calls[0]))

/* the stand-ins in place of the system's calls just loaded */
static void port_system_take_stand_ins(void)
{
	size_t i;
	for (i = 0; i < PORT_SYSTEM_DISPLAY_CALLS; i++)
		if (port_system_display_calls[i].stand_in)
			*port_system_display_calls[i].call = port_system_display_calls[i].stand_in;
}

int port_window_system_stand_in(const char *name, void *call)
{
	size_t i;
	for (i = 0; i < PORT_SYSTEM_DISPLAY_CALLS; i++)
		if (name && strcmp(name, port_system_display_calls[i].name) == 0)
		{
			port_system_display_calls[i].stand_in = call;
			if (call)
				*port_system_display_calls[i].call = call;
			else if (port_system_user)
				*port_system_display_calls[i].call = dlsym(port_system_user, name);
			return 1;
		}
	return 0;
}

/* a key's scan code (set 1, as the key messages give it) to its USB HID
   usage; extended codes (the extended bit set) in the second table */
static const unsigned char port_system_keys[0x59] = {
	0, 41, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 45, 46, 42, 43,      /* 0x00: escape, 1-0, minus, equals, backspace, tab */
	20, 26, 8, 21, 23, 28, 24, 12, 18, 19, 47, 48, 40, 224, 4, 22,      /* 0x10: q-p, brackets, enter, left control, a, s */
	7, 9, 10, 11, 13, 14, 15, 51, 52, 53, 225, 49, 29, 27, 6, 25,       /* 0x20: d-l, semicolon, apostrophe, grave, left shift, backslash, z-v */
	5, 17, 16, 54, 55, 56, 229, 85, 226, 44, 57, 58, 59, 60, 61, 62,    /* 0x30: b, n, m, comma, period, slash, right shift, keypad *, left alt, space, caps lock, f1-f5 */
	63, 64, 65, 66, 67, 83, 71, 95, 96, 97, 86, 92, 93, 94, 87, 89,     /* 0x40: f6-f10, num lock, scroll lock, keypad 7-9, -, 4-6, +, 1 */
	90, 91, 98, 99, 0, 0, 0, 68, 69};                                   /* 0x50: keypad 2, 3, 0, period, f11, f12 */

static unsigned port_system_extended_key(unsigned code)
{
	switch (code)
	{
	case 0x1c: return 88;  /* keypad enter */
	case 0x1d: return 228; /* right control */
	case 0x35: return 84;  /* keypad divide */
	case 0x38: return 230; /* right alt */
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
	default: return 0;
	}
}

static void port_system_key(intptr_t lparam, int down)
{
	unsigned code = (unsigned)(lparam >> 16) & 0xff, key;
	if (down && (lparam & (1 << 30)))
		return; /* held: a repeat */
	key = (lparam & (1 << 24)) ? port_system_extended_key(code) : code < sizeof(port_system_keys) ? port_system_keys[code] : 0;
	if (key)
		port_window_on_key(key, down);
}

static void port_system_clip_to_window(void)
{
	struct port_system_rect rect;
	struct port_system_point corner[2];
	if (!port_system_client(port_system_window, &rect))
		return;
	corner[0].x = rect.left;
	corner[0].y = rect.top;
	corner[1].x = rect.right;
	corner[1].y = rect.bottom;
	port_system_to_screen(port_system_window, &corner[0]);
	port_system_to_screen(port_system_window, &corner[1]);
	rect.left = corner[0].x;
	rect.top = corner[0].y;
	rect.right = corner[1].x;
	rect.bottom = corner[1].y;
	port_system_clip(&rect);
}

static intptr_t PORT_SYSTEM_CALL port_system_procedure(void *window, uint32_t message, uintptr_t wparam,
	intptr_t lparam)
{
	switch (message)
	{
	case PORT_SYSTEM_CLOSE:
		port_window_on_event();
		port_window_on_close();
		return 0;
	case PORT_SYSTEM_SET_FOCUS:
	case PORT_SYSTEM_KILL_FOCUS:
		port_window_on_event();
		port_window_on_focus(message == PORT_SYSTEM_SET_FOCUS);
		return 0;
	case PORT_SYSTEM_MOVE:
		if (port_system_hidden)
			port_system_clip_to_window();
		break;
	case PORT_SYSTEM_SIZE:
		port_window_on_event();
		port_window_on_resize();
		port_system_on_size(wparam);
		if (port_system_hidden)
			port_system_clip_to_window();
		break;
	case PORT_SYSTEM_DISPLAY_CHANGE:
		/* the display's settings changed: full screen is put over it again
		   at the next frame's events, at once */
		port_system_display_changed = 1;
		break;
	case PORT_SYSTEM_PAINT:
		/* a part uncovered: the frame again at the next present (the
		   default procedure marks it painted) */
		port_window_on_resize();
		break;
	case PORT_SYSTEM_COMMAND:
		if ((wparam & 0xfff0) == PORT_SYSTEM_KEY_MENU)
			return 0;
		break;
	case PORT_SYSTEM_KEY_DOWN:
	case PORT_SYSTEM_KEY_UP:
		port_window_on_event();
		port_system_key(lparam, message == PORT_SYSTEM_KEY_DOWN);
		return 0;
	case PORT_SYSTEM_ALT_KEY_DOWN:
	case PORT_SYSTEM_ALT_KEY_UP:
		/* the key, then the system's own use of it (Alt+F4 closes) */
		port_window_on_event();
		port_system_key(lparam, message == PORT_SYSTEM_ALT_KEY_DOWN);
		break;
	case PORT_SYSTEM_INPUT:
	{
		struct port_system_raw_input input;
		uint32_t size = sizeof(input);
		if (port_system_raw_data((void *)lparam, PORT_SYSTEM_RAW_INPUT_DATA, &input, &size, 16) != (uint32_t)-1 &&
			input.type == PORT_SYSTEM_RAW_MOUSE && !(input.flags & PORT_SYSTEM_ABSOLUTE) && (input.dx || input.dy))
		{
			port_window_on_event();
			port_window_on_motion(input.dx, input.dy);
		}
		break;
	}
	case PORT_SYSTEM_LEFT_DOWN:
	case PORT_SYSTEM_LEFT_UP:
		port_window_on_event();
		port_window_on_button(1, message == PORT_SYSTEM_LEFT_DOWN);
		return 0;
	case PORT_SYSTEM_MIDDLE_DOWN:
	case PORT_SYSTEM_MIDDLE_UP:
		port_window_on_event();
		port_window_on_button(2, message == PORT_SYSTEM_MIDDLE_DOWN);
		return 0;
	case PORT_SYSTEM_RIGHT_DOWN:
	case PORT_SYSTEM_RIGHT_UP:
		port_window_on_event();
		port_window_on_button(3, message == PORT_SYSTEM_RIGHT_DOWN);
		return 0;
	case PORT_SYSTEM_SIDE_DOWN:
	case PORT_SYSTEM_SIDE_UP:
		port_window_on_event();
		port_window_on_button(((wparam >> 16) & 0xffff) == 2 ? 5 : 4, message == PORT_SYSTEM_SIDE_DOWN);
		return 1;
	case PORT_SYSTEM_WHEEL:
	{
		int steps = (int16_t)((wparam >> 16) & 0xffff) / 120;
		port_window_on_event();
		if (steps)
			port_window_on_wheel(steps);
		return 0;
	}
	default:
		break;
	}
	return port_system_default(window, message, wparam, lparam);
}

static void port_system_let_go(void)
{
	if (port_system_user)
		dlclose(port_system_user);
	if (port_system_graphics)
		dlclose(port_system_graphics);
	if (port_system_kernel)
		dlclose(port_system_kernel);
	port_system_user = port_system_graphics = port_system_kernel = NULL;
}

/* the main display's place on the desktop: the desktop window's
   rectangle, or the system's metrics when that is empty. (Under Wine's
   desktop without a display driver the width metric can read 0, at about
   half of all readings in a small program, the desktop window's
   rectangle never; README.md, "Full screen and the display's size".) */
static int port_system_main_display(struct port_system_rect *whole)
{
	whole->left = whole->top = whole->right = whole->bottom = 0;
	if (port_system_window_rect(port_system_desktop(), whole) && whole->right > whole->left &&
		whole->bottom > whole->top)
		return 1;
	whole->left = whole->top = 0;
	whole->right = port_system_metric(0);
	whole->bottom = port_system_metric(1);
	return whole->right > 0 && whole->bottom > 0;
}

/* after a placing that should leave the window's inside at the asked
   size: whether the system gave less (port_system_short). That is asked
   again later only when the display read no size just now, or has room
   for the size (a display too small for it is the system's to cut), and
   only PORT_SYSTEM_ASK_TRIES times for one size */
static void port_system_check_asked(void)
{
	struct port_system_rect inside, display, outer;
	port_system_short = 0;
	if (port_system_full || !port_system_asked_width || !port_system_asked_height ||
		port_system_iconic(port_system_window) || !port_system_client(port_system_window, &inside))
		return;
	if (inside.right - inside.left >= (int32_t)port_system_asked_width &&
		inside.bottom - inside.top >= (int32_t)port_system_asked_height)
		return;
	outer.left = outer.top = 0;
	outer.right = (int32_t)port_system_asked_width;
	outer.bottom = (int32_t)port_system_asked_height;
	port_system_adjust(&outer, PORT_SYSTEM_STYLE, 0, 0);
	if (port_system_main_display(&display) && (display.right - display.left < outer.right - outer.left ||
			display.bottom - display.top < outer.bottom - outer.top))
		return;
	port_system_short = port_system_tries < PORT_SYSTEM_ASK_TRIES;
}

/* a size the window asks for itself: kept as the size it should have */
static void port_system_ask(unsigned width, unsigned height)
{
	port_system_asked_width = width;
	port_system_asked_height = height;
	port_system_tries = 0;
}

/* the window's size message: one of the window's own placings is checked
   after it (port_system_check_asked); one that is not, while the display
   reads a size, is the player's (dragging the frame, maximising,
   restoring), whose inside becomes the size to keep; one while the
   display reads none is the system's cut, checked as the window's own */
static void port_system_on_size(uintptr_t kind)
{
	struct port_system_rect inside, display;
	if (port_system_asking || port_system_full || kind == 1 /* minimised */ || !port_system_window)
		return;
	if (!port_system_main_display(&display))
	{
		port_system_check_asked();
		return;
	}
	if (port_system_client(port_system_window, &inside) && inside.right > inside.left && inside.bottom > inside.top)
	{
		port_system_ask((unsigned)(inside.right - inside.left), (unsigned)(inside.bottom - inside.top));
		port_system_short = 0;
	}
}

/* at a frame's events: the size the system cut asked for again, once the
   display reads a size (the window's place kept) */
static void port_system_ask_again(void)
{
	struct port_system_rect rect, display;
	if (!port_system_short || port_system_full || port_system_iconic(port_system_window) ||
		!port_system_main_display(&display))
		return;
	port_system_tries++;
	port_system_asked_again++;
	port_window_note("the system cut the window's size while the display read no size (under Wine: another "
		"program of the prefix starting); the window asks for it again once the display reads a size");
	rect.left = rect.top = 0;
	rect.right = (int32_t)port_system_asked_width;
	rect.bottom = (int32_t)port_system_asked_height;
	port_system_adjust(&rect, PORT_SYSTEM_STYLE, 0, 0);
	port_system_asking = 1;
	port_system_place(port_system_window, NULL, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
		PORT_SYSTEM_SIZE_ONLY);
	port_system_asking = 0;
	port_system_check_asked();
}

unsigned long port_window_system_asked_again(void)
{
	return port_system_asked_again;
}

/* the display the window is on, its place on the desktop; when the
   system names no display for the window (Wine's desktop without a
   display driver names none), the main display; when no call gives a
   size at all (under Wine, for a moment while another program of the
   prefix starts, every one of them can fail at once), the last reading
   that gave one */
static int port_system_display(struct port_system_rect *whole)
{
	struct port_system_monitor monitor;
	void *display = port_system_monitor_of(port_system_window, PORT_SYSTEM_NEAREST_MONITOR);
	memset(&monitor, 0, sizeof(monitor));
	monitor.size = sizeof(monitor);
	if (display && port_system_monitor_info(display, &monitor) && monitor.whole.right > monitor.whole.left &&
		monitor.whole.bottom > monitor.whole.top)
		*whole = monitor.whole;
	else if (!port_system_main_display(whole))
	{
		*whole = port_system_last_display;
		return port_system_display_known;
	}
	port_system_last_display = *whole;
	port_system_display_known = 1;
	return 1;
}

static int port_system_same(const struct port_system_rect *a, const struct port_system_rect *b)
{
	return a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

static int port_system_open(char *why, size_t room)
{
	struct port_system_class window_class;
	struct port_system_rect rect, work;
	int32_t free_width, free_height, x, y;
	unsigned width, height;
	struct port_system_raw_device mouse;
	void *instance;
	port_system_user = dlopen("user32.dll", RTLD_NOW);
	port_system_graphics = dlopen("gdi32.dll", RTLD_NOW);
	port_system_kernel = dlopen("kernel32.dll", RTLD_NOW);
	if (!port_system_user || !port_system_graphics || !port_system_kernel)
	{
		snprintf(why, room, "the system's window libraries could not be loaded");
		port_system_let_go();
		return 0;
	}
#define PORT_SYSTEM_FIND(library, pointer, name) (*(void **)&(pointer) = dlsym(library, name)) != NULL
	if (!(PORT_SYSTEM_FIND(port_system_kernel, port_system_module, "GetModuleHandleA") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_register, "RegisterClassExA") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_create, "CreateWindowExA") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_show_window, "ShowWindow") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_peek, "PeekMessageA") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_dispatch, "DispatchMessageA") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_default, "DefWindowProcA") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_adjust, "AdjustWindowRectEx") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_place, "SetWindowPos") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_get_dc, "GetDC") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_release_dc, "ReleaseDC") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_load_cursor, "LoadCursorA") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_clip, "ClipCursor") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_client, "GetClientRect") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_to_screen, "ClientToScreen") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_show_cursor, "ShowCursor") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_focus, "GetFocus") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_register_raw, "RegisterRawInputDevices") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_raw_data, "GetRawInputData") &&
			PORT_SYSTEM_FIND(port_system_graphics, port_system_stretch, "StretchDIBits") &&
			PORT_SYSTEM_FIND(port_system_graphics, port_system_stretch_mode, "SetStretchBltMode") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_set_long, "SetWindowLongA") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_window_rect, "GetWindowRect") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_monitor_of, "MonitorFromWindow") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_monitor_info, "GetMonitorInfoA") &&
			PORT_SYSTEM_FIND(port_system_graphics, port_system_fill, "PatBlt") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_metric, "GetSystemMetrics") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_parameter, "SystemParametersInfoA") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_desktop, "GetDesktopWindow") &&
			PORT_SYSTEM_FIND(port_system_user, port_system_iconic, "IsIconic") &&
			PORT_SYSTEM_FIND(port_system_kernel, port_system_ticks, "GetTickCount")))
	{
		snprintf(why, room, "the system's window libraries lack a call the window needs");
		port_system_let_go();
		return 0;
	}
#undef PORT_SYSTEM_FIND
	/* the call that sets the window's title, for the frame rate in it (the
	   window does without it when the system lacks it); and the call that
	   tells which kinds of message the queue holds (without it every
	   frame's events are taken) */
	*(void **)&port_system_set_text = dlsym(port_system_user, "SetWindowTextA");
	*(void **)&port_system_queue_status = dlsym(port_system_user, "GetQueueStatus");
	port_system_take_stand_ins();
	/* two calls the window does without when the system lacks them: the
	   process marked aware of the display's density, before any size is
	   read, so that sizes are the display's own pixels and the system
	   does not enlarge and soften the picture on a scaled display; and
	   the display kept on while the window is open (a gamepad's input
	   does not count as the user's for the display's idle time) */
	*(void **)&port_system_density_aware = dlsym(port_system_user, "SetProcessDPIAware");
	*(void **)&port_system_execution_state = dlsym(port_system_kernel, "SetThreadExecutionState");
	if (port_system_density_aware)
		port_system_density_aware();
	instance = port_system_module(NULL);
	memset(&window_class, 0, sizeof(window_class));
	window_class.size = sizeof(window_class);
	window_class.procedure = port_system_procedure;
	window_class.instance = instance;
	window_class.cursor = port_system_load_cursor(NULL, PORT_SYSTEM_ARROW);
	window_class.name = "port window";
	if (!port_system_register(&window_class))
	{
		snprintf(why, room, "the system refused the window's class");
		port_system_let_go();
		return 0;
	}
	/* the free room: the main display's work area (or, when the system
	   does not give it, the main display's place) less the window's frame */
	if ((!port_system_parameter(PORT_SYSTEM_WORK_AREA, 0, &work, 0) || work.right <= work.left ||
			work.bottom <= work.top) && !port_system_main_display(&work))
		work.left = work.top = work.right = work.bottom = 0;
	rect.left = rect.top = rect.right = rect.bottom = 0;
	port_system_adjust(&rect, PORT_SYSTEM_STYLE, 0, 0);
	free_width = (work.right - work.left) - (rect.right - rect.left);
	free_height = (work.bottom - work.top) - (rect.bottom - rect.top);
	port_window_first_size(free_width > 0 ? (unsigned)free_width : 0, free_height > 0 ? (unsigned)free_height : 0,
		&width, &height);
	rect.left = rect.top = 0;
	rect.right = (int32_t)width;
	rect.bottom = (int32_t)height;
	port_system_adjust(&rect, PORT_SYSTEM_STYLE, 0, 0);
	/* centred in the work area; at its top left when it does not fit, so
	   the title bar can be reached; the system's own place when the work
	   area is not known */
	x = y = PORT_SYSTEM_DEFAULT_PLACE;
	if (work.right > work.left && work.bottom > work.top)
	{
		x = work.left + ((work.right - work.left) - (rect.right - rect.left)) / 2;
		y = work.top + ((work.bottom - work.top) - (rect.bottom - rect.top)) / 2;
		x = x < work.left ? work.left : x;
		y = y < work.top ? work.top : y;
	}
	port_system_ask(width, height);
	port_system_asking = 1;
	port_system_window = port_system_create(0, "port window", PORT_WINDOW_TITLE,
		PORT_SYSTEM_STYLE | PORT_SYSTEM_VISIBLE, x, y, rect.right - rect.left, rect.bottom - rect.top, NULL, NULL,
		instance, NULL);
	port_system_asking = 0;
	if (!port_system_window)
	{
		snprintf(why, room, "no display: the system could not open a window");
		port_system_let_go();
		return 0;
	}
	port_system_asking = 1;
	port_system_show_window(port_system_window, PORT_SYSTEM_SHOW);
	port_system_asking = 0;
	port_system_check_asked();
	{
		struct port_system_rect display;
		port_system_display(&display); /* a first reading kept for a moment when none can be had */
	}
	if (port_system_execution_state)
		port_system_execution_state(PORT_SYSTEM_KEEP_DISPLAY_ON);
	/* the mouse's motion as raw input, to this window */
	mouse.usage_page = 1;
	mouse.usage = 2;
	mouse.flags = 0;
	mouse.target = port_system_window;
	if (!port_system_register_raw(&mouse, 1, sizeof(mouse)))
		port_window_note("the system gives no raw mouse input; the mouse's motion does not reach the game");
	/* HALO2_PORT_WINDOW_VSYNC: the bitmap call hands the picture to the
	   desktop's compositor (always on since Windows 8), which shows each
	   window's picture whole at the display's refresh; nothing here waits */
	if (port_window_refresh_wanted())
		port_window_note("the system's own window calls add no wait for the display's refresh (the desktop's "
			"compositor shows each picture whole); the frames are shown as they come");
	return 1;
}

static void port_system_resize(unsigned width, unsigned height)
{
	struct port_system_rect rect;
	rect.left = rect.top = 0;
	rect.right = (int32_t)width;
	rect.bottom = (int32_t)height;
	port_system_adjust(&rect, PORT_SYSTEM_STYLE, 0, 0);
	port_system_ask(width, height);
	port_system_asking = 1;
	port_system_place(port_system_window, NULL, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
		PORT_SYSTEM_SIZE_ONLY);
	port_system_asking = 0;
	port_system_check_asked();
}

static void port_system_size(unsigned *width, unsigned *height)
{
	struct port_system_rect inside;
	*width = *height = 0;
	if (port_system_client(port_system_window, &inside) && inside.right > inside.left && inside.bottom > inside.top)
	{
		*width = (unsigned)(inside.right - inside.left);
		*height = (unsigned)(inside.bottom - inside.top);
	}
}

/* the filter's blended picture (port_system_show), kept from one frame to
   the next */
static unsigned char *port_system_smooth;
static size_t port_system_smooth_size;

static int port_system_show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	struct port_system_bitmap header;
	struct port_system_rect inside;
	unsigned factor_x, factor_y;
	void *dc;
	int drawn;
	double began = port_window_clock(), copied, filled;
	if (pitch % 4 || !port_system_client(port_system_window, &inside) || inside.right <= inside.left ||
		inside.bottom <= inside.top)
		return 0; /* minimised: nothing to draw */
	port_window_fit(width, height, (unsigned)(inside.right - inside.left), (unsigned)(inside.bottom - inside.top),
		picture);
	memset(&header, 0, sizeof(header));
	header.size = 40;
	header.width = (int32_t)(pitch / 4); /* the rows' room counts as pixels; the source rectangle leaves it out */
	header.height = -(int32_t)height;
	header.planes = 1;
	header.bits = 32;
	if (port_window_smoothing(width, height, picture->width, picture->height, &factor_x, &factor_y) !=
		PORT_WINDOW_NEAREST)
	{
		/* the filter's blend: the picture drawn here at its own size (no
		   bars: the area is the picture), then handed over one to one */
		struct port_window_picture whole;
		size_t bytes = (size_t)picture->width * picture->height * 4;
		if (bytes > port_system_smooth_size)
		{
			unsigned char *more = realloc(port_system_smooth, bytes);
			if (more)
				port_system_smooth = more, port_system_smooth_size = bytes;
		}
		if (bytes <= port_system_smooth_size)
		{
			whole.area_width = whole.width = picture->width;
			whole.area_height = whole.height = picture->height;
			whole.x = whole.y = 0;
			port_window_draw(port_system_smooth, (size_t)picture->width * 4, pixels, width, height, pitch, &whole);
			pixels = port_system_smooth;
			width = picture->width;
			height = picture->height;
			header.width = (int32_t)picture->width;
			header.height = -(int32_t)picture->height;
		}
	}
	dc = port_system_get_dc(port_system_window);
	if (!dc)
		return 0;
	port_system_stretch_mode(dc, PORT_SYSTEM_COLOUR_ON_COLOUR);
	drawn = port_system_stretch(dc, (int)picture->x, (int)picture->y, (int)picture->width, (int)picture->height, 0, 0,
		(int)width, (int)height, pixels, &header, 0, PORT_SYSTEM_COPY) != 0;
	/* round 341: the showing's parts (window_backend.h): the filter's
	   blend, the device context and the system's stretch from the frame
	   the copy, the bars the drawing, the device context let go the
	   hand-over */
	copied = port_window_clock();
	port_window_on_part(PORT_WINDOW_PART_COPY, copied - began);
	/* the bars: above and below, then left and right of the picture */
	if (picture->y)
		port_system_fill(dc, 0, 0, (int)picture->area_width, (int)picture->y, PORT_SYSTEM_BLACKNESS);
	if (picture->y + picture->height < picture->area_height)
		port_system_fill(dc, 0, (int)(picture->y + picture->height), (int)picture->area_width,
			(int)(picture->area_height - picture->y - picture->height), PORT_SYSTEM_BLACKNESS);
	if (picture->x)
		port_system_fill(dc, 0, (int)picture->y, (int)picture->x, (int)picture->height, PORT_SYSTEM_BLACKNESS);
	if (picture->x + picture->width < picture->area_width)
		port_system_fill(dc, (int)(picture->x + picture->width), (int)picture->y,
			(int)(picture->area_width - picture->x - picture->width), (int)picture->height, PORT_SYSTEM_BLACKNESS);
	filled = port_window_clock();
	port_window_on_part(PORT_WINDOW_PART_DRAW, filled - copied);
	port_system_release_dc(port_system_window, dc);
	port_window_on_part(PORT_WINDOW_PART_HANDOVER, port_window_clock() - filled);
	return drawn;
}

/* full screen kept over its display (after each frame's events, while
   full screen and not minimised): when the display's place and size
   differ from the window's, the window is put over the display once the
   display has read the same for PORT_SYSTEM_SETTLE_MS, or at once after
   the system told of a change of the display's settings. Under Wine the
   display's size is shared by the programs of one prefix and can read as
   another program's for a moment (README.md); a moment is not followed, a
   size that holds is, so a switch made in such a moment ends over the
   display's own size all the same. */
static void port_system_keep_full(void)
{
	struct port_system_rect display, at;
	uint32_t now;
	int changed = port_system_display_changed;
	port_system_display_changed = 0;
	if (!port_system_full || port_system_iconic(port_system_window) || !port_system_display(&display) ||
		!port_system_window_rect(port_system_window, &at))
		return;
	if (port_system_same(&display, &at))
	{
		port_system_waiting = 0;
		return;
	}
	now = port_system_ticks();
	if (!changed)
	{
		if (!port_system_waiting || !port_system_same(&display, &port_system_waiting_rect))
		{
			port_system_waiting = 1;
			port_system_waiting_rect = display;
			port_system_waiting_since = now;
			return;
		}
		if (now - port_system_waiting_since < PORT_SYSTEM_SETTLE_MS)
			return;
	}
	port_system_waiting = 0;
	port_system_asking = 1;
	port_system_place(port_system_window, NULL, display.left, display.top, display.right - display.left,
		display.bottom - display.top, PORT_SYSTEM_KEEP_ORDER | PORT_SYSTEM_NO_ACTIVATE);
	port_system_asking = 0;
	if (port_system_hidden)
		port_system_clip_to_window();
	port_window_on_refit();
}

/* a message's kind for the events' parts (window.h): input (the keys'
   messages, the mouse's, the raw input), the window's own (its size,
   place, focus, a repaint, the close, the display's change) or other */
static int port_system_kind(uint32_t message)
{
	if (message == PORT_SYSTEM_INPUT || (message >= 0x100 && message <= 0x10f) ||
		(message >= 0x200 && message <= 0x20f))
		return PORT_WINDOW_MESSAGE_INPUT;
	switch (message)
	{
	case PORT_SYSTEM_MOVE:
	case PORT_SYSTEM_SIZE:
	case PORT_SYSTEM_PAINT:
	case PORT_SYSTEM_SET_FOCUS:
	case PORT_SYSTEM_KILL_FOCUS:
	case PORT_SYSTEM_CLOSE:
	case PORT_SYSTEM_DISPLAY_CHANGE:
	case PORT_SYSTEM_COMMAND:
		return PORT_WINDOW_MESSAGE_WINDOW;
	default:
		return PORT_WINDOW_MESSAGE_OTHER;
	}
}

/* the queue's messages, each asked for, then dispatched to the window's
   procedure (each part timed: README.md "Where the events' time goes");
   then full screen kept over its display, or the cut size asked again */
static void port_system_pump(void)
{
	struct port_system_message message;
	int taken;
	double asked, got;
	for (taken = 0; taken < 4096; taken++)
	{
		int any;
		asked = port_window_clock();
		any = port_system_peek(&message, NULL, 0, 0, PORT_SYSTEM_REMOVE);
		got = port_window_clock();
		port_window_on_event_part(any ? PORT_WINDOW_EVENT_ASK : PORT_WINDOW_EVENT_EMPTY, got - asked);
		if (!any)
			break;
		port_window_on_message(port_system_kind(message.message));
		port_system_dispatch(&message);
		port_window_on_event_part(PORT_WINDOW_EVENT_HANDLE, port_window_clock() - got);
	}
	asked = port_window_clock();
	if (port_system_full)
		port_system_keep_full();
	else
		port_system_ask_again();
	port_window_on_event_part(PORT_WINDOW_EVENT_KEEP, port_window_clock() - asked);
}

/* round 342: whether the queue holds a message of any kind now (README.md
   "Where the events' time goes"). The system's status of the queue: its
   high half the kinds of message in the queue now (posted messages, those
   sent from other threads, the keys and the mouse, the raw input, a
   repaint, a timer, a hot key: every kind the pump's asks take), read
   without a turn of Wine's server, where an ask of the queue after a pause
   takes one. 1 when it cannot be asked */
#define PORT_SYSTEM_ALL_KINDS 0x04ffu
static int port_system_has_messages(void)
{
	if (!port_system_queue_status)
		return 1;
	return (port_system_queue_status(PORT_SYSTEM_ALL_KINDS) >> 16) != 0;
}

static int port_system_capture(int on)
{
	if (on)
	{
		port_system_clip_to_window();
		if (!port_system_hidden)
			port_system_show_cursor(0);
		port_system_hidden = 1;
	}
	else
	{
		port_system_clip(NULL);
		if (port_system_hidden)
			port_system_show_cursor(1);
		port_system_hidden = 0;
	}
	return 1;
}

/* full screen: the window without its frame over the whole display it
   is on; off: the frame, size and place it had */
static int port_system_fullscreen(int on)
{
	if (on && !port_system_full)
	{
		struct port_system_rect whole;
		if (!port_system_window_rect(port_system_window, &port_system_before_full))
			return 0;
		if (!port_system_display(&whole))
			return 0;
		port_system_full = 1;
		port_system_short = 0;
		port_system_waiting = port_system_display_changed = 0;
		port_system_asking = 1;
		port_system_set_long(port_system_window, PORT_SYSTEM_STYLE_INDEX,
			(int32_t)(PORT_SYSTEM_POPUP | PORT_SYSTEM_VISIBLE));
		port_system_place(port_system_window, NULL, whole.left, whole.top, whole.right - whole.left,
			whole.bottom - whole.top, PORT_SYSTEM_FRAME_CHANGED);
		port_system_asking = 0;
	}
	else if (!on && port_system_full)
	{
		port_system_full = 0;
		port_system_tries = 0;
		port_system_asking = 1;
		port_system_set_long(port_system_window, PORT_SYSTEM_STYLE_INDEX,
			(int32_t)(PORT_SYSTEM_STYLE | PORT_SYSTEM_VISIBLE));
		port_system_place(port_system_window, NULL, port_system_before_full.left, port_system_before_full.top,
			port_system_before_full.right - port_system_before_full.left,
			port_system_before_full.bottom - port_system_before_full.top,
			PORT_SYSTEM_FRAME_CHANGED | PORT_SYSTEM_KEEP_ORDER);
		port_system_asking = 0;
		port_system_check_asked();
	}
	if (port_system_hidden)
		port_system_clip_to_window();
	return 1;
}

static int port_system_has_focus(void)
{
	return port_system_focus() == port_system_window;
}

static void port_system_describe(char *text, size_t room)
{
	snprintf(text, room, "the system's own window calls");
}

static unsigned port_system_window_id(void)
{
	return 0;
}

static int port_system_title(const char *text)
{
	if (!port_system_window)
		return 0;
	if (!port_system_set_text)
	{
		port_window_note("the system has no call to set the window's title; the title shows no frame rate");
		return 0;
	}
	return port_system_set_text(port_system_window, text) != 0;
}

/* the player's close: the window hidden, so it leaves the display at once
   while the start-up's exit runs the exit-time functions on a thread of
   its own (the window itself goes with the process) */
static int port_system_hide(void)
{
	if (!port_system_window)
		return 0;
	port_system_show_window(port_system_window, PORT_SYSTEM_HIDE);
	return 1;
}

const struct port_window_backend port_window_system_backend = {
	"system", port_system_open, port_system_resize, port_system_size, port_system_show, port_system_pump, port_system_capture,
	port_system_has_focus, port_system_fullscreen, port_system_describe, port_system_window_id, port_system_title,
	port_system_hide, port_system_has_messages};

#endif
