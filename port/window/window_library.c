/* port/window/window_library.c opens the window on Linux and macOS through SDL 2,
   handles its events and mouse, and hides it at close. SDL 2 is "the library"
   here (window_library.h).

   Start with port_window_library_backend at the end of this file. Its open
   and pump entries lead to port_library_open and port_library_pump.

   Much of the part about the mouse is for Wayland desktops. They can lose the
   captured pointer, or tell its new place in a way that looks like a motion.
   port_library_motion_came normally recaptures the mouse on the first motion after a change.
   On Wayland with SDL 2 built on SDL 3, port_library_take_loose checks for a change
   in pointer position without a motion event when SDL can report the position.
   port_library_pointer_displaced starts a wait in which no motion counts.

   Only the library's video part is started here: the runtime reads gamepads
   (on Linux, port/runtime/gamepad_evdev.c). The library's handlers for the interrupt and
   termination signals stay off, so that Ctrl+C keeps its meaning. HALO2_PORT_WINDOW_DRIVER suggests
   a video driver. SDL_VIDEODRIVER takes precedence. The tests take the dummy and offscreen drivers.

   On Windows the window_library C files are empty: window_system.c has the window
   there. */

#ifndef _WIN32

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window_library.h"

#define PORT_LIBRARY_VIDEO 0x20u /* SDL_INIT_VIDEO: the video part, for the library's start */

/* the events' kinds, with SDL's own names */
#define PORT_LIBRARY_QUIT 0x100u         /* SDL_QUIT */
#define PORT_LIBRARY_WINDOW_EVENT 0x200u /* SDL_WINDOWEVENT */
#define PORT_LIBRARY_KEY_DOWN 0x300u     /* SDL_KEYDOWN */
#define PORT_LIBRARY_KEY_UP 0x301u       /* SDL_KEYUP */
#define PORT_LIBRARY_MOUSE_MOTION 0x400u /* SDL_MOUSEMOTION */
#define PORT_LIBRARY_BUTTON_DOWN 0x401u  /* SDL_MOUSEBUTTONDOWN */
#define PORT_LIBRARY_BUTTON_UP 0x402u    /* SDL_MOUSEBUTTONUP */
#define PORT_LIBRARY_WHEEL 0x403u        /* SDL_MOUSEWHEEL */
/* the renderer's own: what it drew into is lost, or its whole device is */
#define PORT_LIBRARY_TARGETS_RESET 0x2000u /* SDL_RENDER_TARGETS_RESET */
#define PORT_LIBRARY_DEVICE_RESET 0x2001u  /* SDL_RENDER_DEVICE_RESET */
/* what a window's event tells */
#define PORT_LIBRARY_EXPOSED 3       /* SDL_WINDOWEVENT_EXPOSED */
#define PORT_LIBRARY_RESIZED 5       /* SDL_WINDOWEVENT_RESIZED */
#define PORT_LIBRARY_SIZE_CHANGED 6  /* SDL_WINDOWEVENT_SIZE_CHANGED */
#define PORT_LIBRARY_PUT_AWAY 7      /* SDL_WINDOWEVENT_MINIMIZED */
#define PORT_LIBRARY_RESTORED 9      /* SDL_WINDOWEVENT_RESTORED: shown again */
#define PORT_LIBRARY_FOCUS_GAINED 12 /* SDL_WINDOWEVENT_FOCUS_GAINED */
#define PORT_LIBRARY_FOCUS_LOST 13   /* SDL_WINDOWEVENT_FOCUS_LOST */
#define PORT_LIBRARY_CLOSE 14        /* SDL_WINDOWEVENT_CLOSE */
/* a wheel event's direction where the system turns the wheel round */
#define PORT_LIBRARY_WHEEL_FLIPPED 1u /* SDL_MOUSEWHEEL_FLIPPED */

void *port_library_window;

/* ---- the opening ---- */

/* whether the library is one made on version 3 (window_library.h): its version's third number is 50 or more */
static int port_library_is_layer_over_sdl3(void)
{
	struct port_library_version version = {0, 0, 0};
	port_library.version(&version);
	return version.patch >= 50;
}

/* whether the desktop that the program was started on is a Wayland one */
static int port_library_wayland_desktop(void)
{
	const char *display = getenv("WAYLAND_DISPLAY");
	return display && *display;
}

/* Checks whether to try Wayland first when the player has chosen no driver and the library is new enough.
   On a Wayland desktop the library's own choice is the X server. There GNOME can move the held pointer out of a
   window that moves, and the game gets no motion and no click. Wayland itself avoids this. */
static int port_library_wants_wayland(void)
{
	struct port_library_version version = {0, 0, 0};
	const char *asked = getenv("SDL_VIDEODRIVER");
	if (!port_library_wayland_desktop() || (asked && *asked))
		return 0;
	port_library.version(&version);
	return version.major > 2 || (version.major == 2 && version.minor >= 30);
}

/* Starts the library's video: 1, or 0. Makes two of the library's settings before each start,
   since a stop forgets every setting. The first keeps the library's handlers of the interrupt
   and termination signals off. With them the interrupt that ends the run (port_window_end)
   would only be one more event. The second gives the game's name to a desktop that shows
   which programs keep the display awake. */
static int port_library_try_start(void)
{
	port_library.set("SDL_NO_SIGNAL_HANDLERS", "1");
	port_library.set("SDL_APP_NAME", PORT_WINDOW_TITLE);
	return port_library.start(PORT_LIBRARY_VIDEO) == 0;
}

/* Starts the library's video. Returns 1 on success or 0 on failure. SDL_VIDEODRIVER can override the request. */
static int port_library_start_asked(void)
{
	const char *driver = port_window_setting("HALO2_PORT_WINDOW_DRIVER");
	if (driver)
		port_library.set("SDL_VIDEODRIVER", driver);
	else if (port_library_wants_wayland())
	{
		/* tried first; where it does not start, the library's own choice */
		port_library.set("SDL_VIDEODRIVER", "wayland");
		if (port_library_try_start())
			return 1;
		port_library.stop();
		port_library.set("SDL_VIDEODRIVER", "");
	}
	return port_library_try_start();
}

/* The library's video started, with a driver that can draw: 1, or 0 with WHY. On a Wayland desktop the library needs
   OpenGL. Many PCs lack its 32-bit form, as the library's package does not ask for it. Version 2.30 then ends the
   program as the window opens, and one made on version 3 can leave the window empty. An X window is drawn without
   OpenGL */
static int port_library_start_video(char *why, size_t room)
{
	char lacks[200], text[320];
	int started;
	if (!port_library_start_asked())
	{
		snprintf(why, room, "no display: the window library could not start its video (%s)", port_library.error());
		return 0;
	}
	if (!port_library_on_wayland() || !port_library.load_opengl || !port_library.leave_opengl)
		return 1;
	if (port_library.load_opengl(NULL) == 0)
	{
		port_library.leave_opengl();
		return 1;
	}
	snprintf(lacks, sizeof(lacks), "OpenGL is not here in its 32-bit form (%s)", port_library.error());
	port_library.stop();
	port_library.set("SDL_VIDEODRIVER", "x11");
	started = port_library_try_start();
	if (!started || port_library_on_wayland())
	{
		/* (a player's own SDL_VIDEODRIVER goes before the setting) */
		snprintf(why, room, "no display: %s, which a Wayland window needs, and no window of an X server opens (%s)", lacks,
			started ? "SDL_VIDEODRIVER asks for Wayland" : port_library.error());
		return 0;
	}
	snprintf(text, sizeof(text), "%s, and a Wayland window needs it; the window is the X server's instead", lacks);
	port_window_note(text);
	return 1;
}

/* the window, and the way to draw in it: 1, or 0. On a scaled display its own pixels are many times the window's
   units (four times at 200 %). A graphics card draws them in no time, but on the processor each frame would take so
   much longer that the game slows down: there the window is made again and the desktop enlarges the picture */
static int port_library_make(void)
{
	if (!port_library_make_window(1))
		return 0;
	port_library_choose_drawing();
	if (!port_library.destroy_window || !port_library_is_scaled() || port_library_card_draws())
		return 1;
	port_library_stop_drawing();
	port_library.destroy_window(port_library_window);
	if (!port_library_make_window(0))
		return 0;
	port_library_choose_drawing();
	return 1;
}

static int port_library_open(char *why, size_t room)
{
	if (!port_library_take_calls(why, room))
		return 0;
	port_library_keep_displays();
	if (!port_library_start_video(why, room))
	{
		port_library.stop();
		port_library_leave_calls();
		return 0;
	}
	port_library_watch_displays();
	/* keys only: the library's input of text, on by itself on a desktop, may open the system's input method window */
	if (port_library.stop_text)
		port_library.stop_text();
	if (!port_library_make())
	{
		snprintf(why, room, "the window library could not open a window (%s)", port_library.error());
		port_library.stop();
		port_library_leave_calls();
		return 0;
	}
	return 1;
}

int port_library_on_wayland(void)
{
	const char *driver = port_library.driver();
	return driver && strcmp(driver, "wayland") == 0;
}

int port_library_on_xwayland(void)
{
	const char *driver = port_library.driver();
	return driver && strcmp(driver, "x11") == 0 && port_library_wayland_desktop();
}

static void port_library_describe(char *text, size_t room)
{
	struct port_library_version version = {0, 0, 0};
	const char *driver = port_library.driver(), *renderer = port_window_library_renderer();
	port_library.version(&version);
	snprintf(text, room, "window library %s %u.%u.%u, video driver %s%s%s", port_library_file_name(), version.major,
		version.minor, version.patch, driver ? driver : "(none)", renderer ? ", renderer " : "", renderer ? renderer : "");
}

const char *port_window_library_unseen(void)
{
	const char *driver = port_library_window ? port_library.driver() : NULL;
	if (!driver || (strcmp(driver, "offscreen") != 0 && strcmp(driver, "dummy") != 0 && strcmp(driver, "evdev") != 0))
		return NULL;
	return port_window_setting("HALO2_PORT_WINDOW_DRIVER") || port_window_setting("SDL_VIDEODRIVER") ||
		port_window_setting("SDL_VIDEO_DRIVER") ? NULL : driver;
}

/* ---- the mouse and the focus ---- */

static struct
{
	int captured;
	double moved_at; /* last motion time, or 0 to treat the next motion as the first while captured */
	/* for port_library_take_loose: the pointer's place at the capture or the last look, whether a motion was told since
	   then, whether the last try to take the mouse again failed, and when that was */
	int x, y, motion_seen, failed;
	double taken_at;
} port_library_mouse;

/* Returns 1 if the window uses Wayland, the library is built on SDL 3
   and it can report the pointer's position. This combination needs a
   different way to detect a loose pointer. */
static int port_library_wayland_on_3(void)
{
	return port_library.mouse_place && port_library_on_wayland() && port_library_is_layer_over_sdl3();
}

static int port_library_capture(int on)
{
	const int done = port_library.relative_mouse(on ? 1 : 0) == 0;
	port_library_mouse.captured = on && done;
	port_library_mouse.moved_at = 0;
	port_library_mouse.failed = 0;
	if (port_library.mouse_place)
		port_library.mouse_place(&port_library_mouse.x, &port_library_mouse.y);
	return done;
}

/* port_library_motion_came normally recaptures the mouse on the first motion after
   capture, a resize or a display change. After a pause in motion, it also
   recaptures the mouse if it detects an input device change.
   On Wayland with SDL 2 built on SDL 3 and pointer positions available,
   port_library_take_loose decides when to recapture it instead.

   A Wayland desktop locks the pointer only for a mouse that is there at the capture. Nothing
   says when it could not, or that a mouse went and came back. The view then stops turning,
   at the window's edge or at once, and a click goes to another window.

   The mouse is not taken again at other motions: the desktop takes some hundredths of a
   second for it, and what the hand does meanwhile is lost. It is never taken while the hand
   rests: GNOME 46 can crash, with the player's whole session, when the mouse is unplugged
   just as it is let go and taken. */

/* Releases the mouse and tries to capture it again. Returns 1 if capture succeeds. */
static int port_library_take_again(void)
{
	port_library.relative_mouse(0);
	return port_library.relative_mouse(1) == 0;
}

int port_library_let_go_at(int x, int y)
{
	if (!port_library_mouse.captured || !port_library.put_pointer || !port_library.forget_events)
		return 0;
	/* in this order: the X server moves only a hidden pointer, and letting go shows it */
	port_library.put_pointer(port_library_window, x, y);
	return port_library.relative_mouse(0) == 0;
}

void port_library_hold_again(void)
{
	port_library.relative_mouse(1);
	/* the pointer's own way to that place may wait as a motion, which would turn the view */
	port_library.forget_events(PORT_LIBRARY_MOUSE_MOTION);
}

/* Tries to capture a loose mouse again when the pointer changes position
   and either the library reports no motion or the last attempt fails.
   A library built on SDL 3 holds the pointer of a mouse present at capture.
   A mouse plugged in later stays loose. Its position changes without a
   motion event. Recapturing at fixed intervals would release a pointer
   that the desktop already holds. If the mouse is unplugged just then,
   GNOME 46 can crash and end the player's whole session. */
#define PORT_LIBRARY_LOOSE 0.25 /* seconds between two tries */
static void port_library_take_loose(double now)
{
	int x = 0, y = 0, loose;
	port_library.mouse_place(&x, &y);
	loose = (!port_library_mouse.motion_seen || port_library_mouse.failed) &&
		(x != port_library_mouse.x || y != port_library_mouse.y);
	port_library_mouse.x = x;
	port_library_mouse.y = y;
	port_library_mouse.motion_seen = 0;
	if (!loose || !port_library_mouse.captured || now - port_library_mouse.taken_at < PORT_LIBRARY_LOOSE)
		return;
	port_library_mouse.taken_at = now;
	port_library_mouse.failed = !port_library_take_again();
	port_library.mouse_place(&port_library_mouse.x, &port_library_mouse.y);
}

/* Records mouse motion and returns 1 if the event handler may use it.
   The handler still discards motion while it waits for the pointer's new
   position after a window or display change.
   On Wayland this function normally returns 0 for the first motion after
   capture, a window change or a mouse connection. The library can report
   the pointer's new position as a motion of hundreds of pixels. This can
   happen when a switch between two PCs reconnects a keyboard and mouse
   together. The view would jump.
   If another attempt to capture the mouse fails, this function returns 1
   and tries again on the next motion. */
#define PORT_LIBRARY_PAUSE 0.1 /* seconds without a motion, before a mouse can have been plugged in */
static int port_library_motion_came(double now)
{
	const int changed = now - port_library_mouse.moved_at >= PORT_LIBRARY_PAUSE && port_window_devices_changed("/dev/input");
	const int first = port_library_mouse.captured && (!port_library_mouse.moved_at || changed);
	port_library_mouse.motion_seen = 1;
	if (first && !port_library_wayland_on_3() && !port_library_take_again())
	{
		port_library_mouse.moved_at = 0; /* the next motion asks again */
		return 1;
	}
	port_library_mouse.moved_at = now;
	return !first || !port_library_on_wayland();
}

/* A Wayland desktop that gives the window another size, or moves it as a display comes or
   goes, tells the place the captured pointer has in it by then, once, with the mouse's next
   motion. The library makes a motion of that place, some hundred pixels long at a switch to
   full screen, and the view would leap aside. So after such a change no motion counts until
   a batch contains motion and ends at least PORT_LIBRARY_PLACED seconds after the change,
   with two frames handed to the window since the change. What is taken from the queue in
   one go with it is left out too, since the hand's own motions may come before the place. */
#define PORT_LIBRARY_PLACED 0.3
#define PORT_LIBRARY_PLACED_FRAMES 2
static struct
{
	int place_pending;   /* waiting for the captured pointer's new position */
	double at;           /* when the window or display changed */
	unsigned long frame; /* frames handed to the window by then */
	int came;            /* a motion was in the queue this time */
} port_library_displaced;

/* Begins that wait: the window has another size, or a display came or went. */
static void port_library_pointer_displaced(double now)
{
	port_library_displaced.place_pending = port_library_mouse.captured && port_library_on_wayland();
	port_library_displaced.at = now;
	port_library_mouse.moved_at = 0;
	port_library_displaced.frame = port_window_frames_handed();
}

/* Ends the wait for the pointer's new position after such a change. Motion can
   count again in the next batch of events if this batch contains motion
   and both the time and frame limits have passed. */
static void port_library_pointer_turn(double now)
{
	if (port_library_displaced.came && now - port_library_displaced.at >= PORT_LIBRARY_PLACED &&
		port_window_frames_handed() - port_library_displaced.frame >= PORT_LIBRARY_PLACED_FRAMES)
		port_library_displaced.place_pending = 0;
	port_library_displaced.came = 0;
}

/* A press within PORT_LIBRARY_RETURN_CLICK milliseconds of the focus coming back is
   the click that brought the player back to the window. The library's X window leaves
   it out, its Wayland one gives it on, and the game would fire a shot. A loss of the
   focus counts only where the window had it as the last look at the events ended: as
   it opens the library may make the window a second time, with the focus, none and
   the focus again in one go. */
#define PORT_LIBRARY_RETURN_CLICK 50
static struct
{
	int now, had, lost;   /* the window has it; had it at the last look; lost it and has not got it back */
	uint32_t returned_at; /* on the library's own clock; 0: it never came back */
} port_library_focus;

static void port_library_focus_came(int gained, uint32_t time)
{
	if (gained && port_library_focus.lost)
		port_library_focus.returned_at = time;
	port_library_focus.lost = !gained && port_library_focus.had;
	port_library_focus.now = gained;
	port_window_on_focus(gained);
}

static int port_library_brought_back(uint32_t time)
{
	return port_library_focus.returned_at && time - port_library_focus.returned_at < PORT_LIBRARY_RETURN_CLICK;
}

static int port_library_has_focus(void)
{
	return (port_library.window_flags(port_library_window) & PORT_LIBRARY_INPUT_FOCUS) != 0;
}

/* ---- the events ---- */

/* Lets the screen saver run while nobody plays, and keeps it off again afterwards. Otherwise the
   library keeps the display awake while its video is running, so a player who leaves the game
   minimized could keep the PC from sleeping or locking itself. */
static void port_library_let_rest(int on)
{
	static int resting;
	if (!port_library.saver_allowed || !port_library.saver_on || !port_library.saver_off)
		return;
	if (on && !port_library.saver_allowed())
	{
		port_library.saver_on();
		resting = 1;
	}
	else if (!on && resting)
	{
		port_library.saver_off();
		resting = 0;
	}
}

static void port_library_window_event(int what, uint32_t time, double now)
{
	switch (what)
	{
	case PORT_LIBRARY_SIZE_CHANGED:
	case PORT_LIBRARY_RESIZED:
		port_library_pointer_displaced(now);
		port_window_on_resize();
		break;
	case PORT_LIBRARY_EXPOSED:
		port_window_on_resize();
		break;
	case PORT_LIBRARY_FOCUS_GAINED:
	case PORT_LIBRARY_FOCUS_LOST:
		port_library_focus_came(what == PORT_LIBRARY_FOCUS_GAINED, time);
		/* a Wayland desktop does not tell that the window was minimized, only that the focus went.
		   Losing focus releases held keys. Once the window has had focus, losing it also
		   silences the PC's gamepads */
		if (port_library_on_wayland())
		{
			port_library_let_rest(what == PORT_LIBRARY_FOCUS_LOST);
			port_library_switch_refresh_wait(what == PORT_LIBRARY_FOCUS_GAINED);
		}
		break;
	case PORT_LIBRARY_PUT_AWAY:
	case PORT_LIBRARY_RESTORED:
		if (what == PORT_LIBRARY_RESTORED)
			port_window_on_resize();
		port_library_let_rest(what == PORT_LIBRARY_PUT_AWAY || (port_library_on_wayland() && !port_library_has_focus()));
		break;
	case PORT_LIBRARY_CLOSE:
		port_window_on_close();
		break;
	}
}

/* Classifies an event for the counts as input, a window event or other. */
static int port_library_event_kind(uint32_t kind)
{
	switch (kind)
	{
	case PORT_LIBRARY_KEY_DOWN:
	case PORT_LIBRARY_KEY_UP:
	case PORT_LIBRARY_MOUSE_MOTION:
	case PORT_LIBRARY_BUTTON_DOWN:
	case PORT_LIBRARY_BUTTON_UP:
	case PORT_LIBRARY_WHEEL:
		return PORT_WINDOW_MESSAGE_INPUT;
	case PORT_LIBRARY_QUIT:
	case PORT_LIBRARY_WINDOW_EVENT:
	case PORT_LIBRARY_DEVICE_RESET:
	case PORT_LIBRARY_TARGETS_RESET:
		return PORT_WINDOW_MESSAGE_WINDOW;
	}
	return PORT_WINDOW_MESSAGE_OTHER;
}

/* Handles a library event for the window, the player's keyboard and mouse, or the renderer. */
static void port_library_event_came(const union port_library_event *event, double now)
{
	switch (event->kind)
	{
	case PORT_LIBRARY_QUIT:
		port_window_on_close();
		break;
	case PORT_LIBRARY_WINDOW_EVENT:
		port_library_window_event(event->window.what, event->window.time, now);
		break;
	case PORT_LIBRARY_DISPLAY_EVENT:
		if (event->display.what == PORT_LIBRARY_DISPLAY_GONE && port_library_is_full())
			port_library_disconnected(event->display.index);
		port_library_pointer_displaced(now);
		break;
	case PORT_LIBRARY_KEY_DOWN:
	case PORT_LIBRARY_KEY_UP:
		if (!event->key.repeat && event->key.position >= 0)
			port_window_on_key((unsigned)event->key.position, event->kind == PORT_LIBRARY_KEY_DOWN);
		break;
	case PORT_LIBRARY_MOUSE_MOTION:
		port_library_displaced.came = 1;
		if (port_library_motion_came(now) && !port_library_displaced.place_pending)
			port_window_on_motion(event->motion.dx, event->motion.dy);
		break;
	case PORT_LIBRARY_BUTTON_DOWN:
		if (!port_library_brought_back(event->button.time))
			port_window_on_button(event->button.button, 1);
		break;
	case PORT_LIBRARY_BUTTON_UP:
		port_window_on_button(event->button.button, 0);
		break;
	case PORT_LIBRARY_WHEEL:
		if (event->wheel.y)
			port_window_on_wheel(event->wheel.direction == PORT_LIBRARY_WHEEL_FLIPPED ? -event->wheel.y : event->wheel.y);
		break;
	case PORT_LIBRARY_DEVICE_RESET:
		port_library_device_lost();
		port_window_on_resize();
		break;
	case PORT_LIBRARY_TARGETS_RESET:
		port_window_on_resize();
		break;
	}
}

/* Processes events until the queue is empty or the batch reaches PORT_LIBRARY_EVENTS.
   Each poll and each event handler is timed (docs/scripts_and_counts.md, "Where the
   events' time goes"). */
#define PORT_LIBRARY_EVENTS 4096 /* the most in one go, so that a flood cannot hold the game */
static void port_library_pump(void)
{
	union port_library_event event;
	double ended;
	int taken;
	port_library_place_turn();
	for (taken = 0; taken < PORT_LIBRARY_EVENTS; taken++)
	{
		const double asked = port_window_clock();
		const int any = port_library.next_event(&event);
		const double got = port_window_clock();
		port_window_on_event_part(any ? PORT_WINDOW_EVENT_ASK : PORT_WINDOW_EVENT_EMPTY, got - asked);
		if (!any)
			break;
		port_window_on_event();
		port_window_on_message(port_library_event_kind(event.kind));
		port_library_event_came(&event, got);
		port_window_on_event_part(PORT_WINDOW_EVENT_HANDLE, port_window_clock() - got);
	}
	port_library_focus.had = port_library_focus.now;
	ended = port_window_clock();
	port_library_pointer_turn(ended);
	if (port_library_wayland_on_3())
		port_library_take_loose(ended);
}

/* ---- the rest of the window ---- */

static unsigned port_library_window_id(void)
{
	return port_library_window ? (unsigned)port_library.window_number(port_library_window) : 0;
}

static int port_library_title(const char *text)
{
	if (!port_library_window)
		return 0;
	if (!port_library.set_title)
	{
		port_window_note("the window library has no call to set the window's title; it stays as it is");
		return 0;
	}
	port_library.set_title(port_library_window, text);
	return 1;
}

/* Tries to hide the window immediately when the player closes it.
   Returns 1 if the library reports that the window is hidden.
   The window and its renderer stay alive until the program ends. */
static int port_library_hide(void)
{
	if (!port_library_window || !port_library.hide_window)
		return 0;
	port_library.hide_window(port_library_window);
	return (port_library.window_flags(port_library_window) & PORT_LIBRARY_HIDDEN) != 0;
}

const struct port_window_backend port_window_library_backend = {
	"window library", port_library_open, port_library_resize, port_library_size, port_library_show, port_library_pump,
	port_library_capture, port_library_has_focus, port_library_fullscreen, port_library_describe,
	port_library_window_id, port_library_title, port_library_hide,
	NULL /* it cannot tell cheaply whether an event waits: asking its queue takes the event */, port_library_is_full};

#endif
