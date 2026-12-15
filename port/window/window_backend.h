/* port/window/window_backend.h: what the window's common part
   (window.c: settings, the keyboard and mouse map, the gamepad, the close)
   and its two ways of making a window share. window_library.c drives the
   host's window library, loaded at run time (Linux, and Windows when the
   library's DLL is there); window_system.c drives Windows's own window
   calls, also loaded at run time (Windows only). Each backend turns its
   events into the calls at the end of this file. Keys are numbered by the
   USB HID keyboard usage table (the public standard: 4 is the letter A,
   44 the space bar, 224 the left control key), which the window library
   uses for its key positions as well. */
#ifndef PORT_WINDOW_BACKEND_H
#define PORT_WINDOW_BACKEND_H

#include <stddef.h>

#define PORT_WINDOW_KEYS 512 /* key positions 0-511 */

struct port_window_backend
{
	const char *name;
	/* loads what the backend needs and opens a window of the given inside
	   size; 1, or 0 with a reason in why (nothing left loaded) */
	int (*open)(unsigned width, unsigned height, char *why, size_t room);
	/* a new inside size, for a frame of another size */
	void (*resize)(unsigned width, unsigned height);
	/* shows a frame of 32-bit pixels (blue, green, red, fourth byte), each
	   pixel scale x scale in the window */
	int (*show)(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch, unsigned scale);
	/* takes every waiting event and hands it to the calls below */
	void (*pump)(void);
	/* the mouse captured (hidden, held in the window, motion relative) or
	   let go; 1 when the backend did it */
	int (*capture)(int on);
	/* 1 when the window has the keyboard focus now (asked once, after the
	   window opens) */
	int (*query_focus)(void);
	/* the driver line for the status and the opening note */
	void (*describe)(char *text, size_t room);
	/* the library's number for the window (0 when it has none) */
	unsigned (*window_id)(void);
};

/* the backends */
extern const struct port_window_backend port_window_library_backend;
#ifdef _WIN32
extern const struct port_window_backend port_window_system_backend;
#endif

/* events, from the backend's pump (on the presenting thread) */
void port_window_on_key(unsigned key, int down);
void port_window_on_button(unsigned button, int down); /* 1 left, 2 middle, 3 right, 4 and 5 the side buttons */
void port_window_on_motion(int dx, int dy);           /* relative, in pixels; y down */
void port_window_on_wheel(int steps);                 /* positive away from the player */
void port_window_on_focus(int gained);
void port_window_on_close(void);
void port_window_on_event(void);                      /* counts every event handled */

/* the settings' text (window.c) */
const char *port_window_setting(const char *name);

/* a note on the standard error, once per text */
void port_window_note(const char *text);

#endif
