/* port/window/window_backend.h: what the window's common part
   (window.c: settings, the keyboard and mouse map, the gamepad, the close)
   and its two ways of making a window share. window_library.c drives the
   host's window library, loaded at run time (Linux only); window_system.c
   drives Windows's own window calls, which the program imports (Windows
   only). Each backend turns its
   events into the calls at the end of this file. Keys are numbered by the
   USB HID keyboard usage table (the public standard: 4 is the letter A,
   44 the space bar, 224 the left control key), which the window library
   uses for its key positions as well.

   The picture. The player may resize the window or switch it to full
   screen; the frame then keeps its shape: window.c works out the largest
   picture of the frame's shape (a third wider with HALO2_PORT_WIDESCREEN=1)
   that fits the window's inside, centred, and the rest is black bars
   (port_window_fit). A backend draws the frame there, by the nearest
   pixel (port_window_draw), or has the system scale it to that place.

   The picture's filter (HALO2_PORT_WINDOW_FILTER, README.md "Sharp or
   smooth pixels"): nearest (the default: each picture pixel the frame's
   pixel nearest its centre), linear (each picture pixel blended from the
   four frame pixels round its centre, weighted by distance) or sharp (the
   frame first made larger by the largest whole factor that fits the
   picture, each pixel repeated, then linear from that to the picture's
   size, so only the seams between the frame's pixels are blended).
   port_window_smoothing tells a backend what a picture of a given size
   needs; port_window_draw draws every filter on the processor. */
#ifndef PORT_WINDOW_BACKEND_H
#define PORT_WINDOW_BACKEND_H

#include <stdint.h>
#include <stddef.h>

#include "window.h" /* the events' parts and the messages' kinds */

#define PORT_WINDOW_KEYS 512 /* key positions 0-511 */

/* where a frame went in the window's inside (the area): the picture's
   place and size; the rest of the area is black */
struct port_window_picture
{
	unsigned area_width, area_height;
	unsigned x, y, width, height;
};

struct port_window_backend
{
	const char *name;
	/* loads what the backend needs, asks port_window_first_size for the
	   window's inside size (telling it the display's free room) and opens
	   the window; 1, or 0 with a reason in why (nothing left loaded) */
	int (*open)(char *why, size_t room);
	/* a new inside size, for a frame of another size */
	void (*resize)(unsigned width, unsigned height);
	/* the inside's size now, in the units resize takes (the player may
	   have changed it since the last frame) */
	void (*size)(unsigned *width, unsigned *height);
	/* shows a frame of 32-bit pixels (blue, green, red, fourth byte) in the
	   window's inside as it is now, at the place port_window_fit gives for
	   it, the bars black; where it went, in picture */
	int (*show)(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
		struct port_window_picture *picture);
	/* takes every waiting event and hands it to the calls below */
	void (*pump)(void);
	/* the mouse captured (hidden, held in the window, motion relative) or
	   let go; 1 when the backend did it */
	int (*capture)(int on);
	/* 1 when the window has the keyboard focus now (asked once, after the
	   window opens) */
	int (*query_focus)(void);
	/* full screen (the whole display the window is on, in the desktop's
	   own mode, no frame round it) on, or off again (the window's size and
	   place before it); 1 when the backend did it */
	int (*fullscreen)(int on);
	/* the driver line for the status and the opening note */
	void (*describe)(char *text, size_t room);
	/* the library's number for the window (0 when it has none) */
	unsigned (*window_id)(void);
	/* the window's title from now on (plain ASCII text); 1 when the
	   backend set it, 0 when it cannot (it says why in a note) */
	int (*title)(const char *text);
	/* the window taken off the display at once, at the player's close
	   (window.c, port_window_end): nothing is drawn in it or asked of
	   it after that, while the program may still be ending; 1 when the
	   backend did it */
	int (*hide)(void);
	/* README.md "Where the events' time goes": 0 when the
	   system's queue holds no message of any kind now (so a pump would
	   take nothing), 1 when it may hold one; NULL when the backend cannot
	   tell cheaply (its pump is always made). Asked at a frame whose
	   taking of the events the game's next read can make instead */
	int (*waiting)(void);
};

/* the window's title as it opens; with HALO2_PORT_WINDOW_TITLE_RATE=1
   window.c adds the game's frame rate to it once a second (README.md,
   "The frame rate in the title") */
/* with the build's name, when it was given one (demo.py --build-name): a
   player's picture of the window then says which build it is of */
#ifdef PORT_BUILD_NAME
#define PORT_WINDOW_TITLE "Halo 2 (native port), " PORT_BUILD_NAME
#else
#define PORT_WINDOW_TITLE "Halo 2 (native port)"
#endif

/* the backends */
extern const struct port_window_backend port_window_library_backend;
/* the library's video driver when the window is one nobody can see and no
   setting asked for that; else NULL. With no display the library falls back
   to a driver that draws into memory, and says that the window opened */
const char *port_window_library_unseen(void);
/* the library's backend's 2-D renderer (HALO2_PORT_WINDOW_RENDERER): its
   name while it draws the frames, NULL while the window's surface does.
   For tests: from now on (on, 1) each frame the renderer draws is read
   back before it goes to the display; the last one's pixels (blue, green,
   red, a fourth byte; rows of width * 4 bytes, top first) and size, or
   NULL when none was read */
const char *port_window_library_renderer(void);
void port_window_library_keep_drawn(int on);
const unsigned char *port_window_library_drawn(unsigned *width, unsigned *height);
#ifdef _WIN32
extern const struct port_window_backend port_window_system_backend;
/* for tests of the system's backend: one of the five system calls it
   reads the display's place and the free room with (the display named
   for a window, that display's place, a window's rectangle, the screen's
   metrics, the system's parameters), or the call that sets the window's
   title, by its name in the system's library, handed to a
   stand-in of the test's from now on and at a later opening; NULL gives
   the system's own back. 1 when the name is one of the table's
   (window_system.c, port_system_display_calls: also the calls through
   which a real PC does what Wine does not) */
int port_window_system_stand_in(const char *name, void *call);
/* a stand-in that says the system has no such call (the optional ones) */
#define PORT_WINDOW_SYSTEM_LACKS ((void *)(uintptr_t)1)
/* for tests of the system's backend: how many times the window asked
   again for a size the system cut while the display read no size */
unsigned long port_window_system_asked_again(void);
#endif

/* events, from the backend's pump (on the presenting thread) */
void port_window_on_key(unsigned key, int down);
/* the system's own time (milliseconds, 32 bits of it) of the message whose
   keys and buttons come next; a backend that knows none never calls it */
void port_window_on_message_time(unsigned milliseconds);
void port_window_on_button(unsigned button, int down); /* 1 left, 2 middle, 3 right, 4 and 5 the side buttons */
void port_window_on_motion(int dx, int dy);           /* relative, in pixels; y down */
void port_window_on_wheel(int steps);                 /* positive away from the player */
void port_window_on_focus(int gained);
void port_window_on_close(void);                      /* the player's close */
void port_window_end(void);                           /* the end at once: the system's own (a session that ends) */
/* the look at the addresses left, and a close that waits for the campaign's
   save or for the other machines to be told (window_room.c): once a
   presented frame */
void port_window_room_step(double now);
/* the player's close, on any thread: 1 when it waits for a campaign level or
   a session with other machines to be left, which port_window_room_step then
   does; 0 to end at once */
int port_window_close_waits(double now);
/* 0 no such close; asked for; what the game has been asked to leave */
enum { PORT_WINDOW_CLOSING_ASKED = 1, PORT_WINDOW_CLOSING_LEVEL, PORT_WINDOW_CLOSING_SESSION };
int port_window_closing(void);
/* what the title says meanwhile; NULL with no close on its way */
const char *port_window_closing_words(void);
void port_window_on_resize(void);                     /* the inside changed size, or a part of it was uncovered */
void port_window_on_refit(void);                      /* full screen put over its display again (counted) */
void port_window_on_event(void);                      /* counts every event handled */

/* the window's first inside size (window.c: the first frame's size times
   the scale; with HALO2_PORT_WINDOW_SCALE=auto the largest whole scale
   whose window fits the free room). The free room is the largest inside
   a window can have on the display it opens on: the display less the
   system's panels and the window's own frame; 0 x 0 when not known. A
   backend's open calls it once, before it makes the window. */
void port_window_first_size(unsigned free_width, unsigned free_height, unsigned *width, unsigned *height);

/* the picture's place for a frame in an area (window.c: the frame's
   shape, HALO2_PORT_WIDESCREEN and HALO2_PORT_WINDOW_FIT) */
void port_window_fit(unsigned frame_width, unsigned frame_height, unsigned area_width, unsigned area_height,
	struct port_window_picture *picture);

/* the frame drawn into an area of 32-bit pixels (blue, green, red, the
   fourth byte opaque) at the picture's place, by the filter (each of the
   picture's pixels the frame's pixel nearest its centre, or blended as
   port_window_smoothing says), and the bars black */
void port_window_draw(unsigned char *area, size_t area_pitch, const unsigned char *pixels, unsigned width,
	unsigned height, unsigned pitch, const struct port_window_picture *picture);

/* what a picture of the given size needs by HALO2_PORT_WINDOW_FILTER:
   PORT_WINDOW_NEAREST (the nearest pixel gives it: the nearest filter,
   linear at the frame's own size, sharp at a whole multiple of the frame
   both ways), PORT_WINDOW_LINEAR (blended from the frame itself: linear,
   or sharp where no whole factor above 1 fits), or PORT_WINDOW_SHARP (the
   frame first made factor_x times wider and factor_y times taller, each
   pixel repeated, then blended to the picture's size; factor_x by
   factor_y is never larger than the picture). The factors are 1 but for
   PORT_WINDOW_SHARP */
#define PORT_WINDOW_NEAREST 0
#define PORT_WINDOW_LINEAR 1
#define PORT_WINDOW_SHARP 2
int port_window_smoothing(unsigned frame_width, unsigned frame_height, unsigned picture_width,
	unsigned picture_height, unsigned *factor_x, unsigned *factor_y);
/* the filter's name (nearest, linear or sharp), for the opening line */
const char *port_window_filter_name(void);

/* the wait for the display's refresh (HALO2_PORT_WINDOW_VSYNC, README.md
   "Waiting for the display's refresh"): 1 when the setting asks for it
   (read before a backend's open). A backend whose drawing has the wait
   says so (waits 1, with the display's refresh rate in hertz, 0 when not
   known) once it is set up at the opening, and again (waits 0) when it no
   longer has it (the renderer gave up); one whose drawing has none says
   why in a note. It hands over the seconds each drawn frame's hand-over
   took while the wait was on (port_window_on_waited, a part of the
   showing's time: the wait, and any drawing the backend's renderer does
   at its hand-over), timed with port_window_clock (seconds, steady) */
int port_window_refresh_wanted(void);
void port_window_on_refresh_wait(int waits, int hertz);
void port_window_on_waited(double seconds);
double port_window_clock(void);

/* the showing's parts (README.md "The window's own cost"): a
   backend's show tells the seconds each part of a frame took, timed with
   port_window_clock. PORT_WINDOW_PART_COPY: the frame's pixels read into
   memory of the window's or the library's (the window's surface drawn,
   the renderer's texture taken, the system's stretch from the frame);
   PORT_WINDOW_PART_DRAW: the picture made from there (the library's
   conversion into a surface of another format, the renderer's clear and
   copy, the bars); PORT_WINDOW_PART_HANDOVER: the hand-over to the
   display (the surface's update, the renderer's present, the system's
   device context let go). Together they are most of the showing's time
   (the picture's fit and the backend's own questions are the rest) */
#define PORT_WINDOW_PART_COPY 0
#define PORT_WINDOW_PART_DRAW 1
#define PORT_WINDOW_PART_HANDOVER 2
#define PORT_WINDOW_PARTS 3
void port_window_on_part(int part, double seconds);

/* the events' parts (README.md "Where the events' time goes"):
   a backend's pump tells the seconds each ask of its queue took (the
   number PORT_WINDOW_EVENT_ASK when the ask gave a message,
   PORT_WINDOW_EVENT_EMPTY for the last, which found the queue empty), each
   message's handling (PORT_WINDOW_EVENT_HANDLE) and its checks after the
   queue (PORT_WINDOW_EVENT_KEEP), timed with port_window_clock, and the
   kind of each message it took (PORT_WINDOW_MESSAGE_..., window.h);
   window.c counts them for the taking under way (a frame's, a read's or an
   answer's) and times the gamepad state and the title itself */
void port_window_on_event_part(int part, double seconds);
void port_window_on_message(int kind);

/* a window with a thread of its own
   (window_system.c, HALO2_PORT_WINDOW_THREAD; README.md "Held by its title
   bar"). Its backend says so once it is open (port_window_on_thread) and
   then makes the calls above from that thread, at any moment: window.c
   takes them under its lock, and its pump takes nothing.
   port_window_on_thread_message: a message that thread took, its kind and
   the seconds its handling took. port_window_on_switch: the full-screen
   switch the last keys asked for, made now by the calling thread (it is
   made at the next frame's events otherwise).
   port_window_on_loop: the system's own loop begins (1) or ends (0): the
   window held by its title bar or a border, or its menu open; told with
   or without a thread of the window's own. Every key and button is let go,
   as at the focus's loss, since the loop may take their releases */
void port_window_on_thread(void);
void port_window_on_thread_message(int kind, double seconds);
void port_window_on_switch(void);
void port_window_on_loop(int begins);

/* the settings' text (window.c) */
const char *port_window_setting(const char *name);

/* window_room.c: 1 while the game's time runs, in a level or in the menus'
   own map, with its updates so far in *TICKS; 0 with no map, in a pause and
   without the game */
int port_window_level_ticks(unsigned *ticks);

/* a note on the standard error, once per text */
void port_window_note(const char *text);

#endif
