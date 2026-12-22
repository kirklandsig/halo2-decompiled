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
   "FAIL <part> <what>" (test.py runs it). */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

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
} made_up;

static int is_empty(const struct port_system_rect *rect)
{
	return rect->right <= rect->left || rect->bottom <= rect->top;
}

/* the size message a change of the window's size brings */
static void tell_size(void)
{
	made_up.procedure(THE_WINDOW, PORT_SYSTEM_SIZE, made_up.minimised ? 1 : made_up.style & MAXIMISED_STYLE ? 2 : 0, 0);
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
	return 0;
}
static intptr_t PORT_SYSTEM_CALL my_dispatch(const struct port_system_message *message)
{
	return 0;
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
	const struct port_system_rect old = made_up.at;
	if (!(flags & 2u)) /* not "keep the place" */
	{
		made_up.at.left = x;
		made_up.at.top = y;
	}
	made_up.at.right = made_up.at.left + (flags & 1u ? old.right - old.left : width);
	made_up.at.bottom = made_up.at.top + (flags & 1u ? old.bottom - old.top : height);
	if (!(made_up.style & MAXIMISED_STYLE))
		made_up.normal = made_up.at;
	tell_size();
	return 1;
}
static void *PORT_SYSTEM_CALL my_dc(void *window)
{
	return NULL;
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
	made_up.clips++;
	if (rect && is_empty(rect))
		made_up.clipped_to_nothing = 1;
	made_up.room = rect ? *rect : display_place;
	return 1;
}
static int PORT_SYSTEM_CALL my_clip_now(struct port_system_rect *rect)
{
	*rect = made_up.room;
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
	if (made_up.minimised)
		return 1;
	rect->right = made_up.at.right - made_up.at.left - (framed() ? 2 * FRAME : 0);
	rect->bottom = made_up.at.bottom - made_up.at.top - (framed() ? FRAME_TOP + FRAME : 0);
	if (rect->bottom < 0 || made_up.no_inside)
		rect->bottom = 0;
	return 1;
}
static int PORT_SYSTEM_CALL my_to_screen(void *window, struct port_system_point *point)
{
	point->x += made_up.minimised ? -32000 : made_up.at.left + (framed() ? FRAME : 0);
	point->y += made_up.minimised ? -32000 : made_up.at.top + (framed() ? FRAME_TOP : 0);
	return 1;
}
static int PORT_SYSTEM_CALL my_show_cursor(int show)
{
	return made_up.cursor += show ? 1 : -1;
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
	return height;
}
static int PORT_SYSTEM_CALL my_stretch_mode(void *dc, int mode)
{
	return 1;
}
static int32_t PORT_SYSTEM_CALL my_set_long(void *window, int index, int32_t value)
{
	int32_t before = (int32_t)made_up.style;
	made_up.style = (uint32_t)value;
	return before;
}
static int PORT_SYSTEM_CALL my_window_rect(void *window, struct port_system_rect *rect)
{
	*rect = window == THE_WINDOW ? made_up.at : display_place;
	return 1;
}
static void *PORT_SYSTEM_CALL my_monitor_of(void *window, uint32_t flags)
{
	return THE_DISPLAY;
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
	return made_up.minimised;
}
static uint32_t PORT_SYSTEM_CALL my_ticks(void)
{
	static uint32_t now; /* every asking half a second later, so nothing the backend spaces out is put off */
	return now += 500;
}

/* a maximised window covers the work area, its frame outside it */
static void maximise(void)
{
	const struct port_system_rect all = {work_place.left - FRAME, work_place.top - FRAME, work_place.right + FRAME,
		work_place.bottom + FRAME};
	made_up.style |= MAXIMISED_STYLE;
	made_up.at = all;
	tell_size();
}
static void restore(void)
{
	made_up.style &= ~MAXIMISED_STYLE;
	made_up.at = made_up.normal;
	tell_size();
}
static int PORT_SYSTEM_CALL my_get_placement(void *window, struct port_system_placement *placement)
{
	if (placement->size != 44)
		return 0;
	placement->show = made_up.minimised ? 2 : made_up.style & MAXIMISED_STYLE ? 3 : 1;
	placement->normal = made_up.normal;
	return 1;
}
static int PORT_SYSTEM_CALL my_set_placement(void *window, const struct port_system_placement *placement)
{
	if (placement->size != 44 || made_up.refuse_placement)
		return 0;
	made_up.normal = placement->normal;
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
		{"GetWindowPlacement", (void *)my_get_placement}, {"SetWindowPlacement", (void *)my_set_placement}};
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

static unsigned long notes;

void port_window_on_event(void) {}
void port_window_on_key(unsigned key, int down) {}
void port_window_on_button(unsigned button, int down) {}
void port_window_on_motion(int dx, int dy) {}
void port_window_on_wheel(int steps) {}
void port_window_on_close(void) {}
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
	notes++;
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

int main(int count, char **words)
{
	const struct port_window_backend *window = &port_window_system_backend;
	const char *mode = count > 1 ? words[1] : "";
	struct port_system_rect first, largest, inside;
	char why[200] = "";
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
	if (!*mode)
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

	/* the pointer's room */
	made_up.procedure(THE_WINDOW, PORT_SYSTEM_SET_FOCUS, 0, 0);
	check("system", "with the focus the pointer is held in the window's inside and hidden", port_system_inside(&inside) &&
		same(&made_up.room, &inside) && made_up.cursor == -1);
	made_up.no_inside = 1;
	tell_size();
	check("system", "a window cut to its frame, with no inside: the pointer has the whole desktop, and can reach the "
		"frame", same(&made_up.room, &display_place) && !made_up.clipped_to_nothing);
	window->pump();
	window->pump();
	check("system", "and still at later frames' events", same(&made_up.room, &display_place) &&
		!made_up.clipped_to_nothing);
	made_up.no_inside = 0;
	tell_size();
	check("system", "made larger again: the pointer is held in its inside again", port_system_inside(&inside) &&
		same(&made_up.room, &inside));
	made_up.minimised = 1;
	tell_size();
	window->pump();
	check("system", "minimised with the focus: the pointer is free, not thrown to the desktop's corner",
		same(&made_up.room, &display_place) && !made_up.clipped_to_nothing);
	made_up.minimised = 0;
	made_up.procedure(THE_WINDOW, PORT_SYSTEM_KILL_FOCUS, 0, 0);
	check("system", "the focus gone: the pointer free and shown", same(&made_up.room, &display_place) &&
		made_up.cursor == 0);
	printf("done %d\n", failures);
	return failures ? 1 : 0;
}
