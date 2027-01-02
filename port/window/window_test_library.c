/* port/window/window_test_library.c: tests the common window code
   (window.c and the files of window_parts.h) and its Linux backend
   (window_library.c) with a substitute for SDL 2.

   Start at main for the list of checks in the headers included just
   above it. With no argument, run_part runs each part in its own process
   because the window opens once per program. Then test_every_call() tests
   missing and failing library calls. Checks print "PASS <part> <what>" or
   "FAIL <part> <what>". Only the threads test runs separately.

   test.py links the port's own window objects and directs their loader
   and clock calls here. A check can make a library call fail or disappear
   when needed, take focus away or advance the clock by hours at once.
   This makes the checks repeatable even on a host without SDL 2.
   This file also answers the window's runtime calls and keeps the
   gamepad state in memory.

   With the argument threads, main calls threads(), which uses three threads.
   One opens the window and presents frames, one reads the gamepad and
   one calls port_window_answer and queries the window. The compiler's
   race detector reports what it finds. For this run test.py builds the
   program again and has the compiler rename the calls. Redirecting them
   at link time would also redirect the detector's own calls. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "window.h"
#include "window_backend.h"
#include "window_test_screen.h"
#include "../runtime/host_input.h"
#include "../runtime/host_faults.h"
#include "../runtime/host_player.h"

static int failures;

static void check(const char *part, const char *what, int passed)
{
	printf("%s %s %s\n", passed ? "PASS" : "FAIL", part, what);
	fflush(stdout);
	failures += !passed;
}

/* ---- the simulated clock, in nanoseconds. Each reading advances it by a
   microsecond. Tests can also advance it by a given number of seconds. ---- */

static long long clock_now = 1000000000000ll;

static void advance_test_clock(double seconds)
{
	__atomic_add_fetch(&clock_now, (long long)(seconds * 1e9), __ATOMIC_RELAXED);
}

int __wrap_clock_gettime(clockid_t clock, struct timespec *now);
int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
	long long at = __atomic_add_fetch(&clock_now, 1000, __ATOMIC_RELAXED);
	now->tv_sec = at / 1000000000;
	now->tv_nsec = at % 1000000000;
	return 0;
}

/* ---- the folder of the system's input devices: one that comes or goes changes it ---- */

static int devices_changes;

/* Tells only when that folder was last changed; no other file is there. */
int __wrap_stat(const char *path, struct stat *folder);
int __wrap_stat(const char *path, struct stat *folder)
{
	memset(folder, 0, sizeof(*folder));
	folder->st_mtim.tv_sec = 1000 + devices_changes;
	return strcmp(path, "/dev/input") == 0 ? 0 : -1;
}

/* ---- the runtime's side ---- */

static pthread_mutex_t pad_lock = PTHREAD_MUTEX_INITIALIZER;
static void (PORT_HOST_CALL *before_read)(int port);
static struct
{
	unsigned char analog[8];
	int left_x, left_y, right_x, right_y;
	unsigned buttons;
	int unread;
} pad;
static unsigned long interrupts;

static int keyboard_seat;

int PORT_HOST_CALL port_gamepad_seat(int port)
{
	return keyboard_seat;
}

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
void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	pthread_mutex_lock(&pad_lock);
	memcpy(pad.analog, analog, sizeof(pad.analog));
	pad.buttons = buttons;
	pad.left_x = left_x;
	pad.left_y = left_y;
	pad.right_x = right_x;
	pad.right_y = right_y;
	pad.unread = 1;
	pthread_mutex_unlock(&pad_lock);
}
int PORT_HOST_CALL port_gamepad_state_read(int port)
{
	int read;
	pthread_mutex_lock(&pad_lock);
	read = !pad.unread;
	pthread_mutex_unlock(&pad_lock);
	return read;
}
void PORT_HOST_CALL port_gamepad_beside(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
}
int PORT_HOST_CALL port_gamepad_beside_there(int port)
{
	return 1;
}
/* 1: a fourth gamepad has come into the keyboard's port */
static int pad_joined;
static int lent;
int PORT_HOST_CALL port_gamepad_lend(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	lent++;
	if (!pad_joined)
		port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
	return pad_joined;
}
void PORT_HOST_CALL port_gamepad_port_calls(int port, void (PORT_HOST_CALL *before)(int port))
{
	pthread_mutex_lock(&pad_lock);
	before_read = before;
	pthread_mutex_unlock(&pad_lock);
}
void PORT_HOST_CALL port_host_interrupt(void)
{
	interrupts++;
}
void PORT_HOST_CALL port_player_say_end(const char *prefix, const char *text)
{
	fprintf(stderr, "message: %s%s\n", prefix, text);
}

/* The ports whose gamepads the window last told the runtime to ignore, as a
   bit mask. Bit 0 is port 0. */
static unsigned pads_away;
void PORT_HOST_CALL port_gamepad_away(unsigned ports)
{
	pads_away = ports;
}

/* Run the window's callback before marking the current state as read by the game. */
static void read_pad(void)
{
	void (PORT_HOST_CALL *before)(int port);
	pthread_mutex_lock(&pad_lock);
	before = before_read;
	pthread_mutex_unlock(&pad_lock);
	if (before)
		before(0);
	pthread_mutex_lock(&pad_lock);
	pad.unread = 0;
	pthread_mutex_unlock(&pad_lock);
}

static int nothing_held(void)
{
	int i, held = pad.buttons || pad.left_x || pad.left_y || pad.right_x || pad.right_y;
	for (i = 0; i < 8; i++)
		held |= pad.analog[i];
	return !held;
}

#include "window_test_library_made_up.h"

/* ---- events and frames ---- */

/* Queue a window event and return its record for any size data. */
static uint32_t *push_window(int what)
{
	uint32_t *event = queue_event(WINDOW_EVENT);
	event[EVENT_SUBTYPE] = (uint32_t)what;
	return event;
}
/* the title bar's cross */
static void push_cross(void)
{
	push_window(WINDOW_CLOSE);
	queue_event(QUIT_EVENT);
}
static void push_focus(int gained)
{
	library.flags = gained ? library.flags | FLAG_FOCUS : library.flags & ~FLAG_FOCUS;
	push_window(gained ? FOCUS_GAINED : FOCUS_TAKEN_AWAY);
}
static void push_key(unsigned position, int down)
{
	queue_event(down ? KEY_DOWN : KEY_UP)[KEY_POSITION] = position;
}

/* Queue both halves of a key tap before the next read. */
static void tap(unsigned key)
{
	push_key(key, 1);
	push_key(key, 0);
}

static void push_button(int button, int down)
{
	queue_event(down ? BUTTON_DOWN : BUTTON_UP)[MOUSE_BUTTON] = (uint32_t)button;
}
static void push_wheel(int y)
{
	queue_event(MOUSE_WHEEL)[WHEEL_Y] = (uint32_t)y;
}

#define KEY_D 7
#define KEY_SPACE 44
#define KEY_F11 68

/* a small frame, so the hundreds of runs below take seconds */
#define WIDTH 64
#define HEIGHT 48
static unsigned char frame[WIDTH * HEIGHT * 4];

/* Advance the test clock by one sixtieth of a second and present a frame.
   Return 1 if the window reports success on its last attempt to show the frame and 0 otherwise. */
static int present(void)
{
	advance_test_clock(1.0 / 60);
	return port_window_present(frame, WIDTH, HEIGHT, WIDTH * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
}

/* ---- a part in its own process, its lines on the standard error kept ---- */

static int said_file = -1;

/* Count lines containing words in the first 65535 bytes of the captured
   standard error. Return 0 if the read fails. */
static int said(const char *words)
{
	static char text[65536];
	ssize_t length = pread(said_file, text, sizeof(text) - 1, 0);
	int count = 0;
	char *line, *rest = text;
	text[length > 0 ? length : 0] = 0;
	while ((line = strsep(&rest, "\n")) != NULL)
		count += *line && strstr(line, words) != NULL;
	return count;
}

static int no_promise_to_continue(void)
{
	return !said("the run goes on without one");
}

/* Capture the child's standard error for said() and ask it to open a window. */
static void prepare_child(void)
{
	char name[] = "/tmp/window-test-XXXXXX";
	said_file = mkstemp(name);
	unlink(name);
	dup2(said_file, STDERR_FILENO);
	setenv("HALO2_PORT_WINDOW", "1", 1);
}

static void run_part(void (*part)(void))
{
	int status = 0;
	pid_t child;
	fflush(stdout);
	child = fork();
	if (child == 0)
	{
		char text[4096];
		int saved_stderr = dup(STDERR_FILENO);
		ssize_t length;
		off_t at = 0;
		prepare_child();
		failures = 0;
		frame[0] = 1; /* a picture with something in it */
		part();
		fflush(stdout);
		while ((length = pread(said_file, text, sizeof(text), at)) > 0)
		{
			if (write(saved_stderr, text, (size_t)length) != length)
				break;
			at += length;
		}
		_exit(failures > 100 ? 100 : failures);
	}
	if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status))
		check("run", "a part's process ends by itself", 0);
	else
		failures += WEXITSTATUS(status);
}

/* ---- frames for a length of time, and a trip into full screen and back ---- */

static void frames(double seconds)
{
	long long until = clock_now + (long long)(seconds * 1e9);
	while (clock_now < until)
		present();
}

static void full_screen_and_back(void)
{
	int width, height;
	tap(KEY_F11);
	frames(1);
	tap(KEY_F11);
	frames(3);
	my_get_size(NULL, &width, &height); /* this call makes the simulated desktop restore the old size, if still due */
}

/* ---- the parts ---- */

#include "window_test_library_player.h"
#include "window_test_library_title.h"
#include "window_test_library_display.h"
#include "window_test_library_close.h"
#include "window_test_library_calls.h"

/* Releasing a key must cancel all its timers, including one moved into a vacated slot. */
static void part_held_keys(void)
{
	const char *name = file_of("0 press space 6r\n0 press q 3r\n0 press space 8r\n"
		"1r up space\n2r down space\n10r up space\n");
	setenv("HALO2_PORT_WINDOW_KEY_SCRIPT", name, 1);
	check("keys", "a new press survives both canceled releases and the other key expires once",
		play_on(1) == 9 && said("space up") == 2 && said("q up") == 1 && nothing_held());
	unlink(name);
}

/* Check the first size for different displays and the rounding of a scaled picture. */
static void part_scale_limits(void)
{
	unsigned width, height;
	struct port_window_picture fit;
	static unsigned char picture[640 * 480 * 4];
	setenv("HALO2_PORT_WINDOW_SCALE", "auto", 1);
	port_window_present(picture, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_first_size(16000, 16000, &width, &height);
	check("scale", "auto limits the window to 8192 pixels per axis even on a larger display",
		width == 12 * 640 && height == 12 * 480);
	port_window_first_size(1919, 16000, &width, &height);
	check("scale", "auto respects the smaller width available", width == 1280 && height == 960);
	port_window_first_size(16000, 0, &width, &height);
	check("scale", "auto uses scale one when the height is unknown", width == 640 && height == 480);
	port_window_fit(3, 2, 10, 3, &fit);
	check("scale", "a width of four and a half pixels rounds up to five", fit.width == 5 && fit.height == 3);
}

/* A failed read after a resize must discard the previous dimensions and allow the next read. */
static void part_read_back(void)
{
	unsigned width, height;
	library.fails = "SDL_RenderReadPixels";
	library.fails_after = 1;
	library.fails_for = 1;
	port_window_library_keep_drawn(1);
	check("picture", "the first frame can be read back", present() && port_window_library_drawn(&width, &height) &&
		width == WIDTH && height == HEIGHT);
	library.width *= 2;
	check("picture", "a failed read of a larger frame leaves no old picture",
		present() && !port_window_library_drawn(&width, &height) && !width && !height);
	check("picture", "the next read gives the larger frame", present() && port_window_library_drawn(&width, &height) &&
		width == WIDTH * 2 && height == HEIGHT);
}

int main(int argc, char **argv)
{
	static void (*const parts[])(void) = {part_focus, part_pads, part_pads_beside, part_pads_fourth, part_pads_fourth_away,
		part_pads_no_focus, part_script, part_held_keys, part_scale_limits, part_read_back,
		part_notes, part_hours, part_no_size, part_no_size_later, part_no_surface, part_sharp_texture, part_sharp_half,
		part_needs_another, part_wrong_kind, part_missing, part_missing_mac, part_needs_another_mac, part_system,
		part_tap, part_menus, part_actions, part_crouch, part_mouse_crouch, part_mouse_zoom,
		part_loads, part_disk, part_dark, part_loads_rate, part_loads_without,
		part_place, part_place_without, part_unplugged, part_unplugged_desktop, part_unplugged_without, part_desktop_switches,
		part_display_gone, part_display_gone_without,
		part_late_mouse, part_mouse_plugged_in, part_mouse_plugged_in_fails_once, part_placed_pointer, part_pointer_back,
		part_freed_pointer, part_freed_pointer_not, part_freed_pointer_without, part_capture_fails_once,
		part_minimized_rest, part_minimized_rest_wayland, part_minimized_rest_asked, part_size_while_minimized,
		part_scaled, part_scaled_card, part_scaled_processor, part_scaled_surface,
		part_software_only, part_software_only_asked, part_missed_size, part_renderer_long_reason,
		part_return_click,
		part_follow, part_close_level, part_close_twice, part_close_elsewhere, part_close_shared, part_close_loading,
		part_close_opening, part_sleep,
		part_unseen, part_unseen_asked, part_unseen_asked_here, part_unseen_not, part_unseen_none,
		part_refresh, part_refresh_highest, part_refresh_limit, part_refresh_unknown,
		part_refresh_unseen, part_refresh_opened_unseen, part_refresh_not_asked,
		part_wayland, part_wayland_not_there, part_wayland_no_opengl, part_wayland_no_opengl_no_x, part_wayland_no_opengl_asked,
		part_wayland_other, part_wayland_driver, part_no_wayland};
	unsigned i;
	if (argc > 1 && strcmp(argv[1], "threads") == 0)
		return threads();
	for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
		run_part(parts[i]);
	test_every_call();
	printf("done %d\n", failures);
	return failures != 0;
}
