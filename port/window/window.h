/* port/window/window.h: the port's window as plain C calls, for the
   graphics device (which hands it each presented frame), the window's
   test and other host code. Off by default: nothing is loaded and no
   window is opened unless HALO2_PORT_WINDOW is 1 (README.md). C calling
   convention on both sides and no platform type, so host code and a game
   object (Microsoft ABI, fast call by default) can both include it. */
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

/* the device's linear 32-bit colour formats (the back buffer's, as
   port/graphics/graphics_target.c works on them): four bytes a pixel,
   blue, green, red and a fourth byte the window does not show */
#define PORT_WINDOW_FORMAT_LINEAR_A 0x12u
#define PORT_WINDOW_FORMAT_LINEAR_B 0x1eu

/* One presented frame, in the form the graphics device already builds for
   its frame file: pixels, width and height in pixels, pitch in bytes from
   one row to the next (rows top first), the device format. The first call
   with HALO2_PORT_WINDOW=1 opens the window (the frame's size times
   HALO2_PORT_WINDOW_SCALE) and plugs the keyboard and mouse in as a
   gamepad; each call shows the frame and handles the window's events
   (keys, mouse, focus, a close, which hides the window, lets the mouse
   and every key go and ends the run the way Ctrl+C does, the player's
   resizing, the full-screen key). The frame keeps its shape
   in a window of any size: the largest picture of that shape that fits,
   centred, with black bars round it. A frame of another size resizes the
   window while it still has the size the frames gave it (not after the
   player resized it, nor in full screen). Call it on the thread that
   presents, once per presented frame. 1 when the frame is in the window;
   0 when there is no window (off, no window library, no display, or
   closed by the player, while the program is still ending) or the
   frame's format is not one of the two above. Never fails the caller. */
int PORT_WINDOW_CALL port_window_present(const void *pixels, unsigned width, unsigned height, unsigned pitch,
	unsigned format);

/* 1 when HALO2_PORT_WINDOW asks for a window and it has not failed to
   open: a caller whose frame must first be read back (the Vulkan
   backend's image) can skip that work when this is 0. Cheap. */
int PORT_WINDOW_CALL port_window_wanted(void);

/* The window answered within a long frame. The window takes its events
   (the keys, the mouse, the focus, the full-screen key, the player's
   resizing and the close) at each presented frame and at the game's reads
   of its gamepad; a frame that takes seconds (the graphics card's work
   waited for, on a slow device) leaves it unanswered that long, and a
   desktop then calls it not responding. A caller on the presenting thread
   that waits within a frame calls this every few milliseconds of the
   wait: the waiting events are taken as a frame's are, and the title's
   frame rate (HALO2_PORT_WINDOW_TITLE_RATE) is given again once a second.
   Nothing is drawn (a window resized meanwhile gets the next frame at its
   new size). Returns at once, doing nothing, on any other thread, when
   the window is not open (off, failed, closed), or within 50 ms of the
   last time the events were taken (a desktop calls a window not
   responding after some seconds; under Wine one taking of the events
   costs a few milliseconds); 1 when they were taken now. Cheap. */
int PORT_WINDOW_CALL port_window_answer(void);

/* Aiming with the mouse itself (HALO2_PORT_WINDOW_MOUSE_AIM=1, docs/mouse_aim.md),
   for mouse_look.cpp: whether the player of a gamepad port does so, and what
   the mouse's motion between the game's last two reads of that port turns
   the view by, in radians, right and down positive. A read's turn is given
   once, and is gone when the next read comes. */
int PORT_WINDOW_CALL port_window_mouse_aims(int port);
void PORT_WINDOW_CALL port_window_mouse_turn(float *right, float *down);

/* The room for addresses (window_room.c, docs/closing.md "When the addresses run
   out"). The window asks once a second, from port_window_present, whether
   one more piece would fit, tells the player when none does and ends the
   game where nothing is lost. */
enum
{
	PORT_WINDOW_ROOM_ENOUGH = 0,
	PORT_WINDOW_ROOM_SHORT = 1,  /* the held piece is given back; the game is on its way to an end */
	PORT_WINDOW_ROOM_ENDED = 2   /* the last word is said and the end asked for */
};
int PORT_WINDOW_CALL port_window_room(void);
/* a part of the port was refused an allocation it cannot do without: any
   thread */
void PORT_WINDOW_CALL port_window_room_refused(void);
/* The graphics driver's own answer, for a host where its memory comes from
   another place than the program's (the software driver of Linux under
   Wine). WHAT: a piece of so many MB fits now (1, 0), is held back, or is
   let go. Called on the presenting thread. The device has to map what it
   asks for and look at the address: the software driver finds a piece's
   addresses only then, and with none left says success all the same, the
   address being all bits set (docs/closing.md, "When the addresses run out"). */
enum
{
	PORT_WINDOW_ROOM_FITS = 0,
	PORT_WINDOW_ROOM_HOLD = 1,
	PORT_WINDOW_ROOM_LET_GO = 2
};
typedef int(PORT_WINDOW_CALL *port_window_room_call)(int what, unsigned megabytes);
void PORT_WINDOW_CALL port_window_room_driver(port_window_room_call call);

/* what the window is doing, for tests and reports */
enum
{
	PORT_WINDOW_OFF = 0,     /* HALO2_PORT_WINDOW is not 1, or no frame came yet */
	PORT_WINDOW_OPEN = 1,    /* on screen, or on the library's off-screen driver */
	PORT_WINDOW_FAILED = 2,  /* asked for, but no library or no display: the run goes on without */
	PORT_WINDOW_CLOSED = 3   /* closed by the player: hidden, its gamepad nothing held; the run is ending */
};

struct port_window_status
{
	int state;                /* one of the four above */
	unsigned width, height;   /* the window's inside, in pixels, as the last frame was drawn into it */
	unsigned scale;           /* the whole factor from the frame to the window's first size */
	unsigned frame_width, frame_height;     /* the last frame's size */
	unsigned picture_x, picture_y;          /* the picture's place in the window's inside (the rest is bars) */
	unsigned picture_width, picture_height; /* and its size */
	int fullscreen;           /* 1 while the window covers the display */
	int player_sized;         /* 1 when the window no longer has the size the frames gave it */
	unsigned long switches;   /* full-screen switches made (on and off) */
	unsigned long redraws;    /* frames shown again at once because the window changed size or was uncovered */
	unsigned long refits;     /* full screen put over its display again: the display's size changed, or the
	                             window was left off it (the system's backend, docs/desktops.md "Full screen and the
	                             display's size") */
	int port;                 /* the gamepad port the keyboard and mouse fill; -1 none */
	int script_port;          /* the port left to a gamepad script (HALO2_PORT_GAMEPAD_SCRIPT); -1 none */
	int focused;              /* the window has the keyboard focus (by its events) */
	int capture_wanted;       /* the mouse should be captured (focus, and capture on) */
	int captured;             /* the library said yes to the capture */
	int before_read;          /* 1 when the runtime calls the window before each read of its port */
	unsigned long frames;     /* frames shown */
	unsigned long events;     /* the library's events handled */
	unsigned long reads;      /* states given at the game's reads of the port */
	unsigned window_id;       /* the library's number for the window (0 with the system's own calls) */
	/* the window's own cost: microseconds spent inside its calls so far
	   (wall clock), by part, so a frame rate measurement can leave them
	   out. This and every sum of microseconds below is kept modulo 2 to the
	   32nd: it goes round after 71 minutes of its part, which a difference
	   over less time than that does not mind (b - a in unsigned
	   arithmetic). The frames' two parts are inside port_window_present; the reads'
	   part is inside the game's own read of the port. */
	unsigned long open_microseconds;        /* opening: the library loaded and started, the window, the map */
	unsigned long show_microseconds;        /* every frame's copy into the window and its hand-over to the display */
	unsigned long events_microseconds;      /* every frame's events and the gamepad state after them */
	unsigned long read_microseconds;        /* the calls before the game's reads of the port */
	unsigned long worst_frame_microseconds; /* the longest single frame (its showing and events) */
	char backend[96];         /* which window calls, and the library's video driver */
	unsigned long undrawn;    /* frames handed to the open window but not drawn: it was hidden or minimised
	                             (or the drawing failed); not counted in frames */
	int refresh_wait;         /* 1 while each drawn frame's hand-over waits for the display's refresh
	                             (HALO2_PORT_WINDOW_VSYNC=1, and the way of drawing has the wait) */
	int refresh_hertz;        /* the display's refresh rate the backend told then, 0 when not known */
	unsigned long wait_microseconds; /* the hand-overs' whole time while that wait was on: the wait,
	                                    and the drawing a renderer leaves to its hand-over (a part of
	                                    show_microseconds) */
	int title_rate;           /* 1 when the title shows the game's frame rate (HALO2_PORT_WINDOW_TITLE_RATE=1) */
	unsigned long title_updates;    /* the times the title was given a new rate (once a second at most) */
	unsigned long title_frames;     /* the frames the last rate counted: handed to the window, drawn or not */
	unsigned long title_microseconds; /* and the time they took by the window's clock */
	unsigned long title_same;       /* of the updates, those whose text the title already read: the system was not
	                                   asked */
	char title[64];           /* the title as the window last set it (empty before the window opens) */
	int hidden_at_close;      /* 1 once the player's close has hidden the window (state PORT_WINDOW_CLOSED;
	                             docs/closing.md "Closed in a campaign level") */
	unsigned long answers;    /* the times port_window_answer took the events (within frames) */
	unsigned long answer_microseconds; /* and the time it took for them (wall clock) */
	/* the showing's time by its parts (parts of show_microseconds,
	   the picture's fit and the backend's own questions the rest): */
	unsigned long copy_microseconds;     /* the frame's pixels read into the window's or the library's memory
	                                        (the window's surface drawn, the renderer's texture taken, the
	                                        system's stretch from the frame) */
	unsigned long draw_microseconds;     /* the picture made from there (the library's conversion into a
	                                        surface of another format, the renderer's clear and copy, the bars) */
	unsigned long handover_microseconds; /* the hand-over to the display (the surface's update, the renderer's
	                                        present, the system's device context let go) */
	/* the events' time by where they were taken and by part
	   (docs/scripts_and_counts.md "Where the events' time goes"), microseconds, indexed
	   [PORT_WINDOW_AT_...][PORT_WINDOW_EVENT_...]; the takings, and the
	   messages taken from the queue by kind [PORT_WINDOW_AT_...]
	   [PORT_WINDOW_MESSAGE_...] */
	unsigned long event_part_microseconds[3][6];
	unsigned long takings[3];
	unsigned long messages[3][3];
	unsigned long left_to_read; /* frames whose events were left to the game's next read: it reads the window's
	                               port every frame and the system's queue held nothing (the system's own calls
	                               only) */
	/* how long the window went unanswered (docs/desktops.md "Answered
	   within a long frame"): the stretches between two takings of the
	   backend's events (a frame's, a read's, an answer's; a frame left to
	   the read is not a taking), from the window's first taking on */
	unsigned long unanswered_longest_microseconds; /* the longest stretch */
	unsigned long unanswered_half_seconds;         /* the stretches of half a second or more */
	/* the scripted keyboard and mouse (HALO2_PORT_WINDOW_KEY_SCRIPT, docs/scripts_and_counts.md
	   "A scripted keyboard and mouse") */
	int key_script_steps;                /* the steps read from the file; 0 with no script; -1 a file not read */
	unsigned long key_script_made;       /* the steps made so far (a press's release is not a step) */
	unsigned long key_script_refused;    /* the lines the script could not read, left out */
	/* the events' time by where and by part as above, in whole
	   nanoseconds of the same running sums, kept modulo 2 to the 32nd (they
	   go round after 4.29 s of a part, which a difference over less time
	   than that does not mind: b - a in unsigned arithmetic). The whole
	   microseconds above are cut from the sums, so one taking's part of
	   less than a microsecond can leave them unchanged; these still move.
	   (Whole numbers, not a double: the game's objects, which read this
	   too, align a double otherwise than the window's own code does) */
	unsigned long event_part_nanoseconds[3][6];
	/* a thread of the window's own (docs/desktops.md
	   "Held by its title bar"; Windows's own window calls only) */
	int own_thread;                      /* 1 when the window has one: the takings above then take nothing */
	unsigned long thread_messages[3];    /* the messages it took, by kind [PORT_WINDOW_MESSAGE_...] */
	unsigned long thread_microseconds;   /* and the time their handling took, the system's own loops left out */
	/* the system's own loops: the window held by its title bar or a border,
	   or its menu open (with or without that thread) */
	int looping;                         /* 1 while one runs */
	unsigned long loops;                 /* those begun */
	unsigned long loop_microseconds;     /* the time in those that have ended */
	unsigned long loop_frames;           /* the frames shown while one ran */
};

/* where the events were taken: at a frame (port_window_present), at a
   read of the window's port (the runtime's call before it), in an answer
   within a long frame (port_window_answer) */
#define PORT_WINDOW_AT_FRAME 0
#define PORT_WINDOW_AT_READ 1
#define PORT_WINDOW_AT_ANSWER 2
#define PORT_WINDOW_SOURCES 3
/* the events' parts: the queue asked for a message and gave one; the
   last ask, which found the queue empty (where a system does its own work
   of an empty queue); the messages handled (the window's handling of each:
   the system's dispatch and the window's procedure, or the library's event
   turned into the window's calls); the backend's checks after the queue
   (full screen kept over its display, the cut size asked again); the
   gamepad state made and handed to the runtime (the mouse's speed, the
   keys and buttons through the map); the title's rate set */
#define PORT_WINDOW_EVENT_ASK 0
#define PORT_WINDOW_EVENT_EMPTY 1
#define PORT_WINDOW_EVENT_HANDLE 2
#define PORT_WINDOW_EVENT_KEEP 3
#define PORT_WINDOW_EVENT_STATE 4
#define PORT_WINDOW_EVENT_TITLE 5
#define PORT_WINDOW_EVENT_PARTS 6
/* the messages' kinds: input (keys, mouse buttons, motion, the wheel),
   the window's own (its size, place, focus, a repaint, the close) and
   any other */
#define PORT_WINDOW_MESSAGE_INPUT 0
#define PORT_WINDOW_MESSAGE_WINDOW 1
#define PORT_WINDOW_MESSAGE_OTHER 2
#define PORT_WINDOW_MESSAGE_KINDS 3
void PORT_WINDOW_CALL port_window_read_status(struct port_window_status *status);

#ifdef __cplusplus
}
#endif

#endif
