/* port/window/window_test_windows.c: the window's Windows backend on the
   system's own window calls (window_system.c), tested with no display at
   all: under Wine, on a desktop of Wine's own that has no display driver
   (test.py --wine starts it there), a window still opens, takes drawing,
   gives its pixels back and gets the messages posted to it. Windows
   only; plain C over the runtime's host layer (port/runtime/windows). On
   Linux this file is empty.

   The runtime's gamepad slots are stand-ins here: the five calls the window
   makes (the script's port, plug a port in, claim a port, give its state,
   the call before a read of its port) are defined below, so the test reads
   the very state the window hands the runtime and needs none of the
   runtime's input code. The system's calls the test itself makes (find
   the window, read a pixel, post a message, move the focus) are loaded at
   run time, as the backend loads its own.

   One mode a run (the first argument): frames (also the process marked
   aware of the display's density and the display kept on), input, resize (the
   player's resizing made with the system's own size call, full screen
   by F11 and Alt+Enter, Alt alone), wide (HALO2_PORT_WIDESCREEN=1: the
   window, a size of the player's and full screen), scale-auto (HALO2_PORT_WINDOW_SCALE=
   auto: the largest scale whose window fits the work area, the window
   centred there), fullscreen-display (full screen kept over the display's
   own size), display (the display as another program reads it, during
   fullscreen-display's hold), close, no-display (on a desktop where
   the system refuses a window), script (a gamepad script's port left to
   it), display-fail and display-none (the backend's display readings
   handed to stand-ins that fail one at a time, or all), cut (the window
   cut to nothing by the system's size call while those readings fail,
   and asked for its size again once they give one), filter (the
   picture's filter, HALO2_PORT_WINDOW_FILTER: frames of noise at whole
   and other sizes, each pixel against the blend worked out here again),
   keys (the window's scripted keyboard and mouse), walk (the map's walk
   key, left shift by its scan code: the left stick's keys push it part of
   the way while it is held; the third argument is the value they must
   then give), pc, pc-old and pc-refused (what a real PC does and Wine does
   not show: the system's calls handed to stand-ins that do it, on a
   Windows of today, on one without the newer calls, and on one where
   those are there and refuse), session-end
   (the session ends: the program ends within the message, its exit-time
   functions run), close-stuck (the window's thread stands still for good:
   the program ends all the same), text-window (the program's text window
   comes in front of the game's; the third argument says how).
   Each check
   writes "PASS <part> <what>" or "FAIL <part> <what>" to the file the
   second argument names (a program started on another desktop has no
   standard output the test's script could read). A thread ends the
   program after 90 s whatever happens: nothing outside ever has to stop
   it. Another writes "MOMENT display <when>" each time the display stops
   reading a size, as it does under Wine for a moment while another
   program of the prefix starts (README.md, "Full screen and the display's
   size"): test.py runs a mode that failed once more only when it had
   such a moment. */

#ifdef _WIN32

#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "window.h"
#include "window_backend.h" /* port_window_system_stand_in */
#include "../runtime/host_input.h"

#define TEST_SYSTEM_CALL __attribute__((stdcall))

/* the game's time (window_room.c): no level runs here */
unsigned char *volatile test_level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A");

/* ---- the results ---- */

static FILE *test_out;
static int test_failures;

static void test_line(const char *state, const char *part, const char *what)
{
	if (!test_out)
		return;
	fprintf(test_out, "%s %s %s\n", state, part, what);
	fflush(test_out);
}

static void test_check(const char *part, const char *what, int passed)
{
	if (!passed)
		test_failures++;
	test_line(passed ? "PASS" : "FAIL", part, what);
}

static double test_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)now.tv_sec + (double)now.tv_nsec * 1e-9;
}

static void test_sleep(unsigned milliseconds)
{
	struct timespec wait;
	wait.tv_sec = milliseconds / 1000;
	wait.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	nanosleep(&wait, NULL);
}

static void *test_watchdog(void *unused)
{
	(void)unused;
	test_sleep(90000);
	test_line("FAIL", "run", "the test did not end in 90 s; its own watchdog ends it");
	exit(3);
	return NULL;
}

/* ---- the runtime's gamepad slots, as stand-ins ---- */

static struct
{
	int port, claims;
	unsigned plugged; /* a bit for each port plugged in */
	unsigned long given, given_elsewhere, calls_elsewhere;
	unsigned short buttons;
	unsigned char analog[8];
	short left_x, left_y, right_x, right_y;
	void (PORT_HOST_CALL *before_read)(int port);
	int unread; /* a state was given since the last read */
} test_pad = {-1, 0, 0, 0, 0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, 0, NULL, 0};

void PORT_HOST_CALL port_gamepad_connect(int port)
{
	if (port >= 0 && port < 4)
		test_pad.plugged |= 1u << port;
}

/* the scripted gamepad's port, as the runtime's call: the first while
   HALO2_PORT_GAMEPAD_SCRIPT names a file that opens, else -1 */
int PORT_HOST_CALL port_gamepad_script_port(void)
{
	const char *path = getenv("HALO2_PORT_GAMEPAD_SCRIPT");
	FILE *file = path && *path ? fopen(path, "rb") : NULL;
	if (!file)
		return -1;
	fclose(file);
	return 0;
}

/* the lowest free port, as the runtime's claim */
int PORT_HOST_CALL port_gamepad_claim(void)
{
	int port;
	test_pad.claims++;
	for (port = 0; port < 4 && (test_pad.plugged & (1u << port)); port++)
		;
	if (port == 4)
		return -1;
	test_pad.plugged |= 1u << port;
	test_pad.port = port;
	return port;
}

void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	if (port != test_pad.port)
	{
		test_pad.given_elsewhere++;
		return;
	}
	test_pad.given++;
	test_pad.buttons = buttons;
	memcpy(test_pad.analog, analog, 8);
	test_pad.left_x = left_x;
	test_pad.left_y = left_y;
	test_pad.right_x = right_x;
	test_pad.right_y = right_y;
	test_pad.unread = 1;
}

int PORT_HOST_CALL port_gamepad_state_read(int port)
{
	return port == test_pad.port && !test_pad.unread;
}

/* the call before a read, kept for one port: the window's own */
void PORT_HOST_CALL port_gamepad_beside(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
}
int PORT_HOST_CALL port_gamepad_beside_there(int port)
{
	return 1;
}
void PORT_HOST_CALL port_gamepad_port_calls(int port, void (PORT_HOST_CALL *before_read)(int port))
{
	if (port == test_pad.port)
		test_pad.before_read = before_read;
	else
		test_pad.calls_elsewhere++;
}

static void settle(void);

/* a read as the runtime makes it: the call before the read, then the state */
static void read_pad(void)
{
	settle();
	if (test_pad.before_read && test_pad.port >= 0)
		test_pad.before_read(test_pad.port);
	test_pad.unread = 0;
}

static int analog_is(int a0, int a1, int a2, int a3, int a4, int a5, int a6, int a7)
{
	const unsigned char *b = test_pad.analog;
	return b[0] == a0 && b[1] == a1 && b[2] == a2 && b[3] == a3 && b[4] == a4 && b[5] == a5 && b[6] == a6 && b[7] == a7;
}

static int sticks_are(int lx, int ly, int rx, int ry)
{
	return test_pad.left_x == lx && test_pad.left_y == ly && test_pad.right_x == rx && test_pad.right_y == ry;
}

static int nothing_held(void)
{
	return test_pad.buttons == 0 && analog_is(0, 0, 0, 0, 0, 0, 0, 0) && sticks_are(0, 0, 0, 0);
}

/* ---- the system's calls the test makes itself ---- */

struct test_rect
{
	int32_t left, top, right, bottom;
};

static void *(TEST_SYSTEM_CALL *system_find_window)(const char *class_name, const char *title);
static void *(TEST_SYSTEM_CALL *system_get_dc)(void *window);
static int (TEST_SYSTEM_CALL *system_release_dc)(void *window, void *dc);
static uint32_t (TEST_SYSTEM_CALL *system_get_pixel)(void *dc, int x, int y);
static int (TEST_SYSTEM_CALL *system_post)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static void *(TEST_SYSTEM_CALL *system_set_focus)(void *window);
static void *(TEST_SYSTEM_CALL *system_get_focus)(void);
static int (TEST_SYSTEM_CALL *system_client)(void *window, struct test_rect *rect);
static int (TEST_SYSTEM_CALL *system_place)(void *window, void *after, int x, int y, int width, int height,
	uint32_t flags);
static int (TEST_SYSTEM_CALL *system_adjust)(struct test_rect *rect, uint32_t style, int menu, uint32_t extended);
static int32_t (TEST_SYSTEM_CALL *system_get_long)(void *window, int index);
static int (TEST_SYSTEM_CALL *system_metric)(int index);
static int (TEST_SYSTEM_CALL *system_parameter)(uint32_t what, uint32_t number, void *value, uint32_t update);
static int (TEST_SYSTEM_CALL *system_window_rect)(void *window, struct test_rect *rect);
static void *(TEST_SYSTEM_CALL *system_monitor_of)(void *window, uint32_t flags);
static int (TEST_SYSTEM_CALL *system_monitor_info)(void *monitor, void *info);
static void *(TEST_SYSTEM_CALL *system_desktop)(void);
static int (TEST_SYSTEM_CALL *system_show_window)(void *window, int how);
static int (TEST_SYSTEM_CALL *system_iconic)(void *window);
static uint32_t (TEST_SYSTEM_CALL *system_ticks)(void);
static int (TEST_SYSTEM_CALL *system_density_aware)(void);
static uint32_t (TEST_SYSTEM_CALL *system_execution_state)(uint32_t state);
/* the window's title as the system reads it (the frame rate in the title) */
static int (TEST_SYSTEM_CALL *system_get_text)(void *window, char *text, int room);
/* a part of the window marked for repainting (the events mode: a message
   of the window's own kind) */
static int (TEST_SYSTEM_CALL *system_invalidate)(void *window, const struct test_rect *rect, int erase);

/* a message as the window takes it off the queue, looked for or waited for */
struct test_message
{
	void *window;
	uint32_t message;
	uintptr_t wparam;
	intptr_t lparam;
	uint32_t time;
	int32_t x, y;
	uint32_t reserved;
};
static int (TEST_SYSTEM_CALL *system_peek)(struct test_message *message, void *window, uint32_t first, uint32_t last,
	uint32_t remove);
static int (TEST_SYSTEM_CALL *system_wait)(struct test_message *message, void *window, uint32_t first, uint32_t last);

static void *test_window;

static int load_system(void)
{
	void *user = dlopen("user32.dll", RTLD_NOW), *graphics = dlopen("gdi32.dll", RTLD_NOW),
		*kernel = dlopen("kernel32.dll", RTLD_NOW);
	if (!user || !graphics || !kernel)
		return 0;
#define TEST_FIND(library, pointer, name) (*(void **)&(pointer) = dlsym(library, name)) != NULL
	return TEST_FIND(user, system_find_window, "FindWindowA") && TEST_FIND(user, system_get_dc, "GetDC") &&
		TEST_FIND(user, system_release_dc, "ReleaseDC") && TEST_FIND(graphics, system_get_pixel, "GetPixel") &&
		TEST_FIND(user, system_post, "PostMessageA") && TEST_FIND(user, system_set_focus, "SetFocus") &&
		TEST_FIND(user, system_get_focus, "GetFocus") && TEST_FIND(user, system_client, "GetClientRect") &&
		TEST_FIND(user, system_place, "SetWindowPos") && TEST_FIND(user, system_adjust, "AdjustWindowRectEx") &&
		TEST_FIND(user, system_get_long, "GetWindowLongA") && TEST_FIND(user, system_metric, "GetSystemMetrics") &&
		TEST_FIND(user, system_parameter, "SystemParametersInfoA") &&
		TEST_FIND(user, system_window_rect, "GetWindowRect") &&
		TEST_FIND(user, system_monitor_of, "MonitorFromWindow") &&
		TEST_FIND(user, system_monitor_info, "GetMonitorInfoA") &&
		TEST_FIND(user, system_desktop, "GetDesktopWindow") && TEST_FIND(user, system_show_window, "ShowWindow") &&
		TEST_FIND(user, system_iconic, "IsIconic") && TEST_FIND(kernel, system_ticks, "GetTickCount") &&
		TEST_FIND(user, system_density_aware, "IsProcessDPIAware") &&
		TEST_FIND(kernel, system_execution_state, "SetThreadExecutionState") &&
		TEST_FIND(user, system_get_text, "GetWindowTextA") && TEST_FIND(user, system_invalidate, "InvalidateRect") &&
		TEST_FIND(user, system_peek, "PeekMessageA") && TEST_FIND(user, system_wait, "GetMessageA");
#undef TEST_FIND
}

/* the window's handle. When the window has a thread of its own (the +own
   modes, README.md "Held by its title bar") the two threads share one
   state of the keyboard, so that this program can take the window's focus
   away and give it back, as it does with a window of its own thread */
static void *find_test_window(void)
{
	static int (TEST_SYSTEM_CALL *attach)(uint32_t one, uint32_t other, int on);
	static uint32_t (TEST_SYSTEM_CALL *thread_of)(void *window, uint32_t *process);
	void *window = system_find_window("port window", NULL);
	if (!attach)
	{
		void *user = dlopen("user32.dll", RTLD_NOW);
		*(void **)&attach = dlsym(user, "AttachThreadInput");
		*(void **)&thread_of = dlsym(user, "GetWindowThreadProcessId");
	}
	if (window && attach && thread_of && thread_of(window, NULL) != (uint32_t)port_host_thread_id())
		attach((uint32_t)port_host_thread_id(), thread_of(window, NULL), 1);
	return window;
}

/* ---- the window's own thread, waited for ----

   A window with a thread of its own takes each message as it comes. The
   +own modes run it as a player has it, and wait at every frame and read
   until that thread has handled all that the queue holds, so that no check
   hangs on which of the two threads was quicker. PORT_WINDOW_TEST_SETTLE=1
   asks for it (wine_test.py). */
#define MESSAGE_SETTLE 0x7ffd
static int settles;
static unsigned long settles_asked, settles_done;
static pthread_mutex_t settle_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t settle_told = PTHREAD_COND_INITIALIZER;
static void pc_stamp(struct test_message *message);

/* the call by which that thread waits for its next message. A repaint
   comes only once nothing else is left, so the queue is settled when
   nothing is found behind the test's own message */
static int TEST_SYSTEM_CALL settling_wait(struct test_message *message, void *window, uint32_t first, uint32_t last)
{
	static unsigned long asked;
	for (;;)
	{
		int got;
		if (asked && !system_peek(message, NULL, 0, 0, 0))
		{
			pthread_mutex_lock(&settle_lock);
			settles_done = asked;
			pthread_cond_broadcast(&settle_told);
			pthread_mutex_unlock(&settle_lock);
			asked = 0;
		}
		got = system_wait(message, window, first, last);
		/* (messages the test posts under this lock reach the thread together) */
		pthread_mutex_lock(&settle_lock);
		pthread_mutex_unlock(&settle_lock);
		if (got <= 0 || message->message != MESSAGE_SETTLE)
		{
			pc_stamp(message);
			return got;
		}
		asked = (unsigned long)message->wparam;
	}
}

static void settle(void)
{
	struct timespec until;
	int late = 0;
	if (!settles || !test_window)
		return;
	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_sec += 10;
	system_post(test_window, 0x113, 1, 0); /* the window's timer, at which its thread looks after it */
	system_post(test_window, MESSAGE_SETTLE, ++settles_asked, 0);
	pthread_mutex_lock(&settle_lock);
	while (settles_done < settles_asked && !late)
		late = pthread_cond_timedwait(&settle_told, &settle_lock, &until) != 0;
	pthread_mutex_unlock(&settle_lock);
	if (late)
		test_check("settle", "the window's thread handled its messages within 10 s", 0);
}

/* the display's place on the desktop, by README.md's rule ("Full screen
   and the display's size"): the display the system names for the window
   (the nearest), else the desktop window's rectangle, else the screen's
   metrics. 1 when one of them gave a size */
static int display_rect(struct test_rect *rect)
{
	struct
	{
		uint32_t size;
		struct test_rect whole, work;
		uint32_t flags;
	} monitor;
	void *display = test_window ? system_monitor_of(test_window, 2) : NULL;
	memset(&monitor, 0, sizeof(monitor));
	monitor.size = sizeof(monitor);
	if (display && system_monitor_info(display, &monitor) && monitor.whole.right > monitor.whole.left &&
		monitor.whole.bottom > monitor.whole.top)
	{
		*rect = monitor.whole;
		return 1;
	}
	memset(rect, 0, sizeof(*rect));
	if (system_window_rect(system_desktop(), rect) && rect->right > rect->left && rect->bottom > rect->top)
		return 1;
	rect->left = rect->top = 0;
	rect->right = system_metric(0);
	rect->bottom = system_metric(1);
	return rect->right > 0 && rect->bottom > 0;
}

static int same_rect(const struct test_rect *a, const struct test_rect *b)
{
	return a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

/* the messages the backend reads (window_system.c names them the same way) */
enum
{
	MESSAGE_CLOSE = 0x10, MESSAGE_KEY_DOWN = 0x100, MESSAGE_KEY_UP = 0x101, MESSAGE_LEFT_DOWN = 0x201,
	MESSAGE_LEFT_UP = 0x202, MESSAGE_RIGHT_DOWN = 0x204, MESSAGE_RIGHT_UP = 0x205, MESSAGE_MIDDLE_DOWN = 0x207,
	MESSAGE_MIDDLE_UP = 0x208, MESSAGE_WHEEL = 0x20a, MESSAGE_ALT_KEY_DOWN = 0x104, MESSAGE_ALT_KEY_UP = 0x105
};

/* keys by their scan codes (set 1), as the key messages carry them */
enum
{
	SCAN_ESCAPE = 0x01, SCAN_1 = 0x02, SCAN_TAB = 0x0f, SCAN_Q = 0x10, SCAN_W = 0x11, SCAN_E = 0x12,
	SCAN_LEFT_CONTROL = 0x1d, SCAN_V = 0x2f, SCAN_A = 0x1e, SCAN_S = 0x1f, SCAN_D = 0x20, SCAN_F = 0x21, SCAN_G = 0x22,
	SCAN_SPACE = 0x39, SCAN_ENTER = 0x1c, SCAN_ALT = 0x38, SCAN_F11 = 0x57, SCAN_UP = 0x148, SCAN_LEFT = 0x14b, SCAN_RIGHT = 0x14d, SCAN_DOWN = 0x150, /* 0x100: extended */
	SCAN_I = 0x17, SCAN_L = 0x26, SCAN_LEFT_SHIFT = 0x2a, SCAN_RIGHT_SHIFT = 0x36
};

static void post_key(int scan, int down, int repeat)
{
	intptr_t lparam = 1 | (intptr_t)(scan & 0xff) << 16;
	if (scan & 0x100)
		lparam |= (intptr_t)1 << 24;
	if (repeat)
		lparam |= (intptr_t)1 << 30;
	if (!down)
		lparam |= (intptr_t)(3u << 30);
	system_post(test_window, down ? MESSAGE_KEY_DOWN : MESSAGE_KEY_UP, 0, lparam);
}

/* a key with Alt held, as the system sends it (its own messages, the
   context bit set) and with its virtual key, which the system's default
   procedure reads */
static void post_alt_key(int scan, unsigned virtual_key, int down)
{
	intptr_t lparam = 1 | (intptr_t)(scan & 0xff) << 16 | (intptr_t)1 << 29;
	if (!down)
		lparam |= (intptr_t)(3u << 30);
	system_post(test_window, down ? MESSAGE_ALT_KEY_DOWN : MESSAGE_ALT_KEY_UP, virtual_key, lparam);
}

/* ---- frames ---- */

#define FRAME_PITCH_MAX (640 * 4 + 64)
static unsigned char test_frame[FRAME_PITCH_MAX * 480];

static void make_frame(unsigned width, unsigned height, unsigned pitch, unsigned seed)
{
	unsigned x, y;
	for (y = 0; y < height; y++)
		for (x = 0; x < width; x++)
		{
			unsigned char *p = test_frame + y * pitch + x * 4;
			p[0] = (unsigned char)(x + seed);
			p[1] = (unsigned char)(y * 3 + seed);
			p[2] = (unsigned char)(x * 5 + y * 7);
			p[3] = 0x5a;
		}
}

/* a frame, and what the window's thread has to do before and after it */
static int show_frame(unsigned width, unsigned height, unsigned pitch, unsigned format)
{
	int shown;
	settle();
	shown = port_window_present(test_frame, width, height, pitch, format);
	settle();
	return shown;
}

/* the window's own pixels against the frame, each frame pixel scale x
   scale: the pixels that differ, or -1 when the window cannot be read */
static long compare_window(unsigned width, unsigned height, unsigned pitch, unsigned scale)
{
	void *dc = system_get_dc(test_window);
	long wrong = 0;
	unsigned x, y;
	if (!dc)
		return -1;
	for (y = 0; y < height * scale && wrong >= 0; y++)
		for (x = 0; x < width * scale; x++)
		{
			const unsigned char *f = test_frame + (y / scale) * pitch + (x / scale) * 4;
			uint32_t pixel = system_get_pixel(dc, (int)x, (int)y); /* red in the low byte */
			if (pixel == 0xffffffffu)
			{
				wrong = -1;
				break;
			}
			if ((pixel & 0xff) != f[2] || ((pixel >> 8) & 0xff) != f[1] || ((pixel >> 16) & 0xff) != f[0])
				wrong++;
		}
	system_release_dc(test_window, dc);
	return wrong;
}

static int client_is(int width, int height)
{
	struct test_rect rect = {0, 0, 0, 0};
	return system_client(test_window, &rect) && rect.right - rect.left == width && rect.bottom - rect.top == height;
}

static int test_wide; /* frames are shown a third wider (mode_wide) */

/* the largest picture of the frame's shape in an area, centred, worked out
   here again (README.md, "The picture") */
static void rule_fit(unsigned width, unsigned height, unsigned area_width, unsigned area_height, unsigned *fit_x, unsigned *fit_y,
	unsigned *fit_width, unsigned *fit_height)
{
	const unsigned long long across = test_wide ? 4 * width : width, down = test_wide ? 3 * height : height;
	if (area_width * down <= area_height * across)
	{
		*fit_width = area_width;
		*fit_height = (unsigned)((area_width * down * 2 + across) / (2 * across));
	}
	else
	{
		*fit_height = area_height;
		*fit_width = (unsigned)((area_height * across * 2 + down) / (2 * down));
	}
	*fit_x = (area_width - *fit_width) / 2;
	*fit_y = (area_height - *fit_height) / 2;
}

/* the window's pixels against the frame fitted into it (the frames of this
   test fit at whole factors, where the system's stretch is exact): the
   status's picture must be the rule's, each picture pixel the frame's, each
   other pixel black.
   The pixels that differ (a wrong place counts as all of them), or -1 */
static long compare_fitted(unsigned width, unsigned height, unsigned pitch)
{
	struct port_window_status status;
	struct test_rect rect = {0, 0, 0, 0};
	unsigned area_width, area_height, fit_width, fit_height, fit_x, fit_y, x, y;
	void *dc;
	long wrong = 0;
	port_window_read_status(&status);
	if (!system_client(test_window, &rect))
		return -1;
	area_width = (unsigned)(rect.right - rect.left);
	area_height = (unsigned)(rect.bottom - rect.top);
	rule_fit(width, height, area_width, area_height, &fit_x, &fit_y, &fit_width, &fit_height);
	if (status.width != area_width || status.height != area_height || status.picture_x != fit_x ||
		status.picture_y != fit_y || status.picture_width != fit_width || status.picture_height != fit_height)
	{
		char text[240];
		snprintf(text, sizeof(text), "the picture: the window's inside %u x %u, the status's %u x %u with the picture "
			"%u x %u at %u, %u; the rule's %u x %u at %u, %u", area_width, area_height, status.width, status.height,
			status.picture_width, status.picture_height, status.picture_x, status.picture_y, fit_width, fit_height,
			fit_x, fit_y);
		test_line("NOTE", "picture", text);
		return (long)area_width * area_height;
	}
	dc = system_get_dc(test_window);
	if (!dc)
		return -1;
	for (y = 0; y < area_height && wrong >= 0; y++)
		for (x = 0; x < area_width; x++)
		{
			uint32_t pixel = system_get_pixel(dc, (int)x, (int)y);
			if (pixel == 0xffffffffu)
			{
				wrong = -1;
				break;
			}
			if (x < fit_x || x >= fit_x + fit_width || y < fit_y || y >= fit_y + fit_height)
				wrong += (pixel & 0xffffff) != 0;
			else
			{
				const unsigned char *f = test_frame + ((y - fit_y) * height / fit_height) * pitch +
					((x - fit_x) * width / fit_width) * 4;
				if ((pixel & 0xff) != f[2] || ((pixel >> 8) & 0xff) != f[1] || ((pixel >> 16) & 0xff) != f[0])
					wrong++;
			}
		}
	system_release_dc(test_window, dc);
	if (wrong)
	{
		char text[160];
		snprintf(text, sizeof(text), "the picture: %ld of the %u x %u inside's pixels differ from the rule's", wrong,
			area_width, area_height);
		test_line("NOTE", "picture", text);
	}
	return wrong;
}

/* after a failed check of the frames or display-none mode's window: what
   the system then says of the window (its inside, its outer rectangle,
   whether it is minimised) and of the desktop, as a note under the mode's
   area, so that a miss under a busy Wine says what the window was given
   (README.md, "Full screen and the display's size") */
static void note_window_shape(const char *area, const char *when)
{
	struct test_rect inside = {0, 0, 0, 0}, outer = {0, 0, 0, 0}, desk = {0, 0, 0, 0};
	char text[320];
	int got_inside = test_window && system_client(test_window, &inside);
	int got_outer = test_window && system_window_rect(test_window, &outer);
	int got_desk = system_window_rect(system_desktop(), &desk);
	snprintf(text, sizeof(text), "%s: the window's inside %s%ld x %ld, its outer rectangle %s(%ld, %ld) to "
		"(%ld, %ld), minimised %s; the desktop %s%ld x %ld", when, got_inside ? "" : "(not read) ",
		(long)(inside.right - inside.left), (long)(inside.bottom - inside.top), got_outer ? "" : "(not read) ",
		(long)outer.left, (long)outer.top, (long)outer.right, (long)outer.bottom,
		test_window && system_iconic(test_window) ? "yes" : "no", got_desk ? "" : "(not read) ",
		(long)(desk.right - desk.left), (long)(desk.bottom - desk.top));
	test_line("NOTE", area, text);
}

static int present_test_frame(void)
{
	make_frame(320, 240, 320 * 4, 9);
	return show_frame(320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

static void mode_frames(void)
{
	struct port_window_status status;
	unsigned pitch = 320 * 4 + 64;
	char text[300];
	int shown, i, opened, fits, resized, aware_before = system_density_aware();
	uint32_t kept_state;
	test_check("port_window_wanted", "HALO2_PORT_WINDOW=1 asks for a window", port_window_wanted() == 1);
	make_frame(320, 240, pitch, 0);
	shown = show_frame(320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	opened = shown == 1 && status.state == PORT_WINDOW_OPEN && status.frames == 1 &&
		strstr(status.backend, "system's own window calls") != NULL;
	test_check("port_window_present", "the first frame opens the window on the system's own calls and is shown",
		opened);
	snprintf(text, sizeof(text), "backend: %s; window %u x %u, scale %u", status.backend, status.width, status.height,
		status.scale);
	test_line("NOTE", "frames", text);
	test_window = find_test_window();
	test_check("port_window_present", "the system has a window of the backend's class", test_window != NULL);
	if (!test_window)
		return;
	fits = status.width == 640 && status.height == 480 && status.scale == 2 && client_is(640, 480);
	test_check("port_window_present", "the window's inside is the frame's size times HALO2_PORT_WINDOW_SCALE (2)", fits);
	if (!opened || !fits)
		note_window_shape("frames", "after the first frame");
	/* the process aware of the display's density from the window's opening
	   (not before it), and the display kept on: the execution state the
	   window set on this, the presenting thread, given back by setting
	   the same again */
	test_check("port_window_present", "the process is marked aware of the display's density when the window opens "
		"(not before)", aware_before == 0 && system_density_aware() != 0);
	kept_state = system_execution_state(0x80000002u);
	snprintf(text, sizeof(text), "the execution state the window left: 0x%08x", (unsigned)kept_state);
	test_line("NOTE", "frames", text);
	test_check("port_window_present", "the display is kept on while the window is open (the execution state: "
		"continuous, display required)", kept_state == 0x80000002u);
	test_check("port_window_present", "the window holds the frame, each pixel 2 x 2 (the rows' room and the fourth "
		"byte left out)", compare_window(320, 240, pitch, 2) == 0);
	make_frame(320, 240, 320 * 4, 77);
	shown = show_frame(320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_B);
	test_check("port_window_present", "a frame of the other linear format (0x1e), rows end to end, replaces it",
		shown == 1 && compare_window(320, 240, 320 * 4, 2) == 0);
	make_frame(160, 120, 160 * 4, 31);
	shown = show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	resized = shown == 1 && status.width == 320 && status.height == 240 && client_is(320, 240) &&
		compare_window(160, 120, 160 * 4, 2) == 0;
	test_check("port_window_present", "a frame of another size resizes the window (160 x 120 -> 320 x 240)", resized);
	if (!resized)
		note_window_shape("frames", "after the frame of another size");
	test_check("port_window_present", "a format the window does not show is left out (0)",
		show_frame(160, 120, 160 * 4, 0x05) == 0);
	test_check("port_window_present", "a pitch shorter than the row is refused (0)",
		show_frame(160, 120, 100, PORT_WINDOW_FORMAT_LINEAR_A) == 0);
	port_window_read_status(&status);
	test_check("port_window_read_status", "three frames shown", status.frames == 3);
	for (i = 0; i < 100; i++)
		show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	test_check("port_window_present", "100 more frames shown", status.frames == 103);
	snprintf(text, sizeof(text), "the window's own account: opening %lu us, showing %lu us and events %lu us over %lu "
		"frames", status.open_microseconds, status.show_microseconds, status.events_microseconds, status.frames);
	test_line("NOTE", "frames", text);
}

static void mode_input(void)
{
	struct port_window_status status;
	int first, second, third, presses, previous, i;
	char text[200];
	if (!present_test_frame())
	{
		test_check("gamepad", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	port_window_read_status(&status);
	test_check("gamepad", "the window plugs the keyboard and mouse into the port the runtime gives it, once",
		test_window != NULL && status.port == 0 && test_pad.claims == 1);
	test_check("gamepad", "the window gives the runtime its call before a read, for its own port alone",
		status.before_read == 1 && test_pad.before_read != NULL && test_pad.calls_elsewhere == 0);
	if (!test_window || !test_pad.before_read)
		return;
	read_pad();
	test_check("gamepad", "a new keyboard gamepad reads nothing held", test_pad.given > 0 && nothing_held());

	/* the focus: the system gives a new shown window the keyboard */
	if (system_get_focus() != test_window)
	{
		test_line("NOTE", "focus", "the new window did not have the focus; the test gives it");
		system_set_focus(test_window);
		present_test_frame();
	}
	port_window_read_status(&status);
	test_check("focus", "the focused window asks for the mouse's capture and the backend holds it",
		status.focused == 1 && status.capture_wanted == 1 && status.captured == 1);

	/* keys, by their scan codes; each read takes the waiting messages */
	post_key(SCAN_W, 1, 0);
	post_key(SCAN_D, 1, 0);
	read_pad();
	test_check("keyboard", "W and D: the left stick up and right, at the read (no frame between)",
		sticks_are(32767, 32767, 0, 0));
	post_key(SCAN_W, 0, 0);
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_S, 1, 0);
	post_key(SCAN_A, 1, 0);
	read_pad();
	test_check("keyboard", "S and A: down and left", sticks_are(-32768, -32768, 0, 0));
	post_key(SCAN_S, 0, 0);
	post_key(SCAN_A, 0, 0);
	read_pad();
	test_check("keyboard", "every key up: nothing held", nothing_held());
	post_key(SCAN_SPACE, 1, 1);
	read_pad();
	test_check("keyboard", "a key message marked as a repeat of a held key is left out", nothing_held());
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_Q, 1, 0);
	post_key(SCAN_E, 1, 0);
	post_key(SCAN_1, 1, 0);
	read_pad();
	test_check("keyboard", "space, Q, E, 1: A, B, X, Y at 255", analog_is(255, 255, 255, 255, 0, 0, 0, 0));
	post_key(SCAN_SPACE, 0, 0);
	post_key(SCAN_Q, 0, 0);
	post_key(SCAN_E, 0, 0);
	post_key(SCAN_1, 0, 0);
	post_key(SCAN_G, 1, 0);
	post_key(SCAN_F, 1, 0);
	read_pad();
	test_check("keyboard", "G and F: black and white", analog_is(0, 0, 0, 0, 255, 255, 0, 0));
	post_key(SCAN_G, 0, 0);
	post_key(SCAN_F, 0, 0);
	post_key(SCAN_UP, 1, 0);
	post_key(SCAN_LEFT, 1, 0);
	post_key(SCAN_ESCAPE, 1, 0);
	post_key(SCAN_TAB, 1, 0);
	post_key(SCAN_LEFT_CONTROL, 1, 0);
	read_pad();
	test_check("keyboard", "up and left arrows (extended codes), escape, tab, left control: the pad's up and left, "
		"start, back, the left stick's press", test_pad.buttons == (0x01 | 0x04 | 0x10 | 0x20 | 0x40));
	post_key(SCAN_UP, 0, 0);
	post_key(SCAN_LEFT, 0, 0);
	post_key(SCAN_ESCAPE, 0, 0);
	post_key(SCAN_TAB, 0, 0);
	post_key(SCAN_LEFT_CONTROL, 0, 0);
	post_key(SCAN_DOWN, 1, 0);
	post_key(SCAN_RIGHT, 1, 0);
	read_pad();
	test_check("keyboard", "down and right arrows: the pad's down and right", test_pad.buttons == (0x02 | 0x08));
	post_key(SCAN_DOWN, 0, 0);
	post_key(SCAN_RIGHT, 0, 0);
	read_pad();
	test_check("keyboard", "all up again", nothing_held());
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_SPACE, 0, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	read_pad();
	test_check("keyboard", "a key and a button tapped between two reads still read as held at the next one",
		analog_is(255, 0, 0, 0, 0, 0, 0, 255));
	read_pad();
	test_check("keyboard", "and as let go at the read after it", nothing_held());
	/* the whole game on Windows reads through the window's call about once
	   a frame; with frames more than half a second apart a frame's events
	   hand the state over too, and the tap must outlast that */
	test_sleep(600);
	post_key(SCAN_Q, 1, 0);
	post_key(SCAN_Q, 0, 0);
	present_test_frame();
	read_pad();
	test_check("keyboard", "a tap a frame's events handed over while the reads had paused is still held at the next "
		"read", analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	read_pad();
	test_check("keyboard", "and let go at the read after that", nothing_held());
	/* two presses between two reads. A window with a
	   thread of its own knows how long a key was let go */
	{
		char found[5];
		int i;
		for (i = 0; i < 2; i++)
		{
			post_key(SCAN_W, 1, 0);
			post_key(SCAN_W, 0, 0);
			post_key(SCAN_Q, 1, 0);
			post_key(SCAN_Q, 0, 0);
			system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
			system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
			test_sleep(80);
		}
		for (i = 0; i < 5; i++)
		{
			read_pad();
			found[i] = nothing_held() ? '.' : test_pad.left_y == 32767 && analog_is(0, 255, 0, 0, 0, 0, 0, 255) ? 'D' : '?';
		}
		test_check("keyboard", "a key of a stick, a key of a button and a mouse button tapped twice between two reads: two "
			"presses, with a read between them that has all three let go",
			found[0] == 'D' && found[1] == '.' && found[2] == 'D' && found[3] == '.' && found[4] == '.');
		/* a held key let go and pressed again: by a hand, and by a worn
		   contact, which takes no time (tried again when this program was
		   held up between the two messages) */
		post_key(SCAN_Q, 1, 0);
		read_pad();
		for (i = 0; i < 20; i++)
		{
			double began = test_now(), took;
			post_key(SCAN_Q, 0, 0);
			post_key(SCAN_Q, 1, 0);
			took = test_now() - began;
			read_pad();
			found[0] = analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : '.';
			read_pad();
			found[1] = analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : '.';
			if (took < 0.010)
				break;
		}
		test_check("keyboard", "a held key let go for no time (a worn contact) is held at every read",
			found[0] == 'D' && found[1] == 'D');
		post_key(SCAN_Q, 0, 0);
		test_sleep(80);
		post_key(SCAN_Q, 1, 0);
		for (i = 0; i < 3; i++)
		{
			read_pad();
			found[i] = analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : nothing_held() ? '.' : '?';
		}
		test_check("keyboard", "let go for 80 ms and pressed again between two reads it is let go for one read",
			found[0] == '.' && found[1] == 'D' && found[2] == 'D');
		post_key(SCAN_Q, 0, 0);
		read_pad();
	}

	/* the mouse's buttons and wheel */
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_RIGHT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_MIDDLE_DOWN, 0, 0);
	read_pad();
	test_check("mouse", "left and right buttons: the right and left triggers; the middle: the right stick's press",
		analog_is(0, 0, 0, 0, 0, 0, 255, 255) && test_pad.buttons == 0x80);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	system_post(test_window, MESSAGE_RIGHT_UP, 0, 0);
	system_post(test_window, MESSAGE_MIDDLE_UP, 0, 0);
	read_pad();
	test_check("mouse", "the buttons up: nothing held", nothing_held());
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)120 << 16, 0);
	read_pad();
	first = test_pad.analog[3] == 255;
	read_pad();
	second = test_pad.analog[3] == 255;
	read_pad();
	third = test_pad.analog[3] == 0;
	test_check("mouse", "a wheel notch: Y held for two reads, then let go", first && second && third);
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)(uint16_t)-240 << 16, 0);
	presses = previous = 0;
	for (i = 0; i < 12; i++)
	{
		int now;
		read_pad();
		now = test_pad.analog[3] == 255;
		if (now && !previous)
			presses++;
		previous = now;
	}
	test_check("mouse", "two notches the other way: two presses of Y", presses == 2);

	/* the focus lost lets go of everything; back, the capture again */
	post_key(SCAN_W, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	read_pad();
	test_check("focus", "held: W and the left button", test_pad.left_y == 32767 && test_pad.analog[7] == 255);
	system_set_focus(NULL);
	read_pad();
	port_window_read_status(&status);
	test_check("focus", "the focus lost: nothing stays held, the capture let go", nothing_held() &&
		status.focused == 0 && status.capture_wanted == 0 && status.captured == 0);
	post_key(SCAN_W, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	system_set_focus(test_window);
	read_pad();
	port_window_read_status(&status);
	test_check("focus", "the focus back: the capture held again", status.focused == 1 && status.captured == 1);
	snprintf(text, sizeof(text), "events handled %lu, reads %lu, states given %lu", status.events, status.reads,
		test_pad.given);
	test_line("NOTE", "input", text);
}

static int present_sized(unsigned width, unsigned height, unsigned seed)
{
	make_frame(width, height, width * 4, seed);
	return show_frame(width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

#define TEST_STYLE_INDEX (-16)
#define TEST_STYLE_CAPTION 0x00c00000u
#define TEST_STYLE_SIZING 0x00040000u

/* the window's place against the display's, both read now */
static int over_display(void)
{
	struct test_rect display, at;
	return display_rect(&display) && system_window_rect(test_window, &at) && same_rect(&display, &at);
}

/* frames (every 40 ms) until the window lies over the display, at most
   for the time given: the milliseconds it took, or -1. The first frame
   is the switch's own; the rest give the window the settle time when a
   switch fell in a moment the display read as another's (README.md) */
static int present_until_over(unsigned width, unsigned height, unsigned seed, unsigned most)
{
	unsigned waited = 0;
	present_sized(width, height, seed);
	while (!over_display())
	{
		if (waited >= most)
			return -1;
		test_sleep(40);
		waited += 40;
		present_sized(width, height, seed);
	}
	return (int)waited;
}

/* after full screen went off (its frame already presented): frames every
   40 ms until the window is back as before (its frame, size and place),
   at most for the time given. A way back that the system cut while the
   display read as another's (under Wine, a moment while another program
   of the prefix starts) is asked for again at a later frame's events
   (window_system.c), as the switch on waits for the display's own size
   (present_until_over); a wait past the first frame is said in a note,
   so a way back that needed it shows */
static void wait_back(unsigned width, unsigned height, unsigned seed, const struct test_rect *before,
	unsigned most, const char *what)
{
	struct port_window_status status;
	struct test_rect at;
	unsigned waited = 0;
	char text[240];
	for (;;)
	{
		port_window_read_status(&status);
		system_window_rect(test_window, &at);
		if ((status.fullscreen == 0 && same_rect(&at, before)) || waited >= most)
			break;
		test_sleep(40);
		waited += 40;
		present_sized(width, height, seed);
	}
	if (!waited)
		return;
	snprintf(text, sizeof(text), "%s: full screen off, the window %s after %u ms of frames", what,
		status.fullscreen == 0 && same_rect(&at, before) ? "back as before" : "still not back", waited);
	test_line("NOTE", "display", text);
}

/* the player's resizing, full screen by F11 and Alt+Enter, and Alt alone */
static void mode_resize(void)
{
	struct port_window_status status;
	struct test_rect outer, display;
	int screen_width, screen_height;
	unsigned full_width, full_height;
	uint32_t style;
	char text[200];
	if (!present_sized(160, 120, 1))
	{
		test_check("resize", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("resize", "the system has a window of the backend's class", 0);
		return;
	}
	/* a frame that fits the display at a whole factor (4 across, bars above
	   and below), where the system's stretch is exact */
	display_rect(&display);
	screen_width = display.right - display.left;
	screen_height = display.bottom - display.top;
	full_width = (unsigned)screen_width / 4;
	full_height = (unsigned)screen_height / 6;
	snprintf(text, sizeof(text), "the desktop is %d x %d", screen_width, screen_height);
	test_line("NOTE", "resize", text);
	style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	test_check("resize", "the window has a frame the player can drag to resize it", (style & TEST_STYLE_SIZING) != 0 &&
		(style & TEST_STYLE_CAPTION) == TEST_STYLE_CAPTION);
	present_sized(200, 150, 2);
	test_check("resize", "a frame of another size: the window follows it (200 x 150 at scale 2: 400 x 300)",
		client_is(400, 300) && compare_fitted(200, 150, 200 * 4) == 0);
	/* the player's drag: the system's own size call, with the inside 500 x 360 */
	outer.left = outer.top = 0;
	outer.right = 500;
	outer.bottom = 360;
	system_adjust(&outer, style, 0, 0);
	system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
	present_sized(160, 120, 3);
	port_window_read_status(&status);
	test_check("resize", "the player's size (500 x 360 inside): the picture keeps its shape (480 x 360), centred, "
		"black bars at the sides", client_is(500, 360) && status.player_sized == 1 &&
		compare_fitted(160, 120, 160 * 4) == 0);
	test_check("resize", "the change of size was seen in the frame's events and the frame shown again at once",
		status.redraws >= 1);
	present_sized(100, 90, 4);
	test_check("resize", "a frame of another size in the player's window: the window keeps its size (100 x 90: "
		"400 x 360 at 50, 0)", client_is(500, 360) && compare_fitted(100, 90, 100 * 4) == 0);
	/* the player makes it smaller: no part is uncovered (the system asks
	   for no painting), so only the change of size itself can show the
	   frame again at once */
	{
		unsigned long redraws;
		port_window_read_status(&status);
		redraws = status.redraws;
		outer.left = outer.top = 0;
		outer.right = 450;
		outer.bottom = 270;
		system_adjust(&outer, style, 0, 0);
		system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
		present_sized(100, 90, 4);
		port_window_read_status(&status);
		test_check("resize", "the player makes the window smaller (450 x 270 inside): the frame is shown again at once, "
			"fitted (300 x 270 at 75, 0)", client_is(450, 270) && status.redraws == redraws + 1 &&
			compare_fitted(100, 90, 100 * 4) == 0);
		outer.left = outer.top = 0;
		outer.right = 500;
		outer.bottom = 360;
		system_adjust(&outer, style, 0, 0);
		system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
		present_sized(100, 90, 4);
	}

	/* F11 */
	post_key(SCAN_F11, 1, 0);
	read_pad();
	test_check("fullscreen", "F11 is the window's: it does not reach the game", nothing_held());
	post_key(SCAN_F11, 0, 0);
	present_until_over(full_width, full_height, 5, 1000);
	port_window_read_status(&status);
	style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	snprintf(text, sizeof(text), "full screen: inside %u x %u, picture %u x %u at %u, %u", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	test_line("NOTE", "fullscreen", text);
	test_check("fullscreen", "F11: full screen, the window without its frame over the whole display",
		status.fullscreen == 1 && status.switches == 1 && client_is(screen_width, screen_height) &&
		(style & TEST_STYLE_CAPTION) == 0);
	test_check("fullscreen", "the picture keeps its shape there, centred, with black bars",
		screen_width % 4 == 0 && screen_height % 6 == 0 && compare_fitted(full_width, full_height, full_width * 4) == 0);
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(100, 90, 6);
	port_window_read_status(&status);
	style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	test_check("fullscreen", "F11 again: the window's frame, size and place back (500 x 360 inside)",
		status.fullscreen == 0 && status.switches == 2 && client_is(500, 360) && (style & TEST_STYLE_SIZING) != 0 &&
		compare_fitted(100, 90, 100 * 4) == 0);

	/* Alt+Enter, by the system's messages for keys with Alt held */
	post_alt_key(SCAN_ALT, 0x12, 1);
	post_alt_key(SCAN_ENTER, 0x0d, 1);
	read_pad();
	test_check("fullscreen", "Alt+Enter: Enter does not reach the game as A", nothing_held());
	post_alt_key(SCAN_ENTER, 0x0d, 0);
	post_alt_key(SCAN_ALT, 0x12, 0);
	{
		int waited = present_until_over(full_width, full_height, 7, 1000), inside = client_is(screen_width, screen_height);
		port_window_read_status(&status);
		test_check("fullscreen", "Alt+Enter: full screen", status.fullscreen == 1 && status.switches == 3 && inside);
		if (!(status.fullscreen == 1 && status.switches == 3 && inside))
		{
			snprintf(text, sizeof(text), "Alt+Enter: full screen %d, switches %lu, waited %d ms, inside %u x %u",
				status.fullscreen, status.switches, waited, status.width, status.height);
			test_line("NOTE", "fullscreen", text);
		}
	}
	post_alt_key(SCAN_ALT, 0x12, 1);
	post_alt_key(SCAN_ENTER, 0x0d, 1);
	post_alt_key(SCAN_ENTER, 0x0d, 0);
	post_alt_key(SCAN_ALT, 0x12, 0);
	present_sized(100, 90, 8);
	port_window_read_status(&status);
	test_check("fullscreen", "Alt+Enter again: the window as before", status.fullscreen == 0 && status.switches == 4 &&
		client_is(500, 360));

	/* Alt pressed and let go alone: the system's default would enter its
	   menu's own loop, which holds every message until the menu is left */
	post_alt_key(SCAN_ALT, 0x12, 1);
	post_alt_key(SCAN_ALT, 0x12, 0);
	read_pad();
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("keyboard", "after Alt alone the next key still reaches the game (no menu loop)",
		sticks_are(0, 32767, 0, 0));
	post_key(SCAN_W, 0, 0);
	read_pad();
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "frames %lu, shown again at once %lu, full-screen switches %lu", status.frames,
		status.redraws, status.switches);
	test_line("NOTE", "resize", text);
}

/* HALO2_PORT_WIDESCREEN=1: every picture a third wider than its frame. At scale
   3 a frame's pixel is 4 x 3 of the window's, where the system's stretch is exact */
static void mode_wide(void)
{
	struct test_rect outer = {0, 0, 480, 270}, display;
	unsigned full_width, full_height;
	test_wide = 1;
	if (!present_sized(100, 90, 1) || !(test_window = find_test_window()))
	{
		test_check("wide", "the window opens", 0);
		return;
	}
	test_check("wide", "a frame of 100 x 90 at scale 3: 400 x 270", client_is(400, 270) && compare_fitted(100, 90, 100 * 4) == 0);
	system_adjust(&outer, (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX), 0, 0);
	system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
	present_sized(100, 90, 2);
	test_check("wide", "the player's size (480 x 270 inside): the same picture, black bars at the sides",
		client_is(480, 270) && compare_fitted(100, 90, 100 * 4) == 0);
	/* a frame whose picture is as wide as the display */
	display_rect(&display);
	full_width = (unsigned)(display.right - display.left) / 4;
	full_height = (unsigned)(display.bottom - display.top) / 4;
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_until_over(full_width, full_height, 3, 1000);
	test_check("wide", "full screen: the picture as wide as the display, black bars above and below",
		over_display() && compare_fitted(full_width, full_height, full_width * 4) == 0);
}

/* HALO2_PORT_WINDOW_SCALE=auto: the largest whole scale whose window, its
   frame included, fits the main display's work area (the system parameter
   0x30; the display's size when it gives none), the window centred in it.
   The frame is 320 x 248: in a work area 768 high, scale 3 (744) fits
   only when the window's frame is left out, so the frame's part shows */
static void mode_scale_auto(void)
{
	struct port_window_status status;
	struct test_rect work, frame, outer;
	unsigned expect = 1, scale;
	int room_width, room_height, side_gap, top_gap;
	char text[240];
	if (!system_parameter(0x30u, 0, &work, 0) || work.right <= work.left || work.bottom <= work.top)
		display_rect(&work); /* no window yet: the desktop window's rectangle, or the metrics */
	frame.left = frame.top = frame.right = frame.bottom = 0;
	system_adjust(&frame, 0x00cf0000u, 0, 0);
	room_width = (work.right - work.left) - (frame.right - frame.left);
	room_height = (work.bottom - work.top) - (frame.bottom - frame.top);
	for (scale = 16; scale > 1; scale--)
		if ((int)(320 * scale) <= room_width && (int)(248 * scale) <= room_height)
		{
			expect = scale;
			break;
		}
	if (!present_sized(320, 248, 1))
	{
		test_check("scale", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("scale", "the system has a window of the backend's class", 0);
		return;
	}
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "the work area %d x %d at %d, %d, the window's frame %d x %d: a 320 x 248 frame at "
		"scale %u", work.right - work.left, work.bottom - work.top, work.left, work.top, frame.right - frame.left,
		frame.bottom - frame.top, status.scale);
	test_line("NOTE", "scale", text);
	test_check("scale", "auto: the largest whole scale whose window and its frame fit the work area",
		status.scale == expect && client_is((int)(320 * expect), (int)(248 * expect)) &&
		compare_fitted(320, 248, 320 * 4) == 0);
	outer.left = outer.top = outer.right = outer.bottom = 0;
	system_window_rect(test_window, &outer);
	side_gap = (outer.left - work.left) - (work.right - outer.right);
	top_gap = (outer.top - work.top) - (work.bottom - outer.bottom);
	test_check("scale", "auto: the window lies inside the work area, centred in it",
		outer.left >= work.left && outer.top >= work.top && outer.right <= work.right && outer.bottom <= work.bottom &&
		side_gap >= -1 && side_gap <= 1 && top_gap >= -1 && top_gap <= 1);
}

/* full screen kept over the display (README.md, "Full screen and the
   display's size"): six switches, each ending over the display; the
   window left off the display (as a switch leaves it when it falls in a
   moment the display reads as another program's) is put back once that
   has held for the settle time, and not at once; a change of the display's settings the system tells of
   puts it back at once; a minimised window is left alone; full screen
   off gives the window back as it was. Then a hold: full screen for
   HOLD_MS with frames every 40 ms, the display read at each, while test.py
   starts another program of Wine's on another desktop (the moment it
   starts is when the display can read as another's), and the window over
   the display at the end. */
#define TEST_HOLD_MS 6000
#define TEST_SETTLE_MS 250

/* the window left off the display, as a switch in a moment the display
   read as another's leaves it: 100 x 60 larger than the display, at its
   corner (not the 1920 x 826 seen under Wine, so that a moment of that
   reading during the check cannot pass for the display) */
static void place_off_display(const struct test_rect *display)
{
	system_place(test_window, NULL, display->left, display->top, display->right - display->left + 100,
		display->bottom - display->top + 60, 0x0004u | 0x0010u);
}

/* the window against the display as the test read it at the step's start */
static int over_rect(const struct test_rect *display)
{
	struct test_rect at;
	return system_window_rect(test_window, &at) && same_rect(display, &at);
}

static void mode_fullscreen_display(void)
{
	struct port_window_status status;
	struct test_rect display, before, at;
	int pair, on_ok = 0, off_ok = 0, waited, most_waited = 0, odd_readings = 0, readings = 0, zero_width = 0;
	unsigned long refits, frames, undrawn, presented;
	unsigned elapsed, w, h;
	char text[300];
	if (!present_sized(160, 120, 1))
	{
		test_check("display", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("display", "the system has a window of the backend's class", 0);
		return;
	}
	/* frames a quarter of the display each way: full screen at a whole
	   factor, where the system's stretch is exact */
	display_rect(&display);
	w = (unsigned)(display.right - display.left) / 4;
	h = (unsigned)(display.bottom - display.top) / 4;
	if (w > 640 || h > 480 || w * 4 != (unsigned)(display.right - display.left) ||
		h * 4 != (unsigned)(display.bottom - display.top))
	{
		test_check("display", "the display is four times a frame the test can make", 0);
		return;
	}
	present_sized(w, h, 1);
	system_window_rect(test_window, &before);
	snprintf(text, sizeof(text), "the display %ld x %ld at %ld, %ld", (long)(display.right - display.left),
		(long)(display.bottom - display.top), (long)display.left, (long)display.top);
	test_line("NOTE", "display", text);

	/* six switches: F11 three times on and three times off */
	for (pair = 0; pair < 3; pair++)
	{
		post_key(SCAN_F11, 1, 0);
		post_key(SCAN_F11, 0, 0);
		waited = present_until_over(w, h, 2, 1000);
		port_window_read_status(&status);
		display_rect(&display);
		if (waited >= 0 && status.fullscreen == 1 && client_is(display.right - display.left, display.bottom - display.top))
			on_ok++;
		if (waited > most_waited)
			most_waited = waited;
		post_key(SCAN_F11, 1, 0);
		post_key(SCAN_F11, 0, 0);
		present_sized(w, h, 3);
		wait_back(w, h, 3, &before, 1000, "a switch of six");
		port_window_read_status(&status);
		system_window_rect(test_window, &at);
		if (status.fullscreen == 0 && same_rect(&at, &before))
			off_ok++;
	}
	snprintf(text, sizeof(text), "six switches: on %d of 3 over the display's own size, off %d of 3 as before; "
		"the longest wait for the display's size %d ms", on_ok, off_ok, most_waited);
	test_check("display", text, on_ok == 3 && off_ok == 3 && most_waited <= 2 * TEST_SETTLE_MS + 80);

	/* left off the display: back after the settle time, not at once */
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_until_over(w, h, 4, 1000);
	display_rect(&display);
	port_window_read_status(&status);
	refits = status.refits;
	{
		/* the frame right after, and one 100 ms later; the second tells
		   only while less than the settle time has passed (a host as busy
		   as several Wine programs at once can sleep longer) */
		uint32_t began;
		unsigned first, second;
		int first_ok, second_ok;
		place_off_display(&display);
		began = system_ticks();
		present_sized(w, h, 5);
		port_window_read_status(&status);
		first = system_ticks() - began;
		first_ok = !over_rect(&display) && status.refits == refits && status.fullscreen == 1;
		test_sleep(100);
		present_sized(w, h, 5);
		second = system_ticks() - began;
		port_window_read_status(&status);
		second_ok = second + 20 >= TEST_SETTLE_MS || (!over_rect(&display) && status.refits == refits);
		test_check("display", "full screen left off the display (100 x 60 larger): not put back at once (the next "
			"frame, and one 100 ms later)", first_ok && second_ok && first < TEST_SETTLE_MS);
		if (!first_ok || !second_ok || first >= TEST_SETTLE_MS || second + 20 >= TEST_SETTLE_MS)
		{
			snprintf(text, sizeof(text), "not at once: the next frame %u ms after (%s), the later one %u ms after (%s)",
				first, first_ok ? "still off" : "put back", second, second + 20 >= TEST_SETTLE_MS ? "too late to tell" :
				second_ok ? "still off" : "put back");
			test_line("NOTE", "display", text);
		}
	}
	test_sleep(TEST_SETTLE_MS + 50);
	present_sized(w, h, 5);
	port_window_read_status(&status);
	{
		int over = over_rect(&display);
		long wrong = compare_fitted(w, h, w * 4);
		test_check("display", "once that has held for the settle time: over the display again, counted once, the "
			"frame shown fitted to it", over && status.refits == refits + 1 && status.redraws > 0 && wrong == 0);
		if (!over || status.refits != refits + 1 || wrong)
		{
			snprintf(text, sizeof(text), "over the display %d, put back %lu times, frames shown again %lu, pixels "
				"apart %ld", over, status.refits - refits, status.redraws, wrong);
			test_line("NOTE", "display", text);
		}
	}

	/* the system tells of a change of the display's settings: at once */
	place_off_display(&display);
	system_post(test_window, 0x7e, 32, (intptr_t)((display.right - display.left) & 0xffff) |
		(intptr_t)((display.bottom - display.top) & 0xffff) << 16);
	present_sized(w, h, 6);
	port_window_read_status(&status);
	test_check("display", "a change of the display's settings told by the system: over the display at the next frame",
		over_rect(&display) && status.refits == refits + 2);

	/* minimised: left alone, and nothing drawn */
	port_window_read_status(&status);
	frames = status.frames;
	undrawn = status.undrawn;
	presented = 0;
	system_show_window(test_window, 6);
	for (elapsed = 0; elapsed < 2 * TEST_SETTLE_MS; elapsed += 40)
	{
		present_sized(w, h, 7);
		presented++;
		test_sleep(40);
	}
	port_window_read_status(&status);
	test_check("display", "a minimised full-screen window is left minimised (not put back over the display)",
		system_iconic(test_window) && status.refits == refits + 2);
	test_check("display", "and draws nothing: each frame counted as not drawn, none as shown",
		status.undrawn - undrawn == presented && status.frames == frames);
	system_show_window(test_window, 9);
	waited = present_until_over(w, h, 8, 1000);
	test_check("display", "restored: over the display again", waited >= 0);

	/* the hold, while test.py starts another program of Wine's */
	port_window_read_status(&status);
	refits = status.refits;
	test_line("NOTE", "display", "hold begins");
	for (elapsed = 0; elapsed < TEST_HOLD_MS; elapsed += 40)
	{
		struct test_rect now;
		present_sized(w, h, 9);
		readings++;
		zero_width += system_metric(0) == 0;
		if (!display_rect(&now) || !same_rect(&now, &display))
		{
			if (!odd_readings)
			{
				snprintf(text, sizeof(text), "during the hold the display read %ld x %ld at %ld ms",
					(long)(now.right - now.left), (long)(now.bottom - now.top), (long)elapsed);
				test_line("NOTE", "display", text);
			}
			odd_readings++;
		}
		test_sleep(40);
	}
	waited = present_until_over(w, h, 9, 1000);
	port_window_read_status(&status);
	display_rect(&at);
	snprintf(text, sizeof(text), "hold of %d ms: %d of %d readings of the display were not %ld x %ld (the screen's "
		"width metric alone read 0 at %d); full screen put over the display again %lu times", TEST_HOLD_MS, odd_readings,
		readings, (long)(display.right - display.left), (long)(display.bottom - display.top), zero_width,
		status.refits - refits);
	test_line("NOTE", "display", text);
	test_check("display", "after the hold: over the display's own size", waited >= 0 && same_rect(&at, &display) &&
		client_is(display.right - display.left, display.bottom - display.top));

	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(w, h, 10);
	wait_back(w, h, 10, &before, 1000, "after the hold");
	system_window_rect(test_window, &at);
	port_window_read_status(&status);
	test_check("display", "full screen off: the window's frame, size and place as before", status.fullscreen == 0 &&
		same_rect(&at, &before));
}

/* another program of Wine's, started by test.py during the hold above:
   the display as it reads here, on another desktop */
static void mode_display(void)
{
	struct test_rect display;
	char text[200];
	int got = display_rect(&display);
	snprintf(text, sizeof(text), "the display read here: %ld x %ld", got ? (long)(display.right - display.left) : 0L,
		got ? (long)(display.bottom - display.top) : 0L);
	test_line("NOTE", "display", text);
	test_check("display", "the second program reads a display", got);
}

/* a gamepad script beside the window (test.py sets HALO2_PORT_GAMEPAD_SCRIPT
   to a file by its Windows path, as port/link.py's Windows runs do): the
   window leaves the first port to the script and takes the next, and no
   state of the window's ever goes to the script's port */
static void mode_script(void)
{
	struct port_window_status status;
	int i;
	test_check("script", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	test_check("script", "the script's file is found by its Windows path: port 0 plugged in for the script, the "
		"window in port 1", status.port == 1 && status.script_port == 0 && test_pad.plugged == 3u &&
		test_pad.claims == 1 && test_pad.port == 1);
	for (i = 0; i < 10; i++)
	{
		present_test_frame();
		read_pad();
	}
	test_check("script", "the window gives its state to its own port after frames and before reads, never to the "
		"script's", test_pad.given >= 10 && test_pad.given_elsewhere == 0);
}

/* ---- one display reading made to fail (window_system.c's stand-ins) ----

   The backend's five calls for the display's place and the free room are
   handed to the stand-ins below (port_window_system_stand_in). Each one
   answers as the system does, fails, or (the display named for the
   window, the screen's metrics) gives a place of the test's. The rule
   (README.md, "Full screen and the display's size"): the display named
   for the window, else the desktop window's rectangle, else the metrics,
   else the last reading that gave a size; the free room: the work area,
   else the same main display less the window's frame. */
enum
{
	READ_SYSTEM = 0, READ_FAIL = 1, READ_GIVE = 2
};

struct test_monitor
{
	uint32_t size;
	struct test_rect whole, work;
	uint32_t flags;
};

static struct
{
	int monitor, monitor_info, desktop, metrics, work;
	struct test_rect monitor_rect, metrics_rect;
	unsigned long asked_monitor, asked_desktop, asked_metrics, asked_work;
} fake;

#define FAKE_MONITOR ((void *)(uintptr_t)0x5a5a0u)

static void *TEST_SYSTEM_CALL fake_monitor_of(void *window, uint32_t flags)
{
	fake.asked_monitor++;
	if (fake.monitor == READ_SYSTEM)
		return system_monitor_of(window, flags);
	return fake.monitor == READ_GIVE ? FAKE_MONITOR : NULL;
}

static int TEST_SYSTEM_CALL fake_monitor_info(void *monitor, void *info)
{
	if (monitor != FAKE_MONITOR)
		return system_monitor_info(monitor, info);
	if (fake.monitor_info == READ_FAIL)
		return 0;
	((struct test_monitor *)info)->whole = fake.monitor_rect;
	((struct test_monitor *)info)->work = fake.monitor_rect;
	((struct test_monitor *)info)->flags = 1;
	return 1;
}

static int TEST_SYSTEM_CALL fake_window_rect(void *window, struct test_rect *rect)
{
	if (window == system_desktop())
	{
		fake.asked_desktop++;
		if (fake.desktop == READ_FAIL)
			return 0;
	}
	return system_window_rect(window, rect);
}

static int TEST_SYSTEM_CALL fake_metric(int index)
{
	if (index == 0 || index == 1)
	{
		fake.asked_metrics++;
		if (fake.metrics == READ_FAIL)
			return 0;
		if (fake.metrics == READ_GIVE)
			return index == 0 ? fake.metrics_rect.right : fake.metrics_rect.bottom;
	}
	return system_metric(index);
}

static int TEST_SYSTEM_CALL fake_parameter(uint32_t what, uint32_t number, void *value, uint32_t update)
{
	if (what == 0x30u)
	{
		fake.asked_work++;
		if (fake.work == READ_FAIL)
			return 0;
	}
	return system_parameter(what, number, value, update);
}

static int give_stand_ins(void)
{
	int given = port_window_system_stand_in("MonitorFromWindow", (void *)fake_monitor_of) +
		port_window_system_stand_in("GetMonitorInfoA", (void *)fake_monitor_info) +
		port_window_system_stand_in("GetWindowRect", (void *)fake_window_rect) +
		port_window_system_stand_in("GetSystemMetrics", (void *)fake_metric) +
		port_window_system_stand_in("SystemParametersInfoA", (void *)fake_parameter);
	int refused = port_window_system_stand_in("CreateWindowExA", (void *)fake_metric) == 0 &&
		port_window_system_stand_in(NULL, (void *)fake_metric) == 0;
	test_check("stand-ins", "the backend takes a stand-in for each of its five display calls, and refuses another "
		"name", given == 5 && refused);
	return given == 5;
}

static void set_rect(struct test_rect *rect, int left, int top, int right, int bottom)
{
	rect->left = left;
	rect->top = top;
	rect->right = right;
	rect->bottom = bottom;
}

/* the expected scale of a 320 x 240 frame with HALO2_PORT_WINDOW_SCALE=
   auto in a free room of the main display's size less the window's frame */
static unsigned expected_scale(int display_width, int display_height)
{
	struct test_rect frame;
	unsigned scale;
	set_rect(&frame, 0, 0, 0, 0);
	system_adjust(&frame, 0x00cf0000u, 0, 0);
	for (scale = 16; scale > 1; scale--)
		if ((int)(320 * scale) <= display_width - (frame.right - frame.left) &&
			(int)(240 * scale) <= display_height - (frame.bottom - frame.top))
			return scale;
	return 1;
}

/* the window over the rectangle; NULL: over the desktop window's
   rectangle as it reads now (it can read otherwise for a moment while
   another program of the prefix starts, README.md) */
static int over_expected(const struct test_rect *expect)
{
	struct test_rect desktop;
	if (expect)
		return over_rect(expect);
	set_rect(&desktop, 0, 0, 0, 0);
	return system_window_rect(system_desktop(), &desktop) && desktop.right > desktop.left &&
		desktop.bottom > desktop.top && over_rect(&desktop);
}

/* F11; frames (every 40 ms) until the window lies over the rectangle, at
   most for the time given: 1 when it does */
static int switch_until_over(const struct test_rect *expect, unsigned most)
{
	unsigned waited = 0;
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(320, 240, 2);
	while (!over_expected(expect))
	{
		if (waited >= most)
			return 0;
		test_sleep(40);
		waited += 40;
		present_sized(320, 240, 2);
	}
	return 1;
}

static void switch_off(void)
{
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(320, 240, 3);
}

static void note_place(const char *what)
{
	struct test_rect at;
	char text[200];
	set_rect(&at, 0, 0, 0, 0);
	system_window_rect(test_window, &at);
	snprintf(text, sizeof(text), "%s: the window at %ld, %ld, %ld x %ld", what, (long)at.left, (long)at.top,
		(long)(at.right - at.left), (long)(at.bottom - at.top));
	test_line("NOTE", "display", text);
}

/* the readings failing one at a time (test.py sets HALO2_PORT_WINDOW_SCALE=
   auto). At the opening the work area and the desktop window's rectangle
   fail and the metrics give 900 x 700: the free room comes from the
   metrics. Then full screen: over the display named for the window
   (800 x 600 at 40, 20); with that call failing, or its place, over the
   desktop window's rectangle (the metrics still giving 900 x 700, which
   must not be taken); with that failing too, over the metrics' 900 x 700;
   with every reading failing, over the last reading that gave a size, and
   kept there; with the readings back, over the display's own size after
   the settle time */
static void mode_display_fail(void)
{
	struct port_window_status status;
	struct test_rect before, desktop, named, metrics, at;
	unsigned long refits;
	unsigned elapsed;
	int ok;
	char text[200];
	if (!give_stand_ins())
		return;
	set_rect(&metrics, 0, 0, 900, 700);
	set_rect(&named, 40, 20, 840, 620);
	fake.metrics_rect = metrics;
	fake.monitor_rect = named;
	fake.work = fake.desktop = READ_FAIL;
	fake.metrics = READ_GIVE;
	if (!present_sized(320, 240, 1))
	{
		test_check("display", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("display", "the system has a window of the backend's class", 0);
		return;
	}
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "the opening, the work area and the desktop's rectangle failing: scale %u (%lu "
		"readings of the work area, %lu of the desktop's rectangle, %lu of the metrics)", status.scale,
		fake.asked_work, fake.asked_desktop, fake.asked_metrics);
	test_line("NOTE", "display", text);
	test_check("display", "the work area and the desktop window's rectangle failing at the opening: the free room is "
		"the metrics' 900 x 700 less the window's frame", status.scale == expected_scale(900, 700) &&
		status.scale != expected_scale(1024, 768) && fake.asked_work > 0 && fake.asked_desktop > 0 &&
		fake.asked_metrics > 0);
	fake.work = fake.desktop = READ_SYSTEM;
	system_window_rect(test_window, &before);
	set_rect(&desktop, 0, 0, 0, 0);
	system_window_rect(system_desktop(), &desktop);
	snprintf(text, sizeof(text), "the desktop window's rectangle %ld x %ld at %ld, %ld", (long)(desktop.right -
		desktop.left), (long)(desktop.bottom - desktop.top), (long)desktop.left, (long)desktop.top);
	test_line("NOTE", "display", text);

	/* the display named for the window */
	fake.monitor = READ_GIVE;
	ok = switch_until_over(&named, 1000);
	port_window_read_status(&status);
	test_check("display", "a display named for the window: full screen over its place (800 x 600 at 40, 20)",
		ok && status.fullscreen == 1);
	if (!ok)
		note_place("named display");
	switch_off();
	wait_back(320, 240, 3, &before, 1000, "a display named");
	system_window_rect(test_window, &at);
	test_check("display", "full screen off: the window back as before", same_rect(&at, &before));

	/* a display named, its place failing: the desktop window's rectangle */
	fake.monitor_info = READ_FAIL;
	ok = switch_until_over(NULL, 1000);
	test_check("display", "the named display's place failing: full screen over the desktop window's rectangle, not "
		"the metrics' 900 x 700", ok && !same_rect(&desktop, &metrics));
	if (!ok)
		note_place("the place failing");
	switch_off();

	/* no display named: the desktop window's rectangle */
	fake.monitor = READ_FAIL;
	fake.monitor_info = READ_SYSTEM;
	ok = switch_until_over(NULL, 1000);
	test_check("display", "no display named for the window: full screen over the desktop window's rectangle, not "
		"the metrics' 900 x 700", ok);
	if (!ok)
		note_place("no display named");
	switch_off();

	/* and the desktop window's rectangle failing: the metrics */
	fake.desktop = READ_FAIL;
	ok = switch_until_over(&metrics, 1000);
	test_check("display", "no display named and the desktop window's rectangle failing: full screen over the "
		"metrics' 900 x 700", ok);
	if (!ok)
		note_place("the desktop failing");
	switch_off();

	/* every reading failing: the last one that gave a size */
	fake.metrics = READ_FAIL;
	ok = switch_until_over(&metrics, 1000);
	port_window_read_status(&status);
	test_check("display", "every reading failing: full screen all the same, over the last reading that gave a size "
		"(900 x 700)", ok && status.fullscreen == 1);
	refits = status.refits;
	for (elapsed = 0; elapsed < 3 * TEST_SETTLE_MS; elapsed += 40)
	{
		present_sized(320, 240, 4);
		test_sleep(40);
	}
	port_window_read_status(&status);
	test_check("display", "every reading failing for three times the settle time in full screen: the window stays "
		"where it is, not put anywhere else", over_rect(&metrics) && status.refits == refits &&
		status.fullscreen == 1);

	/* the readings back: the display's own size, once it has held (timed
	   by the system's clock from the frame before the first that sees it) */
	fake.monitor = fake.desktop = fake.metrics = READ_SYSTEM;
	{
		uint32_t began = system_ticks();
		elapsed = 0;
		present_sized(320, 240, 5);
		while (!over_display() && elapsed < 2000)
		{
			test_sleep(40);
			present_sized(320, 240, 5);
			elapsed = system_ticks() - began;
		}
	}
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "the readings back: over the display's own size after %u ms", elapsed);
	test_line("NOTE", "display", text);
	test_check("display", "the readings back: full screen put over the display's own size after the settle time, "
		"counted once", over_display() && elapsed + 20 >= TEST_SETTLE_MS && status.refits == refits + 1);
	switch_off();
	wait_back(320, 240, 3, &before, 1000, "at the end");
	system_window_rect(test_window, &at);
	port_window_read_status(&status);
	test_check("display", "full screen off at the end: the window back as before", status.fullscreen == 0 &&
		same_rect(&at, &before));
}

/* no reading ever gives a size (test.py sets HALO2_PORT_WINDOW_SCALE=auto):
   the window opens at scale 1 as the free room is not known; full screen
   is refused and the window stays as it is; once the metrics give
   900 x 700, full screen goes over it */
static void mode_display_none(void)
{
	struct port_window_status status;
	struct test_rect before, at, metrics;
	if (!give_stand_ins())
		return;
	set_rect(&metrics, 0, 0, 900, 700);
	fake.metrics_rect = metrics;
	fake.monitor = fake.work = fake.desktop = fake.metrics = READ_FAIL;
	if (!present_sized(320, 240, 1))
	{
		test_check("display", "the window opens", 0);
		test_window = find_test_window();
		note_window_shape("display", "the first frame not shown");
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("display", "the system has a window of the backend's class", 0);
		return;
	}
	port_window_read_status(&status);
	test_check("display", "no reading of the display at the opening: scale 1, the free room not known",
		status.scale == 1 && client_is(320, 240));
	system_window_rect(test_window, &before);
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(320, 240, 2);
	present_sized(320, 240, 2);
	port_window_read_status(&status);
	system_window_rect(test_window, &at);
	test_check("display", "no reading of the display ever: full screen refused, the window stays as it is",
		status.fullscreen == 0 && status.switches == 0 && same_rect(&at, &before));
	fake.metrics = READ_GIVE;
	test_check("display", "the metrics giving 900 x 700: full screen over it", switch_until_over(&metrics, 1000));
	switch_off();
	wait_back(320, 240, 3, &before, 1000, "display-none");
	system_window_rect(test_window, &at);
	test_check("display", "full screen off: the window back as before", same_rect(&at, &before));
	if (!same_rect(&at, &before))
	{
		char text[200];
		snprintf(text, sizeof(text), "before full screen the window was at (%ld, %ld) to (%ld, %ld)",
			(long)before.left, (long)before.top, (long)before.right, (long)before.bottom);
		test_line("NOTE", "display", text);
		note_window_shape("display", "after full screen off");
	}
}

/* the system's cut while the display reads no size (under Wine, for a
   moment while another program of the prefix starts, a window being
   placed is cut to the smallest a window can be: no inside, so nothing is
   shown; README.md, "Full screen and the display's size"). Here
   the display's readings fail through the stand-ins and the test makes
   the cut itself with the system's own size call: the window must leave
   it while the display reads nothing, ask for its size again once the
   display reads one, and keep the player's own size */
static void cut_window(void)
{
	fake.desktop = fake.metrics = READ_FAIL;
	system_place(test_window, NULL, 0, 0, 1, 1, 0x0002u | 0x0004u | 0x0010u);
}

static void mode_cut(void)
{
	struct port_window_status status;
	struct test_rect outer;
	unsigned long frames;
	int shown;
	if (!give_stand_ins())
		return;
	if (!present_sized(320, 240, 1))
	{
		test_check("cut", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("cut", "the system has a window of the backend's class", 0);
		return;
	}
	test_check("cut", "the window opens at the frame's size times 2 (640 x 480 inside)", client_is(640, 480));
	cut_window();
	port_window_read_status(&status);
	frames = status.frames;
	shown = present_sized(320, 240, 2);
	shown += present_sized(320, 240, 2);
	port_window_read_status(&status);
	test_check("cut", "cut while the display reads no size: the window is left as the system cut it (nothing "
		"shown, its size not asked for again)", shown == 0 && status.frames == frames && !client_is(640, 480) &&
		port_window_system_asked_again() == 0);
	fake.desktop = fake.metrics = READ_SYSTEM;
	present_sized(320, 240, 3);
	shown = present_sized(320, 240, 3);
	test_check("cut", "once the display reads a size the window asks for its size again at the frame's events, "
		"once, and the next frame is shown whole", shown == 1 && client_is(640, 480) &&
		port_window_system_asked_again() == 1 && compare_window(320, 240, 320 * 4, 2) == 0);
	/* the player's own size, given while the display reads one */
	outer.left = outer.top = 0;
	outer.right = 500;
	outer.bottom = 360;
	system_adjust(&outer, 0x00cf0000u, 0, 0);
	system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
	present_sized(320, 240, 4);
	shown = present_sized(320, 240, 4);
	test_check("cut", "the player's size (500 x 360 inside) is kept: the window does not ask for its own again",
		shown == 1 && client_is(500, 360) && port_window_system_asked_again() == 1);
	cut_window();
	present_sized(320, 240, 5);
	fake.desktop = fake.metrics = READ_SYSTEM;
	present_sized(320, 240, 5);
	shown = present_sized(320, 240, 5);
	test_check("cut", "a later cut is put back to the player's size, not the window's first",
		shown == 1 && client_is(500, 360) && port_window_system_asked_again() == 2);
}

/* Wine's ordinary desktop here has no display: the system refuses the
   window, the window says so once and the run goes on without it */
static void mode_no_display(void)
{
	struct port_window_status status;
	int first = present_test_frame(), second = present_test_frame();
	port_window_read_status(&status);
	test_check("fallback", "without a display the frame is not shown, and the run goes on", first == 0 &&
		second == 0 && status.state == PORT_WINDOW_FAILED && port_window_wanted() == 0);
	test_check("fallback", "no keyboard gamepad is plugged in", test_pad.claims == 0 && status.port == -1);
	test_sleep(60);
	test_check("fallback", "with no window port_window_answer does nothing (0)", port_window_answer() == 0);
}

/* the window answered within a long frame (port_window_answer, README.md
   "Answered within a long frame") on the system's own calls: with no
   frame and no read, an answer 50 ms after the last events takes the
   window's waiting messages (a key and a button) and the next read has
   them; called again at once it takes nothing; on another thread
   nothing; a frame of 2.5 s with the answer called every 20 ms keeps
   taking them at most every 50 ms, and
   the title's rate (HALO2_PORT_WINDOW_TITLE_RATE=1, test.py) is given
   again within it, and says at last that the game loads, as the system
   reads the title */
static int test_answered_elsewhere = -1;

static void *answer_elsewhere(void *unused)
{
	(void)unused;
	test_answered_elsewhere = port_window_answer();
	return NULL;
}

static void mode_answer(void)
{
	struct port_window_status status;
	unsigned long events, reads, answers, updates;
	int first, quick = 0, i, after_frame, after_read, wheel[6];
	pthread_t thread;
	struct timespec began, now;
	char text[160], title[96];
	present_test_frame();
	test_window = find_test_window();
	if (!test_window || !test_pad.before_read)
	{
		test_check("answer", "the window is open", 0);
		return;
	}
	if (system_get_focus() != test_window)
	{
		system_set_focus(test_window);
		present_test_frame();
	}
	read_pad();
	port_window_read_status(&status);
	events = status.events;
	reads = status.reads;
	post_key(SCAN_W, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	test_sleep(60);
	first = port_window_answer();
	port_window_read_status(&status);
	test_check("answer", "within a frame, with no read, 50 ms after the last events: the answer takes the waiting "
		"messages (a key and a button)", first == 1 && status.events >= events + 2 && status.reads == reads &&
		status.answers == 1);
	read_pad();
	test_check("answer", "the game's next read: W and the left button held", test_pad.left_y == 32767 &&
		test_pad.analog[7] == 255);
	for (i = 0; i < 100; i++)
		quick += port_window_answer();
	snprintf(text, sizeof(text), "of 100 calls back to back, %d took the events", quick);
	test_line("NOTE", "answer", text);
	test_check("answer", "called again at once (100 calls back to back): within 50 ms of the last events nothing "
		"is taken (at most a few of them, a call held up by the host)", quick <= 5);
	test_sleep(60);
	if (pthread_create(&thread, NULL, answer_elsewhere, NULL) == 0)
		pthread_join(thread, NULL);
	test_check("answer", "on a thread other than the presenting one: nothing (0)", test_answered_elsewhere == 0);
	/* the 50 ms run from the last taking of the messages, the frames' and
	   the reads' own as well as the answers' */
	test_sleep(60);
	present_test_frame();
	after_frame = port_window_answer();
	test_sleep(60);
	read_pad();
	after_read = port_window_answer();
	test_check("answer", "an answer at once after a frame, or after a read, takes nothing: they took the messages "
		"themselves", after_frame == 0 && after_read == 0);
	post_key(SCAN_W, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	port_window_read_status(&status);
	updates = status.title_updates;
	answers = status.answers;
	clock_gettime(CLOCK_MONOTONIC, &began);
	do
	{
		port_window_answer();
		test_sleep(20);
		clock_gettime(CLOCK_MONOTONIC, &now);
	} while ((double)(now.tv_sec - began.tv_sec) + (double)(now.tv_nsec - began.tv_nsec) * 1e-9 < 2.5);
	port_window_read_status(&status);
	title[0] = 0;
	system_get_text(test_window, title, (int)sizeof(title));
	snprintf(text, sizeof(text), "a frame of 2.5 s: %lu answers, %lu us in them; the title \"%s\"",
		status.answers - answers, status.answer_microseconds, title);
	test_line("NOTE", "answer", text);
	test_check("answer", "a frame of 2.5 s, the answer called every 20 ms: the answers keep taking the messages, "
		"every 50 ms at most (at least 25 of them, at most 50)", status.answers - answers >= 25 &&
		status.answers - answers <= 50);
	test_check("answer", "and the title's rate given again within it; after two seconds it says that the game loads "
		"(as the system reads the title)", status.title_updates > updates &&
		strcmp(title, "Halo 2 (native port): loading, please wait") == 0);
	read_pad();
	test_check("answer", "the keys let go within it read as let go", nothing_held());
	/* what is pressed and let go early in a frame of
	   1.2 s, whose answers take the messages some twenty times and hand the
	   state over at each once the reads have been quiet for half a second */
	post_key(SCAN_W, 1, 0);
	post_key(SCAN_W, 0, 0);
	post_key(SCAN_Q, 1, 0);
	post_key(SCAN_Q, 0, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)240 << 16, 0);
	clock_gettime(CLOCK_MONOTONIC, &began);
	do
	{
		port_window_answer();
		test_sleep(20);
		clock_gettime(CLOCK_MONOTONIC, &now);
	} while ((double)(now.tv_sec - began.tv_sec) + (double)(now.tv_nsec - began.tv_nsec) * 1e-9 < 1.2);
	for (i = 0; i < 6; i++)
	{
		read_pad();
		wheel[i] = test_pad.analog[3] == 255;
		if (i == 0)
			test_check("answer", "a key of a stick, a key of a button and a mouse button tapped early in a frame of 1.2 s: "
				"all three at the game's next read", test_pad.left_y == 32767 && test_pad.analog[1] == 255 &&
				test_pad.analog[7] == 255);
		else if (i == 1)
			test_check("answer", "the read after that has the three let go", test_pad.left_y == 0 &&
				test_pad.analog[1] == 0 && test_pad.analog[7] == 0);
	}
	test_check("answer", "two notches of the wheel in the frame are two presses of two reads each",
		wheel[0] && wheel[1] && !wheel[2] && wheel[3] && wheel[4] && !wheel[5]);
	/* how long the window went unanswered, as the window counts
	   it: 0.7 s with no frame, read or answer is one stretch of half a
	   second or more, counted at the next taking */
	port_window_read_status(&status);
	answers = status.unanswered_half_seconds;
	test_sleep(700);
	first = port_window_answer();
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "unanswered: the longest stretch between two takings %lu us, %lu of half a second "
		"or more", status.unanswered_longest_microseconds, status.unanswered_half_seconds);
	test_line("NOTE", "answer", text);
	test_check("answer", "0.7 s with no frame, read or answer: the next taking counts one stretch of half a second "
		"or more, and the longest stretch is that long", first == 1 && status.unanswered_half_seconds == answers + 1 &&
		status.unanswered_longest_microseconds >= 700000 && status.unanswered_longest_microseconds < 10000000);
}

/* The scripted keyboard and mouse (HALO2_PORT_WINDOW_KEY_SCRIPT,
   README.md "A scripted keyboard and mouse") through the system's own
   calls: test.py gives the script it gives the Linux test, by its Windows
   path. A frame and then a read, as the game makes them, until the script
   has made its last step; each read's state is written as a line, which
   test.py compares with the Linux program's reads of the same script (there
   equal, read for read, to the runtime's scripted gamepad). */
static void mode_keys(void)
{
	struct port_window_status status;
	int reads = 0, quiet = 0, held = 0;
	test_check("keys", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	test_check("keys", "the window read the key script by its Windows path: its steps, and the eight lines it "
		"cannot read left out", status.key_script_steps > 0 && status.key_script_refused == 8 &&
		status.key_script_made == 0 && status.port == 0);
	if (!test_pad.before_read)
	{
		test_check("keys", "the runtime calls the window before each read of its port", 0);
		return;
	}
	while (reads < 1400)
	{
		present_test_frame();
		read_pad();
		reads++;
		fprintf(test_out, "STATE %d %04x %02x%02x%02x%02x%02x%02x%02x%02x %d %d %d %d\n", reads, test_pad.buttons,
			test_pad.analog[0], test_pad.analog[1], test_pad.analog[2], test_pad.analog[3], test_pad.analog[4],
			test_pad.analog[5], test_pad.analog[6], test_pad.analog[7], test_pad.left_x, test_pad.left_y,
			test_pad.right_x, test_pad.right_y);
		if (nothing_held())
			quiet++;
		else
			quiet = 0, held++;
		port_window_read_status(&status);
		if (status.key_script_made == (unsigned long)status.key_script_steps && quiet >= 40)
			break;
		test_sleep(10);
	}
	fflush(test_out);
	test_check("keys", "the script made every step it read, and the reads saw keys held", status.key_script_made ==
		(unsigned long)status.key_script_steps && held >= 100);
	test_check("keys", "every read went through the window's call before it", status.reads == (unsigned long)reads);
}

/* The walk key (README.md "Your own keys") through the system's own
   calls: the default map's left shift, by its scan code in the key
   messages (the right shift has another and is no walk key). While it is
   down the left stick's keys push the stick part of the way: the value
   test.py gives (9000 + HALO2_PORT_WINDOW_WALK x 23767, cut to a whole
   number; half by default), the same value the Linux program checks. */
static void mode_walk(const char *value_text)
{
	struct port_window_status status;
	char text[200];
	int high = 0, low;
	for (; *value_text >= '0' && *value_text <= '9'; value_text++)
		high = high * 10 + (*value_text - '0');
	low = high == 32767 ? -32768 : -high;
	if (!present_test_frame())
	{
		test_check("walk", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	port_window_read_status(&status);
	test_check("walk", "the window opens with its keyboard and mouse in port 0 and its call before a read",
		test_window != NULL && status.port == 0 && test_pad.before_read != NULL);
	if (!test_window || !test_pad.before_read)
		return;
	if (system_get_focus() != test_window)
	{
		system_set_focus(test_window);
		present_test_frame();
	}
	read_pad();
	snprintf(text, sizeof(text), "a held key of the left stick must give %d with the walk key down", high);
	test_line("NOTE", "walk", text);

	post_key(SCAN_LEFT_SHIFT, 1, 0);
	read_pad();
	test_check("walk", "left shift alone: nothing held", nothing_held());
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("walk", "left shift with W: the left stick up, part of the way", sticks_are(0, high, 0, 0));
	post_key(SCAN_LEFT_SHIFT, 1, 1);
	read_pad();
	test_check("walk", "the same at the next read, after the held shift's repeated key message",
		sticks_are(0, high, 0, 0));
	post_key(SCAN_D, 1, 0);
	read_pad();
	test_check("walk", "with W and D: up and right, each axis that part", sticks_are(high, high, 0, 0));
	post_key(SCAN_W, 0, 0);
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_S, 1, 0);
	post_key(SCAN_A, 1, 0);
	read_pad();
	test_check("walk", "with S and A: down and left, each axis that part", sticks_are(low, low, 0, 0));
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	read_pad();
	test_check("walk", "left shift up, S and A still down: the stick at its end again",
		sticks_are(-32768, -32768, 0, 0));
	post_key(SCAN_RIGHT_SHIFT, 1, 0);
	read_pad();
	test_check("walk", "the right shift is not the walk key: the stick stays at its end",
		sticks_are(-32768, -32768, 0, 0));
	post_key(SCAN_RIGHT_SHIFT, 0, 0);
	post_key(SCAN_LEFT_SHIFT, 1, 0);
	read_pad();
	test_check("walk", "left shift down again: part of the way again", sticks_are(low, low, 0, 0));
	post_key(SCAN_S, 0, 0);
	post_key(SCAN_A, 0, 0);

	/* the walk key is the left stick's alone */
	post_key(SCAN_I, 1, 0);
	post_key(SCAN_L, 1, 0);
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_UP, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	read_pad();
	test_check("walk", "with left shift down the right stick's keys keep its end, and the buttons, the pad's "
		"directions and the triggers are as without it", sticks_are(0, 0, 32767, 32767) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 255) && test_pad.buttons == 0x01);
	post_key(SCAN_I, 0, 0);
	post_key(SCAN_L, 0, 0);
	post_key(SCAN_SPACE, 0, 0);
	post_key(SCAN_UP, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	read_pad();
	test_check("walk", "every key up: nothing held", nothing_held());

	/* tapped between two reads it counts at the next one, as any key does */
	post_key(SCAN_W, 1, 0);
	post_key(SCAN_LEFT_SHIFT, 1, 0);
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	read_pad();
	test_check("walk", "left shift tapped between two reads while W is down: that read has the stick part of the "
		"way", sticks_are(0, high, 0, 0));
	read_pad();
	test_check("walk", "and the read after it at its end", sticks_are(0, 32767, 0, 0));
	post_key(SCAN_W, 0, 0);
	read_pad();

	/* the focus lost with the walk key down lets go of it too */
	post_key(SCAN_LEFT_SHIFT, 1, 0);
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("walk", "held: left shift and W", sticks_are(0, high, 0, 0));
	system_set_focus(NULL);
	read_pad();
	test_check("walk", "the focus lost: nothing stays held", nothing_held());
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	post_key(SCAN_W, 0, 0);
	system_set_focus(test_window);
	read_pad();
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("walk", "the focus back and W alone: the stick at its end (the walk key did not stay down)",
		sticks_are(0, 32767, 0, 0));
	post_key(SCAN_W, 0, 0);
	read_pad();
	test_check("walk", "all up again", nothing_held());
}

/* a line of changes to the port's own map (CHANGES in test.py): F is the left
   trigger, V white and the right mouse button the right stick pressed */
static void mode_changes(void)
{
	if (!present_test_frame() || !(test_window = find_test_window()))
	{
		test_check("changes", "the window opens", 0);
		return;
	}
	if (system_get_focus() != test_window)
	{
		system_set_focus(test_window);
		present_test_frame();
	}
	read_pad();
	post_key(SCAN_F, 1, 0);
	post_key(SCAN_V, 1, 0);
	system_post(test_window, MESSAGE_RIGHT_DOWN, 0, 0);
	read_pad();
	test_check("changes", "the two keys and the mouse button do what the line says, and not what they did",
		analog_is(0, 0, 0, 0, 0, 255, 255, 0) && test_pad.buttons == 0x80);
	post_key(SCAN_F, 0, 0);
	post_key(SCAN_V, 0, 0);
	system_post(test_window, MESSAGE_RIGHT_UP, 0, 0);
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("changes", "what the line does not name is as it was", analog_is(255, 0, 0, 0, 0, 0, 0, 0) &&
		test_pad.buttons == 0 && sticks_are(0, 32767, 0, 0));
}

/* ---- what a real PC does ----

   Two displays of different densities, one of them unplugged later; keys
   whose state the test tells; a mouse that reports places; a pointer's
   room that other programs change; a clock that jumps. The backend's
   calls go to these stand-ins, given before the window opens. The map is
   the test's own (PC_MAP in test.py). */
static struct
{
	void *context;                       /* the awareness asked for, and whether it is refused */
	int refused, contexts, plain_aware;
	uint32_t window_density, first_density, last_density;
	int adjusts, ghosts;
	unsigned char down[256];             /* the keys down now, by virtual key */
	int mapped, last_kind;
	uint32_t raw_flags;
	int32_t raw_x, raw_y;
	int raw_fails;
	int takes, leaves;
	int clips, room_fails;
	struct test_rect room, last_clip;    /* the pointer's room, as the system has it */
	int gone;                            /* no display shows a place left of the origin */
	uint32_t later;                      /* the clock's jump */
	int saver;                           /* the system's default procedure given a screen saver's command */
	uint32_t key_time;                   /* the time the key messages carry; 0: their own */
	int sizes;                           /* the displays' sizes given (pc_metric) */
} pc;

static intptr_t (TEST_SYSTEM_CALL *system_send)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static intptr_t (TEST_SYSTEM_CALL *system_default)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static int (TEST_SYSTEM_CALL *system_to_screen)(void *window, int32_t *point);

static int TEST_SYSTEM_CALL pc_context(void *context)
{
	pc.contexts++;
	pc.context = context;
	return !pc.refused;
}

static int TEST_SYSTEM_CALL pc_aware(void)
{
	pc.plain_aware++;
	return 1;
}

static uint32_t TEST_SYSTEM_CALL pc_window_density(void *window)
{
	return window && !pc.refused ? pc.window_density : 0;
}

static uint32_t TEST_SYSTEM_CALL pc_first_density(void)
{
	return pc.refused ? 0 : pc.first_density;
}

/* the frame is as Wine's window has it, whatever the density; the density
   asked for is kept */
static int TEST_SYSTEM_CALL pc_adjust(struct test_rect *rect, uint32_t style, int menu, uint32_t extended,
	uint32_t density)
{
	if (pc.refused)
		return 0;
	pc.adjusts++;
	pc.last_density = density;
	return system_adjust(rect, style, menu, extended);
}

static void TEST_SYSTEM_CALL pc_no_ghost(void)
{
	pc.ghosts++;
}

static int16_t TEST_SYSTEM_CALL pc_key_now(int key)
{
	return pc.down[key & 0xff] ? (int16_t)0x8000 : 0;
}

/* the scan codes of W and of the up arrow, an extended one */
static uint32_t TEST_SYSTEM_CALL pc_map_key(uint32_t code, uint32_t kind)
{
	pc.mapped++;
	pc.last_kind = (int)kind;
	return pc.refused ? 0 : code == 'W' ? 0x11 : code == 0x26 ? 0xe048 : 0;
}

/* a raw report of the mouse (the header's 16 bytes, then its own) */
static uint32_t TEST_SYSTEM_CALL pc_raw(void *input, uint32_t command, void *data, uint32_t *size, uint32_t header)
{
	unsigned char *bytes = data;
	const uint16_t flags = (uint16_t)pc.raw_flags;
	(void)input;
	(void)command;
	(void)header;
	if (pc.raw_fails || *size < 40)
		return (uint32_t)-1;
	memset(bytes, 0, 40);
	bytes[4] = 40;
	memcpy(bytes + 16, &flags, 2);
	memcpy(bytes + 28, &pc.raw_x, 4);
	memcpy(bytes + 32, &pc.raw_y, 4);
	return 40;
}

static void *TEST_SYSTEM_CALL pc_take(void *window)
{
	(void)window;
	pc.takes++;
	return NULL;
}

static int TEST_SYSTEM_CALL pc_leave(void)
{
	pc.leaves++;
	return 1;
}

static const struct test_rect pc_desktop = {-1920, 0, 1920, 1080};

static int TEST_SYSTEM_CALL pc_clip(const struct test_rect *rect)
{
	if (rect)
	{
		pc.clips++;
		pc.last_clip = *rect;
	}
	pc.room = rect ? *rect : pc_desktop;
	return 1;
}

static int TEST_SYSTEM_CALL pc_clip_now(struct test_rect *rect)
{
	if (pc.room_fails)
		return 0;
	*rect = pc.room;
	return 1;
}

/* the display a window is on: none, when the left one is gone and the
   window is left of the origin, unless the nearest is asked for */
static void *TEST_SYSTEM_CALL pc_monitor_of(void *window, uint32_t flags)
{
	struct test_rect rect;
	return flags == 0 && pc.gone && system_window_rect(window, &rect) && rect.right <= 0 ? NULL : FAKE_MONITOR;
}

/* the right alt key's message at the given time, the one before it at
   it too, or a little before when the time is odd */
static void pc_stamp(struct test_message *message)
{
	if (pc.key_time && message->message >= 0x100 && message->message <= 0x109)
		message->time = pc.key_time - (message->wparam == 0x11 ? pc.key_time & 1 : 0);
}

static int TEST_SYSTEM_CALL pc_peek(struct test_message *message, void *window, uint32_t first, uint32_t last,
	uint32_t remove)
{
	int any = system_peek(message, window, first, last, remove);
	if (any)
		pc_stamp(message);
	return any;
}

/* while the mouse is tested the main display's size is 1024 x 768 and the
   desktop's 2944 x 1080, whatever Wine's reads as at the moment; else as it
   reads, since the window waits for that to ask for a size that was cut */
static int TEST_SYSTEM_CALL pc_metric(int index)
{
	return !pc.sizes ? system_metric(index) : index == 0 ? 1024 : index == 1 ? 768 : index == 78 ? 2944 :
		index == 79 ? 1080 : system_metric(index);
}

static uint64_t TEST_SYSTEM_CALL pc_ticks(void)
{
	return system_ticks() + pc.later;
}

static intptr_t TEST_SYSTEM_CALL pc_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	if (message == 0x112 && ((wparam & 0xfff0) == 0xf140 || (wparam & 0xfff0) == 0xf170))
	{
		pc.saver++;
		return 0;
	}
	return system_default(window, message, wparam, lparam);
}

/* the stand-ins given; old: a Windows that has none of the newer calls
   (the density's, 2017) and refuses the others where it can */
static void pc_stand_ins(int old)
{
	static const struct
	{
		const char *name;
		void *call;
		int newer;
	} table[] = {
		{"SetProcessDpiAwarenessContext", (void *)pc_context, 1}, {"GetDpiForWindow", (void *)pc_window_density, 1},
		{"GetDpiForSystem", (void *)pc_first_density, 1}, {"AdjustWindowRectExForDpi", (void *)pc_adjust, 1},
		{"SetProcessDPIAware", (void *)pc_aware, 0}, {"GetRawInputData", (void *)pc_raw, 0},
		{"MapVirtualKeyA", (void *)pc_map_key, 0}, {"GetKeyState", (void *)pc_key_now, 0},
		{"ClipCursor", (void *)pc_clip, 0},
		{"GetClipCursor", (void *)pc_clip_now, 0}, {"SetCapture", (void *)pc_take, 0},
		{"ReleaseCapture", (void *)pc_leave, 0}, {"DisableProcessWindowsGhosting", (void *)pc_no_ghost, 0},
		{"GetTickCount64", (void *)pc_ticks, 0}, {"DefWindowProcA", (void *)pc_default, 0},
		{"PeekMessageA", (void *)pc_peek, 0}, {"GetSystemMetrics", (void *)pc_metric, 0},
	};
	void *user = dlopen("user32.dll", RTLD_NOW);
	unsigned i, taken = 0;
	*(void **)&system_send = dlsym(user, "SendMessageA");
	*(void **)&system_default = dlsym(user, "DefWindowProcA");
	*(void **)&system_to_screen = dlsym(user, "ClientToScreen");
	pc.room = pc_desktop;
	pc.window_density = pc.first_density = 96;
	pc.refused = old;
	for (i = 0; i < sizeof(table) / sizeof(table[0]); i++)
		taken += port_window_system_stand_in(table[i].name,
			old && table[i].newer ? PORT_WINDOW_SYSTEM_LACKS : table[i].call) != 0;
	test_check("stand-ins", "the backend takes a stand-in for each call a real PC answers otherwise",
		taken == i && system_send && system_default && system_to_screen);
}

/* the window's inside on the desktop */
static struct test_rect pc_inside(void)
{
	struct test_rect rect;
	int32_t corner[2] = {0, 0};
	memset(&rect, 0, sizeof(rect));
	system_client(test_window, &rect);
	system_to_screen(test_window, corner);
	rect.left += corner[0];
	rect.right += corner[0];
	rect.top += corner[1];
	rect.bottom += corner[1];
	return rect;
}

/* the first frame, and more of them for a second when the system cut the
   window as it opened (Wine, while another program starts: the window asks
   for its size again at a later frame's events) */
static int pc_open(void)
{
	int i, shown = present_test_frame();
	for (i = 0; !shown && i < 50; i++)
	{
		test_sleep(20);
		shown = present_test_frame();
	}
	if (!shown)
	{
		test_check("pc", "the window opens", 0);
		return 0;
	}
	test_window = find_test_window();
	test_check("pc", "the window opens", test_window != NULL && test_pad.before_read != NULL);
	if (!test_window || !test_pad.before_read)
		return 0;
	if (system_get_focus() != test_window)
		system_set_focus(test_window);
	present_test_frame();
	read_pad();
	return 1;
}

static void pc_post(unsigned virtual_key, int scan, int down)
{
	intptr_t lparam = 1 | (intptr_t)(scan & 0xff) << 16 | (scan & 0x100 ? (intptr_t)1 << 24 : 0) |
		(down ? 0 : (intptr_t)(3u << 30));
	system_post(test_window, down ? MESSAGE_KEY_DOWN : MESSAGE_KEY_UP, virtual_key, lparam);
}

/* the left control key and the right alt key, which the system queues as one press */
static void pc_control_and_alt(int down)
{
	pthread_mutex_lock(&settle_lock);
	pc_post(0x11, 0x1d, down);
	pc_post(0x12, 0x138, down);
	pthread_mutex_unlock(&settle_lock);
}

static void pc_keys(int old)
{
	/* no scan code: a keyboard on the screen, a remote desktop */
	pc_post('W', 0, 1);
	read_pad();
	test_check("keys", old ? "a key with no scan code the system cannot name either: nothing held" :
		"a key with no scan code (a keyboard on the screen, a remote desktop) is known by its virtual key",
		old ? nothing_held() : sticks_are(0, 32767, 0, 0) && pc.last_kind == 4);
	pc_post('W', 0, 0);
	pc_post(0x26, 0, 1);
	read_pad();
	test_check("keys", old ? "nor an arrow" : "and so is an extended one, the up arrow",
		old ? nothing_held() : test_pad.buttons == 0x01);
	pc_post(0x26, 0, 0);
	read_pad();
	pc_post(0xe7, 0x11, 1);
	read_pad();
	test_check("keys", "a sign typed by another program, whose code is the sign's, is no key", nothing_held());
	pc_post(0xe7, 0x11, 0);
	/* the codes pause and num lock share */
	pc_post(0x13, 0x45, 1);
	read_pad();
	test_check("keys", "pause is pause", analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	pc_post(0x13, 0x45, 0);
	pc_post(0x90, 0x145, 1);
	read_pad();
	test_check("keys", "and num lock num lock", analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	pc_post(0x90, 0x145, 0);
	pc_post(0xe2, 0x56, 1);
	read_pad();
	test_check("keys", "the key between the left shift and Z of European keyboards", test_pad.buttons == 0x10);
	pc_post(0xe2, 0x56, 0);
	read_pad();
	/* the keys past the main ones, each bound by its number */
	pc_post(0xc1, 0x73, 1);
	pc_post(0x7c, 0x64, 1);
	read_pad();
	test_check("keys", "the key by the right shift of Japanese and Brazilian keyboards, and F13",
		test_pad.buttons == (0x02 | 0x04));
	pc_post(0xc1, 0x73, 0);
	pc_post(0x7c, 0x64, 0);
	pc_post(0xdc, 0x7d, 1);
	pc_post(0x87, 0x76, 1);
	read_pad();
	test_check("keys", "the yen key, and F24", test_pad.buttons == (0x08 | 0x20));
	pc_post(0xdc, 0x7d, 0);
	pc_post(0x87, 0x76, 0);
	read_pad();
	/* the left control key the system makes up before the right alt key:
	   the two of one time */
	pc.key_time = 1000;
	pc_control_and_alt(1);
	read_pad();
	test_check("keys", "the right alt key of many layouts presses no left control key", nothing_held());
	pc_control_and_alt(0);
	read_pad();
	pc.key_time = 1001;
	pc_control_and_alt(1);
	read_pad();
	test_check("keys", "a left control key pressed by the player before it does", analog_is(0, 0, 255, 0, 0, 0, 0, 0));
	pc_control_and_alt(0);
	read_pad();
	pc.key_time = 0;
	pc_post(0x11, 0x1d, 1);
	read_pad();
	test_check("keys", "the left control key itself does", analog_is(0, 0, 255, 0, 0, 0, 0, 0));
	pc_post(0x11, 0x1d, 0);
	read_pad();
	/* both shift keys: the system tells of no release until the last */
	pc_post('W', 0x11, 1);
	pc.down[0xa0] = pc.down[0xa1] = 1;
	pc_post(0x10, 0x2a, 1);
	pc_post(0x10, 0x36, 1);
	read_pad();
	test_check("keys", "both shift keys and W: walking", test_pad.left_y > 0 && test_pad.left_y < 32767);
	pc.down[0xa0] = 0;
	read_pad();
	read_pad();
	test_check("keys", "the left one let go, of which no message comes: no longer walking", test_pad.left_y == 32767);
	pc_post(0x10, 0x2a, 1);
	pc.down[0xa0] = 1;
	read_pad();
	pc.down[0xa1] = 0;
	read_pad();
	test_check("keys", "the left again, the right one let go: walking still",
		test_pad.left_y > 0 && test_pad.left_y < 32767);
	pc.down[0xa0] = 0;
	pc_post(0x10, 0x2a, 0);
	pc_post('W', 0x11, 0);
	read_pad();
	read_pad();
	test_check("keys", "all up: nothing held", nothing_held());
}

/* the speed of what was moved before read out of the window's sample */
static void pc_settle(void)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		test_sleep(30);
		read_pad();
	}
}

/* the raw reports sent, a read after each; the right stick's most to the
   right (positive) or left (negative) meanwhile */
static int pc_moves(uint32_t flags, int count, int step_x, int start_x)
{
	int i, most = 0;
	pc.raw_flags = flags;
	for (i = 0; i < count; i++)
	{
		pc.raw_x = start_x + i * step_x;
		pc.raw_y = 0x4000;
		system_send(test_window, 0xff, 0, 1);
		test_sleep(4);
		read_pad();
		if (abs(test_pad.right_x) > abs(most))
			most = test_pad.right_x;
	}
	return most;
}

static void pc_mouse(int old)
{
	int i, presses = 0, takes, leaves;
	pc.sizes = 1;
	pc.raw_flags = 0;
	pc.raw_x = 6;
	system_send(test_window, 0xff, 0, 1);
	test_sleep(20);
	read_pad();
	test_check("mouse", "a mouse that reports its motion turns the view", test_pad.right_x > 0);
	pc_settle();
	test_check("mouse", "one that reports places (a remote desktop, a virtual machine) turns it by the way between them",
		pc_moves(1, 40, 600, 1000) > 0);
	pc_settle();
	test_check("mouse", "back the other way", pc_moves(1, 40, -600, 1000 + 39 * 600) < 0);
	pc_settle();
	test_check("mouse", "a place told again is no motion", pc_moves(1, 10, 0, 1000) == 0);
	test_check("mouse", "nor is the first place on another count of the displays (all of them)",
		pc_moves(3, 1, 0, 60000) == 0);
	/* 15 of the desktop's 65,535 parts are two thirds of a pixel here */
	test_check("mouse", "whose places turn it too, less than a pixel at a time added up", pc_moves(3, 60, 15, 60000) > 0);
	pc.raw_fails = 1;
	pc_settle();
	test_check("mouse", "a report the system does not give is passed over", pc_moves(0, 10, 5, 5) == 0);
	pc.raw_fails = 0;

	/* a wheel of fine steps */
	for (i = 0; i < 4; i++)
	{
		system_post(test_window, MESSAGE_WHEEL, (uintptr_t)30 << 16, 0);
		read_pad();
		presses += test_pad.analog[3] == 255;
	}
	read_pad();
	test_check("mouse", "a wheel's notch given in four parts is a notch", presses == 1);
	for (i = 0; i < 4; i++)
		read_pad();
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)60 << 16, 0);
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)(uint16_t)-60 << 16, 0);
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)60 << 16, 0);
	read_pad();
	test_check("mouse", "a wheel turned to and fro by parts is none", nothing_held());
	/* most of a notch down, then a whole one up, which does not pay for it */
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)(uint16_t)-110 << 16, 0);
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)120 << 16, 0);
	read_pad();
	test_check("mouse", "a notch the other way counts whole, whatever part came before it", test_pad.analog[3] == 255);
	for (i = 0; i < 4; i++)
		read_pad();

	/* a button let go outside the window */
	takes = pc.takes;
	leaves = pc.leaves;
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_RIGHT_DOWN, 0, 0);
	read_pad();
	test_check("mouse", "a button down: the mouse's messages stay the window's, asked for once for two buttons",
		pc.takes == takes + 1 && pc.leaves == leaves);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	read_pad();
	i = pc.leaves == leaves;
	system_post(test_window, MESSAGE_RIGHT_UP, 0, 0);
	read_pad();
	test_check("mouse", "and are let go with the last button", i && pc.leaves == leaves + 1);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	read_pad();
	system_set_focus(NULL);
	read_pad();
	test_check("mouse", "or with the focus (another window in front, the screen locked)", pc.leaves == leaves + 2 &&
		nothing_held());
	system_set_focus(test_window);
	read_pad();
	(void)old;
	pc.sizes = 0;
}

static void pc_pointer(void)
{
	intptr_t eaten;
	struct test_rect inside = pc_inside();
	struct port_window_status status;
	int clips;
	test_check("pointer", "held inside the window with the focus", same_rect(&pc.room, &inside));
	/* another program's own room for the pointer */
	pc.room = pc_desktop;
	pc.later += 300;
	present_test_frame();
	read_pad();
	test_check("pointer", "another program takes the hold off: put back at the next look", same_rect(&pc.room, &inside));
	clips = pc.clips;
	pc.later += 300;
	read_pad();
	test_check("pointer", "a hold still there is left alone", pc.clips == clips);
	pc.room = pc_desktop;
	pc.room_fails = 1;
	pc.later += 300;
	read_pad();
	test_check("pointer", "a room the system does not tell is left alone too", pc.clips == clips);
	pc.room_fails = 0;
	/* made active by its title bar: hit test 2, by a press of the left
	   button */
	system_set_focus(NULL);
	read_pad();
	test_check("pointer", "let go without the focus", same_rect(&pc.room, &pc_desktop));
	pc.down[1] = 1;
	system_send(test_window, 0x21, (uintptr_t)test_window, 2 | (intptr_t)0x201 << 16);
	system_set_focus(test_window);
	read_pad();
	port_window_read_status(&status);
	test_check("pointer", "a window made active by its title bar leaves the pointer to the player while the button "
		"is down", status.focused == 1 && same_rect(&pc.room, &pc_desktop));
	pc.down[1] = 0;
	read_pad();
	test_check("pointer", "and holds it once the button is up", same_rect(&pc.room, &inside));
	system_set_focus(NULL);
	read_pad();
	pc.down[1] = 1;
	eaten = system_send(test_window, 0x21, (uintptr_t)test_window, 1 | (intptr_t)0x201 << 16);
	system_set_focus(test_window);
	read_pad();
	test_check("pointer", "one made active by a press inside it holds it at once", same_rect(&pc.room, &inside));
	test_check("pointer", "and the system is told to drop that press, so it fires no shot", eaten == 2);
	pc.down[1] = 0;
	read_pad();
}

static void pc_answers(void)
{
	struct port_window_status before, after;
	int i;
	/* the game's rhythm: a read, then a frame whose events are left to the
	   next read when the queue is empty */
	for (i = 0; i < 4; i++)
	{
		read_pad();
		present_test_frame();
	}
	read_pad();
	port_window_read_status(&before);
	present_test_frame();
	port_window_read_status(&after);
	i = after.takings[PORT_WINDOW_AT_FRAME] == before.takings[PORT_WINDOW_AT_FRAME];
	read_pad();
	port_window_read_status(&before);
	pc.later += 1100;
	present_test_frame();
	port_window_read_status(&after);
	if (settles)
		test_check("answers", "with a thread of the window's own no frame asks the queue, however long ago it was asked",
			i && after.takings[PORT_WINDOW_AT_FRAME] == before.takings[PORT_WINDOW_AT_FRAME]);
	else
		test_check("answers", "a second after the queue was last asked a frame asks it, empty as it says it is, so the "
			"system does not take the program for one that hangs", i && after.takings[PORT_WINDOW_AT_FRAME] >
			before.takings[PORT_WINDOW_AT_FRAME]);
	pc.saver = 0;
	system_send(test_window, 0x112, 0xf140, 0);
	system_send(test_window, 0x112, 0xf170, 2);
	test_check("answers", "the screen saver and the display's rest are refused while the window is open", pc.saver == 0);
}

/* The two parts below move and size the window, which Wine cuts to nothing
   while another of its programs starts. Such a moment can fall anywhere in
   them, so a part with a wrong answer is done again from its beginning,
   five times at most; code that is wrong is wrong each time. */
#define PC_TURNS 5

static void pc_press_full(void)
{
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_test_frame();
}

/* the window put at a place with its inside 640 x 480 */
static void pc_put(int left, int top)
{
	struct port_window_status status;
	struct test_rect rect;
	port_window_read_status(&status);
	if (status.fullscreen)
		pc_press_full();
	set_rect(&rect, 0, 0, 640, 480);
	system_adjust(&rect, system_get_long(test_window, -16), 0, 0);
	system_place(test_window, NULL, left, top, rect.right - rect.left, rect.bottom - rect.top, 0x14);
	present_test_frame();
}

/* full screen on the left display, which is unplugged meanwhile */
static int pc_displays_turn(int right[3])
{
	struct test_rect before, after, shown;
	pc.gone = 0;
	set_rect(&fake.monitor_rect, -1920, 0, 0, 1080);
	pc_put(-1500, 100);
	system_window_rect(test_window, &before);
	pc_press_full();
	pc_press_full();
	system_window_rect(test_window, &after);
	right[0] = same_rect(&before, &after) && client_is(640, 480);
	pc_press_full();
	pc.gone = 1;
	set_rect(&fake.monitor_rect, 0, 0, 1920, 1080);
	system_send(test_window, 0x7e, 32, 0);
	present_test_frame();
	present_test_frame();
	system_window_rect(test_window, &shown);
	right[1] = same_rect(&shown, &fake.monitor_rect);
	pc_press_full();
	system_window_rect(test_window, &after);
	right[2] = after.right - after.left == before.right - before.left &&
		after.bottom - after.top == before.bottom - before.top &&
		after.left == (1920 - (after.right - after.left)) / 2 && after.top == (1080 - (after.bottom - after.top)) / 2;
	return right[0] && right[1] && right[2];
}

static void pc_displays(void)
{
	int right[3], turn;
	fake.monitor_info = READ_GIVE;
	port_window_system_stand_in("MonitorFromWindow", (void *)pc_monitor_of);
	port_window_system_stand_in("GetMonitorInfoA", (void *)fake_monitor_info);
	for (turn = 1; !pc_displays_turn(right) && turn < PC_TURNS; turn++)
		test_sleep(200);
	test_check("displays", "full screen on the second display and back: the place it had", right[0]);
	test_check("displays", "that display unplugged: full screen on the one that is left", right[1]);
	test_check("displays", "and back: the window's size in the middle of that one, not where nothing shows it", right[2]);
	port_window_system_stand_in("MonitorFromWindow", NULL);
	port_window_system_stand_in("GetMonitorInfoA", NULL);
	present_test_frame();
}

static int pc_densities_turn(int right[3])
{
	struct test_rect to, now, over, inside, back;
	pc.window_density = 96;
	pc_put(100, 100);
	system_window_rect(test_window, &to);
	set_rect(&to, to.left + 40, to.top + 30, to.left + 40 + (to.right - to.left) * 3 / 2,
		to.top + 30 + (to.bottom - to.top) * 3 / 2);
	pc.window_density = 144;
	system_send(test_window, 0x2e0, 144 | 144 << 16, (intptr_t)&to);
	present_test_frame();
	system_window_rect(test_window, &now);
	right[0] = same_rect(&now, &to);
	inside = pc_inside();
	pc_press_full();
	system_window_rect(test_window, &over);
	pc.window_density = 96;
	system_send(test_window, 0x2e0, 96 | 96 << 16, (intptr_t)&to);
	system_window_rect(test_window, &now);
	right[1] = same_rect(&now, &over) && !same_rect(&now, &to);
	pc_press_full();
	system_window_rect(test_window, &now);
	back = pc_inside();
	/* the display has the usual density now: two thirds of the pixels are
	   the same size to the eye (with the pixels kept, the window would be
	   half as large again) */
	right[2] = now.left == to.left && now.top == to.top &&
		back.right - back.left == (inside.right - inside.left) * 2 / 3 &&
		back.bottom - back.top == (inside.bottom - inside.top) * 2 / 3;
	return right[0] && right[1] && right[2];
}

static void pc_densities(void)
{
	int right[3], turn;
	for (turn = 1; !pc_densities_turn(right) && turn < PC_TURNS; turn++)
		test_sleep(200);
	test_check("densities", "the window on a display of half more density takes the place the system suggests", right[0]);
	test_check("densities", "in full screen its own", right[1]);
	test_check("densities", "and back, the display's density another one meanwhile: at the place it had, the same size to "
		"the eye", right[2]);
}

static void mode_pc(void)
{
	struct port_window_status status;
	pc_stand_ins(0);
	pc.first_density = 120;
	pc.window_density = 144;
	if (!pc_open())
		return;
	test_check("densities", "the process asks once for each display's own density, before its window",
		pc.contexts == 1 && pc.context == (void *)(intptr_t)-4 && pc.plain_aware == 0);
	test_check("densities", "and works the window's frame out for the density of the display it opened on",
		pc.adjusts > 1 && pc.last_density == 144 && client_is(640, 480));
	test_check("answers", "the system is told once to put no picture of its own over a window slow to answer",
		pc.ghosts == 1);
	port_window_read_status(&status);
	test_check("pc", "the window has the focus and the mouse", status.focused == 1 && status.captured == 1);
	pc_keys(0);
	pc_mouse(0);
	pc_pointer();
	pc_answers();
	pc_displays();
	pc_densities();
}

/* a Windows without the newer calls, one of whose others gives nothing */
static void mode_pc_old(void)
{
	struct port_window_status status;
	pc_stand_ins(1);
	if (!pc_open())
		return;
	test_check("densities", "without the newer calls the process is marked aware of the main display's density",
		pc.contexts == 0 && pc.plain_aware == 1 && client_is(640, 480));
	port_window_read_status(&status);
	test_check("pc", "the window has the focus and the mouse", status.focused == 1 && status.captured == 1);
	pc_keys(1);
	pc_mouse(1);
	pc_pointer();
	/* calls missing altogether, from now on */
	port_window_system_stand_in("GetKeyState", PORT_WINDOW_SYSTEM_LACKS);
	port_window_system_stand_in("GetClipCursor", PORT_WINDOW_SYSTEM_LACKS);
	port_window_system_stand_in("SetCapture", PORT_WINDOW_SYSTEM_LACKS);
	port_window_system_stand_in("ReleaseCapture", PORT_WINDOW_SYSTEM_LACKS);
	port_window_system_stand_in("MapVirtualKeyA", PORT_WINDOW_SYSTEM_LACKS);
	pc_post('W', 0, 1);
	pc_post(0x10, 0x2a, 1);
	pc_post(0x10, 0x36, 1);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	pc.later += 2000;
	read_pad();
	test_check("pc", "a system that lacks the calls: the keys and the buttons it can tell",
		analog_is(0, 0, 0, 0, 0, 0, 0, 255) && sticks_are(0, 0, 0, 0));
	pc_post(0x10, 0x2a, 0);
	pc_post(0x10, 0x36, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_test_frame();
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_test_frame();
	read_pad();
	test_check("pc", "and full screen and back, nothing held", nothing_held() && client_is(640, 480));
}

/* the newer calls there, and each refusing: an awareness settled before the
   program began (a setting of the file's properties, a manifest) */
static void mode_pc_refused(void)
{
	struct test_rect before, after;
	pc_stand_ins(0);
	pc.refused = 1;
	if (!pc_open())
		return;
	test_check("densities", "the newer density call refused: the older one made, and the frame worked out as before it",
		pc.contexts == 1 && pc.plain_aware == 1 && client_is(640, 480));
	system_window_rect(test_window, &before);
	system_send(test_window, 0x2e0, 144 | 144 << 16, 0);
	present_test_frame();
	system_window_rect(test_window, &after);
	test_check("densities", "a change of density with no place suggested changes nothing", same_rect(&before, &after));
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_test_frame();
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_test_frame();
	system_window_rect(test_window, &after);
	test_check("densities", "full screen and back: the place it had", same_rect(&before, &after));
}

/* ---- the end of the session ----

   The system may end the program once its window has answered the message
   that says the session ends. So the answer waits for the program's own
   end: the exit-time function here takes a second, and must be over
   before the answer. */
static int session_answered;

static void session_exit_checks(void)
{
	struct port_window_status status;
	test_sleep(1000);
	port_window_read_status(&status);
	test_check("session", "at the end of the session the program ends by itself, its exit-time functions run before "
		"the system has its answer", !session_answered && status.state == PORT_WINDOW_CLOSED);
}

static void mode_session_end(void)
{
	pc_stand_ins(0);
	if (!pc_open())
		return;
	atexit(session_exit_checks);
	system_send(test_window, 0x16, 0, 0);
	present_test_frame();
	{
		struct port_window_status status;
		port_window_read_status(&status);
		test_check("session", "a session that does not end after all (another program refused) leaves the window open",
			status.state == PORT_WINDOW_OPEN);
	}
	system_send(test_window, 0x16, 1, 0);
	session_answered = 1;
	test_check("session", "the program ended before the answer", 0);
}

/* ---- the program's text window in front ----

   Which window is in front, which is the program's text window and what
   the time is are made up here, and the window's wish to be in front is
   counted. HOW: "front" (the text window comes up after the game's),
   "owner" (a terminal program shows the text in a window of its own),
   "key" (a key was pressed here before it came), "late" (it comes after
   the first seconds). */
static struct
{
	void *front, *text, *owner;
	int asked, refuses;
	uint64_t later;
} text_window;

static void *TEST_SYSTEM_CALL text_window_front(void) { return text_window.front; }
static void *TEST_SYSTEM_CALL text_window_own(void) { return text_window.text; }
static uint64_t TEST_SYSTEM_CALL text_window_ticks(void) { return system_ticks() + text_window.later; }

static void *TEST_SYSTEM_CALL text_window_owner(void *window, uint32_t which)
{
	return which == 3 && window == text_window.text ? text_window.owner : window;
}

static int TEST_SYSTEM_CALL text_window_to_front(void *window)
{
	text_window.asked++;
	if (!text_window.refuses)
		text_window.front = window;
	return !text_window.refuses;
}

/* a second later: how often the window has asked to be in front */
static int text_window_asks(void *front)
{
	const int before = text_window.asked;
	int i;
	text_window.front = front;
	for (i = 0; i < 4; i++)
	{
		text_window.later += 250;
		present_test_frame();
	}
	return text_window.asked - before;
}

static void mode_text_window(const char *how)
{
	void *const text = (void *)0x1234, *const owner = (void *)0x5678, *const other = (void *)0x9abc;
	port_window_system_stand_in("GetForegroundWindow", (void *)text_window_front);
	port_window_system_stand_in("SetForegroundWindow", (void *)text_window_to_front);
	port_window_system_stand_in("GetConsoleWindow", (void *)text_window_own);
	port_window_system_stand_in("GetAncestor", (void *)text_window_owner);
	port_window_system_stand_in("GetTickCount64", (void *)text_window_ticks);
	present_test_frame();
	test_window = find_test_window();
	test_check("text window", "the window is open", test_window != NULL);
	if (!test_window)
		return;
	text_window.owner = text;
	test_check("text window", "a program with no text window leaves whatever is in front there", text_window_asks(other) == 0);
	text_window.text = text;
	test_check("text window", "with the game's window in front nothing is asked", text_window_asks(test_window) == 0);
	test_check("text window", "with another program in front neither", text_window_asks(other) == 0);
	if (strcmp(how, "owner") == 0)
	{
		text_window.owner = owner;
		test_check("text window", "a terminal program's window that shows the program's text: the game's comes to the front",
			text_window_asks(owner) == 1 && text_window.front == test_window);
		return;
	}
	if (strcmp(how, "key") == 0)
	{
		post_key(SCAN_W, 1, 0);
		post_key(SCAN_W, 0, 0);
		present_test_frame();
		test_check("text window", "after a key here it is left in front: the player went there", text_window_asks(text) == 0);
		return;
	}
	if (strcmp(how, "late") == 0)
	{
		text_window.later += 30000;
		test_check("text window", "after the first seconds it is left in front too", text_window_asks(text) == 0);
		return;
	}
	text_window.refuses = 1;
	test_check("text window", "in front of the game's in the first seconds: the front is asked for, and again while the "
		"system refuses it", text_window_asks(text) == 4 && text_window.front == text);
	text_window.refuses = 0;
	test_check("text window", "and once it is given the game's window is in front", text_window_asks(text) == 1 &&
		text_window.front == test_window);
	test_check("text window", "so a second and a third time", text_window_asks(text) == 1 && text_window_asks(text) == 1);
	test_check("text window", "the fourth time it is left there: the player goes to it", text_window_asks(text) == 0);
}

/* the close: the start-up's exit, on a thread of its own, runs the
   exit-time functions while this program's main thread goes on (as the
   game's would), so the window is done with first. Checked in an exit-time
   function of the test's, registered before the close: the window hidden
   (its style), the pointer no longer held in the window (where the hold
   took effect on this desktop), the mouse let go, and the gamepad's state
   at a read nothing held (a key and a button were down at the close).

   The pointer's room under Wine. While another program of the prefix
   starts, the display reads no size for a moment, and Wine then cuts the
   pointer's room to nothing (0,0-0,0) and leaves it so when the display
   has its size again: also a room the window let go of before (README.md,
   "Full screen and the display's size"). So the window's own calls are
   counted here as it makes them, with the room read right after each; and
   an empty room at the exit is no answer to whether the pointer is let go:
   the check fails and says that it met such a moment, and test.py runs the
   mode again */
static int (TEST_SYSTEM_CALL *system_clip_now)(struct test_rect *rect);
static int (TEST_SYSTEM_CALL *system_clip)(const struct test_rect *rect);
static struct test_rect test_clip_held, test_clip_free;
static int test_clip_took;
static struct
{
	int calls, released, result, read; /* the last one: a release, its result, the read after it */
	struct test_rect room;
} test_clip_last;

/* the pointer's room: the system's answer, 0 for a read that failed */
static int read_room(struct test_rect *room)
{
	memset(room, 0, sizeof(*room));
	return system_clip_now && system_clip_now(room);
}

static int empty_room(const struct test_rect *room)
{
	return room->right <= room->left || room->bottom <= room->top;
}

static int TEST_SYSTEM_CALL counted_clip(const struct test_rect *rect)
{
	int result = system_clip(rect);
	test_clip_last.calls++;
	test_clip_last.released = rect == NULL;
	test_clip_last.result = result;
	test_clip_last.read = read_room(&test_clip_last.room);
	return result;
}

static void close_exit_checks(void)
{
	struct port_window_status status;
	struct test_rect clip;
	int32_t style = system_get_long(test_window, -16);
	int read, wider;
	char text[400];
	port_window_read_status(&status);
	test_check("close", "at the exit after the close: the window closed and hidden at the close (its style; the "
		"status says so)", status.state == PORT_WINDOW_CLOSED && !(style & 0x10000000) && status.hidden_at_close == 1);
	read = read_room(&clip);
	/* the pointer's room after: not the window's any more, and larger
	   (the whole display; its size is not compared, since another
	   program of Wine's in the same prefix can change the display's
	   size the desktop reads) */
	wider = !same_rect(&clip, &test_clip_held) && clip.left <= test_clip_held.left &&
		clip.top <= test_clip_held.top && clip.right >= test_clip_held.right && clip.bottom >= test_clip_held.bottom;
	test_check("close", "at the exit after the close: the mouse let go (the window's last call for the pointer a "
		"release that worked, and the pointer no longer held in the window)",
		status.focused == 0 && status.capture_wanted == 0 && status.captured == 0 &&
		test_clip_last.released && test_clip_last.result && (!test_clip_took || (read && wider)));
	if (!test_clip_took)
		test_line("NOTE", "close", "the pointer's hold took no effect on this desktop; the capture's state is checked");
	else if (!read)
		test_line("NOTE", "close", "the read of the pointer's room at the exit failed: it says nothing of the hold");
	else if (empty_room(&clip))
		test_line("MOMENT", "display", "at the exit after the close: the pointer's room reads empty, cut while the "
			"display read no size");
	read_pad();
	test_check("close", "at the exit after the close: the game's read gives nothing held (W and the left button "
		"were down at the close)", nothing_held());
	snprintf(text, sizeof(text), "the pointer held in %ld,%ld-%ld,%ld before the close, in %ld,%ld-%ld,%ld at the "
		"exit (the read gave %d); free %ld,%ld-%ld,%ld before the window opened; the window's last of %d calls %s, gave "
		"%d, the room then %ld,%ld-%ld,%ld (the read gave %d)", (long)test_clip_held.left, (long)test_clip_held.top,
		(long)test_clip_held.right, (long)test_clip_held.bottom, (long)clip.left, (long)clip.top, (long)clip.right,
		(long)clip.bottom, read, (long)test_clip_free.left, (long)test_clip_free.top, (long)test_clip_free.right,
		(long)test_clip_free.bottom, test_clip_last.calls, test_clip_last.released ? "a release" : "a hold",
		test_clip_last.result, (long)test_clip_last.room.left, (long)test_clip_last.room.top,
		(long)test_clip_last.room.right, (long)test_clip_last.room.bottom, test_clip_last.read);
	test_line("NOTE", "close", text);
}

static void held_stand_in(void);
static void held_close(void);
static void mode_close(int in_hold)
{
	struct port_window_status status;
	void *user = dlopen("user32.dll", RTLD_NOW);
	/* the pointer's room with no hold: before the window opens (a new
	   shown window takes the focus, and with it the mouse) */
	*(void **)&system_clip_now = dlsym(user, "GetClipCursor");
	*(void **)&system_clip = dlsym(user, "ClipCursor");
	read_room(&test_clip_free);
	port_window_system_stand_in("ClipCursor", (void *)counted_clip);
	if (in_hold)
		held_stand_in();
	present_test_frame();
	test_window = find_test_window();
	port_window_read_status(&status);
	test_check("close", "the window is open", status.state == PORT_WINDOW_OPEN && test_window != NULL);
	if (!test_window)
		return;
	if (system_get_focus() != test_window)
	{
		system_set_focus(test_window);
		present_test_frame();
	}
	post_key(SCAN_W, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	if (in_hold)
		test_sleep(200); /* the window's own thread takes them as they come */
	read_pad();
	port_window_read_status(&status);
	test_check("close", "before the close: focused, the mouse captured, W and the left button held",
		status.focused == 1 && status.captured == 1 && test_pad.left_y == 32767 && test_pad.analog[7] == 255 &&
		(system_get_long(test_window, -16) & 0x10000000) != 0);
	test_clip_took = read_room(&test_clip_held) && !empty_room(&test_clip_held) &&
		!same_rect(&test_clip_held, &test_clip_free);
	atexit(close_exit_checks);
	if (in_hold)
	{
		/* closed (from the task bar, by Alt+F4 in another way) while the
		   title bar is held: inside the system's own loop */
		held_close();
		return;
	}
	system_post(test_window, MESSAGE_CLOSE, 0, 0);
	present_test_frame();
	/* the run must be over before this ends */
	test_sleep(5000);
	test_check("close", "the program ended at the close", 0);
}

/* ---- the window's thread held for good ----

   An overlay puts a procedure of its own before the window's, which runs on the window's
   thread and may never return. The game's thread ends the window then as at any other time,
   and the program must still come to its end. */
#define MESSAGE_STUCK 0x7ffe
typedef intptr_t (TEST_SYSTEM_CALL *window_procedure)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static window_procedure own_procedure;
static intptr_t (TEST_SYSTEM_CALL *call_procedure)(window_procedure procedure, void *window, uint32_t message, uintptr_t wparam,
	intptr_t lparam);
static volatile int thread_stuck;
static double stuck_from;

static intptr_t TEST_SYSTEM_CALL overlay_procedure(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	while (message == MESSAGE_STUCK)
	{
		thread_stuck = 1;
		test_sleep(1000);
	}
	return call_procedure(own_procedure, window, message, wparam, lparam);
}

static void stuck_exit_checks(void)
{
	const double seconds = test_now() - stuck_from;
	char text[200];
	snprintf(text, sizeof(text), "at the exit after the close: the window's thread stands in another program's hook for good, "
		"and the program came to its end all the same (after %.1f s)", seconds);
	test_check("close", text, seconds < 10);
}

static void mode_close_stuck(void)
{
	void *user = dlopen("user32.dll", RTLD_NOW);
	int32_t (TEST_SYSTEM_CALL *set_long)(void *window, int index, int32_t value);
	*(void **)&call_procedure = dlsym(user, "CallWindowProcA");
	*(void **)&set_long = dlsym(user, "SetWindowLongA");
	present_test_frame();
	test_window = find_test_window();
	test_check("close", "the window is open", test_window != NULL);
	if (!test_window)
		return;
	own_procedure = (window_procedure)system_get_long(test_window, -4);
	set_long(test_window, -4, (int32_t)overlay_procedure);
	system_post(test_window, MESSAGE_STUCK, 0, 0);
	while (!thread_stuck)
		test_sleep(10);
	atexit(stuck_exit_checks);
	stuck_from = test_now();
	port_window_end();
	test_sleep(20000);
	test_check("close", "the program ended at the close", 0);
}

/* ---- the picture's filter (README.md, "Sharp or smooth pixels"), worked
   out here again from its rule ---- */

/* a frame of noise: every colour byte of every pixel from a hash of its
   place, so a blend of the wrong pixels or at the wrong place is far from
   the rule's */
static void make_noise_frame(unsigned width, unsigned height, unsigned pitch, unsigned seed)
{
	unsigned x, y, c;
	for (y = 0; y < height; y++)
		for (x = 0; x < width; x++)
		{
			unsigned char *p = test_frame + y * pitch + x * 4;
			for (c = 0; c < 3; c++)
			{
				unsigned h = (x * 73856093u) ^ (y * 19349663u) ^ ((c + 1) * 83492791u) ^ (seed * 2654435761u);
				h ^= h >> 13;
				h *= 0x5bd1e995u;
				h ^= h >> 15;
				p[c] = (unsigned char)h;
			}
			p[3] = 0x5a;
		}
}

/* the filter asked for: 1 linear, 2 sharp, 0 nearest (any other word) */
static int filter_asked(void)
{
	const char *how = getenv("HALO2_PORT_WINDOW_FILTER");
	return how && strcmp(how, "linear") == 0 ? 1 : how && strcmp(how, "sharp") == 0 ? 2 : 0;
}

/* one colour byte of the frame magnified by whole factors (each pixel
   factor_x across, factor_y down), the place held to its edges */
static double magnified_byte(unsigned width, unsigned height, unsigned pitch, unsigned factor_x, unsigned factor_y,
	int i, int j, int c)
{
	int last_i = (int)(width * factor_x) - 1, last_j = (int)(height * factor_y) - 1;
	i = i < 0 ? 0 : i > last_i ? last_i : i;
	j = j < 0 ? 0 : j > last_j ? last_j : j;
	return test_frame[(unsigned)j / factor_y * pitch + (unsigned)i / factor_x * 4 + (unsigned)c];
}

/* the place of a picture pixel's centre in the magnified frame, less a
   half (whole numbers are the magnified pixels' centres), rounded to a
   256th of a magnified pixel, halves up, as the window's own drawing
   places it (README.md) */
static double filter_place(unsigned at, unsigned magnified, unsigned count)
{
	double place = (at + 0.5) * magnified / count;
	return (double)(unsigned long long)(place * 256 + 0.5) / 256 - 0.5;
}

/* the rule's colour byte c of the picture pixel (x, y) of an across x down
   picture: its centre placed in the frame magnified by the sharp filter's
   whole factors (1 for linear; the largest whole factor each way, at
   least 1), whose pixels' centres are at whole numbers plus a half, and
   the four magnified pixels round it blended by its distance from each */
static double filtered_byte(unsigned width, unsigned height, unsigned pitch, unsigned across, unsigned down,
	int filter, unsigned x, unsigned y, int c)
{
	unsigned factor_x = 1, factor_y = 1;
	double u, v, fu, fv, top, bottom;
	int i, j;
	if (filter == 2)
	{
		factor_x = across / width ? across / width : 1;
		factor_y = down / height ? down / height : 1;
	}
	u = filter_place(x, width * factor_x, across);
	v = filter_place(y, height * factor_y, down);
	i = (int)(u + 1.0) - 1;
	j = (int)(v + 1.0) - 1;
	fu = u - i;
	fv = v - j;
	top = (1 - fu) * magnified_byte(width, height, pitch, factor_x, factor_y, i, j, c) +
		fu * magnified_byte(width, height, pitch, factor_x, factor_y, i + 1, j, c);
	bottom = (1 - fu) * magnified_byte(width, height, pitch, factor_x, factor_y, i, j + 1, c) +
		fu * magnified_byte(width, height, pitch, factor_x, factor_y, i + 1, j + 1, c);
	return (1 - fv) * top + fv * bottom;
}

/* the window's pixels against the frame filtered into its picture (the
   fit worked out as compare_fitted does): each picture pixel's bytes
   within half a step of the rule's blend (the window's own drawing, whose
   last rounding to a byte is all that is left, handed to the window one
   to one), each bar pixel black. The pixels out (a wrong place counts as all of them), or -1; the
   largest difference in *most */
static long compare_filtered(unsigned width, unsigned height, unsigned pitch, double *most)
{
	struct port_window_status status;
	struct test_rect rect = {0, 0, 0, 0};
	unsigned area_width, area_height, fit_width, fit_height, fit_x, fit_y, x, y;
	int filter = filter_asked(), c;
	void *dc;
	long wrong = 0;
	*most = 0;
	port_window_read_status(&status);
	if (!system_client(test_window, &rect))
		return -1;
	area_width = (unsigned)(rect.right - rect.left);
	area_height = (unsigned)(rect.bottom - rect.top);
	rule_fit(width, height, area_width, area_height, &fit_x, &fit_y, &fit_width, &fit_height);
	if (status.width != area_width || status.height != area_height || status.picture_x != fit_x ||
		status.picture_y != fit_y || status.picture_width != fit_width || status.picture_height != fit_height)
		return (long)area_width * area_height;
	dc = system_get_dc(test_window);
	if (!dc)
		return -1;
	for (y = 0; y < area_height && wrong >= 0; y++)
		for (x = 0; x < area_width; x++)
		{
			uint32_t pixel = system_get_pixel(dc, (int)x, (int)y); /* red in the low byte */
			unsigned char got[3];
			int out = 0;
			if (pixel == 0xffffffffu)
			{
				wrong = -1;
				break;
			}
			if (x < fit_x || x >= fit_x + fit_width || y < fit_y || y >= fit_y + fit_height)
			{
				wrong += (pixel & 0xffffff) != 0;
				continue;
			}
			got[0] = (unsigned char)(pixel >> 16);
			got[1] = (unsigned char)(pixel >> 8);
			got[2] = (unsigned char)pixel;
			for (c = 0; c < 3; c++)
			{
				double want = filtered_byte(width, height, pitch, fit_width, fit_height, filter, x - fit_x, y - fit_y, c);
				double off = got[c] > want ? got[c] - want : want - got[c];
				if (off > *most)
					*most = off;
				if (off > 0.5 + 1e-6)
					out = 1;
			}
			wrong += out;
		}
	system_release_dc(test_window, dc);
	if (wrong)
	{
		char text[200];
		snprintf(text, sizeof(text), "the picture: %ld of the %u x %u inside's pixels out of the rule's blend (the "
			"largest difference %.2f)", wrong, area_width, area_height, *most);
		test_line("NOTE", "filter", text);
	}
	return wrong;
}

/* the window's inside made width x height by the system's own size call,
   as the player's drag ends */
static void filter_inside(int width, int height)
{
	struct test_rect outer;
	uint32_t style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	outer.left = outer.top = 0;
	outer.right = width;
	outer.bottom = height;
	system_adjust(&outer, style, 0, 0);
	system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
}

/* ---- the window held by its title bar, or with its system menu open
   (README.md, "Held by its title bar") ----

   The system then keeps the messages of the thread the window belongs to
   in a loop of its own until the button is up. A thread beside this one
   plays the player: it posts the command the title bar's press gives (or
   the menu's), so that the system's real loop runs, and ends it after some
   seconds, while this thread goes on as the game does: a frame, a read.
   (Wine's loop of a move goes on only while the mouse's button is down by
   the thread's own state of the keys, so held_wine_default sets that; the
   input calls that would press it are refused on a desktop nobody sees.) */
static struct
{
	int menu;                /* the system menu, else the title bar */
	unsigned milliseconds;   /* the hold */
	int work;                /* half way: 1 keys and the mouse, 2 the game's frame of another size, 3 the window
	                            made larger, 4 closed, 5 dragged to a display of another scale, whose settings change */
	/* what it saw half way, and whether it is done */
	volatile int begun, half, done;
	int in_loop, looping, clipped;
	long redrawn;
	uint32_t from, to;
} held;
static uint32_t held_last_shown, held_longest;
static unsigned long held_frames;
static int held_something; /* reads with something held while the loop ran */
static int held_resized;   /* the frame of another size, shown while the loop ran */

/* whether the window's thread is in the system's loop: 1 a move or a
   sizing, 2 a menu, by the system's own account of that thread */
static int held_loop_of(void *window)
{
	struct
	{
		uint32_t size, flags;
		void *windows[6];
		struct test_rect caret;
	} thread;
	static uint32_t (TEST_SYSTEM_CALL *thread_of)(void *window, uint32_t *process);
	static int (TEST_SYSTEM_CALL *thread_state)(uint32_t thread, void *state);
	if (!thread_state)
	{
		void *user = dlopen("user32.dll", RTLD_NOW);
		*(void **)&thread_of = dlsym(user, "GetWindowThreadProcessId");
		*(void **)&thread_state = dlsym(user, "GetGUIThreadInfo");
	}
	memset(&thread, 0, sizeof(thread));
	thread.size = sizeof(thread);
	if (!thread_state || !thread_state(thread_of(window, NULL), &thread))
		return 0;
	return thread.flags & 2 ? 1 : thread.flags & 4 ? 2 : 0;
}

/* whether the pointer is held in the window now: its room the window's
   inside, wherever the player has moved it (Wine's loop moves it a little
   past the display's corner here, where the system cuts the room) */
static int held_pointer(void)
{
	static int (TEST_SYSTEM_CALL *to_screen)(void *window, int32_t *point);
	struct test_rect clip, inside;
	if (!to_screen)
		*(void **)&to_screen = dlsym(dlopen("user32.dll", RTLD_NOW), "ClientToScreen");
	if (!system_clip_now || !system_clip_now(&clip) || !system_client(test_window, &inside) ||
		!to_screen(test_window, &inside.left) || !to_screen(test_window, &inside.right))
		return 0;
	inside.left = inside.left < 0 ? 0 : inside.left;
	inside.top = inside.top < 0 ? 0 : inside.top;
	return same_rect(&clip, &inside);
}

/* the window's inside made black, as where another window lay over it */
static void held_wipe(void)
{
	static int (TEST_SYSTEM_CALL *fill)(void *dc, int x, int y, int width, int height, uint32_t how);
	void *dc = system_get_dc(test_window);
	*(void **)&fill = dlsym(dlopen("gdi32.dll", RTLD_NOW), "PatBlt");
	fill(dc, 0, 0, 160, 120, 0x42);
	system_release_dc(test_window, dc);
}

static void *held_player(void *unused)
{
	struct port_window_status status;
	(void)unused;
	held.from = system_ticks();
	system_post(test_window, 0x112, held.menu ? 0xf093 : 0xf012, 0x00200020);
	held.begun = 1;
	test_sleep(held.milliseconds / 2);
	port_window_read_status(&status);
	held.looping = status.looping;
	held.in_loop = held_loop_of(test_window);
	held.clipped = held_pointer();
	if (held.work == 1)
	{
		/* W's release, and D pressed and not let go: a move's loop hands
		   the release on (or, on a PC, keeps it), and keeps the press.
		   F, sent straight to the window, stands for a press a loop does
		   hand on; and the mouse moves, as it does in any drag */
		post_key(SCAN_W, 0, 0);
		post_key(SCAN_D, 1, 0);
		system_send(test_window, MESSAGE_KEY_DOWN, 0, 1 | SCAN_F << 16);
		system_send(test_window, 0xff, 0, 1);
	}
	else if (held.work == 5)
	{
		/* the system's message of a display of another scale, with the
		   place it suggests, sent within the drag; then the display's
		   settings change */
		struct test_rect to = {0, 0, 640, 480};
		system_adjust(&to, (uint32_t)system_get_long(test_window, -16), 0, 0);
		to.right -= to.left, to.bottom -= to.top, to.left = to.top = 0;
		system_send(test_window, 0x2e0, 144u << 16 | 144u, (intptr_t)&to);
		system_send(test_window, 0x7e, 32, 768 << 16 | 1024);
		test_sleep(300);
		held.redrawn = client_is(640, 480) ? 0 : 1;
	}
	else if (held.work == 3)
	{
		/* smaller (nothing of the window is uncovered), its inside
		   wiped, then larger: the last frame drawn again each time */
		filter_inside(160, 120);
		test_sleep(300);
		held.redrawn = compare_window(160, 120, 160 * 4, 1);
		held_wipe();
		held.redrawn += compare_window(160, 120, 160 * 4, 1) > 0 ? 0 : 1;
		system_invalidate(test_window, NULL, 1);
		test_sleep(300);
		held.redrawn += compare_window(160, 120, 160 * 4, 1);
		filter_inside(480, 360);
		test_sleep(300);
		held.redrawn += compare_window(160, 120, 160 * 4, 3);
	}
	else if (held.work == 4)
		system_post(test_window, MESSAGE_CLOSE, 0, 0);
	held.half = 1;
	test_sleep(held.milliseconds - held.milliseconds / 2);
	if (held.menu)
	{
		system_post(test_window, 0x1f, 0, 0); /* the menu called off, then escape */
		system_post(test_window, MESSAGE_KEY_DOWN, 0x1b, (intptr_t)(1 | SCAN_ESCAPE << 16));
		system_post(test_window, MESSAGE_KEY_UP, 0x1b, (intptr_t)(0xc0000001u | SCAN_ESCAPE << 16));
	}
	else
		system_post(test_window, MESSAGE_LEFT_UP, 0, 0x00200020);
	held.to = system_ticks();
	held.done = 1;
	return NULL;
}

/* the raw input's data: the mouse moved 40 to the right */
static uint32_t TEST_SYSTEM_CALL held_raw(void *input, uint32_t command, void *data, uint32_t *size, uint32_t header)
{
	struct
	{
		uint32_t type, size;
		void *device;
		uintptr_t wparam;
		uint16_t flags, room;
		uint32_t buttons, raw_buttons;
		int32_t dx, dy;
		uint32_t extra;
	} mouse = {0, sizeof(mouse), NULL, 0, 0, 0, 0, 0, 40, 0, 0};
	(void)input, (void)command, (void)header;
	if (*size < sizeof(mouse))
		return (uint32_t)-1;
	memcpy(data, &mouse, sizeof(mouse));
	return sizeof(mouse);
}

/* a frame and a read, as the game's turn; the longest time between two
   frames kept */
static void held_turn(void)
{
	uint32_t now;
	struct port_window_status status;
	int shown = show_frame(held_resized ? 160 : 320, held_resized ? 120 : 240,
		held_resized ? 160 * 4 : 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	read_pad();
	now = system_ticks();
	if (shown)
	{
		if (held_last_shown && now - held_last_shown > held_longest)
			held_longest = now - held_last_shown;
		held_last_shown = now;
		held_frames++;
	}
	port_window_read_status(&status);
	if (status.looping && held.begun && !held.done && !nothing_held())
		held_something++;
	test_sleep(8);
}

/* the player's hold, this thread going on: with a pause (milliseconds)
   the game loads something half a second into it, no frame and no read */
static void held_run(int menu, unsigned milliseconds, int work, unsigned pause)
{
	pthread_t thread;
	int i;
	memset(&held, 0, sizeof(held));
	held.menu = menu;
	held.milliseconds = milliseconds;
	held.work = work;
	held_last_shown = held_longest = 0;
	held_frames = 0;
	held_something = 0;
	held_turn();
	pthread_create(&thread, NULL, held_player, NULL);
	while (!held.done)
	{
		if (pause && held.begun && system_ticks() - held.from > 500)
		{
			test_sleep(pause);
			held_last_shown = 0; /* the game's own pause, not the window's */
			pause = 0;
		}
		if (work == 2 && held.half && !held_resized)
		{
			struct port_window_status status;
			uint32_t from = system_ticks(), took;
			make_frame(160, 120, 160 * 4, 31);
			held_resized = 1;
			held_turn();
			took = system_ticks() - from;
			port_window_read_status(&status);
			held_resized = status.looping && !held.done && took < 1000 && client_is(320, 240) &&
				compare_window(160, 120, 160 * 4, 2) == 0 ? 2 : 1;
			held_last_shown = 0;
		}
		held_turn();
	}
	for (i = 0; i < 12; i++)
		held_turn();
	pthread_join(thread, NULL);
}

/* the default procedure as a PC's: a press on the title bar with the
   mouse still first waits half a second, in which this thread takes
   nothing at all; then the loop, which keeps every key and mouse message
   for itself, the releases too (Wine's hands the releases on) */
static intptr_t (TEST_SYSTEM_CALL *held_own_default)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static int held_pc_loops;
static intptr_t TEST_SYSTEM_CALL held_pc_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	static int (TEST_SYSTEM_CALL *wait)(void *message, void *window, uint32_t first, uint32_t last);
	static intptr_t (TEST_SYSTEM_CALL *dispatch)(const void *message);
	struct
	{
		void *window;
		uint32_t message;
		uintptr_t wparam;
		intptr_t lparam;
		uint32_t time;
		int32_t x, y, room;
	} next;
	if (message != 0x112 || (wparam & 0xfff0) != 0xf010)
		return held_own_default(window, message, wparam, lparam);
	*(void **)&wait = dlsym(dlopen("user32.dll", RTLD_NOW), "GetMessageA");
	*(void **)&dispatch = dlsym(dlopen("user32.dll", RTLD_NOW), "DispatchMessageA");
	test_sleep(500);
	held_pc_loops++;
	system_send(window, 0x231, 0, 0);
	while (wait(&next, NULL, 0, 0) > 0 && next.message != MESSAGE_LEFT_UP)
		if (!(next.message >= 0x100 && next.message <= 0x109) && !(next.message >= 0x200 && next.message <= 0x20e))
			dispatch(&next);
	system_send(window, 0x232, 0, 0);
	return 0;
}

static intptr_t TEST_SYSTEM_CALL held_wine_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	static int (TEST_SYSTEM_CALL *set_keys)(const unsigned char *keys);
	unsigned char keys[256];
	intptr_t answer;
	if (message != 0x112 || (wparam & 0xfff0) != 0xf010)
		return held_own_default(window, message, wparam, lparam);
	*(void **)&set_keys = dlsym(dlopen("user32.dll", RTLD_NOW), "SetKeyboardState");
	memset(keys, 0, sizeof(keys));
	keys[1] = 0x80;
	set_keys(keys);
	answer = held_own_default(window, message, wparam, lparam);
	keys[1] = 0;
	set_keys(keys);
	return answer;
}

/* the pointer held again: the window looks after it a few times a second */
static int held_waits_for_pointer(void)
{
	int i;
	for (i = 0; i < 60 && !held_pointer(); i++)
		held_turn();
	return held_pointer();
}

static void held_note(const char *what)
{
	struct port_window_status status;
	char text[300];
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "%s, held %.1f s: %lu frames, the longest time between two %.3f s; the system's loop "
		"%s; the window's count %lu loops, %.3f s, %lu frames shown meanwhile; %lu messages on the window's own thread, "
		"%.3f ms", what, (held.to - held.from) / 1000.0, held_frames, held_longest / 1000.0,
		held.in_loop == 1 ? "a move" : held.in_loop == 2 ? "a menu" : "not seen", status.loops,
		status.loop_microseconds / 1e6, status.loop_frames,
		status.thread_messages[0] + status.thread_messages[1] + status.thread_messages[2],
		status.thread_microseconds / 1e3);
	test_line("NOTE", "held", text);
}

/* the close mode's hold: the close comes half way into it */
static void held_stand_in(void)
{
	*(void **)&held_own_default = dlsym(dlopen("user32.dll", RTLD_NOW), "DefWindowProcA");
	port_window_system_stand_in("DefWindowProcA", (void *)held_wine_default);
}

static void held_close(void)
{
	make_frame(320, 240, 320 * 4, 5);
	held_run(0, 3000, 4, 0);
	test_sleep(5000);
	test_check("close", "the program ended at the close", 0);
}

static void mode_held(int pc)
{
	const char *setting = getenv("HALO2_PORT_WINDOW_THREAD");
	int own = !(setting && strcmp(setting, "0") == 0), i;
	struct port_window_status status;
	void *user = dlopen("user32.dll", RTLD_NOW);
	*(void **)&system_clip_now = dlsym(user, "GetClipCursor");
	*(void **)&system_send = dlsym(user, "SendMessageA");
	*(void **)&held_own_default = dlsym(user, "DefWindowProcA");
	if (system_clip_now)
		system_clip_now(&test_clip_free);
	port_window_system_stand_in("DefWindowProcA", pc ? (void *)held_pc_default : (void *)held_wine_default);
	port_window_system_stand_in("GetRawInputData", (void *)held_raw);
	make_frame(320, 240, 320 * 4, 5);
	held_turn();
	test_window = find_test_window();
	port_window_read_status(&status);
	test_check("held", own ? "the window opens with a thread of its own" :
		"with HALO2_PORT_WINDOW_THREAD=0 the window opens on the presenting thread",
		test_window != NULL && status.state == PORT_WINDOW_OPEN && status.own_thread == own);
	if (!test_window)
		return;
	if (system_get_focus() != test_window)
		system_set_focus(test_window);
	held_turn();
	test_sleep(200);
	test_clip_took = system_clip_now && system_clip_now(&test_clip_held) &&
		!same_rect(&test_clip_held, &test_clip_free);

	/* held by its title bar, W and the left button down as it begins */
	post_key(SCAN_W, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	test_sleep(100);
	held_turn();
	test_check("held", "before the hold: W and the left button held", test_pad.left_y == 32767 &&
		test_pad.analog[7] == 255);
	held_run(0, 3000, 1, 0);
	held_note("the title bar");
	port_window_read_status(&status);
	test_check("held", "the title bar held: the system's loop ran (its own account of the thread, or the stand-in's), "
		"and the window counts one", (pc ? held_pc_loops == 1 : held.in_loop == 1) && status.loops == 1 &&
		!status.looping && status.loop_microseconds > 2000000 && status.loop_microseconds < 6000000);
	if (own)
	{
		test_check("held", "the title bar held 3 s: the frames go on (less than a second between any two)",
			held_longest < 1000 && status.loop_frames > 10);
		test_check("held", "and every read while the loop runs has nothing held", held.looping && !held_something);
	}
	else
		test_check("held", "the title bar held 3 s: the game stands still that long, as before",
			held_longest > 2700 && status.loop_frames == 0);
	test_check("held", "let go: no key and no button stays held, though the loop kept their releases", nothing_held());
	system_send(test_window, 0xff, 0, 1);
	test_sleep(20);
	held_turn();
	test_check("held", "and the mouse turns the view again, which it did not while it dragged the window",
		test_pad.right_x > 0);
	for (i = 0; i < 40 && !nothing_held(); i++)
		held_turn();
	if (test_clip_took)
		test_check("held", "the pointer is the player's during the hold, and the window's again after it",
			!held.clipped && held_waits_for_pointer() && status.captured == 1);
	else
		test_line("NOTE", "held", "the pointer's hold took no effect on this desktop");
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_F, 0, 0);
	post_key(SCAN_Q, 1, 0);
	test_sleep(100);
	held_turn();
	test_check("held", "and the next key pressed counts (Q: B)", test_pad.analog[1] == 255);
	post_key(SCAN_Q, 0, 0);
	test_sleep(100);
	held_turn();

	/* its system menu open, a key down as it opens and let go in it */
	post_key(SCAN_W, 1, 0);
	test_sleep(100);
	held_turn();
	held_run(1, 2000, 1, 0);
	held_note("the system menu");
	port_window_read_status(&status);
	test_check("held", "the system menu open: the system's loop ran, and the window counts it", held.in_loop == 2 &&
		status.loops == 2 && !status.looping);
	test_check("held", own ? "the menu open 2 s: the frames go on (less than a second between any two)" :
		"the menu open 2 s: the game stands still that long, as before", own ? held_longest < 1000 :
		held_longest > 1800);
	test_check("held", "the menu closed: no key stays held", nothing_held());
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_F, 0, 0);

	/* the game's picture changes its size meanwhile: the window's thread,
	   in the system's loop, is asked for the new size */
	if (own)
	{
		held_run(0, 2000, 2, 0);
		held_note("the title bar, the game's picture changing size");
		test_check("held", "a frame of another size while the title bar is held: the window has its size, and the "
			"picture, at once", held_resized == 2 && held_longest < 1000);
	}
	else
	{
		make_frame(160, 120, 160 * 4, 31);
		held_resized = 1;
		held_turn();
	}

	/* a level's loading meanwhile (no frame, no read), and the window made
	   larger in it */
	held.redrawn = -2;
	held_run(0, 3000, 3, 2500);
	held_note("the title bar, with the game loading for 2.5 s of it");
	port_window_read_status(&status);
	if (own)
	{
		test_check("held", "the game loading, and the window made smaller, uncovered and made larger while it is held: "
			"the last frame drawn again each time, by the window's own thread", held.redrawn == 0);
		test_check("held", "and in the whole run no stretch in which the window did not answer",
			status.unanswered_half_seconds == 0);
	}
	test_check("held", "after it: the frames go on, nothing held", nothing_held() && held_frames > 5 &&
		compare_window(160, 120, 160 * 4, 3) == 0);

	/* dragged to a display of another scale; then the full-screen key */
	held_run(0, 2000, 5, 0);
	held_note("the title bar, dragged to a display of another scale");
	test_check("held", own ? "dragged to a display of another scale, whose settings change: the size the system "
		"suggests taken within the drag, and the frames go on" : "dragged to a display of another scale, whose "
		"settings change: the size the system suggests taken within the drag", held.redrawn == 0 &&
		(!own || held_longest < 1000) && compare_window(160, 120, 160 * 4, 4) == 0 && nothing_held());
	for (i = 0; i < 2; i++)
	{
		int turn;
		post_key(SCAN_F11, 1, 0);
		post_key(SCAN_F11, 0, 0);
		/* with the window's own thread while the game loads: no frame, no
		   read; else at the frames after it */
		if (own)
		{
			test_sleep(700);
			port_window_read_status(&status);
		}
		for (turn = 0; turn < 100 && !own; turn++)
		{
			held_turn();
			port_window_read_status(&status);
			if (status.fullscreen == !i && turn > 5)
				break;
		}
		test_check("held", i ? "and again leaves it, the window as it was" : own ? "after it the full-screen key fills "
			"the display, the game loading meanwhile" : "after it the full-screen key fills the display", status.fullscreen == !i && !(system_get_long(test_window, -16) & 0x00c00000) == !i &&
			(!i || client_is(640, 480)));
	}
}

/* the filter (test.py runs it with each word): a 160 x 120 frame of noise
   at scale 2, then in the player's sizes, each read back and checked
   against the rule (sharp at a whole scale is the nearest pixel; linear
   blends there too) */
static void mode_filter(void)
{
	static const struct { int width, height; const char *what; } sizes[] = {
		{ 360, 270, "the player's 360 x 270: 2.25 times the frame (sharp's factor 2)" },
		{ 500, 360, "500 x 360: a picture of 480 x 360, 3 times (sharp is the nearest pixel)" },
		{ 333, 250, "333 x 250: 2.08 times across (sharp's factor 2)" },
		{ 130, 100, "130 x 100: a picture of 130 x 98, smaller than the frame" },
	};
	struct port_window_status status;
	double most = 0, largest = 0;
	char text[200];
	unsigned k;
	make_noise_frame(160, 120, 160 * 4, 1);
	show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	test_window = find_test_window();
	test_check("filter", "the first frame opens the window on the system's own calls", status.state == PORT_WINDOW_OPEN &&
		test_window != NULL && strstr(status.backend, "system's own window calls") != NULL);
	if (!test_window)
		return;
	test_check("filter", "the frame at scale 2 (320 x 240): filtered by the rule, the bars none",
		client_is(320, 240) && compare_filtered(160, 120, 160 * 4, &most) == 0);
	largest = most;
	for (k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++)
	{
		filter_inside(sizes[k].width, sizes[k].height);
		make_noise_frame(160, 120, 160 * 4, 2 + k);
		show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
		test_check("filter", sizes[k].what, client_is(sizes[k].width, sizes[k].height) &&
			compare_filtered(160, 120, 160 * 4, &most) == 0);
		if (most > largest)
			largest = most;
	}
	snprintf(text, sizeof(text), "the largest difference from the rule's blend: %.2f", largest);
	test_line("NOTE", "filter", text);
}

/* a title of the form "Halo 2 (native port), R frames a second", R with
   one decimal: 1, with R in rate; 0 for any other text */
static int title_rate(const char *title, double *rate)
{
	static const char head[] = "Halo 2 (native port), ";
	const char *at;
	double value = 0;
	int digits = 0;
	if (strncmp(title, head, sizeof(head) - 1) != 0)
		return 0;
	for (at = title + sizeof(head) - 1; *at >= '0' && *at <= '9'; at++, digits++)
		value = value * 10 + (*at - '0');
	if (!digits || at[0] != '.' || at[1] < '0' || at[1] > '9' || strcmp(at + 2, " frames a second") != 0)
		return 0;
	*rate = value + (at[1] - '0') / 10.0;
	return 1;
}

/* the game's frame rate in the title (HALO2_PORT_WINDOW_TITLE_RATE=1, which
   test.py sets for this mode): 160 frames 10 ms apart, the last 50 with the
   window minimised (not drawn, still the game's frames). Each time the
   status says the title was given a new rate, the system's own reading of
   the window's text is held against it, its form ("Halo 2 (native port),
   R frames a second", R with one decimal the window's frames over its
   seconds) and the frames handed over since the one before (the first:
   since the window opened, its first frame too). A NOTE line gives each */
static void mode_title(void)
{
	enum { FRAMES = 160, MINIMISE_AT = 110 };
	struct port_window_status status;
	unsigned long seen = 0;
	int last = -1, updates = 0, minimised_updates = 0, minimised = 0, i;
	int forms = 1, same = 1, counted = 1;
	char read[128], text[400];
	for (i = 0; i < FRAMES; i++)
	{
		if (i == MINIMISE_AT && test_window)
		{
			system_show_window(test_window, 6);
			minimised = system_iconic(test_window) != 0;
		}
		present_sized(320, 240, 40 + (unsigned)i);
		if (i == 0)
			test_window = find_test_window();
		port_window_read_status(&status);
		if (status.title_updates != seen)
		{
			double rate = 0, window_rate = status.title_microseconds ?
				status.title_frames * 1e6 / status.title_microseconds : 0;
			unsigned long expected = last < 0 ? (unsigned long)i + 1 : (unsigned long)(i - last);
			int form = title_rate(status.title, &rate) && rate - window_rate < 0.051 && window_rate - rate < 0.051;
			read[0] = 0;
			if (test_window)
				system_get_text(test_window, read, (int)sizeof(read));
			snprintf(text, sizeof(text), "frame %d%s: \"%s\" (the system reads \"%s\"); the window counted %lu "
				"frames in %.3f s, the test %lu", i + 1, i >= MINIMISE_AT && minimised ? ", minimised" : "",
				status.title, read, status.title_frames, status.title_microseconds / 1e6, expected);
			test_line("NOTE", "title", text);
			forms = forms && form && status.title_updates == seen + 1;
			same = same && strcmp(read, status.title) == 0;
			counted = counted && status.title_frames == expected;
			updates++;
			if (i >= MINIMISE_AT && minimised)
				minimised_updates++;
			last = i;
			seen = status.title_updates;
		}
		test_sleep(10);
	}
	if (minimised)
		system_show_window(test_window, 9);
	port_window_read_status(&status);
	test_check("title", "the window opens, and the status says the title shows the frame rate",
		test_window != NULL && status.title_rate == 1);
	test_check("title", "every frame was handed to the window; those while it was minimised were not drawn",
		status.frames + status.undrawn == FRAMES && (!minimised || status.undrawn == FRAMES - MINIMISE_AT));
	test_check("title", "the title was given a rate at least once (160 frames 10 ms apart)", updates >= 1);
	test_check("title", "each title reads \"Halo 2 (native port), R frames a second\", R with one decimal the "
		"window's frames over its seconds", updates >= 1 && forms);
	test_check("title", "the system reads the title the window set", updates >= 1 && same);
	test_check("title", "each rate counts the frames handed over since the one before (the first since the window "
		"opened), the minimised window's too", updates >= 1 && counted && (!minimised || minimised_updates >= 1 ||
		FRAMES - MINIMISE_AT < 100));
}

/* where the events' time goes (README.md "Where the events'
   time goes"), as window_test.cpp's events mode: the game's rhythm (a
   frame, then a read) with nothing waiting and the title's rate on; then
   messages of each kind in the window's queue (keys and a mouse button
   posted, a part of the window marked for repainting, a message of the
   program's own), taken at a read and at a frame. The window's account by
   where they were taken and by part lies inside its own times, counts
   every taking and each message by kind, and the reads' answers are the
   input mode's. The parts are read in nanoseconds (window.h,
   event_part_nanoseconds), as window_test.cpp reads them: the whole
   microseconds are cut from running sums, so one read's handling, under a
   microsecond, could leave them unchanged */
static void events_parts(const struct port_window_status *a, const struct port_window_status *b, int source,
	double *parts)
{
	int i;
	for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		parts[i] = (unsigned long)(b->event_part_nanoseconds[source][i] - a->event_part_nanoseconds[source][i]) * 1e-9;
}

/* the same parts in whole microseconds agree with them: within a
   microsecond each, both being cut from the same sums */
static int events_parts_agree(const struct port_window_status *a, const struct port_window_status *b)
{
	int source, i;
	for (source = 0; source < PORT_WINDOW_SOURCES; source++)
		for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		{
			double nanoseconds = (unsigned long)(b->event_part_nanoseconds[source][i] -
				a->event_part_nanoseconds[source][i]);
			double microseconds = (double)(b->event_part_microseconds[source][i] -
				a->event_part_microseconds[source][i]);
			if (nanoseconds / 1000.0 - microseconds > 1.0 || microseconds - nanoseconds / 1000.0 > 1.0)
				return 0;
		}
	return 1;
}

static double events_sum(const double *parts)
{
	double sum = 0;
	int i;
	for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		sum += parts[i];
	return sum;
}

static unsigned long events_kind(const struct port_window_status *a, const struct port_window_status *b, int source,
	int kind)
{
	return b->messages[source][kind] - a->messages[source][kind];
}

/* the same, where the window's own thread takes the messages, at a frame or a read or between them */
static unsigned long events_taken(const struct port_window_status *a, const struct port_window_status *b, int source,
	int kind)
{
	return settles ? b->thread_messages[kind] - a->thread_messages[kind] : events_kind(a, b, source, kind);
}

/* the title's cut (README.md "Where the events' time goes"): the
   system's title call counted by a stand-in of the test's in front of the
   system's own. In a pause with answers every 20 ms the rates of 0.0
   frames a second after the first are the title's text already: given
   without asking the system (its calls are the rates less those), which
   reads the same title. Then frames again: each rate that differs asks the
   system once */
static unsigned long test_titles_asked;
static int (TEST_SYSTEM_CALL *test_real_title)(void *window, const char *text);

static int TEST_SYSTEM_CALL counted_title(void *window, const char *text)
{
	test_titles_asked++;
	return test_real_title(window, text);
}

static void events_title(void)
{
	struct port_window_status a, b;
	char read[128], text[300];
	double began, said = 0;
	unsigned long asked;
	*(void **)&test_real_title = dlsym(dlopen("user32.dll", RTLD_NOW), "SetWindowTextA");
	if (!test_real_title || !port_window_system_stand_in("SetWindowTextA", (void *)counted_title))
	{
		test_check("events", "the title's call handed to the test's counting stand-in", 0);
		return;
	}
	/* after a rate or two the title says that the game loads, and is then
	   left alone until frames come (window_test.cpp's events mode has the
	   same) */
	port_window_read_status(&a);
	asked = test_titles_asked;
	began = port_window_clock();
	do
	{
		port_window_answer();
		test_sleep(20);
		port_window_read_status(&b);
		if (!said && strstr(b.title, "): loading, please wait") != NULL)
			said = port_window_clock();
	} while (port_window_clock() - began < 9.0 && !(said && port_window_clock() - said > 1.5));
	read[0] = 0;
	system_get_text(test_window, read, (int)sizeof(read));
	snprintf(text, sizeof(text), "a pause with answers: %lu rates, %lu of them the title's text already, %lu calls of "
		"the system's; the title \"%s\", the system reads \"%s\"", b.title_updates - a.title_updates,
		b.title_same - a.title_same, test_titles_asked - asked, b.title, read);
	test_line("NOTE", "events", text);
	test_check("events", "in a pause of over two seconds the title says that the game loads, by one call of the "
		"system's beside those for the rates before it, and the system reads that title",
		said && strstr(b.title, "): loading, please wait") != NULL && strcmp(read, b.title) == 0 &&
		test_titles_asked - asked == (b.title_updates - a.title_updates) - (b.title_same - a.title_same) + 1);
	/* frames again, 10 ms apart for 2.5 s: the rates differ from 0.0 */
	port_window_read_status(&a);
	asked = test_titles_asked;
	began = port_window_clock();
	while (port_window_clock() - began < 2.5)
	{
		present_test_frame();
		test_sleep(10);
	}
	port_window_read_status(&b);
	read[0] = 0;
	system_get_text(test_window, read, (int)sizeof(read));
	test_check("events", "frames again: the window's own title and then the rates came, each one the title's text already "
		"or one call of the system's, and the system reads the title the window set", b.title_updates > a.title_updates &&
		test_titles_asked - asked == (b.title_updates - a.title_updates) - (b.title_same - a.title_same) + 1 &&
		strcmp(read, b.title) == 0);
	port_window_system_stand_in("SetWindowTextA", NULL);
}

static void mode_events(void)
{
	enum { FRAMES = 80 };
	struct port_window_status a, b;
	double frame_parts[PORT_WINDOW_EVENT_PARTS], read_parts[PORT_WINDOW_EVENT_PARTS], events, reads;
	unsigned long other;
	char text[600];
	int i;
	if (!present_test_frame())
	{
		test_check("events", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window || !test_pad.before_read)
	{
		test_check("events", "the window and its call before a read", 0);
		return;
	}
	if (system_get_focus() != test_window)
		system_set_focus(test_window);
	present_test_frame();
	read_pad();
	port_window_read_status(&a);
	for (i = 0; i < FRAMES; i++)
	{
		present_test_frame();
		read_pad();
		test_sleep(15);
	}
	port_window_read_status(&b);
	events_parts(&a, &b, PORT_WINDOW_AT_FRAME, frame_parts);
	events_parts(&a, &b, PORT_WINDOW_AT_READ, read_parts);
	events = (b.events_microseconds - a.events_microseconds) * 1e-6;
	reads = (b.read_microseconds - a.read_microseconds) * 1e-6;
	test_check("events", "every read took the events, and every frame took them or left them to the next read (the "
		"takings counted where they were made)", b.frames - a.frames == FRAMES &&
		(b.takings[PORT_WINDOW_AT_FRAME] - a.takings[PORT_WINDOW_AT_FRAME]) + (b.left_to_read - a.left_to_read) ==
			FRAMES && b.reads - a.reads == FRAMES &&
		b.takings[PORT_WINDOW_AT_READ] - a.takings[PORT_WINDOW_AT_READ] == FRAMES &&
		b.takings[PORT_WINDOW_AT_ANSWER] == a.takings[PORT_WINDOW_AT_ANSWER]);
	/* with the game reading every frame and nothing in
	   the queue, the frames leave their taking to the read */
	test_check("events", "in the game's rhythm with nothing waiting, the frames left their taking to the next read "
		"(at least 3 in 4 of them; the queue held nothing for the others' asks to take)",
		(b.left_to_read - a.left_to_read) * 4 >= FRAMES * 3 &&
		events_kind(&a, &b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 0);
	test_check("events", "the frames' events by part lie inside the frames' events, and the queue's empty asks took "
		"time", events_sum(frame_parts) <= events + 0.001 && frame_parts[PORT_WINDOW_EVENT_EMPTY] > 0);
	test_check("events", "the parts in nanoseconds agree with the parts in whole microseconds (within one each)",
		events_parts_agree(&a, &b));
	test_check("events", "the reads' events by part lie inside the reads' time, and the gamepad state took time",
		events_sum(read_parts) <= reads + 0.001 && read_parts[PORT_WINDOW_EVENT_STATE] > 0);
	test_check("events", "with the frame rate in the title, the title was set within the frames' events (over a "
		"second of frames)", b.title_updates > a.title_updates && frame_parts[PORT_WINDOW_EVENT_TITLE] > 0);
	snprintf(text, sizeof(text), "a frame then a read, nothing waiting (%d of each; %lu frames left to the next "
		"read): the frames' events %.1f us a frame (the queue asked %.1f, found empty %.1f, messages handled %.1f, "
		"the window kept %.1f, the gamepad state %.1f, the title %.1f; the title set %lu times); the reads' %.1f us a "
		"read (asked %.1f, empty %.1f, handled %.1f, kept %.1f, state %.1f); messages %lu at the frames, %lu at the "
		"reads", (int)FRAMES, b.left_to_read - a.left_to_read,
		events / FRAMES * 1e6, frame_parts[0] / FRAMES * 1e6, frame_parts[1] / FRAMES * 1e6,
		frame_parts[2] / FRAMES * 1e6, frame_parts[3] / FRAMES * 1e6, frame_parts[4] / FRAMES * 1e6,
		frame_parts[5] / FRAMES * 1e6, b.title_updates - a.title_updates, reads / FRAMES * 1e6,
		read_parts[0] / FRAMES * 1e6, read_parts[1] / FRAMES * 1e6, read_parts[2] / FRAMES * 1e6,
		read_parts[3] / FRAMES * 1e6, read_parts[4] / FRAMES * 1e6,
		events_kind(&a, &b, 0, 0) + events_kind(&a, &b, 0, 1) + events_kind(&a, &b, 0, 2),
		events_kind(&a, &b, 1, 0) + events_kind(&a, &b, 1, 1) + events_kind(&a, &b, 1, 2));
	test_line("NOTE", "events", text);

	/* each kind waiting, taken at a read: W, D and the left button down
	   (input), a part of the window marked for repainting (the window's
	   own), a message of the program's own (other) */
	port_window_read_status(&a);
	post_key(SCAN_W, 1, 0);
	post_key(SCAN_D, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_invalidate(test_window, NULL, 0);
	system_post(test_window, 0x400 /* the first message number for a program's own */, 0, 0);
	read_pad();
	port_window_read_status(&b);
	events_parts(&a, &b, PORT_WINDOW_AT_READ, read_parts);
	/* (what the test waits by is a message of the program's own too) */
	other = events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_OTHER);
	snprintf(text, sizeof(text), "at the read: %lu input, %lu of the window's own, %lu other",
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT),
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_WINDOW), other);
	test_line("NOTE", "events", text);
	test_check("events", "a read takes the waiting messages: 3 input, 1 of the window's own (the repaint), 1 other",
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 3 &&
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_WINDOW) == 1 && (settles ? other > 1 : other == 1) &&
		events_kind(&a, &b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 0);
	test_check("events", "and the asks that gave them and their handling took time",
		settles ? b.thread_microseconds > a.thread_microseconds :
			read_parts[PORT_WINDOW_EVENT_ASK] > 0 && read_parts[PORT_WINDOW_EVENT_HANDLE] > 0);
	test_check("events", "the read gives W, D and the left button as the input mode does: the left stick up and "
		"right, the right trigger", test_pad.left_x == 32767 && test_pad.left_y == 32767 && test_pad.analog[7] == 255);
	/* let go, taken by a frame this time, then a read gives nothing held */
	port_window_read_status(&a);
	post_key(SCAN_W, 0, 0);
	post_key(SCAN_D, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	present_test_frame();
	port_window_read_status(&b);
	test_check("events", "a frame takes the waiting messages: 3 input",
		events_taken(&a, &b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 3 &&
		events_kind(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 0);
	read_pad();
	test_check("events", "the next read: nothing held", nothing_held());
	/* a frame left to the read (nothing waiting, a read before it), then a
	   key and a button tapped before the read: the read has them */
	port_window_read_status(&a);
	present_test_frame();
	post_key(SCAN_Q, 1, 0);
	post_key(SCAN_Q, 0, 0);
	system_post(test_window, MESSAGE_RIGHT_DOWN, 0, 0);
	read_pad();
	port_window_read_status(&b);
	test_check("events", "a frame with nothing waiting after a read leaves its taking to the read; the read takes a "
		"tap of Q and the right button that came after the frame: B and the left trigger held",
		b.left_to_read - a.left_to_read == 1 && test_pad.analog[1] == 255 && test_pad.analog[6] == 255);
	system_post(test_window, MESSAGE_RIGHT_UP, 0, 0);
	read_pad();
	test_check("events", "and let go at the read after it", nothing_held());
	events_title();
}

/* the moments the display reads no size: every 5 ms the desktop window's
   rectangle and the screen's metrics are read, and a line is written when
   one of them stops giving a size, gives none at the first reading (a
   program that began in such a moment, and may end in it; Wine's ordinary
   desktop without a display, the no-display mode, says so too), or gives
   its first after that. At most 50 lines */
static void *test_moments(void *unused)
{
	uint32_t began = system_ticks();
	int had = 0, reads = 1, lines = 0, first = 1;
	while (lines < 50)
	{
		struct test_rect rect = {0, 0, 0, 0};
		char text[100];
		int now = system_window_rect(system_desktop(), &rect) && rect.right > rect.left && rect.bottom > rect.top &&
			system_metric(0) > 0 && system_metric(1) > 0;
		if ((had && reads && !now) || (!had && now && !first) || (first && !now))
		{
			snprintf(text, sizeof(text), "%lu ms: the display read no size%s", (unsigned long)(system_ticks() - began),
				now ? " until then" : first ? " from the start" : "");
			test_line("MOMENT", "display", text);
			lines++;
		}
		had |= now;
		reads = now;
		first = 0;
		test_sleep(5);
	}
	return unused;
}

/* the C library's, which the port's own headers for Windows do not declare */
int __cdecl _putenv(const char *setting);
int __cdecl system(const char *command);

/* the start file of a Windows PC's folder (demo.py --windows-folder), with
   this program in the game's place and started as the start file starts the
   game, with no argument: PORT_WINDOW_TEST_PLAY says how it ends ("own",
   "closed" as at the window's close, "fault", "limit", the status of a time
   limit, or "held", the same one with no window's line, as when the system
   does not let the program start) and what it says of the graphics
   device ("on" or "off"). It writes the settings it was given, the window's
   state file as the game's window would, and the lines of the log the start
   file looks for ("data": two on the folder of the game's data, as
   port/link/data_folder.c writes them; "drives": one on a folder the game
   writes in, as port/runtime/drives.c does; "music": the line on a PC without
   the music's decoder, as port/sound/music.c writes it; "second": the status of
   a second copy on the same folder). With "again" it starts the start file a second time while
   it runs itself, as a player's second click would */
static int play_stand_in(const char *how, const char *self)
{
	static const char *const names[] = { "HALO2_PORT_DRIVE_D", "HALO2_PORT_ROOT", "HALO2_PORT_GRAPHICS",
		"HALO2_PORT_WINDOW", "HALO2_PORT_WINDOW_SCALE", "HALO2_PORT_WINDOW_TITLE_RATE" };
	const char *state = getenv("HALO2_PORT_WINDOW_STATE_FILE");
	FILE *file = state && !strstr(how, "held") ? fopen(state, "w") : NULL;
	unsigned i;
	/* U with two dots, "karty" in Russian letters and "Japan" in Japanese
	   ones, as the port writes every name: in UTF-8 */
	const char *const letters = "\xc3\x9c" "bung \xd0\xba\xd0\xb0\xd1\x80\xd1\x82\xd1\x8b \xe6\x97\xa5\xe6\x9c\xac";
	if (file)
	{
		fprintf(file, "open: a stand-in's window%s%s\n", strstr(how, "page") ? " in " : "",
			strstr(how, "page") ? letters : "");
		fclose(file);
	}
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		printf("PLAY %s=%s\n", names[i], getenv(names[i]) ? getenv(names[i]) : "(none)");
	fflush(stdout);
	fprintf(stderr, "graphics: Vulkan backend %s (a stand-in)\n", strstr(how, "off") ? "off" : "on");
	if (strstr(how, "fault"))
		fputs("port library: the start-up values were not found (a stand-in)\n", stderr);
	if (strstr(how, "data"))
		fputs("port link: game data: a stand-in's file is cut short\n"
			"port link: game data: a stand-in's folder is missing\n", stderr);
	if (strstr(how, "drives"))
		fputs("port runtime: drives: a stand-in's disk is full\n", stderr);
	if (strstr(how, "music"))
		fputs("sound: music: the game's music is silent: this Windows has no decoder for it (a stand-in)\n", stderr);
	if (strstr(how, "piece"))
		fputs("sound: music: a stand-in does not take the game's music, the music is silent\n", stderr);
	if (strstr(how, "page"))
		fprintf(stderr, "port link: game data: there is no maps folder in \"%s\", a stand-in's\n", letters);
	fflush(stderr);
	if (strstr(how, "again") && strrchr(self, '\\'))
	{
		char command[600];
		int status;
		/* a second game, if the start file did start one, must not go on */
		_putenv("PORT_WINDOW_TEST_PLAY=own on");
		snprintf(command, sizeof(command), "\"\"%.*s\\play.cmd\"\"", (int)(strrchr(self, '\\') - self), self);
		status = system(command);
		printf("the second start's status %d\n", status);
		fflush(stdout);
	}
	return strstr(how, "fault") ? 3 : strstr(how, "closed") ? (int)0xC000013Au : 
		strstr(how, "limit") || strstr(how, "held") ? 5 : strstr(how, "second") ? 2 : 0;
}

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "";
	pthread_t thread;
	if (argc == 1 && getenv("PORT_WINDOW_TEST_PLAY"))
		return play_stand_in(getenv("PORT_WINDOW_TEST_PLAY"), argv[0]);
	if (argc > 2)
		test_out = fopen(argv[2], "w");
	if (!test_out)
		return 2;
	pthread_create(&thread, NULL, test_watchdog, NULL);
	if (!load_system())
	{
		test_line("FAIL", "test", "the system's window libraries cannot be loaded by the test");
		return 1;
	}
	pthread_create(&thread, NULL, test_moments, NULL);
	settles = getenv("PORT_WINDOW_TEST_SETTLE") != NULL;
	if (settles)
		port_window_system_stand_in("GetMessageA", (void *)settling_wait);
	if (strcmp(mode, "frames") == 0)
		mode_frames();
	else if (strcmp(mode, "input") == 0)
		mode_input();
	else if (strcmp(mode, "resize") == 0)
		mode_resize();
	else if (strcmp(mode, "wide") == 0)
		mode_wide();
	else if (strcmp(mode, "scale-auto") == 0)
		mode_scale_auto();
	else if (strcmp(mode, "fullscreen-display") == 0)
		mode_fullscreen_display();
	else if (strcmp(mode, "display") == 0)
		mode_display();
	else if (strcmp(mode, "close") == 0)
		mode_close(argc > 3);
	else if (strcmp(mode, "close-stuck") == 0)
		mode_close_stuck();
	else if (strcmp(mode, "answer") == 0)
		mode_answer();
	else if (strcmp(mode, "no-display") == 0)
		mode_no_display();
	else if (strcmp(mode, "script") == 0)
		mode_script();
	else if (strcmp(mode, "display-fail") == 0)
		mode_display_fail();
	else if (strcmp(mode, "display-none") == 0)
		mode_display_none();
	else if (strcmp(mode, "cut") == 0)
		mode_cut();
	else if (strcmp(mode, "filter") == 0)
		mode_filter();
	else if (strcmp(mode, "title") == 0)
		mode_title();
	else if (strcmp(mode, "events") == 0)
		mode_events();
	else if (strcmp(mode, "keys") == 0)
		mode_keys();
	else if (strcmp(mode, "changes") == 0)
		mode_changes();
	else if (strcmp(mode, "pc") == 0)
		mode_pc();
	else if (strcmp(mode, "pc-old") == 0)
		mode_pc_old();
	else if (strcmp(mode, "pc-refused") == 0)
		mode_pc_refused();
	else if (strcmp(mode, "session-end") == 0)
		mode_session_end();
	else if (strcmp(mode, "text-window") == 0)
		mode_text_window(argc > 3 ? argv[3] : "front");
	else if (strcmp(mode, "held") == 0)
		mode_held(argc > 3);
	else if (strcmp(mode, "walk") == 0)
		mode_walk(argc > 3 ? argv[3] : "20883");
	else
	{
		test_line("FAIL", "test", "no such mode");
		return 1;
	}
	/* a program that began while the display read no size knows it only
	   once the display reads one (test_moments), so after a check that
	   failed the end waits for that, a second at most; a display that never
	   does leaves no line, and the failure stands */
	if (test_failures)
	{
		int waited;
		for (waited = 0; waited < 1000 && !(system_metric(0) > 0 && system_metric(1) > 0); waited += 5)
			test_sleep(5);
		test_sleep(50);
	}
	fprintf(test_out, "done %d\n", test_failures);
	fflush(test_out);
	return test_failures ? 1 : 0;
}

#endif
