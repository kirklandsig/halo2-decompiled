/* port/window/window_system.c: the window on Windows, through the
   system's own window calls. The program imports the calls
   from the system's user, graphics and input method libraries, as any
   program with a window does: a program that keeps the names as text and
   looks each one up while it runs looks to a virus scanner as if it hid
   what it does. Four calls alone are looked up, those that came with
   Windows 10: a program that imports a call its Windows lacks does not
   start. Their structures and numbers are declared below in the port's
   own words, from Windows's public documentation. On Linux this file is
   empty.

   What it does: one window class and window of the frame's size (its
   first size chosen by window.c from the main display's work area, the
   desktop less its task bar, less the window's frame; the window centred
   in the work area), with a frame the player can drag to resize it, each frame stretched into it by
   the graphics library's device-independent bitmap call (the picture
   fitted with black bars round it, window_draw.c; with the linear or sharp
   filter, HALO2_PORT_WINDOW_FILTER, the picture blended by window_draw.c's own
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
   What a real PC does and Wine does not show
   (the test's pc mode hands the calls below to stand-ins that do
   it): displays of different densities (the window drawn at each
   display's own, and following the system's place for it when it moves to
   another), a key message with no scan code, both shift keys at once, the
   left control key the system makes up before the right alt key of many
   layouts, a mouse whose raw reports are places and not motion (a remote
   desktop, a virtual machine), wheels of fine steps, a button let go
   outside the window, the pointer's hold taken off by another program, a
   window made active by its title bar, a display unplugged during full
   screen, the screen saver, and the end of the session.
   A thread of the window's own
   (HALO2_PORT_WINDOW_THREAD, README.md "Held by its title bar"). While a
   player holds the window by its title bar or a border, or has its system
   menu open, the system keeps the window's messages in a loop of its own
   until the button is up, and the thread that took them stands still that
   long. So the window has a thread that does nothing but open it and take
   its messages, and the game's thread goes on: it draws each frame
   straight into the window (port_system_show; nothing is handed over),
   and what else it asks of the window (a size, full screen, the title)
   goes to the window's thread as a message, which the system's own loops
   hand on as well (port_system_call). The keys and the mouse reach
   window_player.c as they come, under its lock. With 0 the presenting thread
   opens the window and takes its messages at the frames and the reads.
   While such a loop runs, with either way, the game's keys and buttons are
   let go and the mouse is the player's (port_system_loop), so that nothing
   stays held whose release the loop took.
   A size the window asks for itself (at its opening, at its own resize,
   on its way back from full screen) that the system cuts while the
   display reads no size (under Wine, for a moment while another program
   of the prefix starts: the window is left with no inside, and nothing it
   is given is shown) is asked for again at a later frame's events, once
   the display reads a size (port_system_check_asked). */

#ifdef _WIN32

#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "window_parts.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */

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

/* where a window goes when it is shown (3: maximised), minimised, maximised
   and neither */
struct port_system_placement
{
	uint32_t size, flags, show;
	struct port_system_point minimised, maximised;
	struct port_system_rect normal;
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

/* one of the system's helps for the keyboard (sticky keys, toggle keys,
   filter keys): its size, its flags, and for the last its four times */
struct port_system_help
{
	uint32_t size, flags, times[4];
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
#define PORT_SYSTEM_SHOWN_MAXIMISED 3u          /* a placement's word for a maximised window */
#define PORT_SYSTEM_HIDE 0                     /* the show call's word for hidden (the player's close) */
#define PORT_SYSTEM_WORK_AREA 0x30u             /* the system parameter: the main display's work area */
#define PORT_SYSTEM_NO_ACTIVATE 0x0010u
#define PORT_SYSTEM_ACTIVATE_AND_EAT 2 /* the answer to a press on a window not active */
#define PORT_SYSTEM_SETTLE_MS 250u               /* a display size held this long is the display's (README.md) */
#define PORT_SYSTEM_KEEP_DISPLAY_ON 0x80000002u  /* the execution state: from now on (continuous), the display required */
#define PORT_SYSTEM_DISPLAY_MAY_REST 0x80000000u /* from now on nothing required */
#define PORT_SYSTEM_HELP_ON 1u                  /* a help's flags: the player uses it; its shortcut works; it asks first */
#define PORT_SYSTEM_HELP_SHORTCUT 4u
#define PORT_SYSTEM_HELP_ASKS 8u
#define PORT_SYSTEM_LEAVE 0                    /* look at the queue, and leave the message on it */
#define PORT_SYSTEM_REMOVE 1                   /* take a message off the queue */
#define PORT_SYSTEM_ARROW ((const char *)(uintptr_t)32512)
#define PORT_SYSTEM_SIZE_ONLY 0x16u              /* keep the place, the order and the activation */
#define PORT_SYSTEM_RAW_INPUT_DATA 0x10000003u
#define PORT_SYSTEM_RAW_MOUSE 0u
#define PORT_SYSTEM_ABSOLUTE 1u                 /* the report is a place, 0 to 65535 across the main display */
#define PORT_SYSTEM_WHOLE_DESKTOP 2u            /* or across all of them */
#define PORT_SYSTEM_DISPLAY_WIDTH 0             /* the system's metrics: the main display, all the displays */
#define PORT_SYSTEM_DISPLAY_HEIGHT 1
#define PORT_SYSTEM_DESKTOP_WIDTH 78
#define PORT_SYSTEM_DESKTOP_HEIGHT 79
#define PORT_SYSTEM_SCREEN_SAVER 0xf140u        /* the system commands that start the saver and turn the display off */
#define PORT_SYSTEM_DISPLAY_OFF 0xf170u
#define PORT_SYSTEM_EACH_DISPLAY ((void *)(intptr_t)-4) /* aware of each display's density, the frame drawn for it */
#define PORT_SYSTEM_SCAN_OF_KEY 4u              /* a virtual key to its scan code, 0xe0 above an extended one */
#define PORT_SYSTEM_WHEEL_NOTCH 120
#define PORT_SYSTEM_ASK_MS 1000u                /* the queue is asked at least this often */
#define PORT_SYSTEM_HOLD_MS 250u                /* the pointer's hold is looked at this often */
#define PORT_SYSTEM_END_MS 4000u                /* the end of the session waits this long for the program's own */
#define PORT_SYSTEM_TURN_MS 50u                 /* the window's own thread looks after the window this often */
#define PORT_SYSTEM_CALL_MS 2000u               /* the game's thread waits this long at most for the window's */
#define PORT_SYSTEM_STILL_MS 100u               /* no frame for this long: the last one is drawn again when needed */
#define PORT_SYSTEM_FRONT_MS 30000u             /* so long the program's text window is no player's doing, */
#define PORT_SYSTEM_FRONT_AGAIN_MS 250u         /* it is looked for this often, */
#define PORT_SYSTEM_FRONT_TURNS 3               /* and put behind so many times */
#define PORT_SYSTEM_ROOT_OWNER 3u               /* the window that owns another, and those between them */
/* virtual keys (by number: the key messages' first word) */
enum
{
	PORT_SYSTEM_MOUSE_LEFT = 1, PORT_SYSTEM_MOUSE_RIGHT = 2, PORT_SYSTEM_PAUSE_KEY = 0x13, PORT_SYSTEM_ALT = 0x12,
	PORT_SYSTEM_LEFT_SHIFT = 0xa0, PORT_SYSTEM_RIGHT_SHIFT = 0xa1, PORT_SYSTEM_TEXT_KEY = 0xe7,
	PORT_SYSTEM_OWN_KEY = 0x5b /* the left one; the right one comes next */
};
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
	PORT_SYSTEM_SIDE_DOWN = 0x20b, PORT_SYSTEM_SIDE_UP = 0x20c, PORT_SYSTEM_DISPLAY_CHANGE = 0x7e,
	PORT_SYSTEM_SESSION_END = 0x16, PORT_SYSTEM_MOUSE_ACTIVATE = 0x21, PORT_SYSTEM_DENSITY_CHANGE = 0x2e0,
	PORT_SYSTEM_KEYS_FIRST = 0x100, PORT_SYSTEM_KEYS_LAST = 0x109, PORT_SYSTEM_TIMER = 0x113,
	/* the system's own loops: a move or a sizing, a menu */
	PORT_SYSTEM_MENU_BEGINS = 0x211, PORT_SYSTEM_MENU_ENDS = 0x212, PORT_SYSTEM_MOVE_BEGINS = 0x231,
	PORT_SYSTEM_MOVE_ENDS = 0x232,
	/* the program's own messages to the window's thread (from 0x8000 on
	   they are the program's to give a meaning) */
	PORT_SYSTEM_DO_GO = 0x8001, PORT_SYSTEM_DO_RESIZE, PORT_SYSTEM_DO_CAPTURE, PORT_SYSTEM_DO_FULL,
	PORT_SYSTEM_DO_FOCUS, PORT_SYSTEM_DO_TITLE, PORT_SYSTEM_DO_WAITING, PORT_SYSTEM_DO_HIDE, PORT_SYSTEM_DO_MARK
};

/* ---- the calls ---- */

static void *port_system_user; /* the library the four newer calls are looked up in */
static void *port_system_window;
static int port_system_hidden, port_system_full;
static struct port_system_rect port_system_before_full;
/* the window was maximised when it went to full screen, and its placement */
static int port_system_was_maximised;
static struct port_system_placement port_system_placement_before;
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
/* for what a real PC does: when the
   queue was last asked and the pointer's hold last looked at (the
   system's milliseconds); the time of the message in hand; the shift keys
   the window has as held (left, right); the mouse's buttons it has as
   held, a bit each; the part of a wheel's notch turned so far; the last
   place an absolute mouse gave, in 65,535ths of a pixel, across which
   displays, and whether there is one; and the window made active by a
   press on its frame, whose hold of the pointer waits for the release */
static uint32_t port_system_asked_at, port_system_hold_seen, port_system_message_time;
/* the program's text window in front of this one (port_system_leave_text_behind):
   when this one opened, when that was last looked at, and how often this one
   may still take the front back */
static uint32_t port_system_opened_at, port_system_front_asked;
static int port_system_front_turns;
static int port_system_shifts[2], port_system_wheel_part;
static int port_system_controls[2]; /* the left and the right control key are down, by the window's own messages */
static unsigned port_system_buttons;
static int64_t port_system_place_x, port_system_place_y;
static int port_system_place_known, port_system_place_desktop;
static int port_system_frame_press, port_system_hold_waits;
static int port_system_capture(int on);
/* the system's own loop under way (a
   move, a sizing, a menu); the window's own thread: 0 none, 1 it has one,
   2 it has one and each taking of the events waits until every message
   the queue holds is handled (for tests); that thread's number; and what
   the two threads share, under the lock: whether the opening is done and
   how it went, the marks asked for and met, the title to set */
static int port_system_looping, port_system_threaded, port_system_going;
static unsigned long port_system_thread;
static pthread_mutex_t port_system_thread_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_system_thread_told = PTHREAD_COND_INITIALIZER;
static int port_system_opened, port_system_open_done;
static unsigned long port_system_marks_asked, port_system_marks_met;
static char port_system_title_text[128];
static char *port_system_why;
static size_t port_system_why_room;
/* the last frame shown, kept for the window's own thread, which draws it
   again when a part of the window is uncovered or its size changes while
   no frame comes (a level's loading); drawing is one thread's at a time */
static pthread_mutex_t port_system_draw_lock = PTHREAD_MUTEX_INITIALIZER;
static struct
{
	unsigned char *pixels;
	size_t room;
	unsigned width, height;
	uint32_t shown_at;
} port_system_last;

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
static uint64_t (PORT_SYSTEM_CALL *port_system_ticks)(void);
static int (PORT_SYSTEM_CALL *port_system_set_text)(void *window, const char *text);
/* for the window's own thread: the wait for a message, a message to the
   window that is waited for or not, and a timer */
static int (PORT_SYSTEM_CALL *port_system_wait_message)(struct port_system_message *message, void *window,
	uint32_t first, uint32_t last);
static intptr_t (PORT_SYSTEM_CALL *port_system_send)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam,
	uint32_t how, uint32_t milliseconds, uintptr_t *result);
static int (PORT_SYSTEM_CALL *port_system_post)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static uintptr_t (PORT_SYSTEM_CALL *port_system_set_timer)(void *window, uintptr_t number, uint32_t milliseconds,
	void *routine);
/* the kinds of message the thread's queue holds now */
static uint32_t (PORT_SYSTEM_CALL *port_system_queue_status)(uint32_t kinds);
/* a window's placement */
static int (PORT_SYSTEM_CALL *port_system_get_placement)(void *window, struct port_system_placement *placement);
static int (PORT_SYSTEM_CALL *port_system_set_placement)(void *window, const struct port_system_placement *placement);
/* the four that came with Windows 10, each NULL on an older one, which
   the window does without: the process aware of each display's density,
   the density a window or the system has, and a frame's size at one */
static int (PORT_SYSTEM_CALL *port_system_each_display)(void *context);
static uint32_t (PORT_SYSTEM_CALL *port_system_window_density)(void *window);
static uint32_t (PORT_SYSTEM_CALL *port_system_first_density)(void);
static int (PORT_SYSTEM_CALL *port_system_adjust_for)(struct port_system_rect *rect, uint32_t style, int menu,
	uint32_t extended, uint32_t density);
/* a virtual key's scan code; whether a key is down by the keys this
   window's thread has been given (never those of another program); the
   pointer's room now; the mouse kept from a button's press to its
   release; and no picture of the system's own over a window that is slow
   to answer */
static uint32_t (PORT_SYSTEM_CALL *port_system_map_key)(uint32_t code, uint32_t kind);
static int16_t (PORT_SYSTEM_CALL *port_system_key_now)(int key);
static int (PORT_SYSTEM_CALL *port_system_clip_now)(struct port_system_rect *rect);
static void *(PORT_SYSTEM_CALL *port_system_take_mouse)(void *window);
static int (PORT_SYSTEM_CALL *port_system_leave_mouse)(void);
static void (PORT_SYSTEM_CALL *port_system_no_ghost)(void);
/* the input method editor off for a thread */
static int (PORT_SYSTEM_CALL *port_system_no_editor)(uint32_t thread);
/* the window in front of all others, and this one put there; the program's own
   text window (NULL: none), and the window that another one belongs to */
static void *(PORT_SYSTEM_CALL *port_system_front)(void);
static int (PORT_SYSTEM_CALL *port_system_to_front)(void *window);
static void *(PORT_SYSTEM_CALL *port_system_text_window)(void);
static void *(PORT_SYSTEM_CALL *port_system_owner)(void *window, uint32_t which);

/* each pointer with the system's call it is given, imported with the
   pointer's own type (a test that builds this file on another system says
   first where it takes them from: PORT_SYSTEM_OWN). The time is the
   system's wide one: the narrow one's name is also a call of the game's
   own, which is the runtime's here. */
#define PORT_SYSTEM_CALLS(CALL) \
	CALL(port_system_register, RegisterClassExA) CALL(port_system_create, CreateWindowExA) \
	CALL(port_system_show_window, ShowWindow) CALL(port_system_peek, PeekMessageA) \
	CALL(port_system_dispatch, DispatchMessageA) CALL(port_system_default, DefWindowProcA) \
	CALL(port_system_adjust, AdjustWindowRectEx) CALL(port_system_place, SetWindowPos) \
	CALL(port_system_get_dc, GetDC) CALL(port_system_release_dc, ReleaseDC) \
	CALL(port_system_load_cursor, LoadCursorA) CALL(port_system_clip, ClipCursor) \
	CALL(port_system_client, GetClientRect) CALL(port_system_to_screen, ClientToScreen) \
	CALL(port_system_show_cursor, ShowCursor) CALL(port_system_focus, GetFocus) \
	CALL(port_system_register_raw, RegisterRawInputDevices) CALL(port_system_raw_data, GetRawInputData) \
	CALL(port_system_stretch, StretchDIBits) CALL(port_system_stretch_mode, SetStretchBltMode) \
	CALL(port_system_set_long, SetWindowLongA) CALL(port_system_window_rect, GetWindowRect) \
	CALL(port_system_monitor_of, MonitorFromWindow) CALL(port_system_monitor_info, GetMonitorInfoA) \
	CALL(port_system_fill, PatBlt) CALL(port_system_metric, GetSystemMetrics) \
	CALL(port_system_parameter, SystemParametersInfoA) CALL(port_system_desktop, GetDesktopWindow) \
	CALL(port_system_iconic, IsIconic) CALL(port_system_density_aware, SetProcessDPIAware) \
	CALL(port_system_execution_state, SetThreadExecutionState) CALL(port_system_set_text, SetWindowTextA) \
	CALL(port_system_wait_message, GetMessageA) CALL(port_system_send, SendMessageTimeoutA) \
	CALL(port_system_post, PostMessageA) CALL(port_system_set_timer, SetTimer) \
	CALL(port_system_queue_status, GetQueueStatus) CALL(port_system_get_placement, GetWindowPlacement) \
	CALL(port_system_set_placement, SetWindowPlacement) CALL(port_system_map_key, MapVirtualKeyA) \
	CALL(port_system_key_now, GetKeyState) CALL(port_system_clip_now, GetClipCursor) \
	CALL(port_system_take_mouse, SetCapture) CALL(port_system_leave_mouse, ReleaseCapture) \
	CALL(port_system_no_ghost, DisableProcessWindowsGhosting) CALL(port_system_no_editor, ImmDisableIME) \
	CALL(port_system_module, GetModuleHandleA) CALL(port_system_front, GetForegroundWindow) \
	CALL(port_system_to_front, SetForegroundWindow) CALL(port_system_text_window, GetConsoleWindow) \
	CALL(port_system_owner, GetAncestor) \
	CALL(port_system_ticks, GetTickCount64)
#ifndef PORT_SYSTEM_OWN
#define PORT_SYSTEM_OWN(name) name
#define PORT_SYSTEM_DECLARE(pointer, name) __declspec(dllimport) __typeof__(*pointer) name;
PORT_SYSTEM_CALLS(PORT_SYSTEM_DECLARE)
#undef PORT_SYSTEM_DECLARE
#endif

/* the time as a message is stamped with it, in milliseconds */
static uint32_t port_system_now(void)
{
	return (uint32_t)port_system_ticks();
}

/* the calls the display's place and the free room are read with, which a
   test may hand to stand-ins of its own (port_window_system_stand_in), so
   that one reading fails or gives a size of the test's; and the call that
   sets the title (a slow stand-in for the title's spacing,
   README.md "Where the events' time goes"); and the calls through which
   a real PC does what Wine does not (above): their names, the pointers
   they fill, the system's own call (from the window's opening on), and the
   stand-ins given (NULL: the system's own) */
static struct
{
	const char *name;
	void **call;
	void *own, *stand_in;
} port_system_display_calls[] = {
	{"MonitorFromWindow", (void **)&port_system_monitor_of, NULL, NULL},
	{"GetMonitorInfoA", (void **)&port_system_monitor_info, NULL, NULL},
	{"GetWindowRect", (void **)&port_system_window_rect, NULL, NULL},
	{"GetSystemMetrics", (void **)&port_system_metric, NULL, NULL},
	{"SystemParametersInfoA", (void **)&port_system_parameter, NULL, NULL},
	{"SetWindowTextA", (void **)&port_system_set_text, NULL, NULL},
	{"SetProcessDPIAware", (void **)&port_system_density_aware, NULL, NULL},
	{"SetProcessDpiAwarenessContext", (void **)&port_system_each_display, NULL, NULL},
	{"GetDpiForWindow", (void **)&port_system_window_density, NULL, NULL},
	{"GetDpiForSystem", (void **)&port_system_first_density, NULL, NULL},
	{"AdjustWindowRectExForDpi", (void **)&port_system_adjust_for, NULL, NULL},
	{"SetWindowPos", (void **)&port_system_place, NULL, NULL},
	{"GetRawInputData", (void **)&port_system_raw_data, NULL, NULL},
	{"MapVirtualKeyA", (void **)&port_system_map_key, NULL, NULL},
	{"GetKeyState", (void **)&port_system_key_now, NULL, NULL},
	{"ClipCursor", (void **)&port_system_clip, NULL, NULL},
	{"GetClipCursor", (void **)&port_system_clip_now, NULL, NULL},
	{"SetCapture", (void **)&port_system_take_mouse, NULL, NULL},
	{"ReleaseCapture", (void **)&port_system_leave_mouse, NULL, NULL},
	{"DisableProcessWindowsGhosting", (void **)&port_system_no_ghost, NULL, NULL},
	{"GetTickCount64", (void **)&port_system_ticks, NULL, NULL},
	{"DefWindowProcA", (void **)&port_system_default, NULL, NULL},
	{"PeekMessageA", (void **)&port_system_peek, NULL, NULL},
	{"GetForegroundWindow", (void **)&port_system_front, NULL, NULL},
	{"SetForegroundWindow", (void **)&port_system_to_front, NULL, NULL},
	{"GetConsoleWindow", (void **)&port_system_text_window, NULL, NULL},
	{"GetAncestor", (void **)&port_system_owner, NULL, NULL},
};
#define PORT_SYSTEM_DISPLAY_CALLS (sizeof(port_system_display_calls) / sizeof(port_system_display_calls[0]))

/* the system's calls, and the stand-ins in place of those that have one */
static void port_system_take_calls(void)
{
	size_t i;
#define PORT_SYSTEM_TAKE(pointer, name) pointer = PORT_SYSTEM_OWN(name);
	PORT_SYSTEM_CALLS(PORT_SYSTEM_TAKE)
#undef PORT_SYSTEM_TAKE
	*(void **)&port_system_each_display = dlsym(port_system_user, "SetProcessDpiAwarenessContext");
	*(void **)&port_system_window_density = dlsym(port_system_user, "GetDpiForWindow");
	*(void **)&port_system_first_density = dlsym(port_system_user, "GetDpiForSystem");
	*(void **)&port_system_adjust_for = dlsym(port_system_user, "AdjustWindowRectExForDpi");
	for (i = 0; i < PORT_SYSTEM_DISPLAY_CALLS; i++)
		port_system_display_calls[i].own = *port_system_display_calls[i].call;
	for (i = 0; i < PORT_SYSTEM_DISPLAY_CALLS; i++)
		if (port_system_display_calls[i].stand_in)
			*port_system_display_calls[i].call = port_system_display_calls[i].stand_in == PORT_WINDOW_SYSTEM_LACKS ?
				NULL : port_system_display_calls[i].stand_in;
}

int port_window_system_stand_in(const char *name, void *call)
{
	size_t i;
	for (i = 0; i < PORT_SYSTEM_DISPLAY_CALLS; i++)
		if (name && strcmp(name, port_system_display_calls[i].name) == 0)
		{
			port_system_display_calls[i].stand_in = call;
			if (call)
				*port_system_display_calls[i].call = call == PORT_WINDOW_SYSTEM_LACKS ? NULL : call;
			else if (port_system_user)
				*port_system_display_calls[i].call = port_system_display_calls[i].own;
			return 1;
		}
	return 0;
}

/* a key's scan code (set 1, as the key messages give it) to its USB HID
   usage; extended codes (the extended bit set) in the second table */
static const unsigned char port_system_keys[0x5a] = {
	0, 41, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 45, 46, 42, 43,      /* 0x00: escape, 1-0, minus, equals, backspace, tab */
	20, 26, 8, 21, 23, 28, 24, 12, 18, 19, 47, 48, 40, 224, 4, 22,      /* 0x10: q-p, brackets, enter, left control, a, s */
	7, 9, 10, 11, 13, 14, 15, 51, 52, 53, 225, 49, 29, 27, 6, 25,       /* 0x20: d-l, semicolon, apostrophe, grave, left shift, backslash, z-v */
	5, 17, 16, 54, 55, 56, 229, 85, 226, 44, 57, 58, 59, 60, 61, 62,    /* 0x30: b, n, m, comma, period, slash, right shift, keypad *, left alt, space, caps lock, f1-f5 */
	63, 64, 65, 66, 67, 72, 71, 95, 96, 97, 86, 92, 93, 94, 87, 89,     /* 0x40: f6-f10, pause, scroll lock, keypad 7-9, -, 4-6, +, 1 */
	90, 91, 98, 99, 70, 0, 100, 68, 69, 103};                           /* 0x50: keypad 2, 3, 0, period, print screen with alt, the key by a short left shift, f11, f12, keypad = */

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
	return port_system_key_now && (port_system_key_now(key) & 0x8000) != 0;
}

/* Many keyboard layouts have a right alt key that types third signs. The
   system sends such a press as two: a left control key nobody pressed,
   then the right alt key, of the same time. The first is left out, or the
   key would press whatever the map gives the left control key. */
static int port_system_made_up_control(void)
{
	struct port_system_message next;
	return port_system_peek(&next, NULL, PORT_SYSTEM_KEYS_FIRST, PORT_SYSTEM_KEYS_LAST, 0) &&
		(next.message == PORT_SYSTEM_KEY_DOWN || next.message == PORT_SYSTEM_KEY_UP ||
			next.message == PORT_SYSTEM_ALT_KEY_DOWN || next.message == PORT_SYSTEM_ALT_KEY_UP) &&
		next.wparam == PORT_SYSTEM_ALT && (next.lparam & (1 << 24)) && next.time == port_system_message_time;
}

/* The two shift keys held at once: the system sends no message for the
   first of them let go, and one for the last. Once one of the two is up
   (at each turn of the events), or a release came, the state of the keys
   now decides. A release the keys' state does not show (a key made by
   another program) is taken as its message says. */
static void port_system_check_shifts(void)
{
	int left, right;
	if (!port_system_shifts[0] || !port_system_shifts[1])
		return;
	left = port_system_is_down(PORT_SYSTEM_LEFT_SHIFT);
	right = port_system_is_down(PORT_SYSTEM_RIGHT_SHIFT);
	if (left == right)
		return;
	port_system_shifts[left ? 1 : 0] = 0;
	port_window_on_event();
	port_window_on_key(left ? 229 : 225, 0);
}

/* the shift keys that are down as the window gets the keys (the focus
   gained, the system's loop over): the game has neither until its next
   press, but the system says nothing of the first of two let go, whichever
   of them the window saw pressed */
static void port_system_shifts_now(void)
{
	port_system_shifts[0] = port_system_is_down(PORT_SYSTEM_LEFT_SHIFT);
	port_system_shifts[1] = port_system_is_down(PORT_SYSTEM_RIGHT_SHIFT);
}

static void port_system_key(uintptr_t virtual_key, intptr_t lparam, int down)
{
	unsigned code = (unsigned)(lparam >> 16) & 0xff, key;
	int extended = (lparam & (1 << 24)) != 0;
	if (down && (lparam & (1 << 30)))
		return; /* held: a repeat */
	if (down && port_system_looping)
		return; /* the loop's: its release may be the loop's too */
	if (down)
		port_system_front_turns = 0;
	if (virtual_key == PORT_SYSTEM_TEXT_KEY)
		return; /* a sign another program types: its code is the sign's */
	if (!code && virtual_key && port_system_map_key)
	{
		/* a key made with no scan code (a keyboard on the screen, a
		   remote desktop, a tool that gives a button a key) */
		unsigned full = port_system_map_key((uint32_t)virtual_key, PORT_SYSTEM_SCAN_OF_KEY);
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
	if (key == 225 || key == 229)
		port_system_shifts[key == 229] = down;
	if (key == 224 || key == 228)
		port_system_controls[key == 228] = down;
}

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
			port_system_parameter(port_system_help_kinds[i].set, port_system_help_kinds[i].size,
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
		if (port_system_help_changed[i] || !port_system_parameter(port_system_help_kinds[i].get, help.size, &help, 0) ||
			(help.flags & PORT_SYSTEM_HELP_ON) || !(help.flags & PORT_SYSTEM_HELP_SHORTCUT))
			continue;
		port_system_help_before[i] = help;
		help.flags &= ~(PORT_SYSTEM_HELP_SHORTCUT | PORT_SYSTEM_HELP_ASKS);
		if (port_system_parameter(port_system_help_kinds[i].set, help.size, &help, 0))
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
	return (port_system_controls[0] || port_system_controls[1]) && !port_system_looping &&
		!port_system_is_down(PORT_SYSTEM_ALT) && !port_system_is_down(PORT_SYSTEM_OWN_KEY) &&
		!port_system_is_down(PORT_SYSTEM_OWN_KEY + 1);
}

/* the shortcuts out of the game's way with the focus, back without it */
static void port_system_shortcuts(int ours)
{
	if (ours)
		port_system_put_helps_away();
	else
		port_system_put_helps_back();
}

/* The display kept on while the window is open (a gamepad's input does not
   count as the user's), but not for a window put away in the task bar:
   the PC of a player who left would never rest or lock itself. On the
   window's thread: the state is the thread's that asks. */
static void port_system_keep_display(int on)
{
	static int kept;
	if (kept == on + 1)
		return;
	kept = on + 1;
	port_system_execution_state(on ? PORT_SYSTEM_KEEP_DISPLAY_ON : PORT_SYSTEM_DISPLAY_MAY_REST);
}

/* A mouse whose reports are places (a remote desktop, a virtual machine, a
   tablet): the motion is the way from the last place to this one, in the
   pixels of the displays they go across; what is less than a pixel waits
   for the next. */
static void port_system_absolute(const struct port_system_raw_input *input)
{
	int desktop = (input->flags & PORT_SYSTEM_WHOLE_DESKTOP) != 0, dx = 0, dy = 0;
	int width = port_system_metric(desktop ? PORT_SYSTEM_DESKTOP_WIDTH : PORT_SYSTEM_DISPLAY_WIDTH);
	int height = port_system_metric(desktop ? PORT_SYSTEM_DESKTOP_HEIGHT : PORT_SYSTEM_DISPLAY_HEIGHT);
	int64_t x = (int64_t)input->dx * width, y = (int64_t)input->dy * height;
	if (width <= 0 || height <= 0)
		return;
	if (port_system_place_known && desktop == port_system_place_desktop)
	{
		dx = (int)((x - port_system_place_x) / 65535);
		dy = (int)((y - port_system_place_y) / 65535);
		port_system_place_x += (int64_t)dx * 65535;
		port_system_place_y += (int64_t)dy * 65535;
	}
	else
	{
		port_system_place_x = x;
		port_system_place_y = y;
		port_system_place_known = 1;
		port_system_place_desktop = desktop;
	}
	if (dx || dy)
	{
		port_window_on_event();
		port_window_on_motion(dx, dy);
	}
}

/* A button of the mouse: while any is held the mouse's messages stay the
   window's wherever the pointer goes, so a release outside it is not lost
   (the pointer is not always held inside: HALO2_PORT_WINDOW_CAPTURE=0). */
static void port_system_button(unsigned button, int down)
{
	unsigned before = port_system_buttons;
	port_window_on_event();
	if (down && port_system_looping)
		return;
	if (down)
	{
		port_system_buttons |= 1u << button;
		port_system_front_turns = 0;
	}
	else
		port_system_buttons &= ~(1u << button);
	if (!before && port_system_buttons && port_system_take_mouse)
		port_system_take_mouse(port_system_window);
	else if (before && !port_system_buttons && port_system_leave_mouse)
		port_system_leave_mouse();
	port_window_on_button(button, down);
}

/* the focus gone: what was under way with it is over */
static void port_system_let_input_go(void)
{
	if (port_system_buttons && port_system_leave_mouse)
		port_system_leave_mouse();
	port_system_buttons = 0;
	port_system_shifts[0] = port_system_shifts[1] = 0;
	port_system_wheel_part = 0;
	port_system_place_known = 0;
	port_system_frame_press = 0;
}

/* The system's own loop begins or ends: the window held by its title bar
   or a border, or its system menu open. The loop takes the keys and the
   mouse for itself, and a release it took is never told, so the game's
   keys and buttons are let go as it begins and again as it ends (a key
   still down then counts from its next press); and the pointer is the
   player's until it ends. The mouse's messages are not given back here:
   the loop has them by now, and would end. */
static void port_system_loop(int on)
{
	if (on == port_system_looping)
		return;
	if (on && port_system_hidden)
	{
		port_system_capture(0);
		port_system_hold_waits = 1;
	}
	port_system_looping = on;
	port_system_buttons = 0;
	port_system_shifts[0] = port_system_shifts[1] = 0;
	port_system_wheel_part = 0;
	port_system_place_known = 0;
	if (!on)
		port_system_shifts_now();
	port_window_on_loop(on);
}

/* The window's inside, on the desktop; 0 when it has none (minimised, or
   cut to its frame). */
static int port_system_inside(struct port_system_rect *rect)
{
	struct port_system_point corner[2];
	if (!port_system_client(port_system_window, rect) || rect->right <= rect->left || rect->bottom <= rect->top)
		return 0;
	corner[0].x = rect->left;
	corner[0].y = rect->top;
	corner[1].x = rect->right;
	corner[1].y = rect->bottom;
	port_system_to_screen(port_system_window, &corner[0]);
	port_system_to_screen(port_system_window, &corner[1]);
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
	port_system_clip(port_system_inside(&rect) ? &rect : NULL);
}

/* The pointer has one room for all programs: another one's call, or the
   system's own when a window of its own came up, takes the window's hold
   off without a word. Looked at a few times a second, and put back. */
static void port_system_keep_hold(uint32_t now)
{
	struct port_system_rect held, wanted;
	if (!port_system_hidden || !port_system_clip_now || now - port_system_hold_seen < PORT_SYSTEM_HOLD_MS)
		return;
	port_system_hold_seen = now;
	if (port_system_inside(&wanted) && port_system_clip_now(&held) &&
		(held.left != wanted.left || held.top != wanted.top || held.right != wanted.right ||
			held.bottom != wanted.bottom))
		port_system_clip(&wanted);
}

/* The end of a press on the window's frame that made it active, or of the
   system's own loop: the pointer held now, if it was asked for
   meanwhile. */
static void port_system_end_frame_press(void)
{
	if ((!port_system_frame_press && !port_system_hold_waits) || port_system_looping ||
		port_system_is_down(PORT_SYSTEM_MOUSE_LEFT) || port_system_is_down(PORT_SYSTEM_MOUSE_RIGHT))
		return;
	port_system_frame_press = 0;
	if (port_system_hold_waits)
		port_system_capture(1);
}

/* the window's outer size for an inside, at the density of the display it
   is on (the main display's before it is open): the frame is thicker on a
   denser one */
static void port_system_outer(struct port_system_rect *rect)
{
	uint32_t density = port_system_window ? port_system_window_density ? port_system_window_density(port_system_window) : 0
		: port_system_first_density ? port_system_first_density() : 0;
	if (!density || !port_system_adjust_for ||
		!port_system_adjust_for(rect, PORT_SYSTEM_STYLE, 0, 0, density))
		port_system_adjust(rect, PORT_SYSTEM_STYLE, 0, 0);
}

static void port_system_turn(void);
static void port_system_draw_last(void);
static intptr_t port_system_do(uint32_t message, uintptr_t wparam, intptr_t lparam);

/* the window got the keyboard's focus, or lost it. The start menu's key that was kept back
   (port_system_start_kept) is Escape to the game: it pauses behind the menu */
static void port_system_focus_came(int gained)
{
	const int start = !gained && port_system_start_kept();
	if (gained)
		port_system_shifts_now();
	else
		port_system_let_input_go();
	port_system_shortcuts(gained);
	port_window_on_focus(gained);
	port_system_controls[0] = port_system_controls[1] = 0;
	if (start)
	{
		port_window_on_key(41, 1);
		port_window_on_key(41, 0);
	}
}

/* The session ends (a shutdown, a log off): the system may end the program once its
   message is answered, so it closes as at the player's close and is given a while to run
   its exit-time functions. What other threads ask of the window meanwhile is answered at
   each look at the queue: the game's thread may be ending the window at this moment */
static void port_system_session_ends(void)
{
	const uint32_t from = port_system_now();
	port_window_end();
	while (port_system_now() - from < PORT_SYSTEM_END_MS)
	{
		const struct timespec pause = {0, 50000000};
		struct port_system_message message;
		port_system_peek(&message, NULL, 0, 0, PORT_SYSTEM_LEAVE);
		nanosleep(&pause, NULL);
	}
}

static void port_system_size_came(uintptr_t kind)
{
	port_window_on_resize();
	port_system_on_size(kind);
	port_system_keep_display(kind != 1 /* minimised */);
	if (port_system_hidden)
		port_system_clip_to_window();
	port_system_draw_last();
}

/* the mouse's motion as raw input */
static void port_system_motion_came(void *handle)
{
	struct port_system_raw_input input;
	uint32_t size = sizeof(input);
	if (port_system_raw_data(handle, PORT_SYSTEM_RAW_INPUT_DATA, &input, &size, 16) == (uint32_t)-1 ||
		input.type != PORT_SYSTEM_RAW_MOUSE || port_system_looping)
		return;
	if (input.flags & PORT_SYSTEM_ABSOLUTE)
		port_system_absolute(&input);
	else if (input.dx || input.dy)
	{
		port_window_on_event();
		port_window_on_motion(input.dx, input.dy);
	}
}

/* a fine wheel or a touch pad gives parts of a notch, which add up; a turn the other way
   starts again */
static void port_system_wheel_came(int turned)
{
	int steps;
	if ((turned > 0) != (port_system_wheel_part > 0))
		port_system_wheel_part = 0;
	port_system_wheel_part += turned;
	steps = port_system_wheel_part / PORT_SYSTEM_WHEEL_NOTCH;
	port_system_wheel_part -= steps * PORT_SYSTEM_WHEEL_NOTCH;
	if (steps)
		port_window_on_wheel(steps);
}

/* a key's or the mouse's message: 1 with the answer to it in *ANSWER, or 0 when the
   system is to do its own part too */
static int port_system_input_came(uint32_t message, uintptr_t wparam, intptr_t lparam, intptr_t *answer)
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

static intptr_t PORT_SYSTEM_CALL port_system_procedure(void *window, uint32_t message, uintptr_t wparam,
	intptr_t lparam)
{
	intptr_t answer;
	if (message >= PORT_SYSTEM_DO_GO && message <= PORT_SYSTEM_DO_MARK)
		return port_system_do(message, wparam, lparam);
	if (port_system_input_came(message, wparam, lparam, &answer))
		return answer;
	switch (message)
	{
	case PORT_SYSTEM_MOVE_BEGINS:
	case PORT_SYSTEM_MENU_BEGINS:
	case PORT_SYSTEM_MOVE_ENDS:
	case PORT_SYSTEM_MENU_ENDS:
		port_system_loop(message == PORT_SYSTEM_MOVE_BEGINS || message == PORT_SYSTEM_MENU_BEGINS);
		break;
	case PORT_SYSTEM_TIMER:
		if (port_system_threaded && !port_system_looping)
			port_system_turn();
		return 0;
	case PORT_SYSTEM_CLOSE:
		port_window_on_event();
		port_window_on_close();
		return 0;
	case PORT_SYSTEM_SET_FOCUS:
	case PORT_SYSTEM_KILL_FOCUS:
		port_window_on_event();
		port_system_focus_came(message == PORT_SYSTEM_SET_FOCUS);
		return 0;
	case PORT_SYSTEM_MOUSE_ACTIVATE:
		/* a press on the title bar or the frame: the pointer is the player's until the
		   release (the window's inside is hit test 1) */
		if ((lparam & 0xffff) != 1 && ((lparam >> 16) & 0xffff) != 0)
			port_system_frame_press = 1;
		/* a press inside that brings the player back to the window makes it the active one
		   and is no shot in the game: the system drops the press on this answer */
		else if ((lparam & 0xffff) == 1)
			return PORT_SYSTEM_ACTIVATE_AND_EAT;
		break;
	case PORT_SYSTEM_SESSION_END:
		if (wparam)
		{
			port_window_on_event();
			port_system_session_ends();
		}
		return 0;
	case PORT_SYSTEM_DENSITY_CHANGE:
		/* the window now on a display of another density: the place the system suggests
		   keeps its size to the eye; full screen has its own place, and so does one the
		   window is just asking for */
		if (!port_system_full && !port_system_asking && lparam)
		{
			const struct port_system_rect *to = (const struct port_system_rect *)lparam;
			port_system_place(window, NULL, to->left, to->top, to->right - to->left, to->bottom - to->top,
				PORT_SYSTEM_KEEP_ORDER | PORT_SYSTEM_NO_ACTIVATE);
		}
		return 0;
	case PORT_SYSTEM_MOVE:
		if (port_system_hidden)
			port_system_clip_to_window();
		break;
	case PORT_SYSTEM_SIZE:
		port_window_on_event();
		port_system_size_came(wparam);
		break;
	case PORT_SYSTEM_DISPLAY_CHANGE:
		/* the display's settings changed: full screen is put over it again at the next
		   frame's events, at once */
		port_system_display_changed = 1;
		break;
	case PORT_SYSTEM_PAINT:
		/* a part uncovered: the frame again at the next present (the default procedure
		   marks it painted) */
		port_window_on_resize();
		port_system_draw_last();
		break;
	case PORT_SYSTEM_COMMAND:
		/* the menu by a key alone; and what the system does when keyboard and mouse
		   rest, as a gamepad's player touches neither */
		if ((wparam & 0xfff0) == PORT_SYSTEM_KEY_MENU || (wparam & 0xfff0) == PORT_SYSTEM_SCREEN_SAVER ||
			(wparam & 0xfff0) == PORT_SYSTEM_DISPLAY_OFF)
			return 0;
		break;
	}
	return port_system_default(window, message, wparam, lparam);
}

static void port_system_let_go(void)
{
	if (port_system_user)
		dlclose(port_system_user);
	port_system_user = NULL;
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
   for the size, and only PORT_SYSTEM_ASK_TRIES times for one size. (The
   system cuts a window to the whole desktop, never to the one display it
   is on, so where the main display has the room nothing is cut) */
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
	port_system_outer(&outer);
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
	port_system_outer(&rect);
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

/* the display that the system names for the window, the one it is on or
   the nearest: 0 when it names none (Wine's desktop without a display
   driver) */
static int port_system_named_display(struct port_system_monitor *monitor)
{
	void *display = port_system_monitor_of(port_system_window, PORT_SYSTEM_NEAREST_MONITOR);
	memset(monitor, 0, sizeof(*monitor));
	monitor->size = sizeof(*monitor);
	return display && port_system_monitor_info(display, monitor) && monitor->whole.right > monitor->whole.left &&
		monitor->whole.bottom > monitor->whole.top;
}

/* the display the window is on, its place on the desktop; when the
   system names none, the main display; when no call gives a
   size at all (under Wine, for a moment while another program of the
   prefix starts, every one of them can fail at once), the last reading
   that gave one */
static int port_system_display(struct port_system_rect *whole)
{
	struct port_system_monitor monitor;
	if (port_system_named_display(&monitor))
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

/* a size of the inside that the window asks for itself */
static void port_system_resize_here(unsigned width, unsigned height)
{
	struct port_system_rect rect;
	rect.left = rect.top = 0;
	rect.right = (int32_t)width;
	rect.bottom = (int32_t)height;
	port_system_outer(&rect);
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

/* what the system is asked for once, before the window: how it treats this program */
static void port_system_prepare(void)
{
	/* aware of each display's own density where the system can (Windows 10 from 2017),
	   else of the main display's: a window on a second display of another density is then
	   not stretched by the system */
	if (!port_system_each_display || !port_system_each_display(PORT_SYSTEM_EACH_DISPLAY))
		port_system_density_aware();
	/* a level's loading can keep the window from its messages for seconds; the system then
	   puts a pale picture of its own, "not responding", over it, and full screen falls back
	   to the desktop */
	port_system_no_ghost();
	/* the input method editor of some languages would take the keys the game reads and open
	   a window of its own over it */
	port_system_no_editor(0);
}

static int port_system_register_class(void)
{
	struct port_system_class window_class;
	memset(&window_class, 0, sizeof(window_class));
	window_class.size = sizeof(window_class);
	window_class.procedure = port_system_procedure;
	window_class.instance = port_system_module(NULL);
	window_class.cursor = port_system_load_cursor(NULL, PORT_SYSTEM_ARROW);
	window_class.name = "port window";
	return port_system_register(&window_class) != 0;
}

/* the window made, its inside of the first frame's size, centred in the main display's work
   area: 1, or 0 */
static int port_system_make_window(void)
{
	struct port_system_rect rect = {0, 0, 0, 0}, work;
	int32_t free_width, free_height, x = PORT_SYSTEM_DEFAULT_PLACE, y = PORT_SYSTEM_DEFAULT_PLACE;
	unsigned width, height;
	/* the free room: the work area (or, when the system does not give it, the main
	   display's place) less the window's frame */
	if ((!port_system_parameter(PORT_SYSTEM_WORK_AREA, 0, &work, 0) || work.right <= work.left ||
			work.bottom <= work.top) && !port_system_main_display(&work))
		work.left = work.top = work.right = work.bottom = 0;
	port_system_outer(&rect);
	free_width = (work.right - work.left) - (rect.right - rect.left);
	free_height = (work.bottom - work.top) - (rect.bottom - rect.top);
	port_window_first_size(free_width > 0 ? (unsigned)free_width : 0, free_height > 0 ? (unsigned)free_height : 0,
		&width, &height);
	rect.left = rect.top = 0;
	rect.right = (int32_t)width;
	rect.bottom = (int32_t)height;
	port_system_outer(&rect);
	/* at the area's top left when it does not fit, so the title bar can be reached; the
	   system's own place when the work area is not known */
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
		port_system_module(NULL), NULL);
	port_system_asking = 0;
	if (!port_system_window)
		return 0;
	port_system_asked_at = port_system_hold_seen = port_system_opened_at = port_system_now();
	port_system_front_asked = port_system_opened_at;
	port_system_front_turns = PORT_SYSTEM_FRONT_TURNS;
	/* a main display whose density is not the one the frame was worked out for (it was
	   changed since the player logged on): the size again */
	if (port_system_window_density && port_system_first_density &&
		port_system_window_density(port_system_window) != port_system_first_density())
		port_system_resize_here(width, height);
	port_system_asking = 1;
	port_system_show_window(port_system_window, PORT_SYSTEM_SHOW);
	port_system_asking = 0;
	port_system_check_asked();
	return 1;
}

/* the window opened on the thread that calls: its own (port_system_open),
   or the presenting one */
static int port_system_open_here(char *why, size_t room)
{
	struct port_system_raw_device mouse = {.usage_page = 1, .usage = 2};
	struct port_system_rect display;
	const char *refused = NULL;
	port_system_user = dlopen("user32.dll", RTLD_NOW);
	if (!port_system_user)
	{
		snprintf(why, room, "the system's window library could not be loaded");
		return 0;
	}
	port_system_take_calls();
	port_system_prepare();
	if (!port_system_register_class())
		refused = "the system refused the window's class";
	else if (!port_system_make_window())
		refused = "no display: the system could not open a window";
	if (refused)
	{
		snprintf(why, room, "%s", refused);
		port_system_let_go();
		return 0;
	}
	port_system_display(&display); /* a first reading, kept for a moment when none can be had */
	port_system_keep_display(1);
	/* the mouse's motion as raw input, to this window */
	mouse.target = port_system_window;
	if (!port_system_register_raw(&mouse, 1, sizeof(mouse)))
		port_window_note("the system gives no raw mouse input; the mouse's motion does not reach the game");
	/* HALO2_PORT_WINDOW_VSYNC: the bitmap call hands the picture to the desktop's compositor
	   (always on since Windows 8), which shows each window's picture whole at the display's
	   refresh; nothing here waits */
	if (port_window_refresh_wanted())
		port_window_note("the system's own window calls add no wait for the display's refresh (the desktop's "
			"compositor shows each picture whole); the frames are shown as they come");
	return 1;
}

/* a frame blended by the filter to the picture's own size, or NULL when the memory for it
   cannot be had. Kept from one frame to the next */
static const unsigned char *port_system_blend(const struct port_window_frame *frame,
	const struct port_window_picture *picture)
{
	static unsigned char *kept;
	static size_t size;
	/* (no bars: the area is the picture) */
	const struct port_window_picture whole = {picture->width, picture->height, 0, 0, picture->width, picture->height};
	const size_t bytes = (size_t)picture->width * picture->height * 4;
	if (bytes > size)
	{
		unsigned char *more = realloc(kept, bytes);
		if (!more)
			return NULL;
		kept = more;
		size = bytes;
	}
	port_window_draw(kept, (size_t)picture->width * 4, frame->pixels, frame->width, frame->height, frame->pitch, &whole);
	return kept;
}

/* the bars: above and below, then left and right of the picture */
static void port_system_bars(void *dc, const struct port_window_picture *picture)
{
	const int x = (int)picture->x, y = (int)picture->y, right = x + (int)picture->width, bottom = y + (int)picture->height;
	const int area_width = (int)picture->area_width, area_height = (int)picture->area_height;
	if (y)
		port_system_fill(dc, 0, 0, area_width, y, PORT_SYSTEM_BLACKNESS);
	if (bottom < area_height)
		port_system_fill(dc, 0, bottom, area_width, area_height - bottom, PORT_SYSTEM_BLACKNESS);
	if (x)
		port_system_fill(dc, 0, y, x, bottom - y, PORT_SYSTEM_BLACKNESS);
	if (right < area_width)
		port_system_fill(dc, right, y, area_width - right, bottom - y, PORT_SYSTEM_BLACKNESS);
}

/* a part of the showing's time, for a frame that counts (window_backend.h); gives the time */
static double port_system_part(int part, double began, int counted)
{
	const double now = port_window_clock();
	if (counted)
		port_window_on_part(part, now - began);
	return now;
}

static int port_system_draw(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture, int counted)
{
	struct port_window_frame frame = {pixels, width, height, pitch};
	const unsigned char *blended;
	struct port_system_bitmap header;
	struct port_system_rect inside;
	unsigned factor_x, factor_y;
	double at = port_window_clock();
	void *dc;
	int drawn;
	if (pitch % 4 || !port_system_client(port_system_window, &inside) || inside.right <= inside.left ||
		inside.bottom <= inside.top)
		return 0; /* minimised: nothing to draw */
	port_window_fit(width, height, (unsigned)(inside.right - inside.left), (unsigned)(inside.bottom - inside.top),
		picture);
	/* a picture the filter blends is made here at its own size, then handed over one to one */
	if (port_window_smoothing(width, height, picture->width, picture->height, &factor_x, &factor_y) !=
		PORT_WINDOW_NEAREST && (blended = port_system_blend(&frame, picture)) != NULL)
	{
		frame.pixels = blended;
		frame.width = picture->width;
		frame.height = picture->height;
		frame.pitch = picture->width * 4;
	}
	memset(&header, 0, sizeof(header));
	header.size = 40;
	header.width = (int32_t)(frame.pitch / 4); /* the rows' room counts as pixels; the source rectangle leaves it out */
	header.height = -(int32_t)frame.height;
	header.planes = 1;
	header.bits = 32;
	dc = port_system_get_dc(port_system_window);
	if (!dc)
		return 0;
	port_system_stretch_mode(dc, PORT_SYSTEM_COLOUR_ON_COLOUR);
	drawn = port_system_stretch(dc, (int)picture->x, (int)picture->y, (int)picture->width, (int)picture->height, 0, 0,
		(int)frame.width, (int)frame.height, frame.pixels, &header, 0, PORT_SYSTEM_COPY) != 0;
	at = port_system_part(PORT_WINDOW_PART_COPY, at, counted);
	port_system_bars(dc, picture);
	at = port_system_part(PORT_WINDOW_PART_DRAW, at, counted);
	port_system_release_dc(port_system_window, dc);
	port_system_part(PORT_WINDOW_PART_HANDOVER, at, counted);
	return drawn;
}

/* a frame, on the presenting thread. With a thread of the window's own the
   frame is kept too, for port_system_draw_last (a copy of its rows, made
   once the frame is in the window, so it is shown no later for it) */
static int port_system_show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	int drawn;
	if (!port_system_threaded)
		return port_system_draw(pixels, width, height, pitch, picture, 1);
	pthread_mutex_lock(&port_system_draw_lock);
	drawn = port_system_draw(pixels, width, height, pitch, picture, 1);
	if (drawn)
	{
		size_t row = (size_t)width * 4, bytes = row * height;
		if (bytes > port_system_last.room)
		{
			unsigned char *more = realloc(port_system_last.pixels, bytes);
			if (more)
				port_system_last.pixels = more, port_system_last.room = bytes;
		}
		port_system_last.width = 0;
		if (bytes <= port_system_last.room)
		{
			unsigned y;
			if (pitch == row)
				memcpy(port_system_last.pixels, pixels, bytes);
			else
				for (y = 0; y < height; y++)
					memcpy(port_system_last.pixels + y * row, pixels + (size_t)y * pitch, row);
			port_system_last.width = width;
			port_system_last.height = height;
		}
	}
	port_system_last.shown_at = port_system_now();
	pthread_mutex_unlock(&port_system_draw_lock);
	return drawn;
}

/* the last frame again, on the window's own thread, while no new one
   comes: a level's loading can go seconds without one */
static void port_system_draw_last(void)
{
	struct port_window_picture picture;
	if (!port_system_threaded || pthread_mutex_trylock(&port_system_draw_lock) != 0)
		return; /* a frame is being drawn this moment */
	if (port_system_last.width && port_system_now() - port_system_last.shown_at >= PORT_SYSTEM_STILL_MS)
		port_system_draw(port_system_last.pixels, port_system_last.width, port_system_last.height,
			port_system_last.width * 4, &picture, 0);
	pthread_mutex_unlock(&port_system_draw_lock);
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
	now = port_system_now();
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

/* HALO2_PORT_WINDOW_THREAD=wait, for tests: a mark posted for the window's
   thread, which takes everything the queue holds at it and nothing between
   two of them, and waited for: the events then come at the same frames and
   reads as without that thread. 10 s at most */
static void port_system_wait_for_mark(void)
{
	struct timespec until;
	unsigned long mine;
	int late = 0;
	clock_gettime(CLOCK_MONOTONIC, &until);
	until.tv_sec += 10;
	pthread_mutex_lock(&port_system_thread_lock);
	mine = ++port_system_marks_asked;
	pthread_mutex_unlock(&port_system_thread_lock);
	if (!port_system_post(port_system_window, PORT_SYSTEM_DO_MARK, mine, 0))
		return;
	pthread_mutex_lock(&port_system_thread_lock);
	while (port_system_marks_met < mine && !late)
		late = pthread_cond_clockwait(&port_system_thread_told, &port_system_thread_lock, CLOCK_MONOTONIC, &until) != 0;
	pthread_mutex_unlock(&port_system_thread_lock);
}

/* On a busy PC the program's text window can come up after the game's window
   and take the front. The player then looks at text, and neither keys nor
   gamepads reach the game (port_window_pads_away, window_player.c) until the
   game's window is clicked. So in its first seconds the window takes the front
   back from that one, and from no other: three times at most, since the text
   window may be in front for a moment as this one opens, and come up again
   later. With the first key or button here it is over: from then on a text
   window in front is the player's doing.
   (A terminal program that shows the text in a window of its own is that
   window's owner.) */
static void port_system_leave_text_behind(uint32_t now)
{
	void *front, *text;
	if (!port_system_front_turns || now - port_system_opened_at > PORT_SYSTEM_FRONT_MS)
		return;
	if (now - port_system_front_asked < PORT_SYSTEM_FRONT_AGAIN_MS)
		return;
	port_system_front_asked = now;
	text = port_system_text_window();
	if (!text || port_system_iconic(port_system_window))
		return;
	front = port_system_front();
	if (!front || (front != text && front != port_system_owner(text, PORT_SYSTEM_ROOT_OWNER)))
		return;
	if (port_system_to_front(port_system_window))
	{
		port_system_front_turns--;
		port_window_note("the text window came up in front of the game's; the game's is in front again");
	}
}

/* what the window needs after its messages: full screen kept over its
   display or the cut size asked again, the shift keys, the pointer's
   hold, the program's text window behind it */
static void port_system_turn(void)
{
	if (port_system_full)
		port_system_keep_full();
	else
		port_system_ask_again();
	port_system_check_shifts();
	port_system_end_frame_press();
	port_system_keep_hold(port_system_now());
	port_system_leave_text_behind(port_system_now());
}

/* the queue's messages, each asked for, then dispatched to the window's
   procedure (each part timed: README.md "Where the events' time goes");
   then what the window needs after them */
static void port_system_take_all(void)
{
	struct port_system_message message;
	int taken;
	double asked, got;
	port_system_asked_at = port_system_now();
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
		port_system_message_time = message.time;
		port_window_on_message_time((unsigned)message.time);
		port_system_dispatch(&message);
		port_window_on_event_part(PORT_WINDOW_EVENT_HANDLE, port_window_clock() - got);
	}
	asked = port_window_clock();
	port_system_turn();
	port_window_on_event_part(PORT_WINDOW_EVENT_KEEP, port_window_clock() - asked);
}

/* With a thread of the window's own there is nothing to take here: the
   first call lets that thread begin (window.c has all it needs by then),
   and for a test's sake each may wait until that thread has taken what
   the queue holds */
static void port_system_pump(void)
{
	if (!port_system_threaded)
	{
		port_system_take_all();
		return;
	}
	if (!port_system_going)
	{
		port_system_going = 1;
		port_system_post(port_system_window, PORT_SYSTEM_DO_GO, 0, 0);
	}
	if (port_system_threaded == 2)
		port_system_wait_for_mark();
}

/* something asked of the window's own thread by another: its answer, or 0
   when that thread does not answer in time (it is ending the program) */
static int port_system_call(uint32_t what, uintptr_t a, intptr_t b)
{
	uintptr_t result = 0;
	return port_system_send(port_system_window, what, a, b, 0, PORT_SYSTEM_CALL_MS, &result) ? (int)result : 0;
}

/* whether the thread that calls is not the window's own */
static int port_system_elsewhere(void)
{
	return port_system_threaded && port_host_thread_id() != port_system_thread;
}

/* whether the queue holds a message of any kind now (README.md
   "Where the events' time goes"). The system's status of the queue: its
   high half the kinds of message in the queue now (posted messages, those
   sent from other threads, the keys and the mouse, the raw input, a
   repaint, a timer, a hot key: every kind the pump's asks take), read
   without a turn of Wine's server, where an ask of the queue after a pause
   takes one. 1 when it cannot be asked, and once a second all the same:
   only an ask of the queue tells the system the program still answers, and
   the pointer's hold is looked at then */
#define PORT_SYSTEM_ALL_KINDS 0x04ffu
static int port_system_has_messages(void)
{
	/* (with a thread of the window's own none waits here; for a test the
	   thread is asked, once it takes messages) */
	if (port_system_elsewhere())
		return port_system_threaded == 2 && (!port_system_going || port_system_call(PORT_SYSTEM_DO_WAITING, 0, 0));
	if (port_system_frame_press || port_system_hold_waits ||
		port_system_now() - port_system_asked_at >= PORT_SYSTEM_ASK_MS)
		return 1;
	return (port_system_queue_status(PORT_SYSTEM_ALL_KINDS) >> 16) != 0;
}

static int port_system_capture(int on)
{
	if (port_system_elsewhere())
		return port_system_call(PORT_SYSTEM_DO_CAPTURE, (uintptr_t)on, 0);
	/* the player has the window by its title bar or frame: the pointer
	   held inside now would pull the window along with it */
	port_system_hold_waits = on && (port_system_frame_press || port_system_looping);
	if (port_system_hold_waits)
		return 1;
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

/* the display the window was on before full screen (its place all 0 when
   none was named), its density there, and the window's inside then */
static struct port_system_monitor port_system_display_before;
static uint32_t port_system_density_before;
static unsigned port_system_inside_before[2];

/* the inside the window has now, or, maximised, the one its restore button
   gives */
static void port_system_inside_kept(void)
{
	struct port_system_rect inside, frame = {0, 0, 0, 0}, *normal = &port_system_placement_before.normal;
	port_system_inside_before[0] = port_system_inside_before[1] = 0;
	if (!port_system_client(port_system_window, &inside))
		return;
	if (port_system_was_maximised)
	{
		port_system_outer(&frame);
		inside.left = inside.top = 0;
		inside.right = normal->right - normal->left - (frame.right - frame.left);
		inside.bottom = normal->bottom - normal->top - (frame.bottom - frame.top);
	}
	if (inside.right <= inside.left || inside.bottom <= inside.top)
		return;
	port_system_inside_before[0] = (unsigned)(inside.right - inside.left);
	port_system_inside_before[1] = (unsigned)(inside.bottom - inside.top);
}

/* the window back from full screen on a display of another density than
   the one it had before (that one unplugged meanwhile, or another plugged
   in where it stood): the same size to the eye, as the system suggests it
   for a window that is moved there */
static void port_system_back_density(void)
{
	uint32_t now = port_system_window_density ? port_system_window_density(port_system_window) : 0;
	struct port_system_rect rect;
	unsigned width, height;
	if (!now || !port_system_density_before || now == port_system_density_before || !port_system_inside_before[0] ||
		!port_system_inside_before[1])
		return;
	width = (unsigned)((uint64_t)port_system_inside_before[0] * now / port_system_density_before);
	height = (unsigned)((uint64_t)port_system_inside_before[1] * now / port_system_density_before);
	if (!port_system_was_maximised)
	{
		port_system_resize_here(width, height);
		return;
	}
	/* a maximised one: the size its restore button gives */
	rect.left = rect.top = 0;
	rect.right = (int32_t)width;
	rect.bottom = (int32_t)height;
	port_system_outer(&rect);
	port_system_placement_before.normal.right = port_system_placement_before.normal.left + rect.right - rect.left;
	port_system_placement_before.normal.bottom = port_system_placement_before.normal.top + rect.bottom - rect.top;
	port_system_set_placement(port_system_window, &port_system_placement_before);
}

/* a place in the middle of a display's work area, its title bar in reach;
   0 when all of it is in there as it is */
static int port_system_bring_in(struct port_system_rect *at, const struct port_system_rect *work)
{
	const int32_t width = at->right - at->left, height = at->bottom - at->top;
	if (at->left >= work->left && at->top >= work->top && at->right <= work->right && at->bottom <= work->bottom)
		return 0;
	at->left = work->left + (work->right - work->left - width) / 2;
	at->top = work->top + (work->bottom - work->top - height) / 2;
	at->left = at->left < work->left ? work->left : at->left;
	at->top = at->top < work->top ? work->top : at->top;
	at->right = at->left + width;
	at->bottom = at->top + height;
	return 1;
}

/* the window back at the place it had before full screen, which no display
   shows any more (one unplugged meanwhile), or only a part of it where the
   display it was on is gone: put in the middle of the nearest that is
   there; and the place a maximised one's restore button gives */
static void port_system_find_place(void)
{
	struct port_system_monitor monitor;
	struct port_system_rect at, room;
	const int seen = port_system_monitor_of(port_system_window, 0) != NULL;
	if (!port_system_window_rect(port_system_window, &at) || !port_system_named_display(&monitor) ||
		monitor.work.right <= monitor.work.left || monitor.work.bottom <= monitor.work.top)
		return;
	if (seen && port_system_same(&monitor.whole, &port_system_display_before.whole))
		return; /* the display it had: the place is the player's */
	/* the restore button's place is counted from the corner of the work area, which a task
	   bar at the left or at the top moves, and not from the display's */
	room = monitor.work;
	room.left -= monitor.work.left - monitor.whole.left;
	room.right -= monitor.work.left - monitor.whole.left;
	room.top -= monitor.work.top - monitor.whole.top;
	room.bottom -= monitor.work.top - monitor.whole.top;
	if (port_system_was_maximised && port_system_bring_in(&port_system_placement_before.normal, &room))
		port_system_set_placement(port_system_window, &port_system_placement_before);
	if (!(seen && port_system_was_maximised) && port_system_bring_in(&at, &monitor.work))
		port_system_place(port_system_window, NULL, at.left, at.top, at.right - at.left, at.bottom - at.top,
			PORT_SYSTEM_KEEP_ORDER | PORT_SYSTEM_NO_ACTIVATE);
}

/* full screen: the window without its frame over the whole display it
   is on; off: the frame, size and place it had, maximised if it was */
static int port_system_fullscreen(int on)
{
	if (port_system_elsewhere())
		return port_system_call(PORT_SYSTEM_DO_FULL, (uintptr_t)on, 0);
	if (on && !port_system_full)
	{
		struct port_system_rect whole;
		if (!port_system_window_rect(port_system_window, &port_system_before_full))
			return 0;
		if (!port_system_display(&whole))
			return 0;
		port_system_named_display(&port_system_display_before);
		port_system_density_before = port_system_window_density ? port_system_window_density(port_system_window) : 0;
		memset(&port_system_placement_before, 0, sizeof(port_system_placement_before));
		port_system_placement_before.size = sizeof(port_system_placement_before);
		port_system_was_maximised = port_system_get_placement(port_system_window, &port_system_placement_before) &&
			port_system_placement_before.show == PORT_SYSTEM_SHOWN_MAXIMISED;
		port_system_inside_kept();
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
		/* a maximised one is maximised again, and keeps the size and place
		   it had before that for its restore button; either way it must
		   be on a display that is still there */
		if (port_system_was_maximised)
			port_system_set_placement(port_system_window, &port_system_placement_before);
		port_system_back_density();
		port_system_find_place();
		port_system_asking = 0;
		port_system_check_asked();
	}
	if (port_system_hidden)
		port_system_clip_to_window();
	return 1;
}

static int port_system_has_focus(void)
{
	if (port_system_elsewhere())
		return port_system_call(PORT_SYSTEM_DO_FOCUS, 0, 0);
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
	if (port_system_elsewhere())
	{
		/* left with the window's thread, not waited for */
		pthread_mutex_lock(&port_system_thread_lock);
		snprintf(port_system_title_text, sizeof(port_system_title_text), "%s", text);
		pthread_mutex_unlock(&port_system_thread_lock);
		if (port_system_threaded == 2)
			return port_system_call(PORT_SYSTEM_DO_TITLE, 0, 0); /* for a test, which reads it next */
		return port_system_post(port_system_window, PORT_SYSTEM_DO_TITLE, 0, 0) != 0;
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
	if (port_system_elsewhere())
		return port_system_call(PORT_SYSTEM_DO_HIDE, 0, 0);
	port_system_front_turns = 0;
	port_system_show_window(port_system_window, PORT_SYSTEM_HIDE);
	return 1;
}

static void port_system_resize(unsigned width, unsigned height)
{
	if (port_system_elsewhere())
		port_system_call(PORT_SYSTEM_DO_RESIZE, width, (intptr_t)height);
	else
		port_system_resize_here(width, height);
}

/* the program's own messages, on the window's thread; inside one of the
   system's loops too, which hand them on like any other */
static intptr_t port_system_do(uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	char text[sizeof(port_system_title_text)];
	if (!port_system_threaded)
		return 0;
	switch (message)
	{
	case PORT_SYSTEM_DO_RESIZE:
		port_system_resize_here((unsigned)wparam, (unsigned)lparam);
		return 1;
	case PORT_SYSTEM_DO_CAPTURE:
		return port_system_capture(wparam != 0);
	case PORT_SYSTEM_DO_FULL:
		return port_system_fullscreen(wparam != 0);
	case PORT_SYSTEM_DO_FOCUS:
		return port_system_has_focus();
	case PORT_SYSTEM_DO_WAITING:
		return port_system_has_messages();
	case PORT_SYSTEM_DO_HIDE:
		return port_system_hide();
	case PORT_SYSTEM_DO_TITLE:
		pthread_mutex_lock(&port_system_thread_lock);
		memcpy(text, port_system_title_text, sizeof(text));
		pthread_mutex_unlock(&port_system_thread_lock);
		return port_system_title(text);
	case PORT_SYSTEM_DO_MARK:
		if (!port_system_looping)
			port_system_take_all();
		pthread_mutex_lock(&port_system_thread_lock);
		port_system_marks_met = (unsigned long)wparam;
		pthread_cond_broadcast(&port_system_thread_told);
		pthread_mutex_unlock(&port_system_thread_lock);
		return 1;
	default:
		return 0;
	}
}

/* The window's own thread: opens the window, tells the presenting thread
   how that went, and takes the window's messages for as long as the
   program lives (the program's end ends it, as it does the game's). Until
   the first frame's events it takes only what others ask of it: window.c
   reads its map and plugs the gamepad in meanwhile. */
static void *port_system_run(void *unused)
{
	struct port_system_message message;
	int opened;
	(void)unused;
	port_host_fault_stack();
	port_system_thread = port_host_thread_id();
	opened = port_system_open_here(port_system_why, port_system_why_room);
	pthread_mutex_lock(&port_system_thread_lock);
	port_system_opened = opened;
	port_system_open_done = 1;
	pthread_cond_broadcast(&port_system_thread_told);
	pthread_mutex_unlock(&port_system_thread_lock);
	if (!opened)
		return NULL;
	while (port_system_wait_message(&message, NULL, PORT_SYSTEM_DO_GO, PORT_SYSTEM_DO_GO) > 0 &&
		message.message != PORT_SYSTEM_DO_GO)
		;
	if (port_system_threaded == 1)
		port_system_set_timer(port_system_window, 1, PORT_SYSTEM_TURN_MS, NULL);
	for (;;)
	{
		double got;
		/* (for tests only the marks: the rest is taken at each) */
		uint32_t only = port_system_threaded == 2 ? PORT_SYSTEM_DO_MARK : 0;
		if (port_system_wait_message(&message, NULL, only, only) <= 0)
			continue; /* no one asks this thread to end */
		got = port_window_clock();
		port_system_message_time = message.time;
		port_window_on_message_time((unsigned)message.time);
		port_system_dispatch(&message);
		port_window_on_thread_message(port_system_kind(message.message), port_window_clock() - got);
		/* the full-screen key is answered here, whatever the game does
		   (with a mark waited for, at the frame's events) */
		if (port_system_threaded == 1)
			port_window_on_switch();
	}
	return NULL;
}

/* the window with a thread of its own, or, with HALO2_PORT_WINDOW_THREAD=0
   or where no thread can be had, on the presenting thread */
static int port_system_open(char *why, size_t room)
{
	const char *asked = port_window_setting("HALO2_PORT_WINDOW_THREAD");
	pthread_attr_t attributes;
	pthread_t thread;
	int started, opened;
	port_system_threaded = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "wait") == 0 ? 2 : 1;
	if (asked && strcmp(asked, "0") != 0 && strcmp(asked, "1") != 0 && strcmp(asked, "wait") != 0)
		port_window_note("HALO2_PORT_WINDOW_THREAD is not 0 or 1; the window has a thread of its own");
	if (port_system_threaded)
	{
		port_system_why = why;
		port_system_why_room = room;
		port_system_open_done = port_system_going = 0;
		pthread_attr_init(&attributes);
		pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		started = pthread_create(&thread, &attributes, port_system_run, NULL) == 0;
		pthread_attr_destroy(&attributes);
		if (started)
		{
			pthread_mutex_lock(&port_system_thread_lock);
			while (!port_system_open_done)
				pthread_cond_wait(&port_system_thread_told, &port_system_thread_lock);
			opened = port_system_opened;
			pthread_mutex_unlock(&port_system_thread_lock);
			if (opened)
				port_window_on_thread();
			return opened;
		}
		port_window_note("no thread for the window could be started; the game's thread takes its events, and stops "
			"while the window is held by its title bar");
		port_system_threaded = 0;
	}
	return port_system_open_here(why, room);
}

const struct port_window_backend port_window_system_backend = {
	"system", port_system_open, port_system_resize, port_system_size, port_system_show, port_system_pump, port_system_capture,
	port_system_has_focus, port_system_fullscreen, port_system_describe, port_system_window_id, port_system_title,
	port_system_hide, port_system_has_messages};

#endif
