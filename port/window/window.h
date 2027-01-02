/* port/window/window.h declares the C calls that show the game's frames and
   handle window events. Start with port_window_present, which the graphics
   device calls for frames in memory without a pending color curve. Below it are
   the calls for mouse aiming, checks for free address space and port_window_read_status
   for tests and reports.

   On desktops HALO2_PORT_WINDOW=1 enables the window. On Android
   the window is on unless that setting is 0 (README.md). "The library" below
   means SDL 2, the window library on Linux and macOS.

   The calls use the C calling convention and no platform types. Both host code
   and game files can include this header. On x86, game files use Microsoft's ABI
   and default to fast call. */
#ifndef PORT_WINDOW_H
#define PORT_WINDOW_H

#if defined(__GNUC__) || defined(__clang__)
#define PORT_WINDOW_CALL __attribute__((cdecl))
#else
#define PORT_WINDOW_CALL __cdecl
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* the device's linear 32-bit color formats (the back buffer's, as
   port/graphics/graphics_target.c works on them): four bytes a pixel,
   blue, green, red and a fourth byte the window does not show. In ARGB8888
   the fourth byte is alpha. In XRGB8888 it is unused. */
#define PORT_WINDOW_FORMAT_LINEAR_ARGB8888 0x12u
#define PORT_WINDOW_FORMAT_LINEAR_XRGB8888 0x1eu

/* Shows a frame and handles the window's events, opening the window on the first valid frame if enabled.
   The presenting thread calls this once per frame it passes to the window. Rows run top first, with pitch
   bytes between row starts. The frame uses one of the device formats above and measures 1 to 8,192 pixels
   on each axis. Pitch must cover at least four bytes per pixel. On Windows it
   must also be a multiple of four bytes.

   On desktops HALO2_PORT_WINDOW_SCALE sets the window's initial scale. The keyboard and mouse
   act as a gamepad unless a gamepad script leaves no port free.
   On Android the app supplies the window and the gamepads.
   After the first drawing attempt the window checks events. On Windows a separate thread normally
   handles messages. Closing asks the runtime to end the run (docs/closing.md).

   The largest picture that fits keeps the frame's shape, a third wider with HALO2_PORT_WIDESCREEN=1, and sits
   centered between black bars. With HALO2_PORT_WINDOW_FIT=whole, the height is the largest whole multiple
   of the frame height that fits at that shape. The width rounds to the nearest pixel. If no whole
   multiple fits, the picture uses the largest size that fits. HALO2_PORT_WINDOW_FIT=stretch fills the window
   instead, whatever its shape.
   A change in frame size resizes the window only while it still has the size the frames gave it and
   the program's full-screen flag is off.

   Returns 1 if the last attempt to show the frame succeeds, including any redraw after the events.
   Returns 0 for an invalid frame, a disabled, unavailable or already closed window, or a failed
   last attempt. If opening fails, the runtime can end the run (HALO2_PORT_WINDOW_NEEDED). */
int PORT_WINDOW_CALL port_window_present(const void *pixels, unsigned width, unsigned height, unsigned pitch,
	unsigned format);

/* 1 while a window is asked for and has neither failed to open nor been closed. A
   caller whose frame must first be read back from the graphics card can skip that
   work when this is 0. Cheap. */
int PORT_WINDOW_CALL port_window_wanted(void);

/* Handles window events and updates the title while the presenting thread waits
   within a frame. Call this every few milliseconds of the wait.

   On Windows the window normally has its own event thread. Otherwise the
   presenting thread handles desktop events when it presents a frame or
   the game reads the window's gamepad on that thread. A slow graphics card can
   delay the next such call for seconds. The desktop may then report that the
   window is not responding.

   The waiting events are taken as a frame's are, and the title is kept up to date.
   This call sends no new frame. The Windows thread can repaint a saved one.

   1 when this call runs the event check, even if the window's own thread handles messages.
   0, at once and with nothing done, on any other
   thread, when no window is open, or within 50 ms of the last event check,
   even if it skipped the backend's pump. Under Wine the pump costs a few milliseconds. Cheap. */
int PORT_WINDOW_CALL port_window_answer(void);

/* How many times the player asked to log the draws at the center of the picture.
   The device takes one request at a time, between pictures. */
unsigned PORT_WINDOW_CALL port_window_look_presses(void);

enum { PORT_WINDOW_MENU, PORT_WINDOW_TITLE_SCREEN, PORT_WINDOW_TYPING, PORT_WINDOW_PLAY };

/* Switch between play and menu controls only for the keyboard's current
   controller. Return 1 if that controller is in play and the game thread
   should report its action buttons with port_window_set_actions. */
int PORT_WINDOW_CALL port_window_report_input_mode(int controller, int menu_or_pause);

/* Return PORT_WINDOW_TITLE_SCREEN for the title, PORT_WINDOW_TYPING for
   name entry and PORT_WINDOW_MENU for any other or missing front screen.
   Without the game it returns -1. */
int PORT_WINDOW_CALL port_window_menu_screen(void) __asm__("?port_window_menu_screen@@YAHXZ");

/* One gamepad button per play action, or -1 while the action does not
   apply. A seat change also ends a press when both seats have the same
   controls. Only the game thread reads the player and vehicle records. */
enum
{
	PORT_WINDOW_ZOOM, PORT_WINDOW_GRENADE, PORT_WINDOW_LEFT_WEAPON,
	PORT_WINDOW_BOOST, PORT_WINDOW_BRAKE, PORT_WINDOW_HANDBRAKE, PORT_WINDOW_SECONDARY,
	PORT_WINDOW_TRICK, PORT_WINDOW_ACTION_COUNT
};
struct port_window_actions
{
	short seat;
	signed char button[PORT_WINDOW_ACTION_COUNT];
};
void PORT_WINDOW_CALL port_window_set_actions(const struct port_window_actions *actions);

/* port_window_mouse_aims returns 1 if the player at the game's controller
   number PORT aims with the mouse (HALO2_PORT_WINDOW_MOUSE_AIM=1,
   docs/mouse_aim.md). Use the controller number that mouse_look.cpp gets
   from the game. It can differ from the port the window claims.
   Use the player's user_index for choices tied to a local player.
   In window_test_aim.cpp, aim_test_split puts user 1 on controller 0.
   In stick mode port_window_mouse_turn returns 0. It saves zoom for the
   next read only for the mouse controller when the zoom factor differs from 1.
   With direct aim it returns 1 and gives the turn between the last two
   reads in radians, right and down positive. Other controllers return 0.
   Each read's turn is available once and expires at the next read. */
int PORT_WINDOW_CALL port_window_mouse_aims(int port);
int PORT_WINDOW_CALL port_window_mouse_turn(int controller, int zoomed, float *right, float *down);

/* port_window_room returns the state of the window's check for free address
   space (window_room.c, docs/closing.md, "When the addresses run out").
   The check is off in a 64-bit program or with HALO2_PORT_WINDOW_ROOM=0.
   When enabled, port_window_present normally checks once a second whether
   another block fits. If space runs short, the window releases its reserve.
   A shared game can continue while a smaller block fits and no allocation failure
   is reported. Otherwise the window tries to end the game safely.
   It tells the player before it exits.
   A campaign can end without a save if the level takes too long to close. */
enum
{
	PORT_WINDOW_ROOM_ENOUGH = 0,
	PORT_WINDOW_ROOM_SHORT = 1, /* the reserve is released. A shared game can continue */
	PORT_WINDOW_ROOM_ENDED = 2  /* the last word is said and the end asked for */
};
int PORT_WINDOW_CALL port_window_room(void);
/* Reports that a part of the port was refused an allocation it cannot do without.
   Any thread may call it. The next check, at a presented frame, treats it as
   address space running short. It has no effect while the check is off. */
void PORT_WINDOW_CALL port_window_room_refused(void);
/* port_window_room_driver registers the graphics driver's callback for address
   space checks. Pass NULL to remove it. The presenting thread checks the
   registered driver. Registration can request a reserve at once.

   WHAT selects the operation on a block of the given size in MB.
   FITS returns 1 if the block fits now or 0 if it does not.
   HOLD asks the driver to reserve the block. LET_GO asks it to release the
   reserve. The window ignores the return value for these two operations.

   For host-visible memory on a software device, map the block and check
   its address. When no addresses remain, a driver can report success
   and give an address with every bit set. */
enum
{
	PORT_WINDOW_ROOM_FITS = 0,
	PORT_WINDOW_ROOM_HOLD = 1,
	PORT_WINDOW_ROOM_LET_GO = 2
};
typedef int(PORT_WINDOW_CALL *port_window_room_call)(int what, unsigned megabytes);
void PORT_WINDOW_CALL port_window_room_driver(port_window_room_call call);

/* Lets the game leave a session with other machines when the system ends the program
   (docs/closing.md). The first call asks for that, and the next frames do it. Returns 0
   meanwhile, and 1 when there is nothing to wait for. Not for a signal handler. */
int PORT_WINDOW_CALL port_window_others_told(void);

/* ---- what the window is doing, for tests and reports ---- */

enum
{
	PORT_WINDOW_OFF = 0,    /* none is asked for, or no valid frame came yet */
	PORT_WINDOW_OPEN = 1,   /* backend open, even if hidden or minimized */
	PORT_WINDOW_FAILED = 2, /* the backend could not open the window */
	PORT_WINDOW_CLOSED = 3  /* the run is ending. The window releases its gamepad controls.
	                           See hidden_at_close for the result of hiding the window */
};

/* where the events were taken: at a frame (port_window_present), at a read of the
   window's gamepad port (the runtime's call before it), or in an answer within a
   long frame (port_window_answer) */
#define PORT_WINDOW_AT_FRAME 0
#define PORT_WINDOW_AT_READ 1
#define PORT_WINDOW_AT_ANSWER 2
#define PORT_WINDOW_SOURCES 3

/* the parts of the events' time */
#define PORT_WINDOW_EVENT_ASK 0    /* the queue asked for a message, and it gave one */
#define PORT_WINDOW_EVENT_EMPTY 1  /* an empty poll, or the frame's check for waiting messages */
#define PORT_WINDOW_EVENT_HANDLE 2 /* the messages handled */
#define PORT_WINDOW_EVENT_KEEP 3   /* the backend's checks after that, as whether full screen covers its display */
#define PORT_WINDOW_EVENT_STATE 4  /* player input processing, including any state sent to the runtime */
#define PORT_WINDOW_EVENT_TITLE 5  /* the title's frame rate update, even if unchanged or refused */
#define PORT_WINDOW_EVENT_PARTS 6

/* the messages' kinds: input (keys, mouse buttons, motion, the wheel), the window's
   own (its size, place, focus, a repaint, the close) and any other */
#define PORT_WINDOW_MESSAGE_INPUT 0
#define PORT_WINDOW_MESSAGE_WINDOW 1
#define PORT_WINDOW_MESSAGE_OTHER 2
#define PORT_WINDOW_MESSAGE_KINDS 3

/* The window's state, counts and timings. Accumulated times measure elapsed
   time since the window opened, in whole microseconds unless marked otherwise.
   Where unsigned long has 32 bits, a microsecond sum wraps after about 71
   minutes spent in that part. Unsigned subtraction (b - a) still gives the
   correct difference for a shorter interval. */
struct port_window_status
{
	int state; /* PORT_WINDOW_OFF, _OPEN, _FAILED or _CLOSED (above) */

	/* ---- the picture ---- */
	unsigned width, height;                 /* the last successful frame's drawing area in pixels,
	                                           initially the calculated size */
	unsigned scale;                         /* the whole scale used to request the window's height
	                                           in window units. The drawing height in pixels can differ */
	unsigned frame_width, frame_height;     /* the latest frame size used to track window resizing.
	                                           Outside full screen the previous size stays while
	                                           the backend reports no inside size. */
	unsigned picture_x, picture_y;          /* the picture's place in the window's inside (the rest is bars) */
	unsigned picture_width, picture_height; /* and its size */
	int fullscreen;                         /* 1 if the program last switched to full screen */
	unsigned long switches;                 /* full-screen switches made (on and off) */
	unsigned long redraws; /* frames successfully redrawn at once after a window change or reset */
	unsigned long refits;  /* full screen put over its display again, which had changed its size, or which the window
	                          was left off (Windows alone; docs/desktops.md, "Full screen and the display's size") */

	/* ---- the player ---- */
	int port;           /* the gamepad port the keyboard and mouse fill; -1 none */
	int script_port;    /* the port left to a gamepad script (HALO2_PORT_GAMEPAD_SCRIPT); -1 none */
	int focused;        /* the window has the keyboard focus (by its events) */
	int capture_wanted; /* the mouse should be captured (focus, and capture on) */
	int captured;       /* the backend accepted capture, possibly deferred */
	int before_read;    /* 1 when the runtime calls the window before each read of its port */

	/* ---- counts, and what the window costs, so that a measurement of the frame
	   rate can leave it out ---- */
	unsigned long frames;  /* frames shown */
	unsigned long events;  /* events reported through port_window_on_event */
	unsigned long reads;   /* states given at the game's reads of the port */
	unsigned window_id;    /* the library's number for the window (0 with the system's own calls) */
	unsigned long open_microseconds;        /* opening: the library loaded and started, the window, the map */
	unsigned long show_microseconds;        /* every frame's copy into the window and its hand-over to the display */
	unsigned long events_microseconds;      /* every frame's events and the gamepad state after them */
	unsigned long read_microseconds;        /* the calls before the game's reads of the port */
	unsigned long worst_frame_microseconds; /* the longest single frame (its showing and events) */
	char backend[96];      /* which window calls, and the library's video driver */
	unsigned long undrawn; /* frames whose last drawing attempt failed, even if the first succeeded.
	                          These do not count in frames */

	/* ---- the wait for the display's refresh (HALO2_PORT_WINDOW_VSYNC=1) ---- */
	int refresh_wait;                /* 1 while the renderer accepts the wait, even when the window
	                                    temporarily turns it off on Wayland */
	int refresh_hertz;               /* the display's refresh rate the backend told then, 0 when not known */
	unsigned long wait_microseconds; /* the hand-overs' whole time while refresh_wait is 1, including any wait and
	                                    drawing that a renderer leaves to its hand-over (a part of show_microseconds) */

	/* ---- the title ---- */
	int title_rate;                   /* 1 while rate updates are enabled (HALO2_PORT_WINDOW_TITLE_RATE=1) */
	unsigned long title_updates;      /* the times it was given a new rate (once a second at most) */
	unsigned long title_frames;       /* the frames the last rate counted: handed to the window, drawn or not */
	unsigned long title_microseconds; /* and the time they took by the window's clock */
	unsigned long title_same;         /* of the updates, those whose text it already had: the system was not asked */
	char title[64];                   /* up to 63 bytes of the last title (empty before opening) */

	int hidden_at_close; /* 1 if the backend reports success for the hide request (PORT_WINDOW_CLOSED,
	                        docs/closing.md, "Closed in a campaign level") */
	unsigned long answers;             /* the times port_window_answer took the events (within frames) */
	unsigned long answer_microseconds; /* and the time it took for them */

	/* ---- the showing's time by its parts, all of them parts of show_microseconds: Windows
	   includes the fit in the copy. Test readback is timed only in the total ---- */
	unsigned long copy_microseconds;     /* the frame's pixels read into the window's or the library's memory (the
	                                        window's surface drawn, the renderer's texture taken, the system's
	                                        stretch from the frame) */
	unsigned long draw_microseconds;     /* the picture made from there (the library's conversion into a surface of
	                                        another format, the renderer's clear and copy, the bars) */
	unsigned long handover_microseconds; /* the hand-over to the display (the surface's update, the renderer's
	                                        present, the system's device context let go) */

	/* ---- event times by source and part, calls to the backend's pump (takings),
	   and messages by kind. Each call counts even if it takes no messages.
	   See docs/scripts_and_counts.md, "Where the events' time goes". ---- */
	unsigned long event_part_microseconds[PORT_WINDOW_SOURCES][PORT_WINDOW_EVENT_PARTS];
	unsigned long takings[PORT_WINDOW_SOURCES];
	unsigned long messages[PORT_WINDOW_SOURCES][PORT_WINDOW_MESSAGE_KINDS];
	unsigned long left_to_read; /* frames that skip the pump after a gamepad read because the queue appears
	                               empty or the window's own thread handles messages (Windows alone) */

	/* ---- time between calls to the event pump at a frame, a read or an answer.
	   These measurements stay at zero when the window has its own event thread.
	   See docs/desktops.md, "Answered within a long frame". ---- */
	unsigned long unanswered_longest_microseconds; /* the longest */
	unsigned long unanswered_half_seconds;         /* how many were half a second or more */

	/* ---- the scripted keyboard and mouse (HALO2_PORT_WINDOW_KEY_SCRIPT;
	   docs/scripts_and_counts.md, "A scripted keyboard and mouse") ---- */
	int key_script_steps;             /* the steps read from the file; 0 with no script; -1 a file not read */
	unsigned long key_script_made;    /* the steps made so far (a press's release is not a step) */
	unsigned long key_script_refused; /* the lines the script could not read, left out */

	/* The same sums as event_part_microseconds, in nanoseconds. A part that takes
	   less than a microsecond can change these while leaving the microsecond sums
	   unchanged. Where unsigned long has 32 bits, each sum wraps after 4.29 seconds
	   spent in that part. These are integers because the game files that read this
	   structure and the window code align a double differently. */
	unsigned long event_part_nanoseconds[PORT_WINDOW_SOURCES][PORT_WINDOW_EVENT_PARTS];

	/* ---- a thread of the window's own (Windows alone; docs/desktops.md, "Held by its
	   title bar") ---- */
	int own_thread;                                           /* 1 when the window has one: the takings take nothing */
	unsigned long thread_messages[PORT_WINDOW_MESSAGE_KINDS]; /* the messages it took, by kind */
	unsigned long thread_microseconds; /* and the time their handling took, the system's own loops left out */

	/* ---- the system's own loops, with or without that thread: the window held by its
	   title bar or a border, or its menu open ---- */
	int looping;                     /* 1 while one runs */
	unsigned long loops;             /* those begun */
	unsigned long loop_microseconds; /* the time in those that have ended */
	unsigned long loop_frames;       /* the frames shown while one ran */
};

void PORT_WINDOW_CALL port_window_read_status(struct port_window_status *status);

#ifdef __cplusplus
}
#endif

#endif
