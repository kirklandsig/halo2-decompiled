/* port/window/window_test_walk.c: a made-up player's long random walk over the
   window on Windows. The window's common part (window.c) and its Windows backend
   (window_system.h) are the real ones. The PC under them is made up: two displays
   of different scales, the second of which is plugged in and out, a keyboard, a
   mouse, and another program to go to.

   Start at main. Each turn, step chooses a player action, run_frames presents
   eleven frames, and rules checks the result. A drag also runs eleven frames
   and checks the rules before moving. While Wine settles, rules skips the
   checks. The first part supplies the simulated PC and the gamepad that
   the game reads.
   The walk links without the game's menu code, so the window always
   uses the play map, just as in the standalone graphics tests.

   The game should see the keys the player presses while the window has focus.
   Losing focus or starting a move or resize clears the expected input, even
   for keys still down. The pointer is held only while the window has focus.
   The window keeps the size the player gives it and lies on a display.
   Full screen covers its display.

       made_up_walk SEED STEPS [wine] [v]
       made_up_walk keys shifts|printscreen|fullscreen|look

   The seed fixes the sequence of random numbers. The steps also depend on
   the window's state. The first rule broken is printed with up to 16 steps,
   including that step (v prints each step). HALO2_PORT_WINDOW_THREAD says
   who takes the window's messages, as in the game.

   With wine the test simulates Wine on a desktop that takes its time to make
   the window's frame after full screen, as GNOME does (desktop_makes_frame). The
   player goes on meanwhile. Once the desktop is done, the keyboard's focus is
   where the player is, and the window is maximized if the player made it so. */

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

/* the window's files as they are built for Windows, but with every call of the system
   looked up in made_up_call */
static void *made_up_open(const char *name, int flags);
static void *made_up_call(void *library, const char *name);
static int made_up_close(void *library);
#define PORT_SYSTEM_OWN(name) made_up_call(NULL, #name)
#define dlopen made_up_open
#define dlsym made_up_call
#define dlclose made_up_close
#define _WIN32 1
#include "window.c"
#include "window_system_calls.c"
#include "window_system_input.c"
#include "window_system_place.c"
#include "window_system_draw.c"
#include "window_system.c"
#undef _WIN32
#include "window_test_system_made_up.h"

typedef struct port_system_rect rect_t;
#define TEST_BITS_PER_PIXEL 32
#define USUAL 96u         /* the pixels to the inch of a display of the usual density */
#define THE_DISPLAYS 0x20 /* the first display's handle; the second one's comes next */
/* keys as the system tells them: more virtual keys and scan codes, and the keys that there are
   two of by their side */
#define F11 0x7a
#define SPACE 0x20
#define W_SCAN 0x11
#define F11_SCAN 0x57
#define SPACE_SCAN 0x39
#define LEFT_SHIFT 0xa0
#define RIGHT_SHIFT 0xa1
#define LEFT_CONTROL 0xa2

/* ---- the made-up PC ---- */

/* The simulated PC puts a minimized window off screen. */
static const rect_t minimized_rect = {-32000, -32000, -31840, -31972};

static struct display
{
	rect_t whole, work; /* its place on the desktop, and that without its task bar */
	unsigned density;
	int there; /* plugged in */
} displays[2] = {{{0, 0, 1280, 1024}, {0, 0, 1280, 984}, USUAL, 1}, {{1280, 0, 3840, 1440}, {1280, 0, 3840, 1400}, 144, 1}};

static struct
{
	intptr_t (PORT_SYSTEM_CALL *procedure)(void *, uint32_t, uintptr_t, intptr_t);
	uint32_t style;
	rect_t at, normal; /* the window, and where its restore button puts it */
	rect_t room;       /* the clipping rectangle in which the pointer can move */
	int room_was_none; /* it had none at all once */
	int minimized;
	int cursor;        /* the count of the pointer's showings (0: shown, -1: hidden) */
	int focus;
	int looping;       /* held by its title bar or a border */
	int left;          /* the mouse's left button is down */
	unsigned density;  /* of the display that the window was last told it is on */
	int density_depth; /* such tellings inside one another (placed) */
	int keys[256];     /* what is down, by the system's number for the key and its side */
	uint32_t helps[3]; /* the flags of the sticky, the toggle and the filter keys */
} pc;
/* the program under Wine: the window that Wine takes for the one in front, and the one that the desktop gives the
   keyboard's focus to; whether the focus keeper is shown; whether the desktop has the window's frame to make, and when
   it comes to it; whether the player made the window maximized */
#define THE_FOCUS_KEEPER ((void *)(uintptr_t)0x40)
#define ANOTHER_PROGRAM ((void *)(uintptr_t)0x50)
static uint32_t ticks; /* the system's clock */
static unsigned wine_seed = 1;
#define SLOWEST_DESKTOP 3500 /* milliseconds, less than the window waits for it */
static struct
{
	int on;
	void *front, *focused;
	int keeper_shown, frame_due, maximized;
	uint32_t frame_at;
} wine;
/* guards pc between the player's thread and the window's */
static pthread_mutex_t pc_lock = PTHREAD_MUTEX_INITIALIZER;

static void lock_pc(void)
{
	pthread_mutex_lock(&pc_lock);
}
static void unlock_pc(void)
{
	pthread_mutex_unlock(&pc_lock);
}

static intptr_t handle(uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	return pc.procedure(THE_WINDOW, message, wparam, lparam);
}

/* Handle each waiting message outside the queue lock. The walk has no
   session shutdown to coordinate with a sender. */
static void run_sent(void)
{
	while (queue.sent)
	{
		struct sent *one = queue.sent;
		intptr_t answer;
		queue.sent = one->next;
		if (!queue.sent)
			queue.sent_end = NULL;
		pthread_mutex_unlock(&queue.lock);
		answer = handle(one->message, one->wparam, one->lparam);
		pthread_mutex_lock(&queue.lock);
		answer_sent(one, answer);
	}
}

enum { WALK_SEND_WAIT_SECONDS = 20 };

/* two_threads_test.c: what happens on the window's thread just before a message of another thread reaches it,
   and again as soon as that message is answered */
static void (*at_send)(uint32_t message, uintptr_t wparam, int answered);

/* Send the window a message and wait for its answer, which goes into *result.
   Return 1 if the answer came in time. On the thread that opened the window
   the message is handled at once. The caller's own timeout is not used. The
   walk allows a busy host 20 seconds from before it queues the message. The
   stuck-thread test in window_test_system.c starts its caller-dependent
   timeout under the queue lock. */
static intptr_t PORT_SYSTEM_CALL my_send(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam, uint32_t how,
	uint32_t milliseconds, uintptr_t *result)
{
	struct sent *one;
	struct timespec until;
	int answered;
	if (port_host_thread_id() == queue.owner)
	{
		*result = (uintptr_t)handle(message, wparam, lparam);
		return 1;
	}
	if (at_send)
		at_send(message, wparam, 0);
	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_sec += WALK_SEND_WAIT_SECONDS;
	one = new_message(message, wparam, lparam);
	pthread_mutex_lock(&queue.lock);
	answered = send_and_wait(one, &until, result);
	if (at_send)
		at_send(message, wparam, 1);
	return answered;
}

/* Send a player or system message and wait for the window to handle it
   or for the wait to expire. */
static void tell(uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	uintptr_t answer;
	my_send(THE_WINDOW, message, wparam, lparam, 0, 0, &answer);
}

/* Return the index of the connected display that contains the most of the rectangle.
   If none overlaps it, return -1 unless nearest is set. In that case choose the
   display whose center is closest to the rectangle's center horizontally. */
static int display_of(const rect_t *rect, int nearest)
{
	int i, best = -1;
	int64_t most = 0, near = -1;
	for (i = 0; i < 2; i++)
	{
		const rect_t *whole = &displays[i].whole;
		const int64_t width = (rect->right < whole->right ? rect->right : whole->right) -
			(rect->left > whole->left ? rect->left : whole->left);
		const int64_t height = (rect->bottom < whole->bottom ? rect->bottom : whole->bottom) -
			(rect->top > whole->top ? rect->top : whole->top);
		if (displays[i].there && width > 0 && height > 0 && width * height > most)
		{
			most = width * height;
			best = i;
		}
	}
	if (best >= 0 || !nearest)
		return best;
	for (i = 0; i < 2; i++)
	{
		const int64_t way = rect->left + (int64_t)rect->right - displays[i].whole.left - displays[i].whole.right;
		const int64_t far = way < 0 ? -way : way;
		if (displays[i].there && (near < 0 || far < near))
		{
			near = far;
			best = i;
		}
	}
	return best;
}

/* the desktop: the displays there are, together */
static rect_t desktop(void)
{
	rect_t all = displays[0].whole;
	if (displays[1].there)
	{
		all.right = displays[1].whole.right;
		all.bottom = displays[1].whole.bottom;
	}
	return all;
}

static int titled(void)
{
	return (pc.style & TITLED) != 0;
}

/* Convert a length between display densities, truncating to whole pixels. */
static int pixels_at_density(int pixels, unsigned to_density, unsigned from_density)
{
	return (int)((int64_t)pixels * to_density / from_density);
}

/* Keep the rectangle's top left corner fixed as its display density changes. */
static void resize_for_density(rect_t *rect, unsigned to_density, unsigned from_density)
{
	rect->right = rect->left + pixels_at_density(rect->right - rect->left, to_density, from_density);
	rect->bottom = rect->top + pixels_at_density(rect->bottom - rect->top, to_density, from_density);
}

/* the window's border and title bar on a display of a density */
static void frame_of(unsigned density, int *side, int *top)
{
	*side = pixels_at_density(FRAME, density, USUAL);
	*top = pixels_at_density(FRAME_TOP, density, USUAL);
}

/* Send a move message and, if size_too is set, a size message.
   If the display density changes and the window is not minimized, first
   send the new density and a suggested rectangle. Unless the window is
   maximized, scale the rectangle to keep the same apparent size.
   The window can move there at once and trigger another density change.
   Allow at most three nested density messages. */
static void placed(int size_too)
{
	int now, kind;
	lock_pc();
	now = display_of(&pc.at, 1);
	kind = pc.minimized ? SIZE_MINIMIZED : pc.style & MAXIMIZED ? SIZE_MAXIMIZED : SIZE_RESTORED;
	if (displays[now].density != pc.density && !pc.minimized && pc.density_depth < 3)
	{
		const unsigned density = displays[now].density;
		rect_t suggested = pc.at;
		if (!(pc.style & MAXIMIZED))
			resize_for_density(&suggested, density, pc.density);
		pc.density = density;
		pc.density_depth++;
		unlock_pc();
		tell(PORT_SYSTEM_DENSITY_CHANGE, density | density << 16, (intptr_t)&suggested);
		lock_pc();
		pc.density_depth--;
	}
	unlock_pc();
	tell(PORT_SYSTEM_MOVE, 0, 0);
	if (size_too)
		tell(PORT_SYSTEM_SIZE, (uintptr_t)kind, 0);
}

/* a place on no display is moved to the first one's corner */
static void on_a_display(rect_t *rect)
{
	const int width = rect->right - rect->left, height = rect->bottom - rect->top;
	if (display_of(rect, 0) >= 0)
		return;
	rect->left = rect->top = 0;
	rect->right = width;
	rect->bottom = height;
}

/* Apply the restore rectangle on a connected display. The caller holds pc_lock. */
static void apply_restore_rect(void)
{
	on_a_display(&pc.normal);
	pc.at = pc.normal;
}

static void maximize(void)
{
	const struct display *display;
	int side, top;
	lock_pc();
	display = &displays[display_of(&pc.at, 1)];
	frame_of(display->density, &side, &top);
	pc.style |= MAXIMIZED;
	pc.at.left = display->work.left - side;
	pc.at.top = display->work.top - side;
	pc.at.right = display->work.right + side;
	pc.at.bottom = display->work.bottom + side;
	unlock_pc();
	placed(1);
}

static void restore(void)
{
	lock_pc();
	pc.style &= ~MAXIMIZED;
	apply_restore_rect();
	unlock_pc();
	placed(1);
}

/* ---- the system's calls ---- */

static uint16_t PORT_SYSTEM_CALL my_register(const struct port_system_class *class)
{
	pc.procedure = class->procedure;
	return 1;
}
static void *PORT_SYSTEM_CALL my_create(uint32_t extended, const char *class, const char *title, uint32_t style, int x, int y,
	int width, int height, void *parent, void *menu, void *instance, void *argument)
{
	const rect_t at = {x, y, x + width, y + height};
	if (strcmp(class, "STATIC") == 0)
		return THE_FOCUS_KEEPER;
	wine.front = wine.focused = THE_WINDOW;
	queue.owner = port_host_thread_id();
	pc.style = style;
	pc.at = pc.normal = at;
	pc.density = USUAL;
	return THE_WINDOW;
}
static void nothing_wanted(void);
/* Wine takes WINDOW for the one in front, and tells the game's window what that means for it. */
static void make_front(void *window)
{
	const int ours = window == THE_WINDOW;
	wine.front = window;
	if (pc.focus == ours)
		return;
	pc.focus = ours;
	if (!ours)
		nothing_wanted();
	tell(ours ? PORT_SYSTEM_SET_FOCUS : PORT_SYSTEM_KILL_FOCUS, 0, 0);
}
static int PORT_SYSTEM_CALL my_to_front(void *window)
{
	if (wine.front == ANOTHER_PROGRAM)
		return 0;
	make_front(window);
	return 1;
}
static void *PORT_SYSTEM_CALL my_front(void)
{
	return wine.front;
}
static int PORT_SYSTEM_CALL my_put_pointer(int x, int y)
{
	return 1;
}
static const char *my_wine_version(void)
{
	return "made up";
}
static void set_focus(int on);
static int leaves_as_it_opens; /* the program's text window comes in front of the window at once */
/* (the window that opens has the focus) */
static int PORT_SYSTEM_CALL my_show(void *window, int how)
{
	if (window == THE_FOCUS_KEEPER)
	{
		wine.keeper_shown = how == PORT_SYSTEM_SHOW;
		if (wine.keeper_shown)
			make_front(THE_FOCUS_KEEPER);
		if (wine.focused != ANOTHER_PROGRAM)
			wine.focused = wine.keeper_shown ? THE_FOCUS_KEEPER : THE_WINDOW;
		return 1;
	}
	if (how == PORT_SYSTEM_SHOW)
	{
		pc.focus = 1;
		handle(PORT_SYSTEM_SET_FOCUS, 0, 0);
		if (leaves_as_it_opens)
			set_focus(0);
	}
	else if (how == PORT_SYSTEM_HIDE)
		pc.style &= ~PORT_SYSTEM_VISIBLE;
	return 1;
}
static intptr_t PORT_SYSTEM_CALL my_dispatch(const struct port_system_message *message)
{
	return handle(message->message, message->wparam, message->lparam);
}
static intptr_t PORT_SYSTEM_CALL my_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	return 0;
}
static int PORT_SYSTEM_CALL my_adjust_for(rect_t *rect, uint32_t style, int menu, uint32_t extended, uint32_t density)
{
	int side, top;
	frame_of(density, &side, &top);
	rect->left -= side;
	rect->top -= top;
	rect->right += side;
	rect->bottom += side;
	return 1;
}
static int PORT_SYSTEM_CALL my_adjust(rect_t *rect, uint32_t style, int menu, uint32_t extended)
{
	return my_adjust_for(rect, style, menu, extended, USUAL);
}
static int PORT_SYSTEM_CALL my_place(void *window, void *after, int x, int y, int width, int height, uint32_t flags)
{
	rect_t old, now;
	int size;
	lock_pc();
	old = now = pc.at;
	if (!(flags & KEEP_PLACE))
	{
		now.left = x;
		now.top = y;
	}
	now.right = now.left + (flags & KEEP_SIZE ? old.right - old.left : width);
	now.bottom = now.top + (flags & KEEP_SIZE ? old.bottom - old.top : height);
	if (pc.minimized)
	{
		pc.normal = now;
		unlock_pc();
		return 1;
	}
	pc.at = now;
	if (!(pc.style & MAXIMIZED) && titled())
		pc.normal = now;
	size = now.right - now.left != old.right - old.left || now.bottom - now.top != old.bottom - old.top ||
		(flags & FRAME_CHANGED);
	unlock_pc();
	placed(size);
	return 1;
}
static int PORT_SYSTEM_CALL my_clip(const rect_t *rect)
{
	lock_pc();
	if (rect && (rect->right <= rect->left || rect->bottom <= rect->top))
		pc.room_was_none = 1;
	pc.room = rect ? *rect : desktop();
	unlock_pc();
	return 1;
}
static int PORT_SYSTEM_CALL my_clip_now(rect_t *rect)
{
	lock_pc();
	*rect = pc.room;
	unlock_pc();
	return 1;
}
static int PORT_SYSTEM_CALL my_client(void *window, rect_t *rect)
{
	int side, top;
	memset(rect, 0, sizeof(*rect));
	lock_pc();
	frame_of(pc.density, &side, &top);
	if (!pc.minimized)
	{
		rect->right = pc.at.right - pc.at.left - (titled() ? 2 * side : 0);
		rect->bottom = pc.at.bottom - pc.at.top - (titled() ? top + side : 0);
		rect->right = rect->right < 0 ? 0 : rect->right;
		rect->bottom = rect->bottom < 0 ? 0 : rect->bottom;
	}
	unlock_pc();
	return 1;
}
static int PORT_SYSTEM_CALL my_to_screen(void *window, struct port_system_point *point)
{
	int side, top;
	lock_pc();
	frame_of(pc.density, &side, &top);
	point->x += pc.minimized ? minimized_rect.left : pc.at.left + (titled() ? side : 0);
	point->y += pc.minimized ? minimized_rect.top : pc.at.top + (titled() ? top : 0);
	unlock_pc();
	return 1;
}
static int PORT_SYSTEM_CALL my_show_cursor(int show)
{
	int count;
	lock_pc();
	count = pc.cursor += show ? 1 : -1;
	unlock_pc();
	return count;
}
static void *PORT_SYSTEM_CALL my_focus(void)
{
	return pc.focus ? THE_WINDOW : NULL;
}
static int PORT_SYSTEM_CALL my_stretch(void *dc, int x, int y, int width, int height, int from_x, int from_y, int from_width,
	int from_height, const void *bits, const struct port_system_bitmap *info, uint32_t use, uint32_t operation)
{
	return height;
}
static int32_t PORT_SYSTEM_CALL my_set_long(void *window, int index, int32_t value)
{
	int32_t before;
	lock_pc();
	before = (int32_t)pc.style;
	pc.style = (uint32_t)value;
	if (wine.on)
	{
		wine.frame_due = !(before & TITLED) && value & TITLED;
		wine.frame_at = ticks + rand_r(&wine_seed) % SLOWEST_DESKTOP;
	}
	unlock_pc();
	return before;
}
static int PORT_SYSTEM_CALL my_window_rect(void *window, rect_t *rect)
{
	lock_pc();
	*rect = window != THE_WINDOW ? displays[0].whole : pc.minimized ? minimized_rect : pc.at;
	unlock_pc();
	return 1;
}
static void *PORT_SYSTEM_CALL my_monitor_of(void *window, uint32_t flags)
{
	int display;
	lock_pc();
	display = display_of(pc.minimized ? &pc.normal : &pc.at, flags != 0);
	unlock_pc();
	return display < 0 ? NULL : (void *)(uintptr_t)(THE_DISPLAYS + display);
}
static int PORT_SYSTEM_CALL my_monitor_info(void *monitor, struct port_system_monitor *info)
{
	const struct display *display = &displays[(uintptr_t)monitor - THE_DISPLAYS];
	lock_pc();
	info->whole = display->whole;
	info->work = display->work;
	unlock_pc();
	return 1;
}
static int PORT_SYSTEM_CALL my_metric(int index)
{
	enum { METRIC_DISPLAY_WIDTH = 0, METRIC_DISPLAY_HEIGHT = 1 };
	return index == METRIC_DISPLAY_WIDTH ? displays[0].whole.right :
		index == METRIC_DISPLAY_HEIGHT ? displays[0].whole.bottom : 0;
}
/* the main display less its task bar, and the three helps for the keyboard: each starts with its size,
   then its flags (the odd numbers set them). This call ignores the four times for filter keys. */
static int PORT_SYSTEM_CALL my_parameter(uint32_t what, uint32_t number, void *value, uint32_t update)
{
	const int help = what >= GET_STICKY_KEYS ? 0 : what >= GET_TOGGLE_KEYS ? 1 : 2;
	uint32_t *words = value;
	if (what == WORK_AREA)
	{
		*(rect_t *)value = displays[0].work;
		return 1;
	}
	if (what < GET_FILTER_KEYS || what > SET_STICKY_KEYS)
		return 0;
	lock_pc();
	if (what & 1)
		pc.helps[help] = words[1];
	else
		words[1] = pc.helps[help];
	unlock_pc();
	return 1;
}
static int PORT_SYSTEM_CALL my_iconic(void *window)
{
	return pc.minimized;
}
static uint32_t PORT_SYSTEM_CALL my_raw_data(void *input, uint32_t command, void *data, uint32_t *size, uint32_t header)
{
	return (uint32_t)-1; /* none to be had */
}
static uint64_t PORT_SYSTEM_CALL my_ticks(void)
{
	return __atomic_add_fetch(&ticks, 60, __ATOMIC_RELAXED); /* 60 ms go by at each asking */
}
static int16_t PORT_SYSTEM_CALL my_key_now(int key)
{
	int held;
	lock_pc();
	held = key == PORT_SYSTEM_MOUSE_LEFT ? pc.left : key == SHIFT ? pc.keys[LEFT_SHIFT] || pc.keys[RIGHT_SHIFT] :
		key == CONTROL ? pc.keys[LEFT_CONTROL] : pc.keys[key & 255];
	unlock_pc();
	return held ? (int16_t)0x8000 : 0;
}
static uintptr_t PORT_SYSTEM_CALL my_timer(void *window, uintptr_t number, uint32_t milliseconds, void *routine)
{
	return 1;
}
static int PORT_SYSTEM_CALL my_aware(void *context)
{
	return 1;
}
static uint32_t PORT_SYSTEM_CALL my_density(void *window)
{
	return pc.density;
}
static uint32_t PORT_SYSTEM_CALL my_first_density(void)
{
	return displays[0].density;
}
static int PORT_SYSTEM_CALL my_get_placement(void *window, struct port_system_placement *placement)
{
	lock_pc();
	placement->show = pc.minimized ? SHOWN_MINIMIZED : pc.style & MAXIMIZED ? SHOWN_MAXIMIZED : SHOWN_NORMAL;
	placement->flags = pc.minimized && pc.style & MAXIMIZED ? 2 : 0; /* 2: maximized when it is shown again */
	placement->normal = pc.normal;
	unlock_pc();
	return 1;
}
static int PORT_SYSTEM_CALL my_set_placement(void *window, const struct port_system_placement *placement)
{
	lock_pc();
	pc.normal = placement->normal;
	pc.style |= PORT_SYSTEM_VISIBLE; /* the system shows the window too */
	apply_restore_rect();
	unlock_pc();
	if (placement->show == SHOWN_MAXIMIZED)
		maximize();
	else
		restore();
	return 1;
}

static uint32_t PORT_SYSTEM_CALL my_execution_state(uint32_t state)
{
	return 1;
}

/* the call of that name; NULL for the ones that the window does without */
static void *made_up_call(void *library, const char *name)
{
	static const struct
	{
		const char *name;
		void *call;
	} calls[] = {{"GetModuleHandleA", (void *)my_module}, {"RegisterClassExA", (void *)my_register},
		{"CreateWindowExA", (void *)my_create}, {"ShowWindow", (void *)my_show}, {"PeekMessageA", (void *)my_peek},
		{"DispatchMessageA", (void *)my_dispatch}, {"DefWindowProcA", (void *)my_default},
		{"AdjustWindowRectEx", (void *)my_adjust}, {"SetWindowPos", (void *)my_place}, {"GetDC", (void *)my_dc},
		{"ReleaseDC", (void *)my_release}, {"LoadCursorA", (void *)my_cursor}, {"LoadIconA", (void *)my_icon},
		{"ClipCursor", (void *)my_clip},
		{"GetClipCursor", (void *)my_clip_now}, {"GetClientRect", (void *)my_client}, {"ClientToScreen", (void *)my_to_screen},
		{"ShowCursor", (void *)my_show_cursor}, {"GetFocus", (void *)my_focus}, {"RegisterRawInputDevices", (void *)my_raw},
		{"GetRawInputData", (void *)my_raw_data}, {"StretchDIBits", (void *)my_stretch},
		{"SetStretchBltMode", (void *)my_stretch_mode}, {"SetWindowLongA", (void *)my_set_long},
		{"GetWindowRect", (void *)my_window_rect}, {"MonitorFromWindow", (void *)my_monitor_of},
		{"GetMonitorInfoA", (void *)my_monitor_info}, {"PatBlt", (void *)my_fill}, {"GetSystemMetrics", (void *)my_metric},
		{"SystemParametersInfoA", (void *)my_parameter}, {"GetDesktopWindow", (void *)my_desktop},
		{"IsIconic", (void *)my_iconic}, {"GetTickCount64", (void *)my_ticks}, {"GetWindowPlacement", (void *)my_get_placement},
		{"SetWindowPlacement", (void *)my_set_placement}, {"GetMessageA", (void *)my_wait}, {"PostMessageA", (void *)my_post},
		{"SendMessageTimeoutA", (void *)my_send}, {"SetTimer", (void *)my_timer}, {"GetKeyState", (void *)my_key_now},
		{"SetWindowTextA", (void *)my_title},
		{"SetProcessDpiAwarenessContext", (void *)my_aware}, {"GetDpiForWindow", (void *)my_density},
		{"GetDpiForSystem", (void *)my_first_density}, {"AdjustWindowRectExForDpi", (void *)my_adjust_for},
		{"GetQueueStatus", (void *)my_queue_status}, {"SetThreadExecutionState", (void *)my_execution_state},
		{"SetProcessDPIAware", (void *)my_plain_aware}, {"DisableProcessWindowsGhosting", (void *)my_no_ghost},
		{"ImmDisableIME", (void *)my_no_editor},
		{"GetConsoleWindow", (void *)my_text_window}, {"GetForegroundWindow", (void *)my_front},
		{"SetForegroundWindow", (void *)my_to_front}, {"SetCursorPos", (void *)my_put_pointer}};
	size_t i;
	if (strcmp(name, "wine_get_version") == 0)
		return wine.on ? (void *)my_wine_version : NULL;
	for (i = 0; i < sizeof(calls) / sizeof(calls[0]); i++)
		if (strcmp(calls[i].name, name) == 0)
			return calls[i].call;
	return NULL;
}

/* ---- the runtime's side: what the game reads ---- */

/* the keyboard and the mouse as a gamepad, as far as the rules look at it */
static struct
{
	unsigned char analog[8];
	int left_y;
	unsigned buttons;
} pad;
static int pad_read = 1; /* since the last state was given */
static void (PORT_HOST_CALL *before_read)(int port);
static pthread_mutex_t pad_lock = PTHREAD_MUTEX_INITIALIZER;

int PORT_HOST_CALL port_gamepad_claim(void)
{
	return 0;
}
void PORT_HOST_CALL port_gamepad_connect(int port)
{
}
int PORT_HOST_CALL port_gamepad_script_port(void)
{
	return -1;
}
void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8], short left_x,
	short left_y, short right_x, short right_y)
{
	pthread_mutex_lock(&pad_lock);
	memcpy(pad.analog, analog, 8);
	pad.buttons = buttons;
	pad.left_y = left_y;
	pad_read = 0;
	pthread_mutex_unlock(&pad_lock);
}
int PORT_HOST_CALL port_gamepad_state_read(int port)
{
	int read;
	pthread_mutex_lock(&pad_lock);
	read = pad_read;
	pthread_mutex_unlock(&pad_lock);
	return read;
}
void PORT_HOST_CALL port_gamepad_beside(int port, unsigned short buttons, const unsigned char analog[8], short left_x,
	short left_y, short right_x, short right_y)
{
	port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
}
int PORT_HOST_CALL port_gamepad_beside_there(int port)
{
	return 1;
}
void PORT_HOST_CALL port_gamepad_port_calls(int port, void (PORT_HOST_CALL *before)(int port))
{
	before_read = before;
}
static unsigned interrupts;
void PORT_HOST_CALL port_host_interrupt(void)
{
	interrupts++;
}
int PORT_HOST_CALL port_host_fault_stack(void)
{
	return 1;
}

/* ---- the player ---- */

#include "window_test_walk_steps.h"

static int broken_rules;
enum { WALK_ON, JUMP, SLOW, OTHER_SHIFT, CROUCH, START, KEYS };
static const struct
{
	unsigned key, side; /* the system's numbers: as messages have it, and of the key by its side */
	unsigned scan;
	const char *name;
} key[KEYS] = {{'W', 'W', W_SCAN, "W"}, {SPACE, SPACE, SPACE_SCAN, "space"},
	{SHIFT, LEFT_SHIFT, LEFT_SHIFT_SCAN, "left shift"}, {SHIFT, RIGHT_SHIFT, RIGHT_SHIFT_SCAN, "right shift"},
	{CONTROL, LEFT_CONTROL, LEFT_CONTROL_SCAN, "left control"}, {ESCAPE, ESCAPE, ESCAPE_SCAN, "escape"}};
static int down[KEYS]; /* on the keyboard */
static int want[KEYS], want_shot; /* the game should have it */
static int wide, high; /* the window's inside as the player made it, at the usual density */

static void nothing_wanted(void)
{
	memset(want, 0, sizeof(want));
	want_shot = 0;
}

/* Give focus to the window when on is set, or to another program otherwise.
   Notify the window only on a change. Losing focus clears the expected input
   and releases the pointer. */
static void set_focus(int on)
{
	wine.front = wine.focused = on ? THE_WINDOW : ANOTHER_PROGRAM;
	if (pc.focus == on)
		return;
	lock_pc();
	pc.focus = on;
	unlock_pc();
	if (!on)
	{
		nothing_wanted();
		my_clip(NULL); /* the system takes the hold off with the focus */
	}
	tell(on ? PORT_SYSTEM_SET_FOCUS : PORT_SYSTEM_KILL_FOCUS, 0, 0);
}

/* Pack one press or release into the second parameter of a Windows key message. */
static intptr_t key_message_parameter(unsigned scan, int pressed)
{
	const unsigned repeat_count = 1, previously_down = 1u << 30, release = 1u << 31;
	return (intptr_t)((scan << 16) | repeat_count | (pressed ? 0 : previously_down | release));
}

/* A key pressed or let go, as the system hands it on: to its own shortcut (control with escape),
   or to the window with the focus. That one hears nothing of the first of two shift keys that is
   let go. */
static void press(int which, int on)
{
	const int other = which == SLOW ? OTHER_SHIFT : which == OTHER_SHIFT ? SLOW : -1;
	down[which] = on;
	lock_pc();
	pc.keys[key[which].side] = on;
	unlock_pc();
	if (which == START && on && down[CROUCH])
	{
		did("control and escape: the start menu");
		set_focus(0);
		return;
	}
	want[which] = on && pc.focus && !pc.looping;
	if (!pc.focus || (!on && other >= 0 && down[other]))
		return;
	tell(on ? PORT_SYSTEM_KEY_DOWN : PORT_SYSTEM_KEY_UP, key[which].key, key_message_parameter(key[which].scan, on));
}

/* What GNOME does when it comes to a frame that it was asked for: it hides the window until the frame is there, gives the
   focus to the window that was used last before it, and forgets that the window was maximized. Wine takes the hidden
   window for minimized. If the desktop gives another program focus, Wine puts that program in front.
   Showing the game's window again leaves the foreground window unchanged. */
static void desktop_makes_frame(void)
{
	if (pc.minimized)
		return;
	wine.frame_due = 0;
	if (wine.focused != ANOTHER_PROGRAM)
	{
		wine.focused = wine.keeper_shown ? THE_FOCUS_KEEPER : ANOTHER_PROGRAM;
		if (!wine.keeper_shown)
			make_front(ANOTHER_PROGRAM);
	}
	pc.minimized = 1;
	tell(PORT_SYSTEM_SIZE, SIZE_MINIMIZED, 0);
	pc.minimized = 0;
	if (pc.style & MAXIMIZED)
		restore();
	else
		placed(1);
}

/* Present eleven frames and simulate a gamepad read after each one.
   If the window has its own thread, post a timer message after each read
   and wait until that thread has emptied its queue. */
static void run_frames(void)
{
	static unsigned char pixels[640 * 480 * 4];
	int i;
	for (i = 0; i < 11; i++)
	{
		if (wine.frame_due && (int32_t)(ticks - wine.frame_at) >= 0)
			desktop_makes_frame();
		port_window_present(pixels, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
		if (before_read)
			before_read(0);
		pthread_mutex_lock(&pad_lock);
		pad_read = 1;
		pthread_mutex_unlock(&pad_lock);
		if (!port_system_threaded)
			continue;
		my_post(THE_WINDOW, PORT_SYSTEM_TIMER, 1, 0);
		pthread_mutex_lock(&queue.lock);
		while (queue.count || queue.sent || !queue.waiting)
			pthread_cond_wait(&queue.told, &queue.lock);
		pthread_mutex_unlock(&queue.lock);
	}
}

/* ---- the rules ---- */

/* Print the broken rule, the PC state and the last steps. Return 0 so the check fails. */
static int broken(const char *rule)
{
	printf("step %d: %s\n  focus %d minimized %d held %d full screen %d style %08x at %d,%d-%d,%d density %u pointer in "
		"%d,%d-%d,%d shown %d\n", step_number, rule, pc.focus, pc.minimized, pc.looping, port_window.fullscreen, pc.style,
		pc.at.left, pc.at.top, pc.at.right, pc.at.bottom, pc.density, pc.room.left, pc.room.top, pc.room.right,
		pc.room.bottom, pc.cursor);
	print_trail();
	broken_rules++;
	return 0;
}

#include "window_test_walk_pad.h"

/* Return 1 if the gamepad matches the input the game should see.
   Losing focus or starting a move or resize clears the expected input,
   even for keys still down. With W down, a positive push below 32000
   counts as walking. */
static int input_rules(void)
{
	return check_walk_pad(want, want_shot, want[SLOW] ?
		"the walk key is held and the game runs" : "the walk key is up and the game walks slowly");
}

/* Return 1 if the pointer keeps its rules, or report the first broken one and return 0.
   Check for a hidden pointer held inside a focused window when it has an inside,
   is not minimized or being dragged or resized, and the left button is up.
   Without focus or during a drag or resize the pointer has the whole desktop. */
static int pointer_rules(void)
{
	const rect_t all = desktop();
	rect_t inside;
	const int has_inside = port_system_inside(&inside);
	if (pc.room_was_none)
		return broken("the pointer was given no room at all");
	if (!pc.focus && pc.cursor != 0)
		return broken("the pointer is hidden without the focus");
	if (!pc.focus && !port_system_same(&pc.room, &all))
		return broken("the pointer is held without the focus");
	if (pc.looping && !port_system_same(&pc.room, &all))
		return broken("the window is held by its title bar and the pointer is not free");
	if (pc.focus && !pc.looping && !pc.left && has_inside && !pc.minimized)
	{
		if (!port_system_same(&pc.room, &inside))
			return broken("the pointer is not held in the window's inside with the focus");
		if (pc.cursor != -1)
			return broken("the pointer is shown with the focus");
	}
	return 1;
}

/* Return 1 if the window keeps its rules, or report the first broken one and return 0.
   The window lies on a display and has the size that the player gave it, and full screen covers
   its display. A minimized window is not looked at. The size is not looked at while the window is
   maximized or held by its title bar or a border. The size is counted to the eye: a way to another
   density and back cuts it to whole pixels, so it may be off by a few. */
#define SIZE_SLACK 8
static int window_rules(void)
{
	rect_t inside;
	if (pc.minimized)
		return 1;
	if (port_window.fullscreen)
		return port_system_same(&pc.at, &displays[display_of(&pc.at, 1)].whole) ||
			broken("full screen does not cover its display");
	if (!titled())
		return broken("the window has no frame");
	if (display_of(&pc.at, 0) < 0)
		return broken("the window is on no display");
	if (pc.style & MAXIMIZED || pc.looping)
		return 1;
	my_client(THE_WINDOW, &inside);
	if (abs(inside.right - pixels_at_density(wide, pc.density, USUAL)) > SIZE_SLACK ||
		abs(inside.bottom - pixels_at_density(high, pc.density, USUAL)) > SIZE_SLACK)
	{
		char text[160];
		snprintf(text, sizeof(text), "the window's inside is %d x %d at density %u, the player gave it %d x %d at %u", inside.right,
			inside.bottom, pc.density, wide, high, USUAL);
		return broken(text);
	}
	return 1;
}

/* The desktop is done with the frame, and the window with what it does because of that. */
static int wine_is_done(void)
{
	return !wine.frame_due && !wine.keeper_shown && !port_system_maximize.wanted;
}

static int wine_rules(void)
{
	if (wine.focused != (pc.focus ? THE_WINDOW : ANOTHER_PROGRAM))
		return broken("the desktop's focus is not where the player is");
	if (!pc.minimized && titled() && ((pc.style & MAXIMIZED) != 0) != wine.maximized)
		return broken(wine.maximized ? "the window is not maximized any more" : "the window is maximized");
	return 1;
}

static int rules(void)
{
	if (wine.on && !wine_is_done())
		return 1;
	if (wine.on && !wine_rules())
		return 0;
	return pointer_rules() && input_rules() && window_rules() &&
		((!queue.late && !queue.full) || broken("a call between the two threads was not answered"));
}

/* ---- the steps ---- */

/* the title bar or a border held: the system's own loop */
static void loop_begins(void)
{
	nothing_wanted();
	pc.looping = 1;
	tell(PORT_SYSTEM_MOVE_BEGINS, 0, 0);
}
static void loop_ends(void)
{
	pc.looping = 0;
	nothing_wanted();
	tell(PORT_SYSTEM_MOVE_ENDS, 0, 0);
}

/* Drag the window by its title bar and check the rules while the player holds it. */
static void drag(void)
{
	int x = pick(3000) - 100;
	const int y = pick(600), width = pc.at.right - pc.at.left, height = pc.at.bottom - pc.at.top;
	if (!displays[1].there && x > 1100)
		x = 1100; /* leave 180 pixels of display from the left edge of the window */
	did("dragged by its title bar to %d, %d", x, y);
	pc.left = 1;
	if (!pc.focus)
	{
		tell(PORT_SYSTEM_MOUSE_ACTIVATE, 0, 2 | PORT_SYSTEM_LEFT_DOWN << 16); /* 2: on the title bar */
		set_focus(1);
	}
	loop_begins();
	run_frames();
	if (!rules())
		return;
	lock_pc();
	pc.at.left = x;
	pc.at.top = y;
	pc.at.right = x + width;
	pc.at.bottom = y + height;
	pc.normal = pc.at;
	unlock_pc();
	placed(0);
	pc.normal = pc.at;
	loop_ends();
	pc.left = 0;
}

/* Resize the window by its border and remember its new inside size at the usual density. */
static void size_by_border(void)
{
	const int width = 200 + pick(900), height = 200 + pick(600);
	rect_t inside;
	did("sized by its border to %d x %d", width, height);
	set_focus(1);
	loop_begins();
	lock_pc();
	pc.at.right = pc.at.left + width;
	pc.at.bottom = pc.at.top + height;
	pc.normal = pc.at;
	unlock_pc();
	placed(1);
	loop_ends();
	my_client(THE_WINDOW, &inside);
	wide = pixels_at_density(inside.right, USUAL, pc.density);
	high = pixels_at_density(inside.bottom, USUAL, pc.density);
}

/* Disconnect the second display and move the window to the first if
   no part of it overlaps that display. Also move a window maximized
   on the second display, even if its frame overlaps the first.
   Give the pointer the whole first display if its room extends past that display's right edge. */
static void unplug(void)
{
	/* A maximized frame on the second display can extend onto the first.
	   This cutoff lies between the two maximized windows' left edges. */
	enum { MAXIMIZED_LEFT_CUTOFF = 1000 };
	int moved;
	lock_pc();
	displays[1].there = 0;
	moved = display_of(&pc.at, 0) < 0 || (pc.style & MAXIMIZED && pc.at.left > MAXIMIZED_LEFT_CUTOFF);
	if (moved && titled() && pc.style & MAXIMIZED)
	{
		resize_for_density(&pc.normal, USUAL, pc.density);
		pc.at = displays[0].work;
		on_a_display(&pc.normal);
		unlock_pc();
		maximize();
		lock_pc();
	}
	else if (moved)
	{
		const int width = pc.at.right - pc.at.left, height = pc.at.bottom - pc.at.top;
		pc.at.left = pc.at.top = 60;
		pc.at.right = 60 + width;
		pc.at.bottom = 60 + height;
		if (titled())
			pc.normal = pc.at;
	}
	if (pc.room.right > displays[0].whole.right)
		pc.room = displays[0].whole;
	unlock_pc();
}

static void plug_in(void)
{
	lock_pc();
	displays[1].there = 1;
	if (!pc.focus || port_system_same(&pc.room, &displays[0].whole))
		pc.room = desktop();
	unlock_pc();
}

/* Minimize the window and move the focus away. */
static void minimize_window(void)
{
	did("minimized");
	pc.minimized = 1;
	tell(PORT_SYSTEM_SIZE, SIZE_MINIMIZED, 0);
	set_focus(0);
}

/* Show the minimized window on an available display and give it the focus. */
static void show_minimized_window(void)
{
	did("shown again");
	if (!pc.minimized)
		return;
	lock_pc();
	pc.minimized = 0;
	if (titled() && !(pc.style & MAXIMIZED))
		apply_restore_rect();
	unlock_pc();
	placed(1);
	set_focus(1);
}

/* Send both F11 messages if the window can take the key. */
static void press_fullscreen_key(void)
{
	did("the full-screen key");
	if (!pc.focus || pc.minimized)
		return;
	tell(PORT_SYSTEM_KEY_DOWN, F11, key_message_parameter(F11_SCAN, 1));
	tell(PORT_SYSTEM_KEY_UP, F11, key_message_parameter(F11_SCAN, 0));
}

/* Maximize or restore when the title bar is available and Wine has settled. */
static void click_maximize_button(void)
{
	did("the maximize button");
	if (pc.minimized || !titled() || !wine_is_done())
		return;
	wine.maximized = !(pc.style & MAXIMIZED);
	if (wine.maximized)
		maximize();
	else
		restore();
}

/* Plug or unplug the second display on one attempt in three and tell the window. */
static void try_display_change(void)
{
	if (pick(3))
	{
		did("nothing");
		return;
	}
	did(displays[1].there ? "the second display unplugged" : "the second display plugged in");
	if (displays[1].there)
		unplug();
	else
		plug_in();
	if (!pc.minimized)
		placed(0); /* perhaps on the other display now, with its density */
	tell(PORT_SYSTEM_DISPLAY_CHANGE, TEST_BITS_PER_PIXEL, 0);
}

/* Press or release the left mouse button if the window can take the click. */
static void toggle_left_button(void)
{
	if (pc.minimized || !pc.focus)
	{
		did("no click");
		return;
	}
	pc.left = want_shot = !pc.left;
	did("the left button %s", pc.left ? "down" : "up");
	tell(pc.left ? PORT_SYSTEM_LEFT_DOWN : PORT_SYSTEM_LEFT_UP, 0, 0);
}

/* Pick a key and press it if it is up or release it if it is down. */
static void toggle_random_key(void)
{
	const int which = pick(KEYS);
	did("%s %s", key[which].name, down[which] ? "up" : "down");
	press(which, !down[which]);
}

/* Pick one action for the player and release the mouse button if the window lacks focus. */
static void step(void)
{
	const int cannot_drag_or_size = pc.minimized || pc.style & MAXIMIZED || !titled();
	switch (pick(24))
	{
	case 0:
		did("away to another program");
		set_focus(0);
		break;
	case 1:
	case 2:
		did("back to the window");
		if (!pc.minimized)
			set_focus(1);
		break;
	case 3:
		minimize_window();
		break;
	case 4:
	case 5:
		show_minimized_window();
		break;
	case 6:
	case 7:
		press_fullscreen_key();
		break;
	case 8:
		click_maximize_button();
		break;
	case 9:
		if (cannot_drag_or_size)
			did("no drag");
		else
			drag();
		break;
	case 10:
		if (cannot_drag_or_size)
			did("no sizing");
		else
			size_by_border();
		break;
	case 11:
		try_display_change();
		break;
	case 12:
		did("another program takes the pointer's hold off");
		my_clip(NULL);
		break;
	case 13:
		did("nothing");
		break;
	case 14:
		toggle_left_button();
		break;
	default:
		toggle_random_key();
		break;
	}
	if (!pc.focus)
		pc.left = 0; /* a button held as the focus goes comes up elsewhere */
}

static void check_keys(const char *what, int passed)
{
	printf("%s keys %s\n", passed ? "PASS" : "FAIL", what);
	broken_rules += !passed;
}

static void shift_checks(void)
{
	enum { together, late_release, late_state };
	static const struct
	{
		int first, last, timing;
		const char *what;
	} cases[] = {
		{SLOW, OTHER_SHIFT, together, "releasing left then right before the next poll restores full speed"},
		{OTHER_SHIFT, SLOW, together, "releasing right then left before the next poll releases X too"},
		{SLOW, OTHER_SHIFT, late_release, "a poll can see both keys up before the last message"},
		{SLOW, OTHER_SHIFT, late_state, "a poll can confirm a Shift press after the message"}
	};
	enum { pad_x = 2 };
	setenv("HALO2_PORT_WINDOW_MAP", "x:rshift", 1);
	run_frames();
	press(WALK_ON, 1);
	for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		if (cases[i].timing == late_state)
		{
			press(OTHER_SHIFT, 1);
			tell(PORT_SYSTEM_KEY_DOWN, SHIFT, key_message_parameter(LEFT_SHIFT_SCAN, 1));
			lock_pc();
			pc.keys[LEFT_SHIFT] = 1;
			unlock_pc();
		}
		else
		{
			press(SLOW, 1);
			press(OTHER_SHIFT, 1);
		}
		run_frames();
		check_keys("both Shifts walk and press X", pad.left_y > 0 && pad.left_y < 32767 && pad.analog[pad_x]);
		press(cases[i].first, 0);
		if (cases[i].timing == late_release)
		{
			lock_pc();
			pc.keys[key[cases[i].last].side] = 0;
			unlock_pc();
		}
		else
			press(cases[i].last, 0);
		run_frames();
		check_keys(cases[i].what, pad.left_y == 32767 && !pad.analog[pad_x]);
		if (cases[i].timing == late_release)
			press(cases[i].last, 0);
	}

	/* Posted messages leave the system's key state alone. */
	tell(PORT_SYSTEM_KEY_DOWN, SHIFT, key_message_parameter(LEFT_SHIFT_SCAN, 1));
	tell(PORT_SYSTEM_KEY_DOWN, SHIFT, key_message_parameter(RIGHT_SHIFT_SCAN, 1));
	tell(PORT_SYSTEM_KEY_UP, SHIFT, key_message_parameter(RIGHT_SHIFT_SCAN, 0));
	run_frames();
	check_keys("a posted left Shift waits for its release", pad.left_y > 0 && pad.left_y < 32767 && !pad.analog[pad_x]);
	tell(PORT_SYSTEM_KEY_UP, SHIFT, key_message_parameter(LEFT_SHIFT_SCAN, 0));
	run_frames();
	check_keys("the posted release ends the walk", pad.left_y == 32767);
}

static void print_screen_checks(const char *mode)
{
	enum { print_screen = 0x2c, scan = 0x137, alt_scan = 0x54, alt_context = 1 << 29 };
	static const struct
	{
		int alt, paired, looping;
		const char *what;
	} cases[] = {
		{0, 0, 0, "Print Screen with only a release counts once"},
		{1, 0, 0, "Alt and Print Screen with only a release count once"},
		{0, 1, 0, "a Print Screen press with its release counts once"},
		{0, 0, 1, "a Print Screen release during a move does nothing"}
	};
	const int full = !strcmp(mode, "fullscreen"), look = !strcmp(mode, "look");
	if (full)
		setenv("HALO2_PORT_WINDOW_FULLSCREEN_KEY", "printscreen", 1);
	else if (look)
		setenv("HALO2_PORT_LOOK_KEY", "printscreen", 1);
	else
		setenv("HALO2_PORT_WINDOW_MAP", "a:printscreen", 1);
	run_frames();
	for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		const int was_full = port_window.fullscreen, tap = !cases[i].looping;
		const unsigned looks = port_window_look_presses();
		if (cases[i].looping)
			loop_begins();
		if (cases[i].paired)
			tell(PORT_SYSTEM_KEY_DOWN, print_screen, key_message_parameter(scan, 1));
		if (cases[i].alt)
			tell(PORT_SYSTEM_ALT_KEY_UP, print_screen, key_message_parameter(alt_scan, 0) | alt_context);
		else
			tell(PORT_SYSTEM_KEY_UP, print_screen, key_message_parameter(scan, 0));
		before_read(0);
		const int acted = port_window.fullscreen == (full && tap ? !was_full : was_full) &&
			port_window_look_presses() == looks + (look && tap) && pad.analog[PAD_A] == (!full && !look && tap ? 255 : 0);
		before_read(0);
		const int quiet = !pad.analog[PAD_A];
		before_read(0);
		check_keys(cases[i].what, acted && quiet && !pad.analog[PAD_A]);
		if (cases[i].looping)
			loop_ends();
	}
}

int main(int count, char **words)
{
	const int steps = count > 2 ? atoi(words[2]) : 1000;
	rect_t inside;
	setvbuf(stdout, NULL, _IOLBF, 0); /* with v, each step appears even if the run stops early */
	seed = count > 1 ? (unsigned)atoi(words[1]) : 1;
	wine.on = count > 3 && strcmp(words[3], "wine") == 0;
	wine_seed = seed;
	every_step = count > 3 + wine.on;
	setenv("HALO2_PORT_WINDOW", "1", 1);
	pc.helps[0] = 0x1fe; /* as on a PC where nobody changed them */
	pc.helps[1] = 0x1e;
	pc.helps[2] = 0x7e;
	pc.room = desktop();
	if (count == 3 && strcmp(words[1], "keys") == 0)
	{
		if (!strcmp(words[2], "shifts"))
			shift_checks();
		else
			print_screen_checks(words[2]);
		printf("done %d\n", broken_rules);
		return broken_rules != 0;
	}
	did("the window opens");
	run_frames();
	my_client(THE_WINDOW, &inside);
	wide = inside.right;
	high = inside.bottom;
	rules();
	while (step_number < steps && !broken_rules)
	{
		step_number++;
		step();
		if (broken_rules)
			break;
		run_frames();
		rules();
	}
	printf("%s walk seed %s: %d steps, %s\n", broken_rules ? "FAIL" : "PASS", count > 1 ? words[1] : "1", step_number,
		broken_rules ? "a rule broken" : "no rule broken");
	printf("done %d\n", broken_rules);
	return broken_rules != 0;
}
