/* port/window/window_library.h: what the files of the window on Linux and macOS share.
   window_library.c has the window, its events and its mouse; the others one
   subject each: window_library_draw.c (a frame drawn in it),
   window_library_place.c (its size and place, full screen, a display that goes
   away) and window_library_calls.c (the library's calls taken in).

   "The library" is SDL 2, the open-source window library, here and in those files. It
   is loaded while the program runs: a PC without it still starts the game. No header of
   the library is needed: what is used of it is declared in the port's own words, from
   its public documentation. The table in window_library_calls.c has SDL's own name of
   each call, and a comment beside each number of the library's its name there. The
   other PORT_LIBRARY_ numbers, such as times and sizes, are the port's own.

   Newer Linux systems have an SDL 2 that is only a layer over SDL 3 and behaves differently in
   a few places (docs/desktops.md). The comments call it a library made on version 3.

   A function here is for the presenting thread alone. */
#ifndef PORT_WINDOW_LIBRARY_H
#define PORT_WINDOW_LIBRARY_H

#include <stdint.h>

#include "window_parts.h"

/* ---- the library's structures and numbers, in the port's words ---- */

/* its event (SDL_Event): a union of 56 bytes, its kind first */
union port_library_event
{
	uint32_t kind;
	struct
	{
		uint32_t kind, time, window;
		uint8_t what, unused1, unused2, unused3;
		int32_t data1, data2;
	} window;
	struct
	{
		uint32_t kind, time, index;
		uint8_t what;
	} display;
	struct
	{
		uint32_t kind, time, window;
		uint8_t pressed, repeat, unused1, unused2;
		int32_t position; /* the key's place on the keyboard: its USB HID usage */
		int32_t symbol;
		uint16_t modifiers;
		uint32_t unused3;
	} key;
	struct
	{
		uint32_t kind, time, window, which, buttons;
		int32_t x, y, dx, dy;
	} motion;
	struct
	{
		uint32_t kind, time, window, which;
		uint8_t button, pressed, clicks, unused;
		int32_t x, y;
	} button;
	struct
	{
		uint32_t kind, time, window, which;
		int32_t x, y;
		uint32_t direction;
	} wheel;
	uint8_t bytes[56];
};

/* what a display's event says: it went away */
#define PORT_LIBRARY_DISPLAY_GONE 3 /* SDL_DISPLAYEVENT_DISCONNECTED */
#define PORT_LIBRARY_DISPLAY_EVENT 0x150u /* SDL_DISPLAYEVENT */

/* a rectangle on the desktop, or in the window's inside (SDL_Rect) */
struct port_library_rect
{
	int x, y, width, height;
};

/* SDL_version */
struct port_library_version
{
	uint8_t major, minor, patch;
};

/* of window_library_draw.c alone */
struct port_library_surface;
struct port_library_mode;
struct port_library_renderer_info;

/* a window's state, as the library's flags have it */
#define PORT_LIBRARY_HIDDEN 0x8u        /* SDL_WINDOW_HIDDEN */
#define PORT_LIBRARY_MINIMIZED 0x40u    /* SDL_WINDOW_MINIMIZED */
#define PORT_LIBRARY_MAXIMIZED 0x80u    /* SDL_WINDOW_MAXIMIZED */
#define PORT_LIBRARY_INPUT_FOCUS 0x200u /* SDL_WINDOW_INPUT_FOCUS */

/* ---- the library's calls (window_library_calls.c) ---- */

/* Those marked optional are NULL where the library has them not, and the window goes
   without what they are for */
struct port_library_calls
{
	/* the library: its video begun and ended, its last error, a setting of its own */
	int (*start)(uint32_t parts);
	void (*stop)(void);
	const char *(*error)(void);
	int (*set)(const char *name, const char *value);
	void (*version)(struct port_library_version *version);
	const char *(*driver)(void);
	/* optional, both: OpenGL loaded for that driver, 0 when it is there, and let go again */
	int (*load_opengl)(const char *file);
	void (*leave_opengl)(void);
	/* the window */
	void *(*create_window)(const char *title, int x, int y, int width, int height, uint32_t flags);
	void (*destroy_window)(void *window); /* optional */
	uint32_t (*window_flags)(void *window);
	uint32_t (*window_number)(void *window);
	void (*set_title)(void *window, const char *title); /* optional */
	void (*hide_window)(void *window);                  /* optional, both */
	void (*show_window)(void *window);
	/* its size and place */
	void (*set_size)(void *window, int width, int height);
	void (*get_size)(void *window, int *width, int *height);
	void (*size_in_pixels)(void *window, int *width, int *height); /* optional: the display's own */
	void (*minimum_size)(void *window, int width, int height);
	int (*set_fullscreen)(void *window, uint32_t flags);
	void (*get_place)(void *window, int *x, int *y); /* optional, both */
	void (*set_place)(void *window, int x, int y);
	int (*usable)(int display, struct port_library_rect *rect); /* optional: a display's room without the desktop's panels */
	int (*displays)(void);                                      /* optional: how many there are */
	/* its events and its mouse */
	int (*next_event)(union port_library_event *event);
	int (*relative_mouse)(int on);
	uint32_t (*mouse_place)(int *x, int *y); /* optional: the pointer's place in the window; gives the buttons held */
	/* optional, both: the pointer put at a place in the window, and the waiting events of one kind dropped */
	void (*put_pointer)(void *window, int x, int y);
	void (*forget_events)(uint32_t kind);
	void (*stop_text)(void);                 /* optional */
	/* optional, all three: whether the library lets the display go to its rest, and the calls that let it and do not */
	int (*saver_allowed)(void);
	void (*saver_on)(void);
	void (*saver_off)(void);
	/* optional, all three: how the library takes memory and gives it back, and a look at each event as it comes */
	void (*get_memory)(void *(**make)(size_t), void *(**make_clear)(size_t, size_t), void *(**make_again)(void *, size_t),
		void (**give_back)(void *));
	int (*set_memory)(void *(*make)(size_t), void *(*make_clear)(size_t, size_t), void *(*make_again)(void *, size_t),
		void (*give_back)(void *));
	void (*watch)(int (*look)(void *data, union port_library_event *event), void *data);
	/* its own surface of pixels in memory, handed to the display, and pixels put into another format */
	struct port_library_surface *(*window_surface)(void *window);
	int (*update_surface)(void *window);
	int (*convert)(int width, int height, uint32_t from_format, const void *from, int from_pitch, uint32_t to_format,
		void *to, int to_pitch);
	/* the 2-D renderer, once port_library_take_renderer has them */
	void *(*create_renderer)(void *window, int index, uint32_t kinds);
	void (*destroy_renderer)(void *renderer);
	int (*renderer_info)(void *renderer, struct port_library_renderer_info *info);
	int (*output_size)(void *renderer, int *width, int *height);
	void *(*create_texture)(void *renderer, uint32_t format, int access, int width, int height);
	void (*destroy_texture)(void *texture);
	int (*update_texture)(void *texture, const struct port_library_rect *rect, const void *pixels, int pitch);
	int (*texture_blend)(void *texture, int mode);
	int (*draw_color)(void *renderer, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);
	int (*viewport)(void *renderer, const struct port_library_rect *rect);
	int (*clear)(void *renderer);
	int (*copy)(void *renderer, void *texture, const struct port_library_rect *from, const struct port_library_rect *to);
	void (*present)(void *renderer);
	int (*read_pixels)(void *renderer, const struct port_library_rect *rect, uint32_t format, void *pixels, int pitch);
	/* optional: a texture's scaling set after its making; drawing into a texture; the wait for the display's refresh set
	   after the renderer's making; the mode of the window's display; and a call of the graphics driver's by its name */
	int (*texture_scale)(void *texture, int mode);
	int (*render_target)(void *renderer, void *texture);
	int (*refresh_wait)(void *renderer, int on);
	int (*window_display)(void *window); /* both: the display the window is on, and the mode that display is in */
	int (*display_mode)(int display, struct port_library_mode *mode);
	void *(*driver_call)(const char *name);
};
extern struct port_library_calls port_library;

/* the library loaded and its calls taken in: 1, or 0 with WHY it cannot be used (nothing left loaded) */
int port_library_take_calls(char *why, size_t room);
void port_library_leave_calls(void);
/* the calls of its 2-D renderer: 1, or 0 when it lacks a required one */
int port_library_take_renderer(void);
/* the loaded file's name, without its folders */
const char *port_library_file_name(void);

/* ---- the window (window_library.c) ---- */

extern void *port_library_window; /* NULL until it is there */
/* whether the window is a Wayland desktop's own, not one of the X server inside it */
int port_library_on_wayland(void);
/* whether it is one of the X server that runs inside a Wayland desktop */
int port_library_on_xwayland(void);
/* Moves the captured pointer to (x, y) in the window and releases the mouse.
   Returns 1 if the release succeeds. Returns 0 if the mouse is free, a required
   call is missing or the release fails. */
int port_library_let_go_at(int x, int y);
/* takes the mouse again after that */
void port_library_hold_again(void);

/* ---- a frame in it (window_library_draw.c) ---- */

/* the way to draw is chosen, once the window is there; and let go again */
void port_library_choose_drawing(void);
void port_library_stop_drawing(void);
/* whether a graphics card draws, as far as the driver tells */
int port_library_card_draws(void);
/* Draws a frame in the window. Returns 1 with its position and size in *picture,
   or 0 if the frame is not drawn. */
int port_library_show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture);
/* the wait for the display's refresh, where the player asked for one: off for a while, and on again */
void port_library_switch_refresh_wait(int on);
/* the graphics device was lost, and the textures with it */
void port_library_device_lost(void);

/* ---- its size and its place (window_library_place.c) ---- */

/* the window made at its first size and shown: 1, or 0. OWN_PIXELS: on a scaled display it is drawn in the
   display's own pixels, else in the desktop's units, which the desktop enlarges and softens */
int port_library_make_window(int own_pixels);
/* whether that makes a difference: the window has more pixels than units */
int port_library_is_scaled(void);
void port_library_resize(unsigned width, unsigned height);
void port_library_size(unsigned *width, unsigned *height);
/* Switches full screen on or off. Returns 1 if SDL accepts the change.
   Full screen uses the whole display in the desktop's own mode.
   On the way back, SDL restores the window. If the window was not maximized
   and SDL provides position controls, the port checks its position once
   its old size returns. It corrects small shifts and leaves larger moves
   to the desktop. */
int port_library_fullscreen(int on);
/* 1 while the window is full screen. On a Wayland desktop SDL also knows of a switch that the desktop made; on X11 SDL 2
   knows of its own switches alone. */
int port_library_is_full(void);
/* before the events: what the way back from full screen still needs */
void port_library_place_turn(void);
/* Remember a lost full-screen display even if the count later recovers. */
void port_library_disconnected(unsigned display);
/* Sets up the guard against a display that goes away, before and after the library starts.
   App builds skip both steps. */
void port_library_keep_displays(void);
void port_library_watch_displays(void);

#endif
