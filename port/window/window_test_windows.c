/* port/window/window_test_windows.c: the window's Windows backend on the
   system's own window calls (window_system.c), tested with no display at
   all: under Wine, on a desktop of Wine's own that has no display driver
   (test.py --wine starts it there), a window still opens, takes drawing,
   gives its pixels back and gets the messages posted to it. Windows
   only; plain C over the runtime's host layer (port/runtime/windows). On
   Linux this file is empty.

   The runtime's gamepad slots are stand-ins here: the four calls window.c
   makes (claim a port, give its state, the call before a read, the
   Windows gamepad backend's library) are defined below, so the test reads
   the very state the window hands the runtime and needs none of the
   runtime's input code. The system's calls the test itself makes (find
   the window, read a pixel, post a message, move the focus) are loaded at
   run time, as the backend loads its own.

   One mode a run (the first argument): frames, input, resize (the
   player's resizing made with the system's own size call, full screen
   by F11 and Alt+Enter, Alt alone), scale-auto (HALO2_PORT_WINDOW_SCALE=
   auto: the largest scale whose window fits the work area, the window
   centred there), close, and no-display (on a desktop where the system
   refuses a window). Each check
   writes "PASS <part> <what>" or "FAIL <part> <what>" to the file the
   second argument names (a program started on another desktop has no
   standard output the test's script could read). A thread ends the
   program after 90 s whatever happens: nothing outside ever has to stop
   it. */

#ifdef _WIN32

#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "window.h"
#include "../runtime/host_input.h"

#define TEST_SYSTEM_CALL __attribute__((stdcall))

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
	unsigned long given;
	unsigned short buttons;
	unsigned char analog[8];
	short left_x, left_y, right_x, right_y;
	void (PORT_HOST_CALL *before_read)(int port);
} test_pad = {-1, 0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, 0, NULL};

int PORT_HOST_CALL port_gamepad_claim(void)
{
	test_pad.claims++;
	test_pad.port = 0;
	return 0;
}

void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	if (port != test_pad.port)
		return;
	test_pad.given++;
	test_pad.buttons = buttons;
	memcpy(test_pad.analog, analog, 8);
	test_pad.left_x = left_x;
	test_pad.left_y = left_y;
	test_pad.right_x = right_x;
	test_pad.right_y = right_y;
}

void PORT_HOST_CALL port_gamepad_backend_calls(void (PORT_HOST_CALL *before_read)(int port),
	void (PORT_HOST_CALL *send_rumble)(void))
{
	(void)send_rumble;
	test_pad.before_read = before_read;
}

const char *PORT_HOST_CALL port_windows_gamepad_library(void)
{
	return NULL; /* no gamepad backend holds the call before a read */
}

/* a read as the runtime makes it: the call before the read, then the state */
static void read_pad(void)
{
	if (test_pad.before_read && test_pad.port >= 0)
		test_pad.before_read(test_pad.port);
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

static void *test_window;

static int load_system(void)
{
	void *user = dlopen("user32.dll", RTLD_NOW), *graphics = dlopen("gdi32.dll", RTLD_NOW);
	if (!user || !graphics)
		return 0;
#define TEST_FIND(library, pointer, name) (*(void **)&(pointer) = dlsym(library, name)) != NULL
	return TEST_FIND(user, system_find_window, "FindWindowA") && TEST_FIND(user, system_get_dc, "GetDC") &&
		TEST_FIND(user, system_release_dc, "ReleaseDC") && TEST_FIND(graphics, system_get_pixel, "GetPixel") &&
		TEST_FIND(user, system_post, "PostMessageA") && TEST_FIND(user, system_set_focus, "SetFocus") &&
		TEST_FIND(user, system_get_focus, "GetFocus") && TEST_FIND(user, system_client, "GetClientRect") &&
		TEST_FIND(user, system_place, "SetWindowPos") && TEST_FIND(user, system_adjust, "AdjustWindowRectEx") &&
		TEST_FIND(user, system_get_long, "GetWindowLongA") && TEST_FIND(user, system_metric, "GetSystemMetrics") &&
		TEST_FIND(user, system_parameter, "SystemParametersInfoA") &&
		TEST_FIND(user, system_window_rect, "GetWindowRect");
#undef TEST_FIND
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
	SCAN_LEFT_CONTROL = 0x1d, SCAN_A = 0x1e, SCAN_S = 0x1f, SCAN_D = 0x20, SCAN_F = 0x21, SCAN_G = 0x22,
	SCAN_SPACE = 0x39, SCAN_ENTER = 0x1c, SCAN_ALT = 0x38, SCAN_F11 = 0x57, SCAN_UP = 0x148, SCAN_LEFT = 0x14b, SCAN_RIGHT = 0x14d, SCAN_DOWN = 0x150 /* 0x100: extended */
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

/* the window's pixels against the frame fitted into it (README.md, "The
   picture", worked out here again; the frames of this test fit at whole
   factors, where the system's stretch is exact): the status's picture must
   be the rule's, each picture pixel the frame's, each other pixel black.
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
	if ((unsigned long long)area_width * height <= (unsigned long long)area_height * width)
	{
		fit_width = area_width;
		fit_height = (unsigned)(((unsigned long long)area_width * height * 2 + width) / (2ull * width));
	}
	else
	{
		fit_height = area_height;
		fit_width = (unsigned)(((unsigned long long)area_height * width * 2 + height) / (2ull * height));
	}
	fit_x = (area_width - fit_width) / 2;
	fit_y = (area_height - fit_height) / 2;
	if (status.width != area_width || status.height != area_height || status.picture_x != fit_x ||
		status.picture_y != fit_y || status.picture_width != fit_width || status.picture_height != fit_height)
		return (long)area_width * area_height;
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
	return wrong;
}

static int present_test_frame(void)
{
	make_frame(320, 240, 320 * 4, 9);
	return port_window_present(test_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

static void mode_frames(void)
{
	struct port_window_status status;
	unsigned pitch = 320 * 4 + 64;
	char text[300];
	int shown, i;
	test_check("port_window_wanted", "HALO2_PORT_WINDOW=1 asks for a window", port_window_wanted() == 1);
	make_frame(320, 240, pitch, 0);
	shown = port_window_present(test_frame, 320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	test_check("port_window_present", "the first frame opens the window on the system's own calls and is shown",
		shown == 1 && status.state == PORT_WINDOW_OPEN && status.frames == 1 &&
		strstr(status.backend, "system's own window calls") != NULL);
	snprintf(text, sizeof(text), "backend: %s; window %u x %u, scale %u", status.backend, status.width, status.height,
		status.scale);
	test_line("NOTE", "frames", text);
	test_window = system_find_window("port window", NULL);
	test_check("port_window_present", "the system has a window of the backend's class", test_window != NULL);
	if (!test_window)
		return;
	test_check("port_window_present", "the window's inside is the frame's size times HALO2_PORT_WINDOW_SCALE (2)",
		status.width == 640 && status.height == 480 && status.scale == 2 && client_is(640, 480));
	test_check("port_window_present", "the window holds the frame, each pixel 2 x 2 (the rows' room and the fourth "
		"byte left out)", compare_window(320, 240, pitch, 2) == 0);
	make_frame(320, 240, 320 * 4, 77);
	shown = port_window_present(test_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_B);
	test_check("port_window_present", "a frame of the other linear format (0x1e), rows end to end, replaces it",
		shown == 1 && compare_window(320, 240, 320 * 4, 2) == 0);
	make_frame(160, 120, 160 * 4, 31);
	shown = port_window_present(test_frame, 160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	test_check("port_window_present", "a frame of another size resizes the window (160 x 120 -> 320 x 240)",
		shown == 1 && status.width == 320 && status.height == 240 && client_is(320, 240) &&
		compare_window(160, 120, 160 * 4, 2) == 0);
	test_check("port_window_present", "a format the window does not show is left out (0)",
		port_window_present(test_frame, 160, 120, 160 * 4, 0x05) == 0);
	test_check("port_window_present", "a pitch shorter than the row is refused (0)",
		port_window_present(test_frame, 160, 120, 100, PORT_WINDOW_FORMAT_LINEAR_A) == 0);
	port_window_read_status(&status);
	test_check("port_window_read_status", "three frames shown", status.frames == 3);
	for (i = 0; i < 100; i++)
		port_window_present(test_frame, 160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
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
	test_window = system_find_window("port window", NULL);
	port_window_read_status(&status);
	test_check("gamepad", "the window plugs the keyboard and mouse into the port the runtime gives it, once",
		test_window != NULL && status.port == 0 && test_pad.claims == 1);
	test_check("gamepad", "the window gives the runtime its call before a read", status.before_read == 1 &&
		test_pad.before_read != NULL);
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
	return port_window_present(test_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

#define TEST_STYLE_INDEX (-16)
#define TEST_STYLE_CAPTION 0x00c00000u
#define TEST_STYLE_SIZING 0x00040000u

/* the player's resizing, full screen by F11 and Alt+Enter, and Alt alone */
static void mode_resize(void)
{
	struct port_window_status status;
	struct test_rect outer;
	int screen_width = system_metric(0), screen_height = system_metric(1);
	/* a frame that fits the display at a whole factor (4 across, bars above
	   and below), where the system's stretch is exact */
	unsigned full_width = (unsigned)screen_width / 4, full_height = (unsigned)screen_height / 6;
	uint32_t style;
	char text[200];
	if (!present_sized(160, 120, 1))
	{
		test_check("resize", "the window opens", 0);
		return;
	}
	test_window = system_find_window("port window", NULL);
	if (!test_window)
	{
		test_check("resize", "the system has a window of the backend's class", 0);
		return;
	}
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
	present_sized(full_width, full_height, 5);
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
	present_sized(full_width, full_height, 7);
	port_window_read_status(&status);
	test_check("fullscreen", "Alt+Enter: full screen", status.fullscreen == 1 && status.switches == 3 &&
		client_is(screen_width, screen_height));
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

/* Wine's ordinary desktop here has no display: the system refuses the
   window, the window says so once and the run goes on without it */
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
	{
		work.left = work.top = 0;
		work.right = system_metric(0);
		work.bottom = system_metric(1);
	}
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
	test_window = system_find_window("port window", NULL);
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

static void mode_no_display(void)
{
	struct port_window_status status;
	int first = present_test_frame(), second = present_test_frame();
	port_window_read_status(&status);
	test_check("fallback", "without a display the frame is not shown, and the run goes on", first == 0 &&
		second == 0 && status.state == PORT_WINDOW_FAILED && port_window_wanted() == 0);
	test_check("fallback", "no keyboard gamepad is plugged in", test_pad.claims == 0 && status.port == -1);
}

static void mode_close(void)
{
	struct port_window_status status;
	present_test_frame();
	test_window = system_find_window("port window", NULL);
	port_window_read_status(&status);
	test_check("close", "the window is open", status.state == PORT_WINDOW_OPEN && test_window != NULL);
	if (!test_window)
		return;
	system_post(test_window, MESSAGE_CLOSE, 0, 0);
	present_test_frame();
	/* the run must be over before this ends */
	test_sleep(5000);
	test_check("close", "the program ended at the close", 0);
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
	if (strcmp(mode, "frames") == 0)
		mode_frames();
	else if (strcmp(mode, "input") == 0)
		mode_input();
	else if (strcmp(mode, "resize") == 0)
		mode_resize();
	else if (strcmp(mode, "scale-auto") == 0)
		mode_scale_auto();
	else if (strcmp(mode, "close") == 0)
		mode_close();
	else if (strcmp(mode, "no-display") == 0)
		mode_no_display();
	else
	{
		test_line("FAIL", "test", "no such mode");
		return 1;
	}
	fprintf(test_out, "done %d\n", test_failures);
	fflush(test_out);
	return test_failures ? 1 : 0;
}

#endif
