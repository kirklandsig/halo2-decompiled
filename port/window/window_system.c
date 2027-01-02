/* port/window/window_system.c: opens the window on Windows and handles its
   messages through the system's own calls. Start at port_system_open.
   port_system_run takes messages on a dedicated thread. Without that thread,
   port_system_pump takes them through port_system_take_messages.
   Both paths dispatch messages to port_system_procedure.
   window_system.h lists the other files. The Linux window uses SDL instead.

   The thread. While a player holds the window by its title bar or a border, or
   has its system menu open, the system runs a message loop of its own.
   The thread stays in that loop until the move, sizing or menu ends.
   By default a separate thread opens the window and takes its messages,
   and the game's thread goes on. That one draws each frame straight
   into the window, and what else it asks (a size, full screen, the title) goes to
   the window's thread as a message, which the system's loops hand on as well.
   With HALO2_PORT_WINDOW_THREAD=0 the game's thread opens the window and takes
   its messages at frames, at gamepad reads and during long frames.
   See docs/desktops.md, "Held by its title bar".

   Alt or F10 alone do not open the window's menu, whose loop would hold its
   messages too; Alt+F4 still closes. */

#ifdef _WIN32

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "window_system.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */

/* a system command's number: the menu opened from the keyboard, the screen saver started, the display turned off */
#define PORT_SYSTEM_COMMAND_MASK 0xfff0u /* Windows reserves the low four bits. */
#define PORT_SYSTEM_KEY_MENU 0xf100u
#define PORT_SYSTEM_SCREEN_SAVER 0xf140u
#define PORT_SYSTEM_DISPLAY_OFF 0xf170u
/* the state asked for with execution_state: from now on the display stays on, or nothing is asked */
#define PORT_SYSTEM_KEEP_DISPLAY_ON 0x80000002u
#define PORT_SYSTEM_DISPLAY_MAY_REST 0x80000000u
#define PORT_SYSTEM_TAKE_MOST 4096     /* so many messages at one look, so that a flood of them holds no frame */
#define PORT_SYSTEM_INSIDE 1           /* where a press was: in the window's inside, and not on its frame */
#define PORT_SYSTEM_ACTIVATE_AND_EAT 2 /* the answer to a press on a window that is not active */
#define PORT_SYSTEM_ROOT_OWNER 3u      /* for owner: the last window in the chain of owners */
#define PORT_SYSTEM_ARROW ((const char *)(uintptr_t)32512)
/* the list of the program's own icon images (port/runtime/windows/start_image.h) */
#define PORT_SYSTEM_OWN_ICON ((const char *)(uintptr_t)1)
/* A program asks Windows for the raw input of a kind of device by two numbers, its category (usage page) and its type in
   that (usage). These are the mouse's. */
#define PORT_SYSTEM_GENERIC_DESKTOP_PAGE 1
#define PORT_SYSTEM_MOUSE_USAGE 2
#define PORT_SYSTEM_EACH_DISPLAY ((void *)(intptr_t)-4) /* aware of each display's density, the frame drawn for it */
/* times, in milliseconds */
#define PORT_SYSTEM_ASK_MS 1000u         /* poll after this long even if the queue looks empty */
#define PORT_SYSTEM_END_MS 4000u         /* the end of the session waits this long for the program's own */
#define PORT_SYSTEM_TELL_MS 2000u        /* and before that this long at most for the other machines to be told */
#define PORT_SYSTEM_TURN_MS 50u          /* requested timer interval outside the system's own loops */
#define PORT_SYSTEM_CALL_MS 2000u        /* another thread waits this long at most for that one's answer */
#define PORT_SYSTEM_FRONT_MS 30000u      /* look for the text window for up to this long after opening */
#define PORT_SYSTEM_FRONT_AGAIN_MS 250u  /* minimum time between checks */
#define PORT_SYSTEM_FRONT_TURNS 3        /* at most this many successful returns to the front */

/* the program's own messages to the window's thread (0x8000 through 0xbfff are for applications) */
enum
{
	PORT_SYSTEM_DO_GO = 0x8001, PORT_SYSTEM_DO_RESIZE, PORT_SYSTEM_DO_CAPTURE, PORT_SYSTEM_DO_FULL,
	PORT_SYSTEM_DO_FOCUS, PORT_SYSTEM_DO_TITLE, PORT_SYSTEM_DO_HIDE
};

void *port_system_window;
int port_system_hidden;
int port_system_threaded;

static uint32_t port_system_asked_at; /* when the queue was last asked for a message */
/* the program's text window in front of this one (port_system_leave_text_behind): when
   this one opened, when that was last looked at, and how often this one may still take
   the front back */
static struct
{
	uint32_t opened_at, asked_at;
	int turns;
} port_system_front;

/* what the window's own thread and the others share: that thread's number, whether it has
   been told to begin, and, under the lock, how the opening went and the title to set */
static struct
{
	unsigned long number;
	int going;
	pthread_mutex_t lock;
	pthread_cond_t told;
	int open_done, opened;
	char *why; /* where the reason goes when the window cannot be opened */
	size_t why_room;
	char title[128];
} port_system_thread = {.lock = PTHREAD_MUTEX_INITIALIZER, .told = PTHREAD_COND_INITIALIZER};

/* ---- after the messages ---- */

/* Ask Windows to keep the display on (1) or let it rest again (0).
   Gamepad input alone can leave the display idle. Drop the request
   while the window is minimized.
   Call on the window's thread: the state belongs to the thread that asks. */
static void port_system_keep_display(int on)
{
	static int kept;
	if (kept == on + 1)
		return;
	kept = on + 1;
	port_system.execution_state(on ? PORT_SYSTEM_KEEP_DISPLAY_ON : PORT_SYSTEM_DISPLAY_MAY_REST);
}

void port_system_player_is_here(void)
{
	port_system_front.turns = 0;
}

/* Bring the game back to the front if its own text window takes the front
   during startup. A terminal that displays the text can own that window,
   so check the owner too. Leave other programs alone.
   On a busy PC the text window can appear late or more than once.
   If it takes focus from the game, the game loses keyboard input and
   asks the runtime to silence the PC's gamepads until it regains focus.
   Before the game first gets focus, gamepads still work. See
   port_window_pads_away in window_player.c.
   Take the front back at most three times in the first 30 seconds.
   Stop at the first key or button press in the game. From then on, assume
   the player brings the text window forward on purpose. */
static void port_system_leave_text_behind(uint32_t now)
{
	void *front, *text;
	if (!port_system_front.turns || now - port_system_front.opened_at > PORT_SYSTEM_FRONT_MS)
		return;
	if (now - port_system_front.asked_at < PORT_SYSTEM_FRONT_AGAIN_MS)
		return;
	port_system_front.asked_at = now;
	text = port_system.text_window();
	if (!text || port_system.iconic(port_system_window))
		return;
	front = port_system.front();
	if (!front || (front != text && front != port_system.owner(text, PORT_SYSTEM_ROOT_OWNER)))
		return;
	if (port_system.to_front(port_system_window))
	{
		port_system_front.turns--;
		port_window_note("the text window came up in front of the game's; the game's is in front again");
	}
}

/* Checks the window's placement, the Shift keys and the pointer's capture after processing messages,
   and tries to bring the game back in front if its text window came forward during startup. */
static void port_system_turn(void)
{
	port_system_place_turn();
	port_system_input_turn();
	port_system_leave_text_behind(port_system_now());
}

/* ---- the messages ---- */

/* Start the program's exit when Windows shuts down or the user logs off.
   With a dedicated window thread, allow up to PORT_SYSTEM_TELL_MS for
   the game to leave a session. Skip the wait for a save.
   Windows may end the program as soon as we answer, so give the exit
   functions time to run before returning.
   Keep checking the queue to answer requests from other threads.
   The game's thread may itself be closing the window. */
static void port_system_session_ends(void)
{
	const uint32_t from = port_system_now();
	while (port_system_threaded && !port_window_others_told() && port_system_now() - from < PORT_SYSTEM_TELL_MS)
		port_system_wait(PORT_SYSTEM_TURN_MS);
	port_window_end();
	port_system_wait(PORT_SYSTEM_END_MS);
}

static intptr_t port_system_do(uint32_t message, uintptr_t wparam, intptr_t lparam);

static intptr_t PORT_SYSTEM_CALL port_system_procedure(void *window, uint32_t message, uintptr_t wparam,
	intptr_t lparam)
{
	intptr_t answer;
	if (message >= PORT_SYSTEM_DO_GO && message <= PORT_SYSTEM_DO_HIDE)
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
		if (port_system_threaded && !port_system_is_looping())
			port_system_turn();
		return 0;
	case PORT_SYSTEM_CLOSE:
		port_window_on_event();
		port_window_on_close();
		return 0;
	case PORT_SYSTEM_SET_FOCUS:
	case PORT_SYSTEM_KILL_FOCUS:
		if (!port_system_window)
			port_system_window = window; /* the first focus comes before the call that makes the window returns */
		port_window_on_event();
		port_system_focus_came(message == PORT_SYSTEM_SET_FOCUS);
		return 0;
	case PORT_SYSTEM_MOUSE_ACTIVATE:
		/* The low half of lparam says where the pointer is. The high half is the
		   button's message, or 0 without a press.
		   A press on the title bar or the frame: the pointer is the player's until
		   the release. */
		if ((lparam & 0xffff) != PORT_SYSTEM_INSIDE && ((lparam >> 16) & 0xffff) != 0)
			port_system_frame_pressed();
		/* a press inside that brings the player back to the window makes it the active one
		   and is no shot in the game: the system drops the press on this answer */
		else if ((lparam & 0xffff) == PORT_SYSTEM_INSIDE)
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
		if (lparam)
			port_system_density_came((const struct port_system_rect *)lparam);
		return 0;
	case PORT_SYSTEM_MOVE:
		port_system_hold_follows();
		break;
	case PORT_SYSTEM_SIZE:
		port_window_on_event();
		port_window_on_resize();
		port_system_size_came(wparam);
		port_system_keep_display(wparam != PORT_SYSTEM_MINIMIZED);
		port_system_hold_follows();
		port_system_draw_last();
		break;
	case PORT_SYSTEM_DISPLAY_CHANGE:
		port_system_display_changed();
		break;
	case PORT_SYSTEM_PAINT:
		/* a part uncovered: the last frame again if the game has stopped drawing,
		   and a redraw at present (the default procedure marks it painted) */
		port_window_on_resize();
		port_system_draw_last();
		break;
	case PORT_SYSTEM_COMMAND:
		/* Ignore Alt or F10 alone and keep the display on while a gamepad
		   player leaves the keyboard and mouse idle. */
		switch (wparam & PORT_SYSTEM_COMMAND_MASK)
		{
		case PORT_SYSTEM_KEY_MENU:
		case PORT_SYSTEM_SCREEN_SAVER:
		case PORT_SYSTEM_DISPLAY_OFF:
			return 0;
		}
		break;
	}
	return port_system.default_answer(window, message, wparam, lparam);
}

/* Count the whole keyboard and mouse message ranges. The keyboard look-ahead
   in window_system_input.c stops earlier, at PORT_SYSTEM_KEYS_LAST. */
enum
{
	PORT_SYSTEM_COUNT_KEYS_FIRST = PORT_SYSTEM_KEYS_FIRST, PORT_SYSTEM_COUNT_KEYS_LAST = 0x10f,
	PORT_SYSTEM_COUNT_MOUSE_FIRST = 0x200, PORT_SYSTEM_COUNT_MOUSE_LAST = 0x20f
};

/* a message's kind for the events' parts (window.h): input (the keys'
   messages, the mouse's, the raw input), the window's own (its size,
   place, focus, a repaint, the close, a system command or the display's
   change) or other */
static int port_system_kind(uint32_t message)
{
	if (message == PORT_SYSTEM_INPUT ||
		(message >= PORT_SYSTEM_COUNT_KEYS_FIRST && message <= PORT_SYSTEM_COUNT_KEYS_LAST) ||
		(message >= PORT_SYSTEM_COUNT_MOUSE_FIRST && message <= PORT_SYSTEM_COUNT_MOUSE_LAST))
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
   procedure (each part timed: docs/scripts_and_counts.md "Where the events' time goes");
   then what the window needs after them */
static void port_system_take_messages(void)
{
	struct port_system_message message;
	int taken;
	double asked, got;
	port_system_asked_at = port_system_now();
	for (taken = 0; taken < PORT_SYSTEM_TAKE_MOST; taken++)
	{
		int any;
		asked = port_window_clock();
		any = port_system.peek(&message, NULL, 0, 0, PORT_SYSTEM_REMOVE);
		got = port_window_clock();
		port_window_on_event_part(any ? PORT_WINDOW_EVENT_ASK : PORT_WINDOW_EVENT_EMPTY, got - asked);
		if (!any)
			break;
		port_window_on_message(port_system_kind(message.message));
		port_system_message_from(message.time);
		port_system.dispatch(&message);
		port_window_on_event_part(PORT_WINDOW_EVENT_HANDLE, port_window_clock() - got);
	}
	asked = port_window_clock();
	port_system_turn();
	port_window_on_event_part(PORT_WINDOW_EVENT_KEEP, port_window_clock() - asked);
}

/* ---- the opening ---- */

/* what the system is asked for once, before the window: how it treats this program */
static void port_system_prepare(void)
{
	/* Ask for awareness of each display's own density where the system can (Windows 10 from 2017).
	   Otherwise ask for awareness of the main display's density. Windows may then stretch
	   the window on a second display of another density. */
	if (!port_system.each_display || !port_system.each_display(PORT_SYSTEM_EACH_DISPLAY))
		port_system.density_aware();
	/* a level's loading can keep the window from its messages for seconds; the system then
	   puts a pale picture of its own, "not responding", over it, and full screen falls back
	   to the desktop */
	port_system.no_ghost();
	/* the input method editor of some languages would take the keys the game reads and open
	   a window of its own over it */
	port_system.no_editor(0);
}

static int port_system_register_class(void)
{
	struct port_system_class window_class;
	memset(&window_class, 0, sizeof(window_class));
	window_class.size = sizeof(window_class);
	window_class.procedure = port_system_procedure;
	window_class.instance = port_system.module(NULL);
	window_class.cursor = port_system.load_cursor(NULL, PORT_SYSTEM_ARROW);
	/* A program without one, such as a test, gets the system's plain icon. */
	window_class.icon = port_system.load_icon(window_class.instance, PORT_SYSTEM_OWN_ICON);
	window_class.name = PORT_SYSTEM_CLASS;
	return port_system.register_class(&window_class) != 0;
}

/* Open the window on the calling thread and return 1 on success.
   This can be the window's own thread or the presenting thread.
   On failure, write the reason in why, release the window library
   if loaded and return 0. */
static int port_system_open_here(char *why, size_t room)
{
	struct port_system_raw_device mouse = {
		.usage_page = PORT_SYSTEM_GENERIC_DESKTOP_PAGE, .usage = PORT_SYSTEM_MOUSE_USAGE};
	const char *refused = NULL;
	if (!port_system_take_calls())
	{
		snprintf(why, room, "the system's window library could not be loaded");
		return 0;
	}
	port_system_prepare();
	if (!port_system_register_class())
		refused = "the system refused the window's class";
	else if (!port_system_make_window())
		refused = "no display: the system could not open a window";
	if (refused)
	{
		snprintf(why, room, "%s", refused);
		port_system_leave_calls();
		return 0;
	}
	port_system_asked_at = port_system_front.opened_at = port_system_front.asked_at = port_system_now();
	port_system_front.turns = PORT_SYSTEM_FRONT_TURNS;
	port_system_keep_display(1);
	/* the mouse's motion as raw input, to this window */
	mouse.target = port_system_window;
	if (!port_system.register_raw(&mouse, 1, sizeof(mouse)))
		port_window_note("the system gives no raw mouse input; the mouse's motion does not reach the game");
	/* HALO2_PORT_WINDOW_VSYNC: the bitmap call hands the picture to the desktop's compositor
	   (always on since Windows 8), which shows each window's picture whole at the display's
	   refresh; nothing here waits */
	if (port_window_refresh_wanted())
		port_window_note("the system's own window calls add no wait for the display's refresh (the desktop's "
			"compositor shows each picture whole); the frames are shown as they come");
	return 1;
}

/* ---- the window's own thread, and what others ask of it ---- */

/* something asked of the window's own thread by another: its answer, or 0
   when the send fails or that thread does not answer in time */
static int port_system_call(uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	uintptr_t result = 0;
	return port_system.send(port_system_window, message, wparam, lparam, 0, PORT_SYSTEM_CALL_MS, &result) ? (int)result : 0;
}

/* whether the window has a thread of its own and the caller is elsewhere */
static int port_system_elsewhere(void)
{
	return port_system_threaded && port_host_thread_id() != port_system_thread.number;
}

static int port_system_capture(int on)
{
	if (port_system_elsewhere())
		return port_system_call(PORT_SYSTEM_DO_CAPTURE, (uintptr_t)on, 0);
	return port_system_hold(on);
}

/* Switch to full screen without a frame or restore the previous window.
   Ask the window's thread to do this if the caller is on another thread.
   Return 0 if that request fails or times out, or if entering full screen
   requires bounds we cannot get. Otherwise return 1, even if the requested
   mode is already on. */
static int port_system_fullscreen(int on)
{
	if (port_system_elsewhere())
		return port_system_call(PORT_SYSTEM_DO_FULL, (uintptr_t)on, 0);
	return port_system_fullscreen_here(on);
}

static int port_system_has_focus(void)
{
	if (port_system_elsewhere())
		return port_system_call(PORT_SYSTEM_DO_FOCUS, 0, 0);
	return port_system.focus() == port_system_window;
}

static int port_system_title(const char *text)
{
	if (!port_system_window)
		return 0;
	if (port_system_elsewhere())
	{
		/* left with the window's thread, not waited for */
		pthread_mutex_lock(&port_system_thread.lock);
		snprintf(port_system_thread.title, sizeof(port_system_thread.title), "%s", text);
		pthread_mutex_unlock(&port_system_thread.lock);
		return port_system.post(port_system_window, PORT_SYSTEM_DO_TITLE, 0, 0) != 0;
	}
	return port_system.set_text(port_system_window, text) != 0;
}

/* Hide the window when shutdown begins. The startup code
   runs the exit functions on a separate thread if it can start one.
   Otherwise the calling thread runs them. The window itself goes
   away when the process ends.
   Return 1 when the window thread issues the hide request. Return 0
   if there is no window or the call to its thread fails or times out. */
static int port_system_hide(void)
{
	if (!port_system_window)
		return 0;
	if (port_system_elsewhere())
		return port_system_call(PORT_SYSTEM_DO_HIDE, 0, 0);
	port_system_front.turns = 0;
	port_system_hidden = 1;
	port_system.show_window(port_system_window, PORT_SYSTEM_HIDE);
	return 1;
}

static void port_system_resize(unsigned width, unsigned height)
{
	if (port_system_elsewhere())
		port_system_call(PORT_SYSTEM_DO_RESIZE, width, (intptr_t)height);
	else
		port_system_resize_here(width, height);
}

/* Handle one queued message on the window thread and charge it to the same
   counts whether it came from the normal wait or made room for the wake. */
static void port_system_thread_message(struct port_system_message *message)
{
	double got = port_window_clock();
	port_system_message_from(message->time);
	port_system.dispatch(message);
	port_window_on_thread_message(port_system_kind(message->message), port_window_clock() - got);
	port_window_on_switch(); /* handle any pending full-screen switch even while the game is busy */
}

/* the program's own messages, on the window's thread; inside one of the
   system's loops too, which hand them on like any other */
static intptr_t port_system_do(uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	char text[sizeof(port_system_thread.title)];
	if (!port_system_threaded)
		return 0;
	switch (message)
	{
	case PORT_SYSTEM_DO_GO:
	{
		/* A full queue cannot accept the wake message. The filtered wait still
		   delivers sent requests, so handle one queued message to make room. */
		struct port_system_message next;
		if (port_system.peek(&next, NULL, 0, 0, PORT_SYSTEM_REMOVE))
			port_system_thread_message(&next);
		return 1;
	}
	case PORT_SYSTEM_DO_RESIZE:
		port_system_resize_here((unsigned)wparam, (unsigned)lparam);
		return 1;
	case PORT_SYSTEM_DO_CAPTURE:
		return port_system_hold(wparam != 0);
	case PORT_SYSTEM_DO_FULL:
		return port_system_fullscreen_here(wparam != 0);
	case PORT_SYSTEM_DO_FOCUS:
		return port_system_has_focus();
	case PORT_SYSTEM_DO_HIDE:
		return port_system_hide();
	case PORT_SYSTEM_DO_TITLE:
		pthread_mutex_lock(&port_system_thread.lock);
		memcpy(text, port_system_thread.title, sizeof(text));
		pthread_mutex_unlock(&port_system_thread.lock);
		return port_system_title(text);
	default:
		return 0;
	}
}

/* The window's own thread opens the window and tells the presenting
   thread how that went. On success it waits for the first pump to post
   PORT_SYSTEM_DO_GO before taking ordinary queued messages. It can handle
   sent requests meanwhile. window_player.c reads the map and tries to
   connect the gamepad before that first pump. */
static void *port_system_run(void *unused)
{
	struct port_system_message message;
	int opened;
	(void)unused;
	port_host_fault_stack();
	port_system_thread.number = port_host_thread_id();
	opened = port_system_open_here(port_system_thread.why, port_system_thread.why_room);
	pthread_mutex_lock(&port_system_thread.lock);
	port_system_thread.opened = opened;
	port_system_thread.open_done = 1;
	pthread_cond_broadcast(&port_system_thread.told);
	pthread_mutex_unlock(&port_system_thread.lock);
	if (!opened)
		return NULL;
	while (port_system.wait_message(&message, NULL, PORT_SYSTEM_DO_GO, PORT_SYSTEM_DO_GO) > 0 &&
		message.message != PORT_SYSTEM_DO_GO)
		;
	port_system.set_timer(port_system_window, 1, PORT_SYSTEM_TURN_MS, NULL);
	for (;;)
	{
		if (port_system.wait_message(&message, NULL, 0, 0) <= 0)
			continue; /* no one asks this thread to end */
		port_system_thread_message(&message);
	}
	return NULL;
}

/* Open the window and return 1 on success or 0 with the reason in why.
   Use the presenting thread if HALO2_PORT_WINDOW_THREAD=0 or the window's
   own thread cannot start. If that thread starts but cannot open the
   window, return its failure. */
static int port_system_open(char *why, size_t room)
{
	const char *asked = port_window_setting("HALO2_PORT_WINDOW_THREAD");
	pthread_attr_t attributes;
	pthread_t thread;
	int started, opened;
	port_system_threaded = !asked || strcmp(asked, "0") != 0;
	if (asked && port_system_threaded && strcmp(asked, "1") != 0)
		port_window_note("HALO2_PORT_WINDOW_THREAD is not 0 or 1; the window has a thread of its own");
	if (port_system_threaded)
	{
		port_system_thread.why = why;
		port_system_thread.why_room = room;
		port_system_thread.open_done = port_system_thread.going = 0;
		pthread_attr_init(&attributes);
		pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		started = pthread_create(&thread, &attributes, port_system_run, NULL) == 0;
		pthread_attr_destroy(&attributes);
		if (started)
		{
			pthread_mutex_lock(&port_system_thread.lock);
			while (!port_system_thread.open_done)
				pthread_cond_wait(&port_system_thread.told, &port_system_thread.lock);
			opened = port_system_thread.opened;
			pthread_mutex_unlock(&port_system_thread.lock);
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

/* Process waiting messages on the presenting thread unless the window
   has its own thread. In that case the first call tells the window
   thread to start taking queued messages. By then window_player.c has
   read the key map and tried to connect the window's gamepad. Later calls
   do nothing. */
static void port_system_pump(void)
{
	if (!port_system_threaded)
	{
		port_system_take_messages();
		return;
	}
	if (port_system_thread.going)
		return;
	if (!port_system.post(port_system_window, PORT_SYSTEM_DO_GO, 0, 0))
	{
		if (!port_system_call(PORT_SYSTEM_DO_GO, 0, 0) ||
			!port_system.post(port_system_window, PORT_SYSTEM_DO_GO, 0, 0))
			return;
	}
	port_system_thread.going = 1;
}

/* Return 1 if the caller should check the message queue.
   Return 0 if the window's own thread handles messages elsewhere.
   Otherwise check while a frame press or pointer hold is pending and
   on the first test after a second without a poll. Checking the queue
   tells Windows the program still answers and lets us check the pointer's hold.
   Between checks, the high half of the queue status tells us which
   kinds of messages are waiting without a call to Wine's server.
   See docs/scripts_and_counts.md, "Where the events' time goes". */
#define PORT_SYSTEM_ALL_KINDS 0x04ffu
static int port_system_has_messages(void)
{
	if (port_system_elsewhere())
		return 0; /* the window's own thread takes them */
	if (port_system_hold_waits() || port_system_now() - port_system_asked_at >= PORT_SYSTEM_ASK_MS)
		return 1;
	return (port_system.queue_status(PORT_SYSTEM_ALL_KINDS) >> 16) != 0;
}

static void port_system_describe(char *text, size_t room)
{
	snprintf(text, room, "the system's own window calls");
}

static unsigned port_system_window_id(void)
{
	return 0;
}

const struct port_window_backend port_window_system_backend = {
	"system", port_system_open, port_system_resize, port_system_size, port_system_show, port_system_pump, port_system_capture,
	port_system_has_focus, port_system_fullscreen, port_system_describe, port_system_window_id, port_system_title,
	port_system_hide, port_system_has_messages, NULL /* is_full: Windows switches no program's window to full screen by itself */};

#endif
