/* port/window/window_test_system.c: checks of the window's Windows backend
   (window_system.c) on Linux, with no Windows and no Wine: the backend's own
   file is built into this program, and its system calls are answered here by
   a small made-up window system, which does what Windows's public
   documentation says of the few things the checks are about: a window that
   is maximised and keeps the place it had before (its placement), the style
   and the place set together at a switch to full screen, a window with no
   inside, and the pointer's room. So each of them is the same at every run,
   and can be failed or taken away. What the backend tells the window's
   common part (window.c) is only noted here, and the mouse is captured and
   let go with the focus as window.c does it. Prints "PASS <part> <what>" or
   "FAIL <part> <what>" (test.py runs it).

   The words: "all", "no-placement" (the system lacks the two calls of a
   window's placement) or "refused" (it refuses to set one), then how the
   window takes its messages, as HALO2_PORT_WINDOW_THREAD says it (0, 1,
   wait): with a thread of its own (round 306 of the runtime's lane) the
   made-up system has a queue, from which that thread alone is served, and
   an answer waited for that never comes fails the check. "busy" instead of
   the first word: frames, titles and switches on this thread while the
   window's own takes the player's messages, for the compiler's race
   detector. */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

/* the host's number of a thread, which on Windows its header gives */
static unsigned long port_host_thread_id(void)
{
	return (unsigned long)syscall(SYS_gettid);
}

/* the backend's file as on Windows, its libraries and their calls ours */
static void *made_up_open(const char *name, int flags);
static void *made_up_call(void *library, const char *name);
static int made_up_close(void *library);
#define dlopen made_up_open
#define dlsym made_up_call
#define dlclose made_up_close
#define _WIN32 1
#include "window_system.c"
#undef _WIN32

static int failures;

static void check(const char *part, const char *what, int passed)
{
	printf("%s %s %s\n", passed ? "PASS" : "FAIL", part, what);
	failures += !passed;
}

/* ---- the made-up system: one display, 1280 x 1024, its lowest 40 rows the
   task bar's; a window's frame 8 wide, 31 at the top; one window ---- */

#define FRAME 8
#define FRAME_TOP 31
#define MAXIMISED_STYLE 0x01000000u
#define THE_WINDOW ((void *)(uintptr_t)0x10)
#define THE_DISPLAY ((void *)(uintptr_t)0x20)

static const struct port_system_rect display_place = {0, 0, 1280, 1024}, work_place = {0, 0, 1280, 984};
static struct
{
	intptr_t (PORT_SYSTEM_CALL *procedure)(void *, uint32_t, uintptr_t, intptr_t);
	uint32_t style;
	struct port_system_rect at, normal, room; /* the window; its place when not maximised; the pointer's room */
	int minimised, cursor, no_inside;
	unsigned long clips;
	int clipped_to_nothing; /* a room of no size was asked for */
	const char *lacks[2];   /* the calls the system lacks */
	int refuse_placement;
	int left_held;          /* the mouse's left button is down */
	unsigned long pictures; /* frames that reached the window */
} made_up;
/* held for as long as made_up is read or written, never while the
   backend's procedure is called */
static pthread_mutex_t made_up_lock = PTHREAD_MUTEX_INITIALIZER;

/* ---- the message queue of the thread that opened the window ---- */

struct sent
{
	uint32_t message;
	uintptr_t wparam;
	intptr_t lparam, answer;
	int done;
	struct sent *next;
};
#define QUEUE_ROOM 256
static struct
{
	pthread_mutex_t lock;
	pthread_cond_t told;
	struct port_system_message posted[QUEUE_ROOM];
	int count, waiting; /* waiting: that thread stands in its wait for a message */
	struct sent *sent, **sent_end;
	unsigned long owner, late, full;
	uint32_t timer; /* asked for, in milliseconds */
} queue = {.lock = PTHREAD_MUTEX_INITIALIZER, .told = PTHREAD_COND_INITIALIZER};

/* the messages sent by other threads, handled inside any look at the queue
   (its lock held, let go for each) */
static void run_sent(void)
{
	while (queue.sent)
	{
		struct sent *one = queue.sent;
		queue.sent = one->next;
		if (!queue.sent)
			queue.sent_end = NULL;
		pthread_mutex_unlock(&queue.lock);
		one->answer = made_up.procedure(THE_WINDOW, one->message, one->wparam, one->lparam);
		pthread_mutex_lock(&queue.lock);
		one->done = 1;
		pthread_cond_broadcast(&queue.told);
	}
}

/* the first posted message from first to last (both 0: any) */
static int take_posted(struct port_system_message *message, uint32_t first, uint32_t last, int remove)
{
	int i;
	for (i = 0; i < queue.count; i++)
		if ((!first && !last) || (queue.posted[i].message >= first && queue.posted[i].message <= last))
		{
			*message = queue.posted[i];
			if (remove)
			{
				queue.count--;
				memmove(&queue.posted[i], &queue.posted[i + 1], (size_t)(queue.count - i) * sizeof(queue.posted[0]));
			}
			return 1;
		}
	return 0;
}

static int PORT_SYSTEM_CALL my_wait(struct port_system_message *message, void *window, uint32_t first, uint32_t last)
{
	pthread_mutex_lock(&queue.lock);
	for (;;)
	{
		run_sent();
		if (take_posted(message, first, last, 1))
			break;
		queue.waiting = 1;
		pthread_cond_broadcast(&queue.told);
		pthread_cond_wait(&queue.told, &queue.lock);
		queue.waiting = 0;
	}
	pthread_mutex_unlock(&queue.lock);
	return 1;
}
static int PORT_SYSTEM_CALL my_post(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	int posted;
	pthread_mutex_lock(&queue.lock);
	posted = queue.count < QUEUE_ROOM;
	if (posted)
	{
		struct port_system_message *one = &queue.posted[queue.count++];
		memset(one, 0, sizeof(*one));
		one->window = window;
		one->message = message;
		one->wparam = wparam;
		one->lparam = lparam;
	}
	else
		queue.full++;
	pthread_cond_broadcast(&queue.told);
	pthread_mutex_unlock(&queue.lock);
	return posted;
}
static intptr_t PORT_SYSTEM_CALL my_send(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam, uint32_t how,
	uint32_t milliseconds, uintptr_t *result)
{
	struct sent *one;
	struct timespec until;
	int late = 0;
	if (port_host_thread_id() == queue.owner)
	{
		*result = (uintptr_t)made_up.procedure(window, message, wparam, lparam);
		return 1;
	}
	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_sec += milliseconds / 1000 + 8; /* a busy host is not the window's fault */
	one = (struct sent *)calloc(1, sizeof(*one));
	one->message = message;
	one->wparam = wparam;
	one->lparam = lparam;
	pthread_mutex_lock(&queue.lock);
	if (queue.sent)
		*queue.sent_end = one;
	else
		queue.sent = one;
	queue.sent_end = &one->next;
	pthread_cond_broadcast(&queue.told);
	while (!one->done && !late)
		late = pthread_cond_timedwait(&queue.told, &queue.lock, &until) != 0;
	queue.late += (unsigned long)(!one->done);
	*result = (uintptr_t)one->answer;
	late = !one->done;
	pthread_mutex_unlock(&queue.lock);
	if (!late)
		free(one);
	return !late;
}
static uintptr_t PORT_SYSTEM_CALL my_timer(void *window, uintptr_t number, uint32_t milliseconds, void *routine)
{
	pthread_mutex_lock(&queue.lock);
	queue.timer = milliseconds;
	pthread_mutex_unlock(&queue.lock);
	return 1;
}

/* a message of the player's or the system's, handled when this returns */
static void tell(uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	uintptr_t answer;
	my_send(THE_WINDOW, message, wparam, lparam, 0, 2000, &answer);
}

static int is_empty(const struct port_system_rect *rect)
{
	return rect->right <= rect->left || rect->bottom <= rect->top;
}

/* the size message a change of the window's size brings */
static void tell_size(void)
{
	uintptr_t kind;
	pthread_mutex_lock(&made_up_lock);
	kind = made_up.minimised ? 1 : made_up.style & MAXIMISED_STYLE ? 2 : 0;
	pthread_mutex_unlock(&made_up_lock);
	tell(PORT_SYSTEM_SIZE, kind, 0);
}

static void *PORT_SYSTEM_CALL my_module(const char *name)
{
	return (void *)(uintptr_t)1;
}
static uint16_t PORT_SYSTEM_CALL my_register(const struct port_system_class *window_class)
{
	made_up.procedure = window_class->procedure;
	return 1;
}
static void *PORT_SYSTEM_CALL my_create(uint32_t extended, const char *class_name, const char *title, uint32_t style,
	int x, int y, int width, int height, void *parent, void *menu, void *instance, void *parameter)
{
	const struct port_system_rect at = {x, y, x + width, y + height};
	queue.owner = port_host_thread_id();
	made_up.style = style;
	made_up.at = made_up.normal = at;
	return THE_WINDOW;
}
static int PORT_SYSTEM_CALL my_show(void *window, int how)
{
	return 1;
}
static int PORT_SYSTEM_CALL my_peek(struct port_system_message *message, void *window, uint32_t first, uint32_t last,
	uint32_t remove)
{
	int taken;
	pthread_mutex_lock(&queue.lock);
	run_sent();
	taken = take_posted(message, first, last, (int)(remove & 1u));
	pthread_mutex_unlock(&queue.lock);
	return taken;
}
static intptr_t PORT_SYSTEM_CALL my_dispatch(const struct port_system_message *message)
{
	return made_up.procedure(message->window, message->message, message->wparam, message->lparam);
}
static intptr_t PORT_SYSTEM_CALL my_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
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
	if (!(flags & 2u)) /* not "keep the place" */
	{
		made_up.at.left = x;
		made_up.at.top = y;
	}
	made_up.at.right = made_up.at.left + (flags & 1u ? old.right - old.left : width);
	made_up.at.bottom = made_up.at.top + (flags & 1u ? old.bottom - old.top : height);
	if (!(made_up.style & MAXIMISED_STYLE))
		made_up.normal = made_up.at;
	pthread_mutex_unlock(&made_up_lock);
	tell_size();
	return 1;
}
static void *PORT_SYSTEM_CALL my_dc(void *window)
{
	return (void *)(uintptr_t)3;
}
static int PORT_SYSTEM_CALL my_release(void *window, void *dc)
{
	return 1;
}
static void *PORT_SYSTEM_CALL my_cursor(void *instance, const char *name)
{
	return NULL;
}
static int PORT_SYSTEM_CALL my_clip(const struct port_system_rect *rect)
{
	pthread_mutex_lock(&made_up_lock);
	made_up.clips++;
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
	return (made_up.style & 0x00c00000u) != 0;
}
static int PORT_SYSTEM_CALL my_client(void *window, struct port_system_rect *rect)
{
	if (window != THE_WINDOW)
		return 0;
	memset(rect, 0, sizeof(*rect));
	pthread_mutex_lock(&made_up_lock);
	if (!made_up.minimised)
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
	point->x += made_up.minimised ? -32000 : made_up.at.left + (framed() ? FRAME : 0);
	point->y += made_up.minimised ? -32000 : made_up.at.top + (framed() ? FRAME_TOP : 0);
	pthread_mutex_unlock(&made_up_lock);
	return 1;
}
static int PORT_SYSTEM_CALL my_show_cursor(int show)
{
	int now;
	pthread_mutex_lock(&made_up_lock);
	now = made_up.cursor += show ? 1 : -1;
	pthread_mutex_unlock(&made_up_lock);
	return now;
}
static void *PORT_SYSTEM_CALL my_focus(void)
{
	return THE_WINDOW;
}
static int PORT_SYSTEM_CALL my_raw(const struct port_system_raw_device *devices, uint32_t count, uint32_t size)
{
	return 1;
}
static uint32_t PORT_SYSTEM_CALL my_raw_data(void *input, uint32_t command, void *data, uint32_t *size, uint32_t header)
{
	return (uint32_t)-1;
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
static int PORT_SYSTEM_CALL my_stretch_mode(void *dc, int mode)
{
	return 1;
}
static int32_t PORT_SYSTEM_CALL my_set_long(void *window, int index, int32_t value)
{
	int32_t before;
	pthread_mutex_lock(&made_up_lock);
	before = (int32_t)made_up.style;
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
static int on_display(const struct port_system_rect *rect)
{
	return rect->left < display_place.right && rect->right > display_place.left && rect->top < display_place.bottom &&
		rect->bottom > display_place.top;
}
static void *PORT_SYSTEM_CALL my_monitor_of(void *window, uint32_t flags)
{
	int there;
	pthread_mutex_lock(&made_up_lock);
	there = flags != 0 || on_display(&made_up.at);
	pthread_mutex_unlock(&made_up_lock);
	return there ? THE_DISPLAY : NULL;
}
static int PORT_SYSTEM_CALL my_monitor_info(void *monitor, struct port_system_monitor *info)
{
	info->whole = display_place;
	info->work = work_place;
	return 1;
}
static int PORT_SYSTEM_CALL my_fill(void *dc, int x, int y, int width, int height, uint32_t operation)
{
	return 1;
}
static int PORT_SYSTEM_CALL my_metric(int index)
{
	return index == 0 ? display_place.right : index == 1 ? display_place.bottom : 0;
}
static int PORT_SYSTEM_CALL my_parameter(uint32_t what, uint32_t number, void *value, uint32_t update)
{
	*(struct port_system_rect *)value = work_place;
	return 1;
}
static void *PORT_SYSTEM_CALL my_desktop(void)
{
	return (void *)(uintptr_t)2;
}
static int PORT_SYSTEM_CALL my_iconic(void *window)
{
	int minimised;
	pthread_mutex_lock(&made_up_lock);
	minimised = made_up.minimised;
	pthread_mutex_unlock(&made_up_lock);
	return minimised;
}
static uint32_t PORT_SYSTEM_CALL my_ticks(void)
{
	static uint32_t now; /* every asking half a second later, so nothing the backend spaces out is put off */
	return __atomic_add_fetch(&now, 500, __ATOMIC_RELAXED);
}
static int16_t PORT_SYSTEM_CALL my_key_now(int key)
{
	int held;
	pthread_mutex_lock(&made_up_lock);
	held = key == PORT_SYSTEM_MOUSE_LEFT && made_up.left_held;
	pthread_mutex_unlock(&made_up_lock);
	return held ? (int16_t)0x8000 : 0;
}
static int PORT_SYSTEM_CALL my_title(void *window, const char *text)
{
	return 1;
}

/* a maximised window covers the work area, its frame outside it */
static void maximise(void)
{
	const struct port_system_rect all = {work_place.left - FRAME, work_place.top - FRAME, work_place.right + FRAME,
		work_place.bottom + FRAME};
	pthread_mutex_lock(&made_up_lock);
	made_up.style |= MAXIMISED_STYLE;
	made_up.at = all;
	pthread_mutex_unlock(&made_up_lock);
	tell_size();
}
static void restore(void)
{
	pthread_mutex_lock(&made_up_lock);
	made_up.style &= ~MAXIMISED_STYLE;
	made_up.at = made_up.normal;
	pthread_mutex_unlock(&made_up_lock);
	tell_size();
}
static int PORT_SYSTEM_CALL my_get_placement(void *window, struct port_system_placement *placement)
{
	if (placement->size != 44)
		return 0;
	pthread_mutex_lock(&made_up_lock);
	placement->show = made_up.minimised ? 2 : made_up.style & MAXIMISED_STYLE ? 3 : 1;
	placement->normal = made_up.normal;
	pthread_mutex_unlock(&made_up_lock);
	return 1;
}
static int PORT_SYSTEM_CALL my_set_placement(void *window, const struct port_system_placement *placement)
{
	if (placement->size != 44 || made_up.refuse_placement)
		return 0;
	pthread_mutex_lock(&made_up_lock);
	made_up.normal = placement->normal;
	if (!on_display(&made_up.normal)) /* a place on no display is moved onto one */
	{
		made_up.normal.right -= made_up.normal.left;
		made_up.normal.bottom -= made_up.normal.top;
		made_up.normal.left = made_up.normal.top = 0;
	}
	pthread_mutex_unlock(&made_up_lock);
	if (placement->show == 3)
		maximise();
	else
		restore();
	return 1;
}

static void *made_up_open(const char *name, int flags)
{
	return strcmp(name, "imm32.dll") == 0 ? NULL : (void *)(uintptr_t)1;
}
static int made_up_close(void *library)
{
	return 0;
}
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
		{"ReleaseDC", (void *)my_release}, {"LoadCursorA", (void *)my_cursor}, {"ClipCursor", (void *)my_clip},
		{"GetClipCursor", (void *)my_clip_now}, {"GetClientRect", (void *)my_client},
		{"ClientToScreen", (void *)my_to_screen}, {"ShowCursor", (void *)my_show_cursor}, {"GetFocus", (void *)my_focus},
		{"RegisterRawInputDevices", (void *)my_raw}, {"GetRawInputData", (void *)my_raw_data},
		{"StretchDIBits", (void *)my_stretch}, {"SetStretchBltMode", (void *)my_stretch_mode},
		{"SetWindowLongA", (void *)my_set_long}, {"GetWindowRect", (void *)my_window_rect},
		{"MonitorFromWindow", (void *)my_monitor_of}, {"GetMonitorInfoA", (void *)my_monitor_info},
		{"PatBlt", (void *)my_fill}, {"GetSystemMetrics", (void *)my_metric},
		{"SystemParametersInfoA", (void *)my_parameter}, {"GetDesktopWindow", (void *)my_desktop},
		{"IsIconic", (void *)my_iconic}, {"GetTickCount", (void *)my_ticks},
		{"GetWindowPlacement", (void *)my_get_placement}, {"SetWindowPlacement", (void *)my_set_placement},
		{"GetMessageA", (void *)my_wait}, {"PostMessageA", (void *)my_post}, {"SendMessageTimeoutA", (void *)my_send},
		{"SetTimer", (void *)my_timer}, {"GetAsyncKeyState", (void *)my_key_now},
		{"SetWindowTextA", (void *)my_title}};
	size_t i;
	for (i = 0; i < 2; i++)
		if (made_up.lacks[i] && strcmp(made_up.lacks[i], name) == 0)
			return NULL;
	for (i = 0; i < sizeof(calls) / sizeof(calls[0]); i++)
		if (strcmp(calls[i].name, name) == 0)
			return calls[i].call;
	return NULL; /* the optional ones */
}

/* ---- the window's common part, as far as the backend calls it ---- */

static unsigned long notes, own_threads, loops_begun, loops_ended;
static const char *thread_word = "1";

void port_window_on_event(void) {}
void port_window_on_key(unsigned key, int down) {}
void port_window_on_button(unsigned button, int down) {}
void port_window_on_message_time(unsigned milliseconds) {}
void port_window_on_motion(int dx, int dy) {}
void port_window_on_wheel(int steps) {}
void port_window_on_close(void) {}
void port_window_end(void) {}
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

static int same(const struct port_system_rect *a, const struct port_system_rect *b)
{
	return port_system_same(a, b);
}

/* the events of a later frame: every message posted so far handled, and
   what the window looks after between them (with a thread of its own at
   its timer, which is let come here) */
static void later(void)
{
	const struct port_window_backend *window = &port_window_system_backend;
	window->pump();
	if (port_system_threaded == 1)
	{
		my_post(THE_WINDOW, PORT_SYSTEM_TIMER, 1, 0);
		pthread_mutex_lock(&queue.lock);
		while (queue.count || queue.sent || !queue.waiting)
			pthread_cond_wait(&queue.told, &queue.lock);
		pthread_mutex_unlock(&queue.lock);
	}
}

static int is_held(void)
{
	struct port_system_rect inside;
	return port_system_inside(&inside) && same(&made_up.room, &inside) && made_up.cursor == -1;
}
static int is_free(void)
{
	return same(&made_up.room, &display_place) && !made_up.clipped_to_nothing;
}

/* what the player does to the window */
static void minimise(int on)
{
	pthread_mutex_lock(&made_up_lock);
	made_up.minimised = on;
	pthread_mutex_unlock(&made_up_lock);
	tell_size();
}

/* ---- two threads at once ---- */

static int player_done;
static void *player(void *unused)
{
	static const struct port_system_rect small = {40, 40, 500, 400};
	int i;
	for (i = 0; i < 400; i++)
	{
		if (i % 8 == 0)
			maximise();
		if (i % 8 == 1)
			tell(PORT_SYSTEM_KILL_FOCUS, 0, 0);
		if (i % 8 == 2)
			tell(PORT_SYSTEM_SET_FOCUS, 0, 0);
		if (i % 8 == 3)
			minimise(1);
		if (i % 8 == 4)
			minimise(0);
		if (i % 8 == 5)
			tell(PORT_SYSTEM_MOVE_BEGINS, 0, 0);
		if (i % 8 == 6)
			my_place(THE_WINDOW, NULL, small.left, small.top, small.right - small.left, small.bottom - small.top, 0);
		if (i % 8 == 7)
			tell(PORT_SYSTEM_MOVE_ENDS, 0, 0);
		tell(PORT_SYSTEM_PAINT, 0, 0);
		my_post(THE_WINDOW, PORT_SYSTEM_TIMER, 1, 0);
	}
	__atomic_store_n(&player_done, 1, __ATOMIC_RELEASE);
	return NULL;
}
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
	printf("done %d\n", failures);
	return failures ? 1 : 0;
}

int main(int count, char **words)
{
	const struct port_window_backend *window = &port_window_system_backend;
	const char *mode = count > 1 ? words[1] : "all";
	const int all = strcmp(mode, "all") == 0;
	struct port_system_rect first, largest;
	char why[200] = "";
	unsigned long clips;
	thread_word = count > 2 ? words[2] : "1";
	if (strcmp(mode, "no-placement") == 0)
	{
		made_up.lacks[0] = "GetWindowPlacement";
		made_up.lacks[1] = "SetWindowPlacement";
	}
	made_up.room = display_place;
	if (!window->open(why, sizeof(why)))
	{
		printf("FAIL system the made-up system's window did not open: %s\n", why);
		return 1;
	}
	check("system", "the window is a thread of its own's unless the setting says 0", own_threads ==
		(strcmp(thread_word, "0") != 0) && (queue.owner != port_host_thread_id()) == (strcmp(thread_word, "0") != 0));
	window->pump();
	if (strcmp(mode, "busy") == 0)
		return busy();
	first = made_up.at;

	/* full screen and back, not maximised */
	check("system", "a window not maximised: full screen covers the display", window->fullscreen(1) &&
		same(&made_up.at, &display_place));
	check("system", "and back: its size and place, not maximised", window->fullscreen(0) && same(&made_up.at, &first) &&
		!(made_up.style & MAXIMISED_STYLE) && framed());

	/* maximised by the player, then full screen and back */
	maximise();
	largest = made_up.at;
	check("system", "a maximised window: full screen covers the display", window->fullscreen(1) &&
		same(&made_up.at, &display_place));
	made_up.refuse_placement = strcmp(mode, "refused") == 0;
	window->fullscreen(0);
	check("system", "and back: its size and place", same(&made_up.at, &largest) && framed());
	later();
	check("system", "and still at a later frame", same(&made_up.at, &largest) && framed());
	if (all)
	{
		check("system", "it is maximised again, as the player had it", (made_up.style & MAXIMISED_STYLE) != 0);
		restore();
		check("system", "and its restore button gives the size and place from before it was maximised",
			same(&made_up.at, &first));
		check("system", "a second full screen from there comes back not maximised", window->fullscreen(1) &&
			window->fullscreen(0) && same(&made_up.at, &first) && !(made_up.style & MAXIMISED_STYLE));
	}
	else
		restore();

	/* on a second display, unplugged while the game was in full screen */
	my_place(THE_WINDOW, NULL, 2000, 100, first.right - first.left, first.bottom - first.top, 0);
	check("system", "from a display that has gone: full screen goes to the one left", window->fullscreen(1) &&
		same(&made_up.at, &display_place));
	check("system", "and back: the window has its size, on the display that is left", window->fullscreen(0) &&
		on_display(&made_up.at) && made_up.at.right - made_up.at.left == first.right - first.left &&
		made_up.at.bottom - made_up.at.top == first.bottom - first.top);
	my_place(THE_WINDOW, NULL, 2000, 100, first.right - first.left, first.bottom - first.top, 0);
	made_up.style |= MAXIMISED_STYLE;
	check("system", "a maximised window from a display that has gone: full screen and back leaves it on the one left",
		window->fullscreen(1) && window->fullscreen(0) && on_display(&made_up.at));
	restore();
	check("system", "and so does its restore button", !all || on_display(&made_up.at));
	my_place(THE_WINDOW, NULL, first.left, first.top, first.right - first.left, first.bottom - first.top, 0);

	/* the pointer's room */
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
	minimise(1);
	later();
	check("system", "minimised with the focus: the pointer is free, not thrown to the desktop's corner", is_free());
	minimise(0);
	check("system", "shown again: the pointer is held in its inside again", is_held());

	/* the window held by its title bar, or its menu open: the pointer is
	   the player's for as long, whatever becomes of the window meanwhile */
	made_up.left_held = 1;
	tell(PORT_SYSTEM_MOVE_BEGINS, 0, 0);
	check("system", "held by its title bar: the pointer is free and shown", is_free() && made_up.cursor == 0);
	maximise();
	later();
	check("system", "maximised by that hold (dragged to the display's top): still free", is_free() &&
		made_up.cursor == 0);
	tell(PORT_SYSTEM_MOVE_ENDS, 0, 0);
	later();
	check("system", "the hold ended, the button not up yet: still free", is_free() && made_up.cursor == 0);
	made_up.left_held = 0;
	later();
	check("system", "the button up: the pointer is held in the maximised window's inside", is_held());
	restore();
	check("system", "and in the smaller one's when it is restored", is_held());
	/* the title bar pressed while another program had the focus: the focus
	   comes with the press, inside the hold */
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
	minimise(1);
	tell(PORT_SYSTEM_MENU_ENDS, 0, 0);
	later();
	later();
	check("system", "minimised by its menu: the pointer is free, not thrown to the desktop's corner", is_free());
	minimise(0);
	later();
	check("system", "shown again: held in its inside, and hidden", is_held());
	clips = made_up.clips;
	later();
	later();
	check("system", "and a hold that stands is not asked for again", made_up.clips == clips);
	check("system", "each hold by the title bar and each menu is told once, its beginning and its end", loops_begun == 3 &&
		loops_ended == 3);

	tell(PORT_SYSTEM_KILL_FOCUS, 0, 0);
	check("system", "the focus gone: the pointer free and shown", same(&made_up.room, &display_place) &&
		made_up.cursor == 0);
	check("system", "every call between the two threads was answered in time", queue.late == 0 && queue.full == 0);
	printf("done %d\n", failures);
	return failures ? 1 : 0;
}
