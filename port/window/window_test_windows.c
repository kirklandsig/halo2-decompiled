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

   One mode a run (the first argument): frames, input, close, and
   no-display (on a desktop where the system refuses a window). Each check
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
		TEST_FIND(user, system_get_focus, "GetFocus") && TEST_FIND(user, system_client, "GetClientRect");
#undef TEST_FIND
}

/* the messages the backend reads (window_system.c names them the same way) */
enum
{
	MESSAGE_CLOSE = 0x10, MESSAGE_KEY_DOWN = 0x100, MESSAGE_KEY_UP = 0x101, MESSAGE_LEFT_DOWN = 0x201,
	MESSAGE_LEFT_UP = 0x202, MESSAGE_RIGHT_DOWN = 0x204, MESSAGE_RIGHT_UP = 0x205, MESSAGE_MIDDLE_DOWN = 0x207,
	MESSAGE_MIDDLE_UP = 0x208, MESSAGE_WHEEL = 0x20a
};

/* keys by their scan codes (set 1), as the key messages carry them */
enum
{
	SCAN_ESCAPE = 0x01, SCAN_1 = 0x02, SCAN_TAB = 0x0f, SCAN_Q = 0x10, SCAN_W = 0x11, SCAN_E = 0x12,
	SCAN_LEFT_CONTROL = 0x1d, SCAN_A = 0x1e, SCAN_S = 0x1f, SCAN_D = 0x20, SCAN_F = 0x21, SCAN_G = 0x22,
	SCAN_SPACE = 0x39, SCAN_UP = 0x148, SCAN_LEFT = 0x14b, SCAN_RIGHT = 0x14d, SCAN_DOWN = 0x150 /* 0x100: extended */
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
