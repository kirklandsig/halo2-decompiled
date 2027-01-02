/* port/window/window_test_system.c: checks of the window's Windows backend
   (window_system.h) on Linux, without Windows and without Wine. The backend's
   own files are built into this program, and a small made-up window system
   answers their calls. The checks can make the system refuse to read or set a
   window's placement. Some calls always give the same answer. In busy mode the
   number of frames depends on how the threads share the processor.

   Start at main for the order of the checks. The checks begin below the
   stand-ins for window.c. The first half of this file implements the Windows
   calls. window_test_system_made_up.h supplies the message queue and the calls
   that always give the same answer.

   The made-up system does what Windows's public documentation says of the few
   things the checks are about: a maximized window and the place it had before,
   the switch to full screen, a window cut to its frame, the room the pointer
   has, the keyboard's shortcuts, and messages between threads. The stand-ins
   for window.c record or ignore most notifications. A focus change also
   changes pointer capture. At session end, a separate window thread waits
   for the game thread to ask it to hide the window.

       made_up_system all|no-placement|refused|wine 0|1
       made_up_system_threads busy 1

   all           the regular checks, including both displays, with working
                 calls to read and set the window's placement (how it is
                 shown, and its size and place when it is not maximized)
   no-placement  the system does not say a window's placement
   refused       the system refuses to set a placement starting when the
                 maximized window returns from full screen
       wine          full screen and back, and the hold on the pointer, as if
                     under Wine: the call that only Wine has is there, and the
                     desktop does what GNOME does to its X server
   busy          frames, titles and full screen on this thread, the player's
                 messages on another, for the compiler's race detector

   The number is HALO2_PORT_WINDOW_THREAD. With 1 the window has a thread of its
   own. A late answer fails the timing check. Except in wine and busy modes,
   the shutdown checks follow it. With a separate thread one check blocks
   that thread to see how soon the game can quit without an answer.

   test.py runs this program. It prints "PASS <part> <what>" or
   "FAIL <part> <what>". */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

/* the number of the thread that calls: on Windows a header of the runtime has this */
static unsigned long port_host_thread_id(void)
{
	return (unsigned long)syscall(SYS_gettid);
}

/* the backend's files as they are built for Windows, but with every call of the system
   looked up in made_up_call */
static void *made_up_open(const char *name, int flags);
static void *made_up_call(void *library, const char *name);
static int made_up_close(void *library);
#define PORT_SYSTEM_OWN(name) made_up_call(NULL, #name)
#define dlopen made_up_open
#define dlsym made_up_call
#define dlclose made_up_close
static void (*exit_function)(void); /* what the backend leaves for the program's exit */
#define atexit(function) (exit_function = (function), 0)
#define _WIN32 1
#include "window_system_calls.c"
#include "window_system_input.c"
#include "window_system_place.c"
#include "window_system_draw.c"
#include "window_system.c"
#undef _WIN32
#include "window_test_system_made_up.h"

static int failures;

static void check(const char *part, const char *what, int passed)
{
	printf("%s %s %s\n", passed ? "PASS" : "FAIL", part, what);
	fflush(stdout); /* a run that is stopped from outside shows how far it came */
	failures += !passed;
}

/* Prints the last line, with the number of checks that failed, and returns the program's exit status. */
static int finished(void)
{
	printf("done %d\n", failures);
	return failures ? 1 : 0;
}

/* ---- the made-up system ---- */

#define BAR 40 /* a display's task bar: its lowest rows, or its highest */
#define THE_DISPLAY ((void *)(uintptr_t)0x20)
#define THE_SECOND_DISPLAY ((void *)(uintptr_t)0x30)
/* two more windows: the one that the backend opens beside its own under Wine, and another program's */
#define THE_FOCUS_KEEPER ((void *)(uintptr_t)0x40)
#define ANOTHER_PROGRAM ((void *)(uintptr_t)0x50)
/* SHOWN_OR_HIDDEN reports a show (wparam 1) or hide (wparam 0).
   STUCK simulates a hook that stops the window thread until end_checks clears thread_stuck. */
#define SHOWN_OR_HIDDEN 0x18
#define STUCK 0x7fff
/* what SetThreadExecutionState is asked for */
#define KEEP_DISPLAY_ON 0x80000002u
#define DISPLAY_MAY_REST 0x80000000u
/* the pixels to the inch of the two displays */
#define USUAL_DENSITY 96
#define SECOND_DENSITY 144
/* Keep these Windows values independent of the backend's definitions. */
enum
{
	MINIMIZED_ORIGIN = -32000,
	MONITOR_NEAREST = 2, METRIC_DISPLAY_WIDTH = 0, METRIC_DISPLAY_HEIGHT = 1,
	FILTER_KEYS_SIZE = 24, OTHER_KEYS_SIZE = 8
};
/* Indices in made_up.helps. */
enum { STICKY_KEYS, TOGGLE_KEYS, FILTER_KEYS };
#define KEY_REPEAT_COUNT 1u
#define KEY_PREVIOUSLY_DOWN (1u << 30)
#define KEY_RELEASE_BIT (1u << 31)

static const struct port_system_rect display_place = {0, 0, 1280, 1024};
static struct port_system_rect second_place = {1280, 0, 3840, 1440};

static struct
{
	intptr_t (PORT_SYSTEM_CALL *procedure)(void *, uint32_t, uintptr_t, intptr_t);
	/* the window: its outside now, and when it is not maximized; whether it is minimized, or cut
	   to its frame, with no inside */
	uint32_t style;
	struct port_system_rect at, normal;
	int minimized, no_inside;
	int shown;
	int focus;              /* the player is at it, by go; checks that send the focus messages themselves do not set it */
	unsigned long pictures; /* the frames drawn in it */
	/* the pointer: the room it has, how often one was set, whether that was ever one of no size,
	   and the system's count of its showings (0: shown, -1: hidden) */
	struct port_system_rect room;
	unsigned long clips;
	int clipped_to_nothing;
	int cursor;
	/* the displays: the second one is plugged in; the task bars are at the top; what was last
	   asked of the display's rest */
	int second, bar_on_top;
	int framed_large; /* the window got its frame at the first display's size */
	uint32_t display_kept;
	/* what a check makes the system refuse: to say a window's placement, and to set one */
	int no_placement, refuse_placement;
	/* what is held down: the mouse's left button, the left control key, the left and the right
	   shift key */
	int left_held, control_held, shifts[2];
	/* the shortcuts of the keyboard: the flags of the three helps (sticky, toggle and filter
	   keys), the presses of a shift key in a row, and what the shortcuts opened: the question of
	   the sticky keys, the start menu. How often a help was set, and whether the program's exit
	   comes just before the next time */
	uint32_t helps[3];
	int help_sets, exits_at_set;
	int shift_presses, questions, start_menus;
	/* the session's end is told and not answered yet; the window was hidden by then */
	int session_ends, hidden_in_time;
	/* the program runs under Wine. The window that Wine takes for the one in front, and the one that the desktop gives
	   the keyboard's focus to; whether the focus keeper is shown, and whether the desktop has a frame to make */
	int wine;
	void *front, *focused;
	int keeper_shown, frame_due;
	/* how often the backend opened a second window, and how often it put the pointer somewhere: the last place, and
	   whether the pointer was hidden then; whether my_place or my_set_long runs while the pointer is hidden */
	unsigned long focus_keepers, puts;
	struct port_system_point put;
	int put_hidden, changed_held;
	/* Wine confines the pointer only as the window's thread next looks at its messages; the X server locks it in its
	   place only if it is hidden after that */
	int confined, locked;
	/* the mouse's motion that the next raw input tells; whether an input device came or went since the last look, and
	   the folder that was last looked at */
	int motion;
	int devices_changed;
	const char *devices;
	/* milliseconds per clock reading, and whether the next reading
	   with a cursor count of zero should take away the focus */
	uint32_t tick;
	int leaves_in_wait;
} made_up = {.tick = 500}; /* half a second, enough for the pointer check */
/* Guards the window, display and input state in made_up that the test,
   presenting and window threads use concurrently.
   The queue's lock guards session_ends. Release made_up_lock
   before calling the backend's window procedure because it calls back into this code.
   A check can read the result without the lock once the window thread finishes the
   work in question. Unless it times out, tell waits for the message it sends.
   With a separate window thread, later waits for both queues to empty and the
   thread to wait for another message. */
static pthread_mutex_t made_up_lock = PTHREAD_MUTEX_INITIALIZER;

/* two more things of the window's thread, under the queue's lock: it stands in a hook until
   end_checks lets it go, and it has asked for a timer, every so many milliseconds */
static int thread_stuck;
static uint32_t timer_asked;

/* Handles messages sent by other threads, releasing the queue's lock while it handles each one.
   The system may end the program once the session's end is answered. So that answer clears
   session_ends, and a hide request handled after it does not count as in time (my_default). */
static void run_sent(void)
{
	made_up.confined = !port_system_same(&made_up.room, &display_place); /* (a whole display is no hold to Wine) */
	while (queue.sent)
	{
		struct sent *one = queue.sent;
		intptr_t answer;
		queue.sent = one->next;
		if (!queue.sent)
			queue.sent_end = NULL;
		pthread_mutex_unlock(&queue.lock);
		answer = made_up.procedure(THE_WINDOW, one->message, one->wparam, one->lparam);
		pthread_mutex_lock(&queue.lock);
		if (one->message == PORT_SYSTEM_SESSION_END)
			made_up.session_ends = 0;
		answer_sent(one, answer);
	}
}

/* Sends the window a message and waits for the answer. Returns 1 with the answer in *RESULT, or 0
   when it did not come in time. On the window's own thread the message is handled at once, with no
   queue. The wait is the caller's time in whole seconds. A busy host has eight seconds more, unless
   the window's thread is stuck. */
static intptr_t PORT_SYSTEM_CALL my_send(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam,
	uint32_t how, uint32_t milliseconds, uintptr_t *result)
{
	struct sent *one;
	struct timespec until;
	if (port_host_thread_id() == queue.owner)
	{
		*result = (uintptr_t)made_up.procedure(window, message, wparam, lparam);
		return 1;
	}
	one = new_message(message, wparam, lparam);
	pthread_mutex_lock(&queue.lock);
	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_sec += milliseconds / 1000 + (thread_stuck ? 0 : 8);
	return send_and_wait(one, &until, result);
}
static uintptr_t PORT_SYSTEM_CALL my_timer(void *window, uintptr_t number, uint32_t milliseconds, void *routine)
{
	pthread_mutex_lock(&queue.lock);
	timer_asked = milliseconds;
	pthread_mutex_unlock(&queue.lock);
	return 1;
}

/* a message of the player's or of the system's, handled when this returns unless the wait runs out */
static void tell(uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	uintptr_t answer;
	my_send(THE_WINDOW, message, wparam, lparam, 0, 2000, &answer);
}

static int is_empty(const struct port_system_rect *rect)
{
	return rect->right <= rect->left || rect->bottom <= rect->top;
}

/* the message that a new size of the window brings */
static void tell_size(void)
{
	uintptr_t kind;
	pthread_mutex_lock(&made_up_lock);
	kind = made_up.minimized ? SIZE_MINIMIZED : made_up.style & MAXIMIZED ? SIZE_MAXIMIZED : SIZE_RESTORED;
	pthread_mutex_unlock(&made_up_lock);
	tell(PORT_SYSTEM_SIZE, kind, 0);
}

/* ---- the system's calls ---- */

static uint16_t PORT_SYSTEM_CALL my_register(const struct port_system_class *window_class)
{
	made_up.procedure = window_class->procedure;
	return 1;
}
static void *PORT_SYSTEM_CALL my_create(uint32_t extended, const char *class_name, const char *title, uint32_t style,
	int x, int y, int width, int height, void *parent, void *menu, void *instance, void *parameter)
{
	const struct port_system_rect at = {x, y, x + width, y + height};
	if (strcmp(class_name, "STATIC") == 0)
	{
		made_up.focus_keepers++;
		return THE_FOCUS_KEEPER;
	}
	made_up.front = made_up.focused = THE_WINDOW;
	queue.owner = port_host_thread_id();
	made_up.style = style;
	made_up.at = made_up.normal = at;
	/* a window created visible has the focus before the call returns */
	if (made_up.wine && style & PORT_SYSTEM_VISIBLE)
		made_up.procedure(THE_WINDOW, PORT_SYSTEM_SET_FOCUS, 0, 0);
	return THE_WINDOW;
}
/* Wine takes WINDOW for the one in front, and tells the game's window what that means for it. */
static void make_front(void *window)
{
	void *before = made_up.front;
	made_up.front = window;
	if (before == THE_WINDOW && window != THE_WINDOW)
		tell(PORT_SYSTEM_KILL_FOCUS, 0, 0);
	if (before != THE_WINDOW && window == THE_WINDOW)
		tell(PORT_SYSTEM_SET_FOCUS, 0, 0);
}
/* Tells the game window to show or hide itself and waits for it to handle the message.
   The system waits as long as that takes. The test limits the wait, with an allowance
   for a busy host, so that a check of this wait comes to an end.
   For the focus keeper, it sets visibility directly and changes keyboard
   focus unless another program has it. */
static int PORT_SYSTEM_CALL my_show(void *window, int how)
{
	uintptr_t answer;
	if (window == THE_FOCUS_KEEPER)
	{
		made_up.keeper_shown = how != PORT_SYSTEM_HIDE;
		if (made_up.keeper_shown)
			make_front(THE_FOCUS_KEEPER);
		if (made_up.focused != ANOTHER_PROGRAM)
			made_up.focused = made_up.keeper_shown ? THE_FOCUS_KEEPER : THE_WINDOW;
		return 1;
	}
	my_send(window, SHOWN_OR_HIDDEN, how != PORT_SYSTEM_HIDE, 0, 0, 20000, &answer);
	return 1;
}
/* Brings WINDOW to the front in Wine and returns 1. Returns 0 without a
   change if another program is in front. As in the Wine used for these
   tests, this leaves the desktop's keyboard focus alone. */
static int PORT_SYSTEM_CALL my_to_front(void *window)
{
	if (made_up.front == ANOTHER_PROGRAM)
		return 0;
	make_front(window);
	return 1;
}
static void *PORT_SYSTEM_CALL my_front(void)
{
	return made_up.front;
}
static int PORT_SYSTEM_CALL my_put_pointer(int x, int y)
{
	made_up.puts++;
	made_up.put.x = x;
	made_up.put.y = y;
	made_up.put_hidden = made_up.cursor < 0;
	return 1;
}
static const char *my_wine_version(void)
{
	return "made up";
}
/* a mouse's motion to the right */
static uint32_t PORT_SYSTEM_CALL my_motion(void *input, uint32_t command, void *data, uint32_t *size, uint32_t header)
{
	struct port_system_raw_input *told = data;
	memset(told, 0, sizeof(*told));
	told->dx = made_up.motion;
	return *size;
}
static intptr_t PORT_SYSTEM_CALL my_dispatch(const struct port_system_message *message)
{
	return made_up.procedure(message->window, message->message, message->wparam, message->lparam);
}
static intptr_t PORT_SYSTEM_CALL my_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	if (message == SHOWN_OR_HIDDEN)
	{
		made_up.shown = (int)wparam;
		made_up.hidden_in_time = !wparam && made_up.session_ends;
	}
	if (message == STUCK)
	{
		pthread_mutex_lock(&queue.lock);
		thread_stuck = 1;
		pthread_cond_broadcast(&queue.told);
		while (thread_stuck)
			pthread_cond_wait(&queue.told, &queue.lock);
		pthread_mutex_unlock(&queue.lock);
	}
	return 0;
}
static int PORT_SYSTEM_CALL my_adjust(struct port_system_rect *rect, uint32_t style, int menu, uint32_t extended)
{
	rect->left -= FRAME;
	rect->top -= FRAME_TOP;
	rect->right += FRAME;
	rect->bottom += FRAME;
	return 1;
}
static int PORT_SYSTEM_CALL my_place(void *window, void *after, int x, int y, int width, int height, uint32_t flags)
{
	struct port_system_rect old;
	pthread_mutex_lock(&made_up_lock);
	old = made_up.at;
	made_up.changed_held |= made_up.cursor < 0;
	if (!(flags & KEEP_PLACE))
	{
		made_up.at.left = x;
		made_up.at.top = y;
	}
	made_up.at.right = made_up.at.left + (flags & KEEP_SIZE ? old.right - old.left : width);
	made_up.at.bottom = made_up.at.top + (flags & KEEP_SIZE ? old.bottom - old.top : height);
	if (!(made_up.style & MAXIMIZED))
		made_up.normal = made_up.at;
	pthread_mutex_unlock(&made_up_lock);
	tell_size();
	return 1;
}
static int PORT_SYSTEM_CALL my_clip(const struct port_system_rect *rect)
{
	pthread_mutex_lock(&made_up_lock);
	made_up.clips++;
	made_up.confined = 0;
	if (rect && is_empty(rect))
		made_up.clipped_to_nothing = 1;
	made_up.room = rect ? *rect : display_place;
	pthread_mutex_unlock(&made_up_lock);
	return 1;
}
static int PORT_SYSTEM_CALL my_clip_now(struct port_system_rect *rect)
{
	pthread_mutex_lock(&made_up_lock);
	*rect = made_up.room;
	pthread_mutex_unlock(&made_up_lock);
	return 1;
}
static int framed(void)
{
	return (made_up.style & TITLED) != 0;
}
static int PORT_SYSTEM_CALL my_client(void *window, struct port_system_rect *rect)
{
	if (window != THE_WINDOW)
		return 0;
	memset(rect, 0, sizeof(*rect));
	pthread_mutex_lock(&made_up_lock);
	if (!made_up.minimized)
	{
		rect->right = made_up.at.right - made_up.at.left - (framed() ? 2 * FRAME : 0);
		rect->bottom = made_up.at.bottom - made_up.at.top - (framed() ? FRAME_TOP + FRAME : 0);
		if (rect->bottom < 0 || made_up.no_inside)
			rect->bottom = 0;
	}
	pthread_mutex_unlock(&made_up_lock);
	return 1;
}
static int PORT_SYSTEM_CALL my_to_screen(void *window, struct port_system_point *point)
{
	pthread_mutex_lock(&made_up_lock);
	point->x += made_up.minimized ? MINIMIZED_ORIGIN : made_up.at.left + (framed() ? FRAME : 0);
	point->y += made_up.minimized ? MINIMIZED_ORIGIN : made_up.at.top + (framed() ? FRAME_TOP : 0);
	pthread_mutex_unlock(&made_up_lock);
	return 1;
}
static int PORT_SYSTEM_CALL my_show_cursor(int show)
{
	int now;
	pthread_mutex_lock(&made_up_lock);
	now = made_up.cursor += show ? 1 : -1;
	made_up.locked = !show && made_up.confined;
	pthread_mutex_unlock(&made_up_lock);
	return now;
}
static void *PORT_SYSTEM_CALL my_focus(void)
{
	return made_up.front;
}
static int PORT_SYSTEM_CALL my_stretch(void *dc, int x, int y, int width, int height, int from_x, int from_y,
	int from_width, int from_height, const void *bits, const struct port_system_bitmap *header, uint32_t usage,
	uint32_t operation)
{
	pthread_mutex_lock(&made_up_lock);
	made_up.pictures++;
	pthread_mutex_unlock(&made_up_lock);
	return height;
}
static int32_t PORT_SYSTEM_CALL my_set_long(void *window, int index, int32_t value)
{
	int32_t before;
	pthread_mutex_lock(&made_up_lock);
	before = (int32_t)made_up.style;
	made_up.framed_large |= !(before & TITLED) && value & TITLED && made_up.at.right - made_up.at.left ==
		display_place.right && made_up.at.bottom - made_up.at.top == display_place.bottom;
	made_up.changed_held |= made_up.cursor < 0;
	made_up.frame_due |= made_up.wine && !(before & TITLED) && value & TITLED;
	made_up.style = (uint32_t)value;
	pthread_mutex_unlock(&made_up_lock);
	return before;
}
static int PORT_SYSTEM_CALL my_window_rect(void *window, struct port_system_rect *rect)
{
	pthread_mutex_lock(&made_up_lock);
	*rect = window == THE_WINDOW ? made_up.at : display_place;
	pthread_mutex_unlock(&made_up_lock);
	return 1;
}
static int overlap(const struct port_system_rect *a, const struct port_system_rect *b)
{
	const int left = a->left > b->left ? a->left : b->left, right = a->right < b->right ? a->right : b->right;
	const int top = a->top > b->top ? a->top : b->top, bottom = a->bottom < b->bottom ? a->bottom : b->bottom;
	return right > left && bottom > top ? (right - left) * (bottom - top) : 0;
}
static int on_second(const struct port_system_rect *rect)
{
	return made_up.second && overlap(rect, &second_place) > overlap(rect, &display_place);
}
static int on_display(const struct port_system_rect *rect)
{
	return overlap(rect, &display_place) || on_second(rect);
}
static void *PORT_SYSTEM_CALL my_monitor_of(void *window, uint32_t flags)
{
	int there, second;
	pthread_mutex_lock(&made_up_lock);
	there = flags != 0 || on_display(&made_up.at);
	second = on_second(&made_up.at);
	pthread_mutex_unlock(&made_up_lock);
	return second ? THE_SECOND_DISPLAY : there ? THE_DISPLAY : NULL;
}
/* a display without its task bar */
static struct port_system_rect work_of(int second)
{
	struct port_system_rect work = second ? second_place : display_place;
	if (made_up.bar_on_top)
		work.top += BAR;
	else
		work.bottom -= BAR;
	return work;
}
static int PORT_SYSTEM_CALL my_monitor_info(void *monitor, struct port_system_monitor *info)
{
	info->whole = monitor == THE_SECOND_DISPLAY ? second_place : display_place;
	info->work = work_of(monitor == THE_SECOND_DISPLAY);
	return 1;
}
static uint32_t PORT_SYSTEM_CALL my_density(void *window)
{
	return my_monitor_of(window, MONITOR_NEAREST) == THE_SECOND_DISPLAY ? SECOND_DENSITY : USUAL_DENSITY;
}
static int PORT_SYSTEM_CALL my_metric(int index)
{
	return index == METRIC_DISPLAY_WIDTH ? display_place.right :
		index == METRIC_DISPLAY_HEIGHT ? display_place.bottom : 0;
}
/* Reads the main display's work area or reads or sets the flags for Sticky Keys,
   Toggle Keys or Filter Keys. Returns 1 on success. Returns 0 for an unknown
   request, a keyboard setting of the wrong size or any nonzero update
   flags when setting a keyboard feature. Requests to set flags have odd numbers.
   Each keyboard setting starts with its size and flags. The flag 0x1 enables the feature,
   0x4 enables its shortcut and 0x8 makes the shortcut ask first.
   Four timing values follow the flags for Filter Keys. */
static int PORT_SYSTEM_CALL my_parameter(uint32_t what, uint32_t number, void *value, uint32_t update)
{
	const int help = what == GET_STICKY_KEYS || what == SET_STICKY_KEYS ? STICKY_KEYS :
		what == GET_TOGGLE_KEYS || what == SET_TOGGLE_KEYS ? TOGGLE_KEYS :
		what == GET_FILTER_KEYS || what == SET_FILTER_KEYS ? FILTER_KEYS : -1;
	uint32_t *words = (uint32_t *)value;
	if (what == WORK_AREA)
		*(struct port_system_rect *)value = work_of(0);
	else if (help < 0 || words[0] != (help == FILTER_KEYS ? FILTER_KEYS_SIZE : OTHER_KEYS_SIZE) || ((what & 1) && update))
		return 0;
	else
	{
		if (what & 1 && made_up.exits_at_set)
		{
			made_up.exits_at_set = 0;
			exit_function();
		}
		pthread_mutex_lock(&made_up_lock);
		made_up.help_sets += what & 1;
		if (what == SET_STICKY_KEYS || what == SET_TOGGLE_KEYS || what == SET_FILTER_KEYS)
			made_up.helps[help] = words[1];
		else
			words[1] = made_up.helps[help];
		pthread_mutex_unlock(&made_up_lock);
	}
	return 1;
}
static uint32_t PORT_SYSTEM_CALL my_execution_state(uint32_t state)
{
	uint32_t before;
	pthread_mutex_lock(&made_up_lock);
	before = made_up.display_kept;
	made_up.display_kept = state;
	pthread_mutex_unlock(&made_up_lock);
	return before;
}
static int PORT_SYSTEM_CALL my_iconic(void *window)
{
	int minimized;
	pthread_mutex_lock(&made_up_lock);
	minimized = made_up.minimized;
	pthread_mutex_unlock(&made_up_lock);
	return minimized;
}
static uint64_t PORT_SYSTEM_CALL my_ticks(void)
{
	static uint32_t now;
	if (made_up.leaves_in_wait && made_up.cursor == 0)
	{
		made_up.leaves_in_wait = 0;
		made_up.procedure(THE_WINDOW, PORT_SYSTEM_KILL_FOCUS, 0, 0);
	}
	return __atomic_add_fetch(&now, made_up.tick, __ATOMIC_RELAXED);
}
static int16_t PORT_SYSTEM_CALL my_key_now(int key)
{
	int held;
	pthread_mutex_lock(&made_up_lock);
	held = (key == PORT_SYSTEM_MOUSE_LEFT && made_up.left_held) ||
		((key == CONTROL || key == 0xa2 /* left Ctrl */) && made_up.control_held) ||
		(key == PORT_SYSTEM_LEFT_SHIFT && made_up.shifts[0]) || (key == PORT_SYSTEM_RIGHT_SHIFT && made_up.shifts[1]);
	pthread_mutex_unlock(&made_up_lock);
	return held ? (int16_t)0x8000 : 0;
}

/* a maximized window covers the work area, its frame outside it */
static void maximize(void)
{
	struct port_system_rect work;
	pthread_mutex_lock(&made_up_lock);
	work = work_of(on_second(&made_up.normal));
	made_up.style |= MAXIMIZED;
	made_up.at.left = work.left - FRAME;
	made_up.at.top = work.top - FRAME;
	made_up.at.right = work.right + FRAME;
	made_up.at.bottom = work.bottom + FRAME;
	pthread_mutex_unlock(&made_up_lock);
	tell_size();
}
static void restore(void)
{
	pthread_mutex_lock(&made_up_lock);
	made_up.style &= ~MAXIMIZED;
	made_up.at = made_up.normal;
	pthread_mutex_unlock(&made_up_lock);
	tell_size();
}
/* the size of a placement, which the system wants to find in it */
#define PLACEMENT_SIZE 44
/* Gives the window's current show state and its normal position and size.
   A placement counts its rows from the top of the work area, everything else from the display's. */
static int PORT_SYSTEM_CALL my_get_placement(void *window, struct port_system_placement *placement)
{
	if (placement->size != PLACEMENT_SIZE || made_up.no_placement)
		return 0;
	pthread_mutex_lock(&made_up_lock);
	placement->show = made_up.minimized ? SHOWN_MINIMIZED : made_up.style & MAXIMIZED ? SHOWN_MAXIMIZED : SHOWN_NORMAL;
	placement->normal = made_up.normal;
	placement->normal.top -= made_up.bar_on_top * BAR;
	placement->normal.bottom -= made_up.bar_on_top * BAR;
	pthread_mutex_unlock(&made_up_lock);
	return 1;
}
static int PORT_SYSTEM_CALL my_set_placement(void *window, const struct port_system_placement *placement)
{
	if (placement->size != PLACEMENT_SIZE || made_up.refuse_placement)
		return 0;
	pthread_mutex_lock(&made_up_lock);
	made_up.normal = placement->normal;
	made_up.normal.top += made_up.bar_on_top * BAR;
	made_up.normal.bottom += made_up.bar_on_top * BAR;
	if (!on_display(&made_up.normal)) /* a place on no display is moved onto one */
	{
		made_up.normal.right -= made_up.normal.left;
		made_up.normal.bottom -= made_up.normal.top;
		made_up.normal.left = made_up.normal.top = 0;
	}
	pthread_mutex_unlock(&made_up_lock);
	if (placement->show == SHOWN_MAXIMIZED)
		maximize();
	else
		restore();
	return 1;
}

/* the call of that name; NULL for the ones that the backend does without */
static void *made_up_call(void *library, const char *name)
{
	static const struct
	{
		const char *name;
		void *call;
	} calls[] = {
		{"GetModuleHandleA", (void *)my_module}, {"RegisterClassExA", (void *)my_register},
		{"CreateWindowExA", (void *)my_create}, {"ShowWindow", (void *)my_show}, {"PeekMessageA", (void *)my_peek},
		{"DispatchMessageA", (void *)my_dispatch}, {"DefWindowProcA", (void *)my_default},
		{"AdjustWindowRectEx", (void *)my_adjust}, {"SetWindowPos", (void *)my_place}, {"GetDC", (void *)my_dc},
		{"ReleaseDC", (void *)my_release}, {"LoadCursorA", (void *)my_cursor}, {"LoadIconA", (void *)my_icon},
		{"ClipCursor", (void *)my_clip},
		{"GetClipCursor", (void *)my_clip_now}, {"GetClientRect", (void *)my_client},
		{"ClientToScreen", (void *)my_to_screen}, {"ShowCursor", (void *)my_show_cursor}, {"GetFocus", (void *)my_focus},
		{"RegisterRawInputDevices", (void *)my_raw}, {"GetRawInputData", (void *)my_motion},
		{"StretchDIBits", (void *)my_stretch}, {"SetStretchBltMode", (void *)my_stretch_mode},
		{"SetWindowLongA", (void *)my_set_long}, {"GetWindowRect", (void *)my_window_rect},
		{"MonitorFromWindow", (void *)my_monitor_of}, {"GetMonitorInfoA", (void *)my_monitor_info},
		{"GetDpiForWindow", (void *)my_density},
		{"PatBlt", (void *)my_fill}, {"GetSystemMetrics", (void *)my_metric},
		{"SystemParametersInfoA", (void *)my_parameter}, {"GetDesktopWindow", (void *)my_desktop},
		{"IsIconic", (void *)my_iconic}, {"GetTickCount64", (void *)my_ticks},
		{"GetWindowPlacement", (void *)my_get_placement}, {"SetWindowPlacement", (void *)my_set_placement},
		{"GetMessageA", (void *)my_wait}, {"PostMessageA", (void *)my_post}, {"SendMessageTimeoutA", (void *)my_send},
		{"SetTimer", (void *)my_timer}, {"GetKeyState", (void *)my_key_now},
		{"SetWindowTextA", (void *)my_title}, {"SetThreadExecutionState", (void *)my_execution_state},
		{"GetQueueStatus", (void *)my_queue_status}, {"SetProcessDPIAware", (void *)my_plain_aware},
		{"DisableProcessWindowsGhosting", (void *)my_no_ghost}, {"ImmDisableIME", (void *)my_no_editor},
		{"GetConsoleWindow", (void *)my_text_window}, {"SetForegroundWindow", (void *)my_to_front},
		{"GetForegroundWindow", (void *)my_front},
		{"SetCursorPos", (void *)my_put_pointer}};
	size_t i;
	if (strcmp(name, "wine_get_version") == 0)
		return made_up.wine ? (void *)my_wine_version : NULL;
	for (i = 0; i < sizeof(calls) / sizeof(calls[0]); i++)
		if (strcmp(calls[i].name, name) == 0)
			return calls[i].call;
	return NULL;
}

/* ---- the window's common part, as far as the backend calls it ---- */

static unsigned long notes; /* the lines it had for the log */
static unsigned long own_threads, loops_begun, loops_ended;
static const char *thread_word = "1"; /* HALO2_PORT_WINDOW_THREAD */
/* how often each key was pressed and let go, by its number on the USB keyboard */
static unsigned long key_downs[256], key_ups[256];
#define USB_ESCAPE 41
#define USB_LEFT_SHIFT 225

void port_window_on_event(void) {}
void port_window_on_key(unsigned key, int down)
{
	__atomic_add_fetch(&(down ? key_downs : key_ups)[key & 255], 1, __ATOMIC_RELAXED);
}
void port_window_on_button(unsigned button, int down) {}
void port_window_on_message_time(unsigned milliseconds) {}
static int motion_counted; /* horizontal mouse motion reported to the test */
void port_window_on_motion(int dx, int dy)
{
	__atomic_add_fetch(&motion_counted, dx, __ATOMIC_RELAXED);
}
int port_window_devices_changed(const char *folder)
{
	const int changed = made_up.devices_changed;
	made_up.devices = folder;
	made_up.devices_changed = 0;
	return changed;
}
static int wheel_notches;
void port_window_on_wheel(int steps)
{
	__atomic_add_fetch(&wheel_notches, steps, __ATOMIC_RELAXED);
}
void port_window_on_close(void) {}
/* how many more times the window hears that other machines are not told yet that this one leaves */
static int others_wait;
int PORT_WINDOW_CALL port_window_others_told(void)
{
	return others_wait-- <= 0;
}
/* Tells the game's thread that the window thread is handling the end of the session.
   The window thread then waits for the game's thread to send its request to hide the
   window. With no separate window thread, this call returns at once. */
void port_window_end(void)
{
	if (!own_threads)
		return;
	pthread_mutex_lock(&queue.lock);
	made_up.session_ends = 1;
	pthread_cond_broadcast(&queue.told);
	while (!queue.sent)
		pthread_cond_wait(&queue.told, &queue.lock);
	pthread_mutex_unlock(&queue.lock);
}
void port_window_on_resize(void) {}
void port_window_on_refit(void) {}
void port_window_on_event_part(int part, double seconds) {}
void port_window_on_message(int kind) {}
void port_window_on_part(int part, double seconds) {}
void port_window_on_focus(int gained)
{
	port_window_system_backend.capture(gained);
}
void port_window_note(const char *text)
{
	__atomic_add_fetch(&notes, 1, __ATOMIC_RELAXED);
}
const char *port_window_setting(const char *name)
{
	return strcmp(name, "HALO2_PORT_WINDOW_THREAD") == 0 ? thread_word : NULL;
}
int PORT_HOST_CALL port_host_fault_stack(void)
{
	return 1;
}
void port_window_on_thread(void)
{
	own_threads++;
}
void port_window_on_thread_message(int kind, double seconds) {}
void port_window_on_switch(void) {}
void port_window_on_loop(int begins)
{
	__atomic_add_fetch(begins ? &loops_begun : &loops_ended, 1, __ATOMIC_RELAXED);
}
int port_window_refresh_wanted(void)
{
	return 0;
}
double port_window_clock(void)
{
	return 0;
}
void port_window_first_size(unsigned free_width, unsigned free_height, unsigned *width, unsigned *height)
{
	*width = 640;
	*height = 480;
}
void port_window_fit(unsigned frame_width, unsigned frame_height, unsigned area_width, unsigned area_height,
	struct port_window_picture *picture)
{
	memset(picture, 0, sizeof(*picture));
	picture->area_width = picture->width = area_width;
	picture->area_height = picture->height = area_height;
}
int port_window_smoothing(unsigned frame_width, unsigned frame_height, unsigned picture_width, unsigned picture_height,
	unsigned *factor_x, unsigned *factor_y)
{
	return PORT_WINDOW_NEAREST;
}
void port_window_draw(unsigned char *area, size_t area_pitch, const unsigned char *pixels, unsigned width,
	unsigned height, unsigned pitch, const struct port_window_picture *picture) {}

/* ---- the checks ---- */

/* Processes the events of a later frame. If the window has its own thread, this
   posts a timer message and waits until it has handled all sent and posted
   messages and is waiting for another. */
static void later(void)
{
	const struct port_window_backend *window = &port_window_system_backend;
	window->pump();
	if (port_system_threaded)
	{
		my_post(THE_WINDOW, PORT_SYSTEM_TIMER, 1, 0);
		pthread_mutex_lock(&queue.lock);
		while (queue.count || queue.sent || !queue.waiting)
			pthread_cond_wait(&queue.told, &queue.lock);
		pthread_mutex_unlock(&queue.lock);
	}
}

/* Whether the pointer is hidden and held in the window's inside (is_held), or has the whole first
   display as its room (is_free). is_free does not look at whether the pointer is shown. It stays 0
   for the rest of the run once the backend has given the pointer a room of no size. */
static int is_held(void)
{
	struct port_system_rect inside;
	return port_system_inside(&inside) && port_system_same(&made_up.room, &inside) && made_up.cursor == -1;
}
static int is_free(void)
{
	return port_system_same(&made_up.room, &display_place) && !made_up.clipped_to_nothing;
}

/* what the player does to the window */
static void minimize(int on)
{
	pthread_mutex_lock(&made_up_lock);
	made_up.minimized = on;
	pthread_mutex_unlock(&made_up_lock);
	tell_size();
}

/* the player at another window, or back */
static void go(int back)
{
	made_up.focus = back;
	tell(back ? PORT_SYSTEM_SET_FOCUS : PORT_SYSTEM_KILL_FOCUS, 0, 0);
}

/* Updates the keyboard state and sends the key to the window if it has focus.
   The system checks its own shortcuts first, regardless of focus. Ctrl+Escape
   opens the Start menu. Five Shift presses in a row bring up the Sticky Keys
   prompt if the shortcut is enabled and Sticky Keys is off. Either action takes
   focus away from the game and consumes the press. */
static void key(uint32_t virtual_key, unsigned scan, int down)
{
	const int window_has_it = made_up.focus, right = scan == RIGHT_SHIFT_SCAN;
	pthread_mutex_lock(&made_up_lock);
	if (virtual_key == CONTROL)
		made_up.control_held = down;
	if (virtual_key == SHIFT)
		made_up.shifts[right] = down;
	if (down)
		made_up.shift_presses = virtual_key == SHIFT ? made_up.shift_presses + 1 : 0;
	pthread_mutex_unlock(&made_up_lock);
	if (down && virtual_key == ESCAPE && made_up.control_held)
	{
		made_up.start_menus++;
		if (window_has_it)
			go(0);
		return;
	}
	if (down && made_up.shift_presses == 5)
	{
		made_up.shift_presses = 0;
		if ((made_up.helps[STICKY_KEYS] & HELP_SHORTCUT) && !(made_up.helps[STICKY_KEYS] & HELP_ON))
		{
			made_up.questions++;
			if (window_has_it)
				go(0);
			return;
		}
	}
	/* (it says nothing of the first of two shift keys that is let go) */
	if (window_has_it && !(virtual_key == SHIFT && !down && made_up.shifts[!right]))
	{
		const uint32_t release = down ? 0 : KEY_PREVIOUSLY_DOWN | KEY_RELEASE_BIT;
		tell(down ? PORT_SYSTEM_KEY_DOWN : PORT_SYSTEM_KEY_UP, virtual_key,
			(intptr_t)((scan << 16) | KEY_REPEAT_COUNT | release));
	}
}

/* Check the system's shortcuts on keys of the default map. Five presses of walk open no question
   of the system's. Start pressed with crouch held opens the start menu, and still reaches the
   game. The player's own settings are back once the focus is gone.
   Walk is the left shift key, crouch the left control key, start is escape. */
static void shortcut_checks(void)
{
	/* the flags of the three helps, as a PC has them that nobody changed, and with the helps on */
	static const uint32_t usual[3] = {0x1fe, 0x1e, 0x7e}, used[3] = {0x1ff, 0x1f, 0x7f};
	unsigned long downs, ups;
	int i;
	memcpy(made_up.helps, usual, sizeof(usual));
	go(1);
	for (i = 0; i < 10; i++)
	{
		key(SHIFT, LEFT_SHIFT_SCAN, i % 2 == 0);
		later();
	}
	check("shortcuts", "five presses of the walk key (left shift) in a row bring no question of the system's, and the "
		"game keeps the focus", !made_up.questions && made_up.focus);
	go(0);
	check("shortcuts", "the focus gone: the three helps' settings are the player's own again",
		memcmp(made_up.helps, usual, sizeof(usual)) == 0);
	made_up.questions = made_up.shift_presses = 0;
	for (i = 0; i < 10; i++)
		key(SHIFT, LEFT_SHIFT_SCAN, i % 2 == 0);
	check("shortcuts", "and in another program five presses of shift bring the question", made_up.questions == 1);
	made_up.questions = made_up.shift_presses = 0;
	memcpy(made_up.helps, used, sizeof(used));
	go(1);
	check("shortcuts", "a player who plays with the helps on keeps them on", memcmp(made_up.helps, used, sizeof(used)) == 0);
	go(0);
	check("shortcuts", "and has them after the game too", memcmp(made_up.helps, used, sizeof(used)) == 0);
	memcpy(made_up.helps, usual, sizeof(usual));

	/* Check that the backend reports one Escape press and release for Start
	   while the player holds Control to crouch. The system takes the Escape
	   press to open its Start menu. */
	go(1);
	downs = key_downs[USB_ESCAPE];
	ups = key_ups[USB_ESCAPE];
	key(CONTROL, LEFT_CONTROL_SCAN, 1);
	key(ESCAPE, ESCAPE_SCAN, 1);
	key(CONTROL, LEFT_CONTROL_SCAN, 0);
	key(ESCAPE, ESCAPE_SCAN, 0);
	later();
	check("shortcuts", "escape pressed while crouched (left control held) opens the system's start menu",
		made_up.start_menus == 1 && !made_up.focus);
	check("shortcuts", "and start reaches the game, pressed once and let go", key_downs[USB_ESCAPE] == downs + 1 &&
		key_ups[USB_ESCAPE] == ups + 1);
	made_up.start_menus = made_up.control_held = 0;
	go(1);
	downs = key_downs[USB_ESCAPE];
	key(ESCAPE, ESCAPE_SCAN, 1);
	key(ESCAPE, ESCAPE_SCAN, 0);
	check("shortcuts", "escape alone is the window's as before", key_downs[USB_ESCAPE] == downs + 1 && made_up.focus);
	downs = key_downs[USB_ESCAPE];
	go(0);
	later();
	check("shortcuts", "the focus gone with no control key held: no start", key_downs[USB_ESCAPE] == downs);
	go(1);
	key(CONTROL, LEFT_CONTROL_SCAN, 1);
	key(CONTROL, LEFT_CONTROL_SCAN, 0);
	go(0);
	later();
	check("shortcuts", "nor with one let go before", key_downs[USB_ESCAPE] == downs);
	key(CONTROL, LEFT_CONTROL_SCAN, 1);
	key(ESCAPE, ESCAPE_SCAN, 1);
	key(ESCAPE, ESCAPE_SCAN, 0);
	key(CONTROL, LEFT_CONTROL_SCAN, 0);
	later();
	check("shortcuts", "and in another program control with escape is none of the game's", made_up.start_menus == 1 &&
		key_downs[USB_ESCAPE] == downs);
	made_up.start_menus = 0;
}

/* Check that the backend detects the release of left Shift while right Shift
   stays down. The system reports the release only through the keyboard state.
   In one case the player holds right Shift before the window gains focus.
   In the other the player holds it before and during a drag by the title bar. */
static void shift_checks(void)
{
	unsigned long downs, ups;
	int loop;
	for (loop = 0; loop < 2; loop++)
	{
		go(loop);
		key(SHIFT, RIGHT_SHIFT_SCAN, 1);
		if (loop)
		{
			tell(PORT_SYSTEM_MOVE_BEGINS, 0, 0);
			tell(PORT_SYSTEM_MOVE_ENDS, 0, 0);
		}
		else
			go(1);
		downs = key_downs[USB_LEFT_SHIFT];
		ups = key_ups[USB_LEFT_SHIFT];
		key(SHIFT, LEFT_SHIFT_SCAN, 1);
		later();
		check("shifts", loop ? "the right shift key held over a hold of the title bar, then the walk key (left shift) "
			"pressed: the game walks" : "the right shift key held as the player comes back to the window, then the walk "
			"key (left shift) pressed: the game walks", key_downs[USB_LEFT_SHIFT] == downs + 1 && key_ups[USB_LEFT_SHIFT] == ups);
		key(SHIFT, LEFT_SHIFT_SCAN, 0);
		later();
		check("shifts", "the walk key let go, the right shift key still down: the game walks no longer",
			key_ups[USB_LEFT_SHIFT] == ups + 1);
		key(SHIFT, RIGHT_SHIFT_SCAN, 0);
	}
	made_up.shift_presses = 0;
	go(0);
}

/* Check where the window returns after full screen on a second display with
   a different pixel density. If the display stays connected, the window keeps
   its old size and position. If the player unplugs it, as when undocking a
   laptop, the window keeps its apparent size and moves to the center of the
   remaining work area.
   Try a window wholly on the second display and one that extends onto
   the first. Test each both maximized and at its normal size. */
static void display_checks(int bar_on_top)
{
	const struct port_window_backend *window = &port_window_system_backend;
	static const int lefts[2] = {1500, 1200};
	const struct port_system_rect before = made_up.at;
	struct port_system_rect at, inside, work;
	int i, maximized;
	made_up.bar_on_top = bar_on_top;
	work = work_of(0);
	for (i = 0; i < 2; i++)
		for (maximized = 0; maximized < 2; maximized++)
		{
			made_up.second = 1;
			/* an inside of 1050 x 600 there is 700 x 400 on the first display */
			my_place(THE_WINDOW, NULL, lefts[i], 100, 1050 + 2 * FRAME, 600 + FRAME_TOP + FRAME, 0);
			at = made_up.at;
			made_up.style |= maximized ? MAXIMIZED : 0;
			check("displays", "full screen on the second display covers it", window->fullscreen(1) &&
				port_system_same(&made_up.at, &second_place));
			window->fullscreen(0);
			made_up.style &= ~MAXIMIZED;
			check("displays", "and back with the display still there: the size and place from before",
				port_system_same(maximized ? &made_up.normal : &made_up.at, &at));

			/* again, and now the display is unplugged: the system brings the window over */
			made_up.style |= maximized ? MAXIMIZED : 0;
			window->fullscreen(1);
			made_up.second = 0;
			pthread_mutex_lock(&made_up_lock);
			made_up.at.left = made_up.at.top = 60;
			made_up.at.right = 60 + 2560;
			made_up.at.bottom = 60 + 1440;
			pthread_mutex_unlock(&made_up_lock);
			tell(PORT_SYSTEM_DISPLAY_CHANGE, 32, 0);
			later();
			window->fullscreen(0);
			later();
			if (maximized)
				restore();
			my_client(THE_WINDOW, &inside);
			printf("back from the display that has gone: %d x %d inside, at %d, %d\n", (int)inside.right, (int)inside.bottom,
				(int)made_up.at.left, (int)made_up.at.top);
			check("displays", maximized ? "unplugged during full screen, a maximized window: its restore button gives the "
				"same size to the eye as before" : "unplugged during full screen, and back: the same size to the eye as "
				"before", inside.right >= 699 && inside.right <= 701 && inside.bottom >= 399 && inside.bottom <= 401);
			check("displays", bar_on_top ? "and it stands in the middle of the display that is left, below the task bar" :
				"and it stands in the middle of the display that is left, above the task bar",
				abs(made_up.at.left - work.left - (work.right - made_up.at.right)) <= 1 &&
				abs(made_up.at.top - work.top - (work.bottom - made_up.at.bottom)) <= 1);
		}
	made_up.bar_on_top = 0;
	my_place(THE_WINDOW, NULL, before.left, before.top, before.right - before.left, before.bottom - before.top, 0);
}

/* A maximized window on a second display that gets smaller during full screen, and is smaller
   than the main one. Back from there it fills the work area as it is now. */
static void smaller_display_checks(void)
{
	const struct port_system_rect before = made_up.at, usual = second_place;
	struct port_system_rect work;
	made_up.second = 1;
	second_place.right = second_place.left + 1100;
	second_place.bottom = 900;
	my_place(THE_WINDOW, NULL, 1400, 100, 500, 400, 0);
	maximize();
	port_window_system_backend.fullscreen(1);
	second_place.right = second_place.left + 800;
	second_place.bottom = 600;
	tell(PORT_SYSTEM_DISPLAY_CHANGE, 32, 0);
	later();
	port_window_system_backend.fullscreen(0);
	later();
	later();
	work = work_of(1);
	check("displays", "maximized on a second display that got smaller during full screen: the window fits it again",
		made_up.style & MAXIMIZED && made_up.at.right == work.right + FRAME && made_up.at.bottom == work.bottom + FRAME);
	restore();
	second_place = usual;
	made_up.second = 0;
	my_place(THE_WINDOW, NULL, before.left, before.top, before.right - before.left, before.bottom - before.top, 0);
}

/* the display is kept on for a player at a gamepad, but not for a window put away in the task
   bar */
static void rest_checks(void)
{
	check("rest", "the window open: the display is kept on", made_up.display_kept == KEEP_DISPLAY_ON);
	minimize(1);
	later();
	check("rest", "minimized and left: the display may go to its rest (and the PC lock itself)",
		made_up.display_kept == DISPLAY_MAY_REST);
	minimize(0);
	later();
	check("rest", "shown again: kept on again", made_up.display_kept == KEEP_DISPLAY_ON);
}

/* ---- the end of the program, which the game's thread asks for ---- */

static double seconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)now.tv_sec + (double)now.tv_nsec * 1e-9;
}
/* The console window is closed: another thread runs the exit functions, and the desktop hands the
   focus to the game's window meanwhile. */
static void shortcuts_at_exit_checks(void)
{
	static const uint32_t usual[3] = {0x1fe, 0x1e, 0x7e};
	int sets;
	memcpy(made_up.helps, usual, sizeof(usual));
	go(1);
	check("end", "with the focus the shortcuts are off", memcmp(made_up.helps, usual, sizeof(usual)) != 0);
	exit_function();
	check("end", "the program's exit gives the player's shortcuts back", !memcmp(made_up.helps, usual, sizeof(usual)));
	sets = made_up.help_sets;
	go(0);
	go(1);
	/* set and put back at once would leave them off if the system ends the program in between */
	check("end", "and the focus that comes back after that leaves them alone",
		!memcmp(made_up.helps, usual, sizeof(usual)) && made_up.help_sets == sets);
	go(0);
	port_system_exiting = 0;
	made_up.exits_at_set = 1;
	go(1);
	check("end", "an exit that comes while the focus turns them off gives them back too",
		!made_up.exits_at_set && !memcmp(made_up.helps, usual, sizeof(usual)));
	go(0);
}
static void *session_ends(void *unused)
{
	tell(PORT_SYSTEM_SESSION_END, 1, 0);
	return NULL;
}
static void end_checks(void)
{
	const struct port_window_backend *window = &port_window_system_backend;
	pthread_t system;
	uintptr_t answer = 123;
	double began, took;
	int asked;
	check("end", "the window is hidden at the end", window->hide() && !made_up.shown);
	if (!own_threads)
		return;

	/* the PC is shut down at the moment at which the game ends the window. In a session the
	   other machines are told before that, for which the clock goes on in small steps */
	others_wait = 3;
	made_up.tick = 10;
	pthread_create(&system, NULL, session_ends, NULL);
	pthread_mutex_lock(&queue.lock);
	while (!made_up.session_ends)
		pthread_cond_wait(&queue.told, &queue.lock);
	pthread_mutex_unlock(&queue.lock);
	asked = 3 - others_wait;
	made_up.tick = 500;
	check("end", "the session ends while other machines play with this one: they are told before the program's end begins",
		asked == 4);
	window->hide();
	pthread_join(system, NULL);
	check("end", "the session ends as the game's thread hides the window: that thread is answered before the system is, "
		"which may end the program with its answer", made_up.hidden_in_time);

	/* Keep the window thread in a hook until the call to hide it returns. */
	my_post(THE_WINDOW, STUCK, 0, 0);
	pthread_mutex_lock(&queue.lock);
	while (!thread_stuck)
		pthread_cond_wait(&queue.told, &queue.lock);
	pthread_mutex_unlock(&queue.lock);
	check("end", "a send that times out leaves the caller's answer untouched",
		!my_send(THE_WINDOW, 0, 0, 0, 0, 0, &answer) && answer == 123);
	began = seconds();
	window->hide();
	took = seconds() - began;
	pthread_mutex_lock(&queue.lock);
	thread_stuck = 0;
	pthread_cond_broadcast(&queue.told);
	pthread_mutex_unlock(&queue.lock);
	printf("the window's thread stuck: the call to hide the window came back after %.1f s\n", took);
	check("end", "another program's hook holds the window's thread for good: the end goes on without it", took < 10);
}

/* ---- two threads at once ---- */

static int player_done;
/* the player's messages, one kind after another, 50 times round */
static void *player(void *unused)
{
	static const struct port_system_rect small = {40, 40, 500, 400};
	int i;
	for (i = 0; i < 400; i++)
	{
		switch (i % 8)
		{
		case 0:
			maximize();
			break;
		case 1:
			tell(PORT_SYSTEM_KILL_FOCUS, 0, 0);
			break;
		case 2:
			tell(PORT_SYSTEM_SET_FOCUS, 0, 0);
			break;
		case 3:
			minimize(1);
			break;
		case 4:
			minimize(0);
			break;
		case 5:
			tell(PORT_SYSTEM_MOVE_BEGINS, 0, 0);
			break;
		case 6:
			my_place(THE_WINDOW, NULL, small.left, small.top, small.right - small.left, small.bottom - small.top, 0);
			break;
		case 7:
			tell(PORT_SYSTEM_MOVE_ENDS, 0, 0);
			break;
		}
		tell(PORT_SYSTEM_PAINT, 0, 0);
		my_post(THE_WINDOW, PORT_SYSTEM_TIMER, 1, 0);
	}
	__atomic_store_n(&player_done, 1, __ATOMIC_RELEASE);
	return NULL;
}
/* the game's frames, titles, sizes and full screen meanwhile: the program's exit status */
static int busy(void)
{
	static unsigned char pixels[64 * 48 * 4];
	const struct port_window_backend *window = &port_window_system_backend;
	struct port_window_picture picture;
	unsigned long frames = 0, shown = 0;
	unsigned width, height;
	pthread_t thread;
	char title[64];
	pthread_create(&thread, NULL, player, NULL);
	while (!__atomic_load_n(&player_done, __ATOMIC_ACQUIRE) || frames < 400)
	{
		window->pump();
		pixels[frames % sizeof(pixels)]++;
		shown += (unsigned long)(window->show(pixels, 64, 48, 64 * 4, &picture) != 0);
		window->size(&width, &height);
		snprintf(title, sizeof(title), "frame %lu", ++frames);
		window->title(title);
		if (frames % 32 == 0)
			window->fullscreen(frames % 64 == 0);
		if (frames % 50 == 0)
			window->query_focus();
		if (frames % 70 == 0)
			window->resize(320, 240);
	}
	pthread_join(thread, NULL);
	later();
	check("busy", "frames, titles, sizes and full screen on one thread, the player's messages on the window's own: every "
		"call is answered in time", queue.late == 0 && queue.full == 0 && shown > 0);
	check("busy", "and every loop of the system's that began has ended", loops_begun == 50 && loops_ended == 50);
	printf("busy: %lu frames, %lu shown\n", frames, shown);
	return finished();
}

/* ---- the window by itself ---- */

/* Check that only a whole-pixel pitch and a usable client area reach the drawing calls. */
static void draw_size_checks(void)
{
	const unsigned char pixel[4] = {0};
	struct port_window_picture picture;
	const unsigned long before = made_up.pictures;
	int shown;
	check("system", "a pitch with a partial pixel skips the frame",
		!port_system_show(pixel, 1, 1, 5, &picture) && made_up.pictures == before);
	made_up.no_inside = 1;
	shown = port_system_show(pixel, 1, 1, 4, &picture);
	made_up.no_inside = 0;
	check("system", "a window with no inside skips the frame", !shown && made_up.pictures == before);
	check("system", "the next frame fits the restored inside",
		port_system_show(pixel, 1, 1, 4, &picture) && picture.area_width == 640 && picture.area_height == 480 &&
		made_up.pictures == before + 1);
}

/* Full screen and back, from a window that is not maximized and from one that is. FIRST: where
   the window opened. ALL means the system reads and sets a placement.
   With REFUSED it refuses to set one on the maximized window's return. */
static void full_screen_checks(const struct port_system_rect *first, int all, int refused)
{
	const struct port_window_backend *window = &port_window_system_backend;
	struct port_system_rect largest;
	check("system", "a window not maximized: full screen covers the display", window->fullscreen(1) &&
		port_system_same(&made_up.at, &display_place));
	check("system", "and back: its size and place, not maximized", window->fullscreen(0) &&
		port_system_same(&made_up.at, first) && !(made_up.style & MAXIMIZED) && framed());
	check("system", "it was small again before it got its frame, or GNOME would maximize it", !made_up.framed_large);

	/* maximized by the player, then full screen and back */
	maximize();
	largest = made_up.at;
	check("system", "a maximized window: full screen covers the display", window->fullscreen(1) &&
		port_system_same(&made_up.at, &display_place));
	made_up.refuse_placement = refused;
	window->fullscreen(0);
	check("system", "and back: its size and place", port_system_same(&made_up.at, &largest) && framed());
	later();
	check("system", "and still at a later frame", port_system_same(&made_up.at, &largest) && framed());
	if (all)
	{
		check("system", "it is maximized again, as the player had it", (made_up.style & MAXIMIZED) != 0);
		restore();
		check("system", "and its restore button gives the size and place from before it was maximized",
			port_system_same(&made_up.at, first));
		check("system", "a second full screen from there comes back not maximized", window->fullscreen(1) &&
			window->fullscreen(0) && port_system_same(&made_up.at, first) && !(made_up.style & MAXIMIZED));
	}
	else
		restore();
}

/* Returns true if the pointer is held once the window has been looked after again. Under Wine the hold comes back some
   time after a change. The made-up clock goes on half a second at each asking, so that time has gone by then. */
static int is_held_later(void)
{
	later();
	return is_held() && made_up.locked;
}

/* The mouse moves by DX. AFTER_REST: it has rested for a while. */
static void hand_moves(int dx, int after_rest)
{
	made_up.motion = dx;
	if (after_rest)
	{
		made_up.tick = 500;
		later();
		made_up.tick = 1;
	}
	tell(PORT_SYSTEM_INPUT, 0, 0);
}

/* Simulates GNOME adding a frame to the game window. GNOME hides the window
   while it adds the frame and forgets that the window was maximized. Wine
   treats the hidden window as minimized.
   The desktop gives keyboard focus to the previously used window. Here that
   is the focus keeper if it is visible, unless another program already has
   focus. If another program gets or keeps focus, Wine puts it in front too. */
static void desktop_makes_frame(void)
{
	if (!made_up.frame_due)
		return;
	made_up.frame_due = 0;
	if (made_up.focused != ANOTHER_PROGRAM)
		made_up.focused = made_up.keeper_shown ? THE_FOCUS_KEEPER : ANOTHER_PROGRAM;
	if (made_up.focused == ANOTHER_PROGRAM)
		make_front(ANOTHER_PROGRAM);
	minimize(1);
	if (made_up.style & MAXIMIZED)
		restore();
	minimize(0);
}

/* One change to full screen or back under Wine. SMALL: the window's place without full screen. */
static void wine_change(int on, const struct port_system_rect *small)
{
	const unsigned long puts = made_up.puts;
	const char *way = on ? "to full screen" : "and back";
	char what[200];
	made_up.changed_held = 0;
	port_window_system_backend.fullscreen(on);
	snprintf(what, sizeof(what), "%s under Wine: the pointer is let go first, in the middle of the small window, and is "
		"still hidden when it is put there", way);
	check("wine", what, made_up.puts == puts + 1 && made_up.put_hidden && !made_up.changed_held &&
		made_up.put.x == (small->left + small->right) / 2 && made_up.put.y == (small->top + small->bottom) / 2);
	snprintf(what, sizeof(what), "%s: free just after it, as the desktop still moves the window", way);
	check("wine", what, is_free() && made_up.cursor == 0);
}

/* Full screen and back. TURNS counts the extra calls to later before the two that let the pointer be held again.
   Below 0, skip the desktop's simulated hide and restore. */
static void wine_there_and_back(int turns)
{
	const struct port_system_rect small = made_up.at;
	const int maximized = (made_up.style & MAXIMIZED) != 0;
	unsigned long puts;
	const char *kind = turns < 0 ? "a frame that hides nothing" : turns ? "a busy desktop" : "a quick desktop";
	char what[200];
	int i;
	wine_change(1, &small);
	check("wine", "to full screen: then held again in the window's inside, and locked", is_held_later() &&
		made_up.focused == THE_WINDOW);
	wine_change(0, &small);
	snprintf(what, sizeof(what), "%s, and back: the game's window is in front at once", kind);
	check("wine", what, made_up.front == THE_WINDOW);
	made_up.tick = 1;
	for (i = 0; i < turns; i++)
		later();
	/* the pointer is held again before the frame is made, and the hand moves */
	made_up.tick = 50;
	for (i = 0; i < 2; i++)
		later();
	made_up.tick = 1;
	for (i = 0; i < 3; i++)
		hand_moves(5, 0);
	snprintf(what, sizeof(what), "%s, and back: the keys reach the game, and the focus keeper waits for the frame", kind);
	check("wine", what, made_up.keeper_shown && made_up.front == THE_WINDOW);
	snprintf(what, sizeof(what), "%s: the mouse is held meanwhile", kind);
	check("wine", what, is_held() && made_up.locked);
	puts = made_up.puts;
	if (turns < 0)
		made_up.frame_due = 0;
	desktop_makes_frame();
	made_up.tick = 500;
	for (i = 0; i < 8; i++)
		later();
	snprintf(what, sizeof(what), "%s: the keeper has gone, and the desktop's focus is the game's", kind);
	check("wine", what, !made_up.keeper_shown && made_up.front == THE_WINDOW && made_up.focused == THE_WINDOW);
	snprintf(what, sizeof(what), "%s: the window is where it was%s, and the pointer held in it", kind,
		maximized ? ", maximized" : "");
	check("wine", what, port_system_same(&made_up.at, &small) && ((made_up.style & MAXIMIZED) != 0) == maximized &&
		is_held());
	hand_moves(5, 1);
	hand_moves(5, 0);
	hand_moves(5, 1);
	hand_moves(5, 0);
	snprintf(what, sizeof(what), "%s: the pointer is taken again once after the frame", kind);
	check("wine", what, made_up.puts == puts + 1 && is_held() && made_up.locked);
	made_up.tick = 500;
}

/* The desktop may have left the pointer free, for the reason WHY, and the hand begins to move. */
static void wine_retake(const char *why)
{
	const unsigned long puts = made_up.puts;
	const int counted = motion_counted;
	struct port_system_rect inside;
	char what[200];
	hand_moves(300, 1);
	snprintf(what, sizeof(what), "%s: a leap that comes alone does not turn the view, and the pointer stays held", why);
	check("wine", what, motion_counted == counted && made_up.puts == puts && is_held());
	hand_moves(300, 1);
	hand_moves(5, 0);
	snprintf(what, sizeof(what), "%s: at the second motion in a row the pointer is let go in the middle of the inside and "
		"held again", why);
	check("wine", what, port_system_inside(&inside) && made_up.puts == puts + 1 && made_up.put_hidden && is_held() &&
		made_up.put.x == (inside.left + inside.right) / 2 && made_up.put.y == (inside.top + inside.bottom) / 2);
	hand_moves(300, 0);
	snprintf(what, sizeof(what), "%s: nothing turns the view until the pointer has been held for a moment", why);
	check("wine", what, motion_counted == counted);
	hand_moves(7, 1);
	hand_moves(5, 0);
	snprintf(what, sizeof(what), "%s: then every motion does, and the pointer is not taken again", why);
	check("wine", what, motion_counted == counted + 12 && made_up.puts == puts + 1 && is_held());
}

static void wine_mouse_checks(void)
{
	const unsigned long puts = made_up.puts;
	tell(PORT_SYSTEM_SET_FOCUS, 0, 0);
	unsetenv("WAYLAND_DISPLAY");
	hand_moves(300, 1);
	hand_moves(5, 0);
	check("wine", "on an X11 desktop every motion turns the view, and the pointer is not taken again",
		motion_counted == 305 && made_up.puts == puts && is_held());
	setenv("WAYLAND_DISPLAY", "made-up", 1);
	wine_retake("the window has opened");
	check("wine", "the folder of Linux's input devices is looked at, by Wine's name for it",
		made_up.devices && strcmp(made_up.devices, "\\\\?\\unix/dev/input") == 0);
	made_up.devices_changed = 1;
	wine_retake("a mouse was plugged in");
	made_up.devices_changed = 1;
	hand_moves(5, 1);
	made_up.leaves_in_wait = 1;
	hand_moves(5, 0);
	check("wine", "the focus lost while the pointer is let go: it stays free", is_free() && made_up.cursor == 0 &&
		made_up.puts == puts + 3);
	tell(PORT_SYSTEM_SET_FOCUS, 0, 0);
	made_up.tick = 500;
}

static void wine_checks(void)
{
	int turns;
	wine_mouse_checks();
	tell(PORT_SYSTEM_SET_FOCUS, 0, 0);
	check("wine", "the player at a window under Wine: the pointer is held", is_held_later());
	for (turns = -1; turns < 4; turns += 2)
	{
		wine_there_and_back(turns);
		maximize();
		wine_there_and_back(turns);
		restore();
	}
	check("wine", "one focus keeper is made, however often the player comes back", made_up.focus_keepers == 1);
	tell(PORT_SYSTEM_KILL_FOCUS, 0, 0);
	made_up.front = made_up.focused = ANOTHER_PROGRAM;
	port_window_system_backend.fullscreen(1);
	port_window_system_backend.fullscreen(0);
	check("wine", "a window without the focus comes back without the focus keeper", !made_up.keeper_shown);
	desktop_makes_frame();
	later();
	check("wine", "a window without the focus changes too, and takes neither the focus nor the pointer",
		made_up.front == ANOTHER_PROGRAM && is_free() && made_up.cursor == 0);
}

/* Move the window to the missing second display and give it its opening size. */
static void move_to_removed_display(const struct port_system_rect *first)
{
	my_place(THE_WINDOW, NULL, 2000, 100, first->right - first->left, first->bottom - first->top, 0);
}

/* the window lies where no display is any more, as its display was unplugged */
static void gone_display_checks(const struct port_system_rect *first, int all)
{
	const struct port_window_backend *window = &port_window_system_backend;
	move_to_removed_display(first);
	check("system", "from a display that has gone: full screen goes to the one left", window->fullscreen(1) &&
		port_system_same(&made_up.at, &display_place));
	check("system", "and back: the window has its size, on the display that is left", window->fullscreen(0) &&
		on_display(&made_up.at) && made_up.at.right - made_up.at.left == first->right - first->left &&
		made_up.at.bottom - made_up.at.top == first->bottom - first->top);
	move_to_removed_display(first);
	made_up.style |= MAXIMIZED;
	check("system", "a maximized window from a display that has gone: full screen and back leaves it on the one left",
		window->fullscreen(1) && window->fullscreen(0) && on_display(&made_up.at));
	restore();
	if (all)
		check("system", "and so does its restore button", on_display(&made_up.at));
	my_place(THE_WINDOW, NULL, first->left, first->top, first->right - first->left, first->bottom - first->top, 0);
}

/* where the pointer may go while the player is at the window */
static void pointer_checks(void)
{
	tell(PORT_SYSTEM_SET_FOCUS, 0, 0);
	check("system", "with the focus the pointer is held in the window's inside and hidden", is_held());
	made_up.no_inside = 1;
	tell_size();
	check("system", "a window cut to its frame, with no inside: the pointer has the whole desktop, and can reach the "
		"frame", is_free());
	later();
	later();
	check("system", "and still at later frames' events", is_free());
	made_up.no_inside = 0;
	tell_size();
	check("system", "made larger again: the pointer is held in its inside again", is_held());
	minimize(1);
	later();
	check("system", "minimized with the focus: the pointer is free, not thrown to the desktop's corner", is_free());
	minimize(0);
	check("system", "shown again: the pointer is held in its inside again", is_held());
}

/* Check that the game gets each whole notch of the wheel, but none that is turned while the window
   is held by its title bar. A notch is 120, in the upper half of the message's wparam. A fine wheel
   sends a notch in parts. The last check counts the system's loops from the start of the run, so
   this comes before hold_checks. */
static void wheel_checks(void)
{
	wheel_notches = 0;
	tell(PORT_SYSTEM_WHEEL, 120u << 16, 0);
	check("system", "a notch of the wheel is the game's", wheel_notches == 1);
	tell(PORT_SYSTEM_MOVE_BEGINS, 0, 0);
	tell(PORT_SYSTEM_WHEEL, 120u << 16, 0);
	tell(PORT_SYSTEM_WHEEL, 60u << 16, 0);
	check("system", "but not while the window is held by its title bar, as no key or button is", wheel_notches == 1);
	tell(PORT_SYSTEM_MOVE_ENDS, 0, 0);
	tell(PORT_SYSTEM_WHEEL, 60u << 16, 0);
	check("system", "nor is the half notch turned meanwhile a part of the next one", wheel_notches == 1);
	tell(PORT_SYSTEM_WHEEL, 60u << 16, 0);
	check("system", "and afterwards the wheel is the game's again",
		wheel_notches == 2 && loops_begun == 1 && loops_ended == 1);
}

/* Check that the pointer is free while the player holds the window by its title bar, and is held in
   the window's inside again afterwards. Then the same for a window minimized by its menu and shown
   again. Two things are called a hold here: the player's on the title bar, and the backend's on the
   pointer. */
static void hold_checks(void)
{
	const unsigned long begun = loops_begun, ended = loops_ended;
	unsigned long clips;
	/* dragged to the display's top, which maximizes it */
	made_up.left_held = 1;
	tell(PORT_SYSTEM_MOVE_BEGINS, 0, 0);
	check("system", "held by its title bar: the pointer is free and shown", is_free() && made_up.cursor == 0);
	maximize();
	later();
	check("system", "maximized by that hold (dragged to the display's top): still free", is_free() &&
		made_up.cursor == 0);
	tell(PORT_SYSTEM_MOVE_ENDS, 0, 0);
	later();
	check("system", "the hold ended, the button not up yet: still free", is_free() && made_up.cursor == 0);
	made_up.left_held = 0;
	later();
	check("system", "the button up: the pointer is held in the maximized window's inside", is_held());
	restore();
	check("system", "and in the smaller one's when it is restored", is_held());

	/* the title bar pressed while another program had the focus, which comes with the press */
	tell(PORT_SYSTEM_KILL_FOCUS, 0, 0);
	made_up.left_held = 1;
	tell(PORT_SYSTEM_MOVE_BEGINS, 0, 0);
	tell(PORT_SYSTEM_SET_FOCUS, 0, 0);
	later();
	check("system", "the focus got by a press on the title bar: free and shown while it is held", is_free() &&
		made_up.cursor == 0);
	tell(PORT_SYSTEM_MOVE_ENDS, 0, 0);
	made_up.left_held = 0;
	later();
	check("system", "and held in the window's inside once the button is up", is_held());

	tell(PORT_SYSTEM_MENU_BEGINS, 0, 0);
	minimize(1);
	tell(PORT_SYSTEM_MENU_ENDS, 0, 0);
	later();
	later();
	check("system", "minimized by its menu: the pointer is free, not thrown to the desktop's corner", is_free());
	minimize(0);
	later();
	check("system", "shown again: held in its inside, and hidden", is_held());
	clips = made_up.clips;
	later();
	later();
	check("system", "and a hold that stands is not asked for again", made_up.clips == clips);
	check("system", "each hold by the title bar and each menu is told once, its beginning and its end",
		loops_begun == begun + 3 && loops_ended == ended + 3);
}

int main(int count, char **words)
{
	const struct port_window_backend *window = &port_window_system_backend;
	const char *mode = count > 1 ? words[1] : "all";
	const int all = strcmp(mode, "all") == 0;
	struct port_system_rect first;
	char why[200] = "";
	int bar_on_top;
	thread_word = count > 2 ? words[2] : "1";
	made_up.no_placement = strcmp(mode, "no-placement") == 0;
	made_up.wine = strcmp(mode, "wine") == 0;
	made_up.room = display_place;
	if (!window->open(why, sizeof(why)))
	{
		printf("FAIL system the made-up system's window did not open: %s\n", why);
		return 1;
	}
	check("system", "the window has a thread of its own unless the setting says 0", own_threads ==
		(strcmp(thread_word, "0") != 0) && (queue.owner != port_host_thread_id()) == (strcmp(thread_word, "0") != 0));
	window->pump();
	if (made_up.wine)
	{
		check("wine", "the window opens with the focus: the pointer is hidden once it is held, so that it is locked",
			is_held() && made_up.locked);
		tell(PORT_SYSTEM_KILL_FOCUS, 0, 0);
	}
	if (strcmp(mode, "busy") == 0)
		return busy();
	first = made_up.at;

	if (all)
		draw_size_checks();
	full_screen_checks(&first, all || made_up.wine, strcmp(mode, "refused") == 0);
	if (made_up.wine)
	{
		wine_checks();
		check("wine", "every call between the two threads was answered in time", queue.late == 0 && queue.full == 0);
		return finished();
	}
	check("system", "on Windows the change needs no second window, and the pointer is not put anywhere",
		made_up.focus_keepers == 0 && made_up.puts == 0);
	gone_display_checks(&first, all);
	for (bar_on_top = 0; all && bar_on_top < 2; bar_on_top++)
		display_checks(bar_on_top);
	if (all)
		smaller_display_checks();
	pointer_checks();
	wheel_checks();
	hold_checks();
	tell(PORT_SYSTEM_KILL_FOCUS, 0, 0);
	check("system", "the focus gone: the pointer free and shown", port_system_same(&made_up.room, &display_place) &&
		made_up.cursor == 0);
	shortcut_checks();
	shift_checks();
	rest_checks();
	check("system", "every call between the two threads was answered in time", queue.late == 0 && queue.full == 0);
	check("system", "a thread of the window's own asked for the timer at which it looks after the window",
		(timer_asked != 0) == (own_threads != 0));
	check("system", "and the window had nothing to say in the log", notes == 0);
	shortcuts_at_exit_checks();
	end_checks();
	return finished();
}
