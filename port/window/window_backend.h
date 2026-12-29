/* port/window/window_backend.h: what the window's common part (window.c and the
   files of window_parts.h) and a backend say to each other. A backend is one way of
   making a window: window_library.c by SDL 2 on Linux and macOS ("the library" here),
   window_system.c by Windows's own calls, port/android/host/window.c in the
   window that Android gives the app. It fills in the calls of struct
   port_window_backend, and turns the system's events into calls of
   port_window_on_key and those after it. The Windows section also declares
   the message queue options and rectangle comparison shared by the Windows
   backend and its tests.

   Keys are numbered by the USB HID keyboard usage table (a public standard: 4 is the
   letter A, 44 the space bar, 224 the left control key), which the window library
   uses for its key positions as well. */
#ifndef PORT_WINDOW_BACKEND_H
#define PORT_WINDOW_BACKEND_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

#include "window.h" /* the events' parts and the messages' kinds */

#define PORT_WINDOW_KEYS 512 /* key positions 0-511 */

/* where a frame went in the window's inside (the area): the picture's place and
   size; the rest of the area is black */
struct port_window_picture
{
	unsigned area_width, area_height;
	unsigned x, y, width, height;
};

/* Grows the buffer if it is smaller than the requested bytes. This can move it and
   updates PIXELS and CAPACITY. Returns 1 if the buffer now has room, or 0 if there is
   no memory. On failure the previous allocation and capacity stay. */
static inline __attribute__((always_inline)) int port_window_reserve_pixels(unsigned char **pixels,
	size_t *capacity, size_t bytes)
{
	if (bytes > *capacity)
	{
		unsigned char *more = (unsigned char *)realloc(*pixels, bytes);
		if (!more)
			return 0;
		*pixels = more;
		*capacity = bytes;
	}
	return 1;
}

/* ---- a backend ---- */

struct port_window_backend
{
	const char *name;
	/* loads what the backend needs, asks port_window_first_size for the window's inside
	   size and opens the window: 1, or 0 with a reason in WHY and nothing left loaded */
	int (*open)(char *why, size_t room);
	/* a new inside size, for a frame of another size */
	void (*resize)(unsigned width, unsigned height);
	/* the inside's size now, in the units resize takes: the player may have changed it
	   since the last frame */
	void (*size)(unsigned *width, unsigned *height);
	/* shows a frame of 32-bit pixels (blue, green, red, a fourth byte) in the window's
	   inside as it is now, at the place port_window_fit gives for it, the bars black: 1 with
	   that place in PICTURE, or 0 when it was not drawn */
	int (*show)(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
		struct port_window_picture *picture);
	/* Passes waiting events to the calls below. The desktop backends take at most
	   4,096 events per call so a flood of events cannot hold up a frame.
	   A backend with its own event thread takes no events here. */
	void (*pump)(void);
	/* Requests mouse capture (hidden, held in the window, its motion relative) or release.
	   Returns 1 if the backend accepts the request. Windows can defer capture. */
	int (*capture)(int on);
	/* 1 when the window has the keyboard focus now (asked once, after the window opens) */
	int (*query_focus)(void);
	/* full screen on (the whole display the window is on, in the desktop's own mode, no frame
	   round it), or off again (the window's size and place before it); 1 when the backend
	   did it */
	int (*fullscreen)(int on);
	/* the words for what draws, for the status and the opening line */
	void (*describe)(char *text, size_t room);
	/* the library's number for the window (0 when it has none) */
	unsigned (*window_id)(void);
	/* Sets the window title to the given plain ASCII text. Returns 1 if the backend
	   accepts the request or 0 on failure. Windows can post the request to the
	   window's thread. The library reports a missing title call in a note.
	   Android owns the title and returns 1 without changing it. */
	int (*title)(const char *text);
	/* Hides the window immediately when port_window_end closes it. Returns 1 on
	   success. Android owns the window and returns 1 without hiding it.
	   The program may keep running for a while. It draws no more frames,
	   but a status request can still call window_id. */
	int (*hide)(void);
	/* 0 when the queue appears empty or the window's own thread handles messages.
	   1 when the caller should pump. Asked at a frame if a gamepad read checked events
	   since the previous frame (docs/scripts_and_counts.md, "Where the events' time goes"). NULL when the
	   backend cannot tell cheaply: its pump is always made */
	int (*waiting)(void);
	/* 1 while the window is full screen, whether this program made it so or the desktop, as far as the backend
	   hears of the desktop's switches (SDL 2 on X11 does not). NULL when the backend cannot tell, or when its
	   system switches no window by itself: what was asked for last counts then */
	int (*is_full)(void);
};

/* the window's title as it opens (window_title.c has what comes to stand beside it). With
   the build's name, where given one (port/link/player_folder.py --build-name), so that a player's
   picture of the window says which build it is of */
#ifdef PORT_BUILD_NAME
#define PORT_WINDOW_TITLE "Halo 2 (native port), " PORT_BUILD_NAME
#else
#define PORT_WINDOW_TITLE "Halo 2 (native port)"
#endif

/* ---- the window library's backend (window_library.c) ---- */

extern const struct port_window_backend port_window_library_backend;
/* the library's video driver when the window is one nobody can see and no setting asked
   for that; else NULL. With no display the library falls back to a driver that draws into
   memory, and says that the window opened */
const char *port_window_library_unseen(void);
/* its 2-D renderer (HALO2_PORT_WINDOW_RENDERER): the name while it draws the frames, NULL
   while the window's surface does */
const char *port_window_library_renderer(void);
/* Turns frame readback on (1) or off (0) for tests. Either call clears the recorded
   size. While readback is on, the renderer reads each frame before it goes to
   the display. */
void port_window_library_keep_drawn(int on);
/* Returns the last frame read back and writes its size to WIDTH and HEIGHT.
   Returns NULL if no frame is available. Rows run top first, with width * 4
   bytes per row. Each pixel holds blue, green, red and a fourth byte.
   The renderer reuses this buffer. Copy the pixels before the next readback
   if you need to keep them. */
const unsigned char *port_window_library_drawn(unsigned *width, unsigned *height);

/* ---- Windows's own backend (window_system.c) ---- */

#ifdef _WIN32
/* a look at the queue that leaves the message there, and one that takes it */
#define PORT_SYSTEM_LEAVE 0
#define PORT_SYSTEM_REMOVE 1
extern const struct port_window_backend port_window_system_backend;
struct port_system_rect;
/* Return 1 if the two Windows rectangles have the same four edges. */
int port_system_same(const struct port_system_rect *a, const struct port_system_rect *b);
/* For tests: one of the system's calls, by its name in the system's library, handed to a
   stand-in from now on and at a later opening; NULL gives the system's own back. 1 when the
   name is one of those that can be (window_system_calls.c) */
int port_window_system_stand_in(const char *name, void *call);
/* a stand-in that says the system has no such call (the optional ones) */
#define PORT_WINDOW_SYSTEM_LACKS ((void *)(uintptr_t)1)
/* For tests: how many times the window asked again for a size the system cut while the
   display read no size */
unsigned long port_window_system_asked_again(void);
#endif

/* ---- the events (window_player.c, window.c, window_counts.c) ---- */

/* The backend reports the player's input and the window's changes through these calls. It
   makes them from its pump, on the presenting thread, or from the window's own thread
   (port_window_on_thread) at any moment.

   port_window_on_message_time gives the message's own time by the system's clock
   (milliseconds, 32 bits of it). It comes before the message's keys and buttons. A backend
   that knows no such time never calls it. */
void port_window_on_message_time(unsigned milliseconds);
void port_window_on_key(unsigned key, int down);
void port_window_on_button(unsigned button, int down); /* 1 left, 2 middle, 3 right, 4 and 5 the side buttons */
void port_window_on_motion(int dx, int dy);           /* relative, in pixels or raw mouse counts, y down */
void port_window_on_wheel(int steps);                 /* positive away from the player */
void port_window_on_focus(int gained);
void port_window_on_resize(void); /* the inside changed size, or a part of it was uncovered */
void port_window_on_refit(void);  /* full screen put over its display again (counted) */
void port_window_on_event(void);  /* counts every event handled */

/* ---- the close (window.c, window_room.c) ---- */

void port_window_on_close(void); /* the player's close */
void port_window_end(void);      /* the end at once: the system's own (a session that ends) */
/* the player's close, on any thread: 1 when it waits for a campaign level or a session with
   other machines to be left, which port_window_room_step then does; 0 to end at once */
int port_window_close_waits(double now);
/* port_window_closing returns the stage of the player's close request.
   It returns 0 when no close is pending. ASKED means the next frame still
   has to handle the request. LEVEL and SESSION identify what the game
   is leaving. */
enum { PORT_WINDOW_CLOSING_ASKED = 1, PORT_WINDOW_CLOSING_LEVEL, PORT_WINDOW_CLOSING_SESSION };
int port_window_closing(void);
/* what the title says meanwhile; NULL with no close on its way */
const char *port_window_closing_words(void);
/* 1 while the game, on any of its threads, waits for a disk that is away. The runtime has this call
   (port/runtime/host_waits.h); in a program without the runtime window_room.c's own gives 0 */
int PORT_WINDOW_CALL port_host_disk_away(void);
/* Carries on a close that waits. With none, checks whether enough address space is left.
   The presenting thread calls it once per frame with no lock held if the window
   is still open after the frame's events. */
void port_window_room_step(double now);
/* 1 while the game's time runs, in a level or in the menus' own map, with its updates so far
   in *TICKS; 0 with no map, in a pause and without the game */
int port_window_level_ticks(unsigned *ticks);

/* ---- the picture's place and its drawing (window_draw.c) ----

   The player may resize the window or switch to full screen. The picture keeps
   the frame's shape, a third wider with HALO2_PORT_WIDESCREEN=1. It fills as
   much of the window as possible and sits centered between black bars.

   With HALO2_PORT_WINDOW_FIT=whole, the height is the largest whole multiple
   of the frame height that fits at that shape. The width rounds to the nearest
   pixel. If even the original height does not fit at that shape, the picture
   uses the largest size that fits.

   With HALO2_PORT_WINDOW_FIT=stretch the picture fills the window without bars
   around it, and changes its shape where the window has another one. A window on
   a desktop still opens at the picture's shape. On Android the system gives the
   window its size.

   A backend calls port_window_draw or asks the system or graphics card to scale
   the frame to that place. */

/* Computes the window's first inside size from the first frame, the picture's
   shape and the scale (window.c). The backend calls this before it creates the window.
   Give the available display size after subtracting the system's panels and the
   window's own frame. Give 0 x 0 if the size is unknown.

   HALO2_PORT_WINDOW_SCALE=auto chooses the largest whole scale up to 16 that fits
   the available space. Both automatic and explicit scales decrease until each
   dimension fits within 8,192 pixels or the scale reaches 1. At scale 1 the
   picture can still exceed a limit. Automatic scaling also uses 1 when either
   available dimension is unknown. */
void port_window_first_size(unsigned free_width, unsigned free_height, unsigned *width, unsigned *height);

/* the picture's place for a frame in an area (HALO2_PORT_WIDESCREEN and
   HALO2_PORT_WINDOW_FIT) */
void port_window_fit(unsigned frame_width, unsigned frame_height, unsigned area_width, unsigned area_height,
	struct port_window_picture *picture);

/* the frame drawn by the processor into an area of 32-bit pixels (blue, green, red, the
   fourth byte opaque) at the picture's place, through the filter, and the bars black */
void port_window_draw(unsigned char *area, size_t area_pitch, const unsigned char *pixels, unsigned width,
	unsigned height, unsigned pitch, const struct port_window_picture *picture);

/* Returns how to draw a picture of the given size with the player's filter
   (HALO2_PORT_WINDOW_FILTER; docs/picture.md, "Sharp or smooth pixels"):

   - PORT_WINDOW_NEAREST: each picture pixel is the frame's pixel nearest its center. The
     filter nearest always gives this. The filter linear gives it at the frame's own size,
     and sharp gives it at a whole multiple of the frame both ways.
   - PORT_WINDOW_LINEAR: each is blended from the four frame pixels round its center, weighted
     by distance. The filter linear gives this at any other size, and sharp gives it where no
     whole factor above 1 fits.
   - PORT_WINDOW_SHARP: repeat each frame pixel factor_x times across and
     factor_y times down, then blend the result to the picture's size.
     Repeated copies of the same pixel blend to the same color. Each axis
     uses the largest whole factor that fits, with a minimum of 1. If the
     picture is smaller along one axis, the last step shrinks that axis.

   The factors are 1 but for the last */
#define PORT_WINDOW_NEAREST 0
#define PORT_WINDOW_LINEAR 1
#define PORT_WINDOW_SHARP 2
int port_window_smoothing(unsigned frame_width, unsigned frame_height, unsigned picture_width,
	unsigned picture_height, unsigned *factor_x, unsigned *factor_y);
/* the filter's name (nearest, linear or sharp), for the opening line */
const char *port_window_filter_name(void);

/* ---- the wait for the display's refresh (window.c; HALO2_PORT_WINDOW_VSYNC,
   docs/picture.md, "Waiting for the display's refresh") ---- */

/* whether the setting asks for it. The window reads the setting before it calls the backend's
   open. A backend whose drawing has no such wait says so in a note */
int port_window_refresh_wanted(void);
/* Reports that the renderer accepts the wait (1), with the display's rate in hertz
   (0 if unknown), or that the renderer stops drawing (0). Temporary changes to
   the wait on Wayland do not change this report. */
void port_window_on_refresh_wait(int waits, int hertz);
/* the seconds a drawn frame's hand-over takes while the renderer accepts the wait,
   including any wait and drawing at hand-over (a part of the showing's time).
   This includes hand-overs while the window temporarily turns off the wait on Wayland. */
void port_window_on_waited(double seconds);

/* Whether an input device came or went since the last look, and 1 at the first look. FOLDER is where Linux keeps them
   (/dev/input), which changes then; 0 where there is no such folder. */
int port_window_devices_changed(const char *folder);

/* ---- what a backend tells of its time (window_counts.c) ---- */

/* seconds, steady: every time here is taken with it (window.c) */
double port_window_clock(void);

/* The seconds of a part of a frame's showing (docs/scripts_and_counts.md, "The window's own
   cost"). Together they are most of it; the picture's fit and the backend's own questions are
   the rest */
#define PORT_WINDOW_PART_COPY 0     /* the frame's pixels read into the window's or the library's memory */
#define PORT_WINDOW_PART_DRAW 1     /* the picture made from there, and the bars */
#define PORT_WINDOW_PART_HANDOVER 2 /* the hand-over to the display */
#define PORT_WINDOW_PARTS 3
void port_window_on_part(int part, double seconds);

/* The seconds of a part of the events that only a backend knows: PORT_WINDOW_EVENT_ASK, _EMPTY,
   _HANDLE and _KEEP (window.h); and the kind of each message it took. They count for the taking
   under way (a frame's, a read's or an answer's) */
void port_window_on_event_part(int part, double seconds);
void port_window_on_message(int kind);

/* ---- a window with a thread of its own, and the system's own loops (window_system.c;
   HALO2_PORT_WINDOW_THREAD, docs/desktops.md, "Held by its title bar") ---- */

/* the backend is open and has such a thread: it makes the calls for the events from there, at
   any moment, and its pump takes nothing */
void port_window_on_thread(void);
/* a message that thread took: its kind, and the seconds its handling took */
void port_window_on_thread_message(int kind, double seconds);
/* the full-screen switch the last keys asked for, made now by the calling thread. window.c asks
   for it too, after each of its own takings of the events */
void port_window_on_switch(void);
/* The system's own loop begins (1) or ends (0): the window is held by its title bar or a border,
   or its menu is open. Told with or without that thread. Every key and button is let go, as at the
   focus's loss, since the loop may take their releases */
void port_window_on_loop(int begins);

/* ---- settings and notes (window.c) ---- */

/* a setting's text; NULL where it is not set, or empty */
const char *port_window_setting(const char *name);
/* Prints a line to standard error unless its text is among the recent notes
   kept by port_window_note in window.c. */
void port_window_note(const char *text);

#endif
