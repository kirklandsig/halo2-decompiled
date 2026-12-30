/* port/window/window_test_windows.c: the window's Windows backend on the
   system's own window calls (window_system.h), tested with no display at
   all: under Wine, on a desktop of Wine's own that has no display driver
   (test.py --wine starts it there), a window still opens, takes drawing,
   gives its pixels back and gets the messages posted to it. Windows
   only; plain C over the runtime's host layer (port/runtime/windows). On
   Linux this file is empty.

   The runtime's gamepad slots are stand-ins here: eight calls are defined
   below, including those for a keyboard beside a gamepad and the check
   that the game has read a state, so the test reads
   the very state the window hands the runtime and needs none of the
   runtime's input code. The system's calls the test itself makes (find
   the window, read a pixel, post a message, move the focus) are loaded at
   run time. The backend imports most of its own directly.

   Start at main. It passes the first argument to run_mode, which selects one
   test for the run. The test_modes table lists the modes that take no extra
   argument. The window_test_windows_*.h files included above the table contain
   the tests. README.md ("Tests") and docs/tests_on_windows.md list the modes.

   Each check writes "PASS <part> <what>" or "FAIL <part> <what>" to the file
   named by the second argument. A program on another desktop has no standard
   output that the test script can read. A watchdog thread ends the program
   after ten minutes so nothing outside has to stop it. Another writes "MOMENT display
   <when>" each time the display stops reading a size, as it does under Wine for a
   moment while another program of the prefix starts (docs/desktops.md, "Full screen and
   the display's size"). The close test also reports a MOMENT if the pointer's room
   was held and reads empty at exit. wine_test.py runs a failed mode again only
   when it reports a MOMENT, up to three runs in all. */

#ifdef _WIN32

#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "window.h"
#include "window_system.h" /* Windows messages and display metrics */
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

/* Give the window a clock the test can control for timing answers,
   titles and pauses. The linker routes the port's clock requests
   through this wrapper (wine_test.py). It uses the host clock until
   test_clock_stop freezes CLOCK_MONOTONIC. Other clocks still run.
   Only test_sleep advances the frozen clock, without making the PC
   wait. This gives exact timing on a busy PC when the test need not
   wait for another thread. */
int __real_port_host_clock_gettime(clockid_t clock, struct timespec *now);
int __wrap_port_host_clock_gettime(clockid_t clock, struct timespec *now);
static struct timespec test_clock_at;
static unsigned test_elapsed_ms;
static int test_clock_stopped;

int __wrap_port_host_clock_gettime(clockid_t clock, struct timespec *now)
{
	if (clock != CLOCK_MONOTONIC)
		return __real_port_host_clock_gettime(clock, now);
	if (__atomic_load_n(&test_clock_stopped, __ATOMIC_ACQUIRE))
		*now = test_clock_at;
	else if (__real_port_host_clock_gettime(clock, now))
		return -1;
	unsigned elapsed = __atomic_load_n(&test_elapsed_ms, __ATOMIC_RELAXED);
	now->tv_nsec += (long)(elapsed % 1000) * 1000000L;
	now->tv_sec += elapsed / 1000 + now->tv_nsec / 1000000000L;
	now->tv_nsec %= 1000000000L;
	return 0;
}

static void test_clock_stop(void)
{
	__real_port_host_clock_gettime(CLOCK_MONOTONIC, &test_clock_at);
	__atomic_store_n(&test_clock_stopped, 1, __ATOMIC_RELEASE);
}

static void test_advance(unsigned milliseconds)
{
	__atomic_add_fetch(&test_elapsed_ms, milliseconds, __ATOMIC_RELAXED);
}

/* Read the same clock as the window, including when test_clock_stop freezes it. */
static double test_now(void)
{
	return port_window_clock();
}

static void test_sleep_by_the_pc(unsigned milliseconds)
{
	struct timespec wait;
	wait.tv_sec = milliseconds / 1000;
	wait.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	nanosleep(&wait, NULL);
}

static void test_sleep(unsigned milliseconds)
{
	if (__atomic_load_n(&test_clock_stopped, __ATOMIC_ACQUIRE))
		test_advance(milliseconds);
	else
		test_sleep_by_the_pc(milliseconds);
}

/* milliseconds after which a run is held to stand still for ever (wine_test.py waits a little longer) */
#define TEST_STANDS_STILL 600000

static void *test_watchdog(void *unused)
{
	(void)unused;
	test_sleep_by_the_pc(TEST_STANDS_STILL);
	test_line("FAIL", "run", "the test stands still; its own watchdog ends it");
	exit(3);
	return NULL;
}

/* ---- the runtime's gamepad slots, as stand-ins ---- */

/* Indices in the analog button array and masks for the digital buttons. */
enum { PAD_B = 1, PAD_Y = 3, PAD_LEFT_TRIGGER = 6, PAD_RIGHT_TRIGGER = 7 };
enum
{
	PAD_UP = 0x01, PAD_DOWN = 0x02, PAD_LEFT = 0x04, PAD_RIGHT = 0x08,
	PAD_START = 0x10, PAD_BACK = 0x20, PAD_LEFT_STICK = 0x40, PAD_RIGHT_STICK = 0x80
};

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
} test_pad = {.port = -1};

void PORT_HOST_CALL port_gamepad_connect(int port)
{
	if (port >= 0 && port < 4)
		test_pad.plugged |= 1u << port;
}

/* The scripted gamepad's port, as the runtime reports it before the
   script starts. Return 0 if the file named by HALO2_PORT_GAMEPAD_SCRIPT
   opens, else -1. */
int PORT_HOST_CALL port_gamepad_script_port(void)
{
	const char *path = getenv("HALO2_PORT_GAMEPAD_SCRIPT");
	FILE *file = path && *path ? fopen(path, "rb") : NULL;
	if (!file)
		return -1;
	fclose(file);
	return 0;
}

/* Claim the lowest port with nothing plugged in. This stand-in ignores
   script reservations and does not borrow a keyboard port. */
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

/* the keyboard beside a gamepad: give its state as usual and always report it plugged in */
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

enum { TEST_MONITOR_NEAREST = 2 };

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
/* the window marked for repainting (the events mode: a message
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
   modes, docs/desktops.md "Held by its title bar") the two threads share one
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
   +own modes run it as a player has it, and once the window is found wait at each frame and read
   until that thread has handled all that the queue holds, so that no check
   hangs on which of the two threads was quicker. PORT_WINDOW_TEST_SETTLE=1
   asks for it (wine_test.py).

   settle posts MESSAGE_SETTLE at the end of the message queue.
   settling_wait stands in for GetMessageA. It takes that message off the queue
   and answers settle once the queue is empty. */
#define MESSAGE_SETTLE 0x7ffd
static int settles;
static unsigned long settles_asked, settles_done;
static pthread_mutex_t settle_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t settle_told = PTHREAD_COND_INITIALIZER;
static int stamp_input;
static void pc_stamp(struct test_message *message);
static int TEST_SYSTEM_CALL pc_peek(struct test_message *message, void *window, uint32_t first, uint32_t last,
	uint32_t remove);

/* Wait for the window thread's next message. Consume each MESSAGE_SETTLE
   request here and return the system's result for other messages, a
   quit request or an error. A repaint can follow the posted messages.
   Acknowledge the numbered request only when the queue is empty. */
static int TEST_SYSTEM_CALL settling_wait(struct test_message *message, void *window, uint32_t first, uint32_t last)
{
	static unsigned long asked;
	for (;;)
	{
		int got;
		if (asked && !system_peek(message, NULL, 0, 0, PORT_SYSTEM_LEAVE))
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
	until.tv_sec += 60;
	system_post(test_window, PORT_SYSTEM_TIMER, 1, 0); /* the window's timer, at which its thread looks after it */
	system_post(test_window, MESSAGE_SETTLE, ++settles_asked, 0);
	pthread_mutex_lock(&settle_lock);
	while (settles_done < settles_asked && !late)
		late = pthread_cond_timedwait(&settle_told, &settle_lock, &until) != 0;
	pthread_mutex_unlock(&settle_lock);
	if (late)
		test_check("settle", "the window's thread handled its messages within a minute", 0);
}

/* the display's place on the desktop, by the first three readings in docs/desktops.md
   ("Full screen and the display's size"): the display the system names for the window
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
	void *display = test_window ? system_monitor_of(test_window, TEST_MONITOR_NEAREST) : NULL;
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
	rect->right = system_metric(PORT_SYSTEM_DISPLAY_WIDTH);
	rect->bottom = system_metric(PORT_SYSTEM_DISPLAY_HEIGHT);
	return rect->right > 0 && rect->bottom > 0;
}

static int same_rect(const struct test_rect *a, const struct test_rect *b)
{
	return a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

/* The two Windows messages the test sends that window_system.h does not name. */
enum { MESSAGE_CANCEL_MODE = 0x1f, MESSAGE_APPLICATION = 0x400 };

/* Keeps the command in the first parameter of PORT_SYSTEM_COMMAND and drops the low
   four bits. For mouse commands the low four bits give the click location. */
#define TEST_COMMAND_MASK 0xfff0u

/* Windows identifies a key by its virtual key and its physical position
   by a scan code. A letter such as W is its own virtual key.
   The layout determines the characters on the OEM keys. Here OEM_5
   sends yen, OEM_102 is next to left Shift and ABNT_C1 is the Brazilian
   slash key next to right Shift. PACKET carries a character as input. */
enum
{
	TEST_VIRTUAL_MOUSE_LEFT = 0x01, TEST_VIRTUAL_ENTER = 0x0d, TEST_VIRTUAL_SHIFT = 0x10,
	TEST_VIRTUAL_CONTROL = 0x11, TEST_VIRTUAL_ALT = 0x12, TEST_VIRTUAL_PAUSE = 0x13,
	TEST_VIRTUAL_ESCAPE = 0x1b, TEST_VIRTUAL_UP = 0x26, TEST_VIRTUAL_F13 = 0x7c, TEST_VIRTUAL_F24 = 0x87,
	TEST_VIRTUAL_NUM_LOCK = 0x90, TEST_VIRTUAL_LEFT_SHIFT = 0xa0, TEST_VIRTUAL_RIGHT_SHIFT = 0xa1,
	TEST_VIRTUAL_ABNT_C1 = 0xc1, TEST_VIRTUAL_OEM_5 = 0xdc, TEST_VIRTUAL_OEM_102 = 0xe2, TEST_VIRTUAL_PACKET = 0xe7
};

/* Set 1 scan codes with the extended key flag in bit 8. */
enum
{
	SCAN_ESCAPE = 0x01, SCAN_1 = 0x02, SCAN_TAB = 0x0f, SCAN_Q = 0x10, SCAN_W = 0x11, SCAN_E = 0x12,
	SCAN_LEFT_CONTROL = 0x1d, SCAN_V = 0x2f, SCAN_A = 0x1e, SCAN_S = 0x1f, SCAN_D = 0x20, SCAN_F = 0x21, SCAN_G = 0x22,
	SCAN_SPACE = 0x39, SCAN_ENTER = 0x1c, SCAN_ALT = 0x38, SCAN_F11 = 0x57,
	SCAN_UP = 0x148, SCAN_LEFT = 0x14b, SCAN_RIGHT = 0x14d, SCAN_DOWN = 0x150,
	SCAN_I = 0x17, SCAN_L = 0x26, SCAN_LEFT_SHIFT = 0x2a, SCAN_RIGHT_SHIFT = 0x36,
	SCAN_RIGHT_ALT = 0x138, SCAN_PAUSE = 0x45, SCAN_NUM_LOCK = 0x145, SCAN_OEM_102 = 0x56,
	SCAN_INTERNATIONAL_1 = 0x73, SCAN_YEN = 0x7d, SCAN_F13 = 0x64, SCAN_F24 = 0x76
};

/* Pack one keystroke into the second message parameter. The scan code
   and extended flag occupy bits 16 through 24. A release also reports
   that the key was down. */
static intptr_t key_message_bits(int scan, int down, int repeat, int alt)
{
	const unsigned context = 1u << 29, was_down = 1u << 30, released = 1u << 31;
	unsigned bits = 1u | ((unsigned)scan & 0x1ff) << 16;
	if (alt)
		bits |= context;
	if (repeat || !down)
		bits |= was_down;
	if (!down)
		bits |= released;
	return (intptr_t)bits;
}

/* Post an ordinary key message with the supplied virtual key and scan code. */
static void post_key_message(unsigned virtual_key, int scan, int down, int repeat)
{
	system_post(test_window, down ? PORT_SYSTEM_KEY_DOWN : PORT_SYSTEM_KEY_UP, virtual_key,
		key_message_bits(scan, down, repeat, 0));
}

/* Leave out the virtual key to test the binding by position alone. */
static void post_key(int scan, int down, int repeat)
{
	post_key_message(0, scan, down, repeat);
}

/* Post a complete key press without an intervening frame or gamepad read. */
static void post_key_tap(int scan)
{
	post_key(scan, 1, 0);
	post_key(scan, 0, 0);
}

/* a key with Alt held, as the system sends it (its own messages, the
   context bit set) and with its virtual key, which the system's default
   procedure reads */
static void post_alt_key(int scan, unsigned virtual_key, int down)
{
	system_post(test_window, down ? PORT_SYSTEM_ALT_KEY_DOWN : PORT_SYSTEM_ALT_KEY_UP, virtual_key,
		key_message_bits(scan & 0xff, down, 0, 1));
}

#define TEST_WHEEL_NOTCH 120

/* Post a signed wheel movement in the high word of the first parameter. */
static void post_wheel(int amount)
{
	system_post(test_window, PORT_SYSTEM_WHEEL, (uintptr_t)(uint16_t)amount << 16, 0);
}

/* ---- the modes ---- */

#include "window_test_windows_picture.h"
#include "window_test_windows_size.h"
#include "window_test_windows_input.h"
#include "window_test_windows_pc.h"
#include "window_test_windows_close.h"
#include "window_test_windows_held.h"
#include "window_test_windows_counts.h"

/* Write a MOMENT line each time the display stops giving a size. This runs on
   a thread of its own. Every 5 ms it reads the desktop window's rectangle and
   the screen's metrics. The display has a size while all of them give one.
   No size at the first reading has a line too: the program began in such a
   moment, and may end in it. Wine's ordinary desktop without a display, the
   no-display mode, says so too. The first size after such a start also has
   a line. At most 50 lines. */
static void *test_moments(void *unused)
{
	uint32_t began = system_ticks();
	/* Treat an initial missing size as a loss. Only the first recovery
	   after starting without a size needs a line of its own. */
	int ever_had_size = 0, last_had_size = 1, first = 1;
	int lines = 0;
	while (lines < 50)
	{
		struct test_rect rect = {0, 0, 0, 0};
		char text[100];
		int has_size = system_window_rect(system_desktop(), &rect) && rect.right > rect.left && rect.bottom > rect.top &&
			system_metric(PORT_SYSTEM_DISPLAY_WIDTH) > 0 && system_metric(PORT_SYSTEM_DISPLAY_HEIGHT) > 0;
		if ((last_had_size && !has_size) || (!last_had_size && !ever_had_size && has_size))
		{
			snprintf(text, sizeof(text), "%lu ms: the display read no size%s", (unsigned long)(system_ticks() - began),
				has_size ? " until then" : first ? " from the start" : "");
			test_line("MOMENT", "display", text);
			lines++;
		}
		ever_had_size |= has_size;
		last_had_size = has_size;
		first = 0;
		test_sleep_by_the_pc(5);
	}
	return unused;
}

/* the modes that take no word */
static const struct
{
	const char *name;
	void (*run)(void);
} test_modes[] = {
	{"frames", mode_frames}, {"input", mode_input}, {"resize", mode_resize}, {"wide", mode_wide}, {"stretch", mode_stretch},
	{"scale-auto", mode_scale_auto}, {"fullscreen-display", mode_fullscreen_display}, {"display", mode_display},
	{"close-stuck", mode_close_stuck}, {"answer", mode_answer}, {"no-display", mode_no_display},
	{"script", mode_script}, {"display-fail", mode_display_fail}, {"display-none", mode_display_none},
	{"cut", mode_cut}, {"filter", mode_filter}, {"title", mode_title}, {"events", mode_events}, {"keys", mode_keys},
	{"changes", mode_changes}, {"pc", mode_pc}, {"pc-old", mode_pc_old}, {"pc-refused", mode_pc_refused},
	{"session-end", mode_session_end}};

/* Half the stick travel beyond the dead zone, as in test_tools.py, walk_value(0.5). */
#define TEST_HALF_WALK_STICK "20883"

/* Run the named test with its optional argument, or NULL if absent.
   Return 1 if the name is recognized, even if a check fails.
   Return 0 if no test has that name.
   With any word, close closes the window while its title bar is held, and held
   uses a stand-in for a PC's move loop instead of Wine's own loop. For
   text-window the word says how the text window comes to the front. For walk it
   is the stick's value while the walk key is down. */
static int run_mode(const char *mode, const char *word)
{
	size_t i;
	for (i = 0; i < sizeof(test_modes) / sizeof(test_modes[0]); i++)
		if (strcmp(mode, test_modes[i].name) == 0)
		{
			test_modes[i].run();
			return 1;
		}
	if (strcmp(mode, "close") == 0)
		mode_close(word != NULL);
	else if (strcmp(mode, "text-window") == 0)
		mode_text_window(word ? word : "front");
	else if (strcmp(mode, "held") == 0)
		mode_held(word != NULL);
	else if (strcmp(mode, "walk") == 0)
		mode_walk(word ? word : TEST_HALF_WALK_STICK);
	else
		return 0;
	return 1;
}

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "";
	pthread_t thread;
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
	if (!run_mode(mode, argc > 3 ? argv[3] : NULL))
	{
		test_line("FAIL", "test", "no such mode");
		return 1;
	}
	/* After a failed check, allow up to a second for the screen metrics
	   to give a size, then another 50 ms. With the test clock stopped,
	   these delays advance that clock without waiting for the PC.
	   test_moments logs a missing size even at its first reading. */
	if (test_failures)
	{
		int waited;
		for (waited = 0; waited < 1000 &&
			!(system_metric(PORT_SYSTEM_DISPLAY_WIDTH) > 0 && system_metric(PORT_SYSTEM_DISPLAY_HEIGHT) > 0); waited += 5)
			test_sleep(5);
		test_sleep(50);
	}
	fprintf(test_out, "done %d\n", test_failures);
	fflush(test_out);
	return test_failures ? 1 : 0;
}

#endif
