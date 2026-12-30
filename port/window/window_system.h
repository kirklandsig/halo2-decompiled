/* port/window/window_system.h: what the files of the window on Windows share.
   window_system.c has the window, its messages and its thread; the others one
   subject each: window_system_input.c (the keys, the mouse and the hold on its
   pointer), window_system_place.c (the window's size and place, its display and
   full screen), window_system_draw.c (a frame drawn in it) and
   window_system_calls.c (the system's calls taken in).

   Start at struct port_system_calls for the Windows calls the port uses.
   The declarations below it show what the files share. The structures
   and numbers above it come from Windows's public documentation, in the
   port's own words.

   The thread that opens the window handles its messages and changes its
   state. This is a dedicated thread unless HALO2_PORT_WINDOW_THREAD=0 or
   thread creation fails. The presenting thread can query the size and
   draw a new frame. The window thread can redraw the last frame. Both
   threads use port_system_now. */
#ifndef PORT_WINDOW_SYSTEM_H
#define PORT_WINDOW_SYSTEM_H

#include <stdint.h>

#include "window_parts.h"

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

/* How a window is shown, and where it goes. show is its state (3: maximized).
   minimized and maximized are its places in those states. normal is its place
   when it is neither. */
struct port_system_placement
{
	uint32_t size, flags, show;
	struct port_system_point minimized, maximized;
	struct port_system_rect normal;
};

/* a device-independent bitmap's header; a negative height is rows top first.
   The size given to Windows ends before colors, which the port leaves zero */
struct port_system_bitmap
{
	uint32_t size;
	int32_t width, height;
	uint16_t planes, bits;
	uint32_t compression, image_size;
	int32_t x_per_meter, y_per_meter;
	uint32_t colors_used, colors_important;
	uint32_t colors[4];
};

/* a device whose raw input is asked for */
struct port_system_raw_device
{
	uint16_t usage_page, usage;
	uint32_t flags;
	void *target;
};

/* the messages, by their numbers */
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
	PORT_SYSTEM_MOVE_ENDS = 0x232
};

/* for metric: the main display's size, and that of all the displays */
#define PORT_SYSTEM_DISPLAY_WIDTH 0
#define PORT_SYSTEM_DISPLAY_HEIGHT 1
#define PORT_SYSTEM_DESKTOP_WIDTH 78
#define PORT_SYSTEM_DESKTOP_HEIGHT 79
#define PORT_SYSTEM_MINIMIZED 1u        /* the kind of a size message */
#define PORT_SYSTEM_HIDE 0              /* for show_window: hidden, or shown and made active */
#define PORT_SYSTEM_SHOW 5
#define PORT_SYSTEM_CLASS "port window" /* the name of the window's class */

/* ---- the system's calls (window_system_calls.c) ---- */

/* The Windows calls that the port uses, under the port's own names.
   The lists in window_system_calls.c give the Windows name of each member. */
struct port_system_calls
{
	/* the program, the window's class and the window */
	void *(PORT_SYSTEM_CALL *module)(const char *name);
	uint16_t (PORT_SYSTEM_CALL *register_class)(const struct port_system_class *window_class);
	void *(PORT_SYSTEM_CALL *load_cursor)(void *instance, const char *name);
	void *(PORT_SYSTEM_CALL *load_icon)(void *instance, const char *name);
	void *(PORT_SYSTEM_CALL *create)(uint32_t extended, const char *class_name, const char *title, uint32_t style,
		int x, int y, int width, int height, void *parent, void *menu, void *instance, void *parameter);
	int (PORT_SYSTEM_CALL *show_window)(void *window, int how);
	int (PORT_SYSTEM_CALL *set_text)(void *window, const char *text);
	int32_t (PORT_SYSTEM_CALL *set_long)(void *window, int index, int32_t value);
	int (PORT_SYSTEM_CALL *iconic)(void *window);
	/* With a dedicated window thread, wait_message blocks for a message
	   and set_timer schedules periodic checks. send waits for a reply,
	   post returns immediately. queue_status reports pending message kinds. */
	int (PORT_SYSTEM_CALL *peek)(struct port_system_message *message, void *window, uint32_t first, uint32_t last,
		uint32_t remove);
	int (PORT_SYSTEM_CALL *wait_message)(struct port_system_message *message, void *window, uint32_t first,
		uint32_t last);
	intptr_t (PORT_SYSTEM_CALL *dispatch)(const struct port_system_message *message);
	intptr_t (PORT_SYSTEM_CALL *default_answer)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
	intptr_t (PORT_SYSTEM_CALL *send)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam,
		uint32_t how, uint32_t milliseconds, uintptr_t *result);
	int (PORT_SYSTEM_CALL *post)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
	uintptr_t (PORT_SYSTEM_CALL *set_timer)(void *window, uintptr_t number, uint32_t milliseconds, void *routine);
	uint32_t (PORT_SYSTEM_CALL *queue_status)(uint32_t kinds);
	/* where it is: its size and place, the displays, and where it goes maximized and restored */
	int (PORT_SYSTEM_CALL *adjust)(struct port_system_rect *rect, uint32_t style, int menu, uint32_t extended);
	int (PORT_SYSTEM_CALL *place)(void *window, void *after, int x, int y, int width, int height, uint32_t flags);
	int (PORT_SYSTEM_CALL *client)(void *window, struct port_system_rect *rect);
	int (PORT_SYSTEM_CALL *to_screen)(void *window, struct port_system_point *point);
	int (PORT_SYSTEM_CALL *window_rect)(void *window, struct port_system_rect *rect);
	int (PORT_SYSTEM_CALL *get_placement)(void *window, struct port_system_placement *placement);
	int (PORT_SYSTEM_CALL *set_placement)(void *window, const struct port_system_placement *placement);
	void *(PORT_SYSTEM_CALL *desktop)(void);
	void *(PORT_SYSTEM_CALL *monitor_of)(void *window, uint32_t flags);
	int (PORT_SYSTEM_CALL *monitor_info)(void *monitor, struct port_system_monitor *info);
	int (PORT_SYSTEM_CALL *metric)(int index);
	int (PORT_SYSTEM_CALL *parameter)(uint32_t what, uint32_t number, void *value, uint32_t update);
	/* a frame drawn in it */
	void *(PORT_SYSTEM_CALL *get_dc)(void *window);
	int (PORT_SYSTEM_CALL *release_dc)(void *window, void *dc);
	int (PORT_SYSTEM_CALL *stretch)(void *dc, int x, int y, int width, int height, int from_x, int from_y,
		int from_width, int from_height, const void *bits, const struct port_system_bitmap *header, uint32_t usage,
		uint32_t operation);
	int (PORT_SYSTEM_CALL *stretch_mode)(void *dc, int mode);
	int (PORT_SYSTEM_CALL *fill)(void *dc, int x, int y, int width, int height, uint32_t operation);
	/* the pointer: its room, its picture, and the mouse kept from a button's press to its release */
	int (PORT_SYSTEM_CALL *clip)(const struct port_system_rect *rect);
	int (PORT_SYSTEM_CALL *clip_now)(struct port_system_rect *rect);
	int (PORT_SYSTEM_CALL *show_cursor)(int show);
	int (PORT_SYSTEM_CALL *put_pointer)(int x, int y);
	void *(PORT_SYSTEM_CALL *take_mouse)(void *window);
	int (PORT_SYSTEM_CALL *leave_mouse)(void);
	/* the keys and the mouse's motion. map_key: a virtual key's scan code. key_now: whether a key is down by the keys
	   this window's thread was given, never those of another program */
	void *(PORT_SYSTEM_CALL *focus)(void);
	uint32_t (PORT_SYSTEM_CALL *map_key)(uint32_t code, uint32_t kind);
	int16_t (PORT_SYSTEM_CALL *key_now)(int key);
	int (PORT_SYSTEM_CALL *register_raw)(const struct port_system_raw_device *devices, uint32_t count,
		uint32_t size);
	uint32_t (PORT_SYSTEM_CALL *raw_data)(void *input, uint32_t command, void *data, uint32_t *size,
		uint32_t header_size);
	/* the window in front of all others, and this one put there; the program's own text window, which is its console
	   window (NULL: none), and the window that another one belongs to */
	void *(PORT_SYSTEM_CALL *front)(void);
	int (PORT_SYSTEM_CALL *to_front)(void *window);
	void *(PORT_SYSTEM_CALL *text_window)(void);
	void *(PORT_SYSTEM_CALL *owner)(void *window, uint32_t which);
	/* Display density (DPI), keeping the display awake, disabling window ghosting
	   and the input method editor, and the system clock in milliseconds. */
	int (PORT_SYSTEM_CALL *density_aware)(void);
	uint32_t (PORT_SYSTEM_CALL *execution_state)(uint32_t state);
	void (PORT_SYSTEM_CALL *no_ghost)(void);
	int (PORT_SYSTEM_CALL *no_editor)(uint32_t thread);
	uint64_t (PORT_SYSTEM_CALL *ticks)(void);
	/* Optional density calls, NULL when unavailable. Enable per-display
	   awareness, query window and system density, and adjust the window
	   rectangle for a given density. */
	int (PORT_SYSTEM_CALL *each_display)(void *context);
	uint32_t (PORT_SYSTEM_CALL *window_density)(void *window);
	uint32_t (PORT_SYSTEM_CALL *first_density)(void);
	int (PORT_SYSTEM_CALL *adjust_for)(struct port_system_rect *rect, uint32_t style, int menu, uint32_t extended,
		uint32_t density);
	/* A call that only Wine has, NULL on Windows: where it is not NULL, the program runs under Wine. It is never called. */
	const char *(*wine_version)(void);
};
extern struct port_system_calls port_system;

/* Initialize port_system before opening the window. Return 0 if user32.dll
   cannot be loaded, otherwise 1. port_system_leave_calls releases the library. */
int port_system_take_calls(void);
void port_system_leave_calls(void);
/* the time as a message is stamped with it, in milliseconds */
uint32_t port_system_now(void);
/* Wait on the window's thread. Requests that other threads send to it are answered meanwhile. */
void port_system_wait(uint32_t milliseconds);

/* ---- the window (window_system.c) ---- */

extern void *port_system_window; /* NULL until it is there */
/* the window has a thread of its own (HALO2_PORT_WINDOW_THREAD) */
extern int port_system_threaded;
/* the player has pressed something in this window: from now on a text window in front of it is their doing */
void port_system_player_is_here(void);

/* ---- the keys and the mouse (window_system_input.c) ---- */

/* the time of the message that is handled next */
void port_system_message_from(uint32_t time);
/* a key's or the mouse's message: 1 with the answer to it in *ANSWER, or 0 when the system is to do its own part too */
int port_system_input_came(uint32_t message, uintptr_t wparam, intptr_t lparam, intptr_t *answer);
/* the window got the keyboard's focus, or lost it (Ctrl+Escape can give the game Escape) */
void port_system_focus_came(int gained);
/* one of the system's own loops begins or ends (a move, a sizing, a menu), letting all keys and buttons go,
   and whether one is under way */
void port_system_loop(int on);
int port_system_is_looping(void);
/* Hide and confine the pointer when on, otherwise release it.
   Always return 1, even if confinement must wait or the system refuses it. */
int port_system_hold(int on);
/* the window has another place or size: the pointer's room follows it */
void port_system_hold_follows(void);
/* Mark the pointer's hold as uncertain. Under Wine on Wayland the mouse filter
   tries to renew it if the pointer is hidden and the previous report is less than 100 ms old. */
void port_system_doubt_hold(void);
/* a press on the title bar or the frame made the window active: the pointer is the player's until its release */
void port_system_frame_pressed(void);
/* Around a change to full screen or back, where the program runs under Wine: the pointer let go at the
   middle of SMALL, the window's place without full screen, and held again some time after the change. */
void port_system_change_begins(const struct port_system_rect *small);
void port_system_change_ends(void);
/* Is a frame press still active or pointer confinement deferred? */
int port_system_hold_waits(void);
/* After processing messages, check for missed Shift releases, finish
   any frame press and restore pointer confinement if it was lost. */
void port_system_input_turn(void);

/* ---- its size and its place (window_system_place.c) ---- */

/* Create and show the window, centered in the main display's work area
   when it fits. Return 1 on success or 0 if creation fails. */
int port_system_make_window(void);
/* a new size of its inside, and the size it has now (0 x 0: none) */
void port_system_resize_here(unsigned width, unsigned height);
void port_system_size(unsigned *width, unsigned *height);
/* its messages: it has another size (KIND as the message has it); its display's settings changed; it is on a display of
   another density, where the system suggests a place for it */
void port_system_size_came(uintptr_t kind);
void port_system_display_changed(void);
void port_system_density_came(const struct port_system_rect *to);
/* Enter full screen without a frame or restore the previous window.
   Return 0 if entering full screen requires window or display bounds that
   we cannot get. Return 1 otherwise, even if the requested mode is already on. */
int port_system_fullscreen_here(int on);
/* after the messages: full screen kept over its display, or a size asked for again that the system cut */
void port_system_place_turn(void);

/* ---- a frame in it (window_system_draw.c) ---- */

/* Draws a frame on the presenting thread. pitch is the row stride in bytes.
   Returns 1 if drawn, with the destination rectangle in *picture, otherwise 0. */
int port_system_show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture);
/* Redraw the last saved frame on the dedicated window thread if the
   drawing lock is free and the presenting thread has not tried to draw
   recently. A failed attempt also restarts the wait. */
void port_system_draw_last(void);

#endif
