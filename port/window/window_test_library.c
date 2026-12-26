/* port/window/window_test_library.c: checks of the window's common part
   (window.c and the files of window_parts.h) and of its library backend (window_library.c) on Linux with
   the window library, SDL 2, made up here: this program is linked with the port's
   own objects of the two, and the linker hands it their calls of the
   loader and of the clock (test.py). So any call of the library can be
   missing or fail at the moment a check needs, the window can be without
   the focus, hours pass at once, and every run is the same, on a host with
   no window library too. The runtime's calls the window makes are answered
   here as well: the gamepad's state is only kept. Each part runs in a
   process of its own, as the window opens once in a program.

   With no argument every check except threads is made, as "PASS <part> <what>" or "FAIL
   <part> <what>". With the argument threads (test.py builds the program a
   second time for that, with the compiler's race detector and the calls
   renamed by the compiler, as the linker would hand over the detector's
   own too) the window is opened, drawn, read and answered from three
   threads, and the detector says what it finds. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "window.h"
#include "window_backend.h"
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

/* ---- the clock: a microsecond passes at each reading, and what a check
   says at once ---- */

static long long clock_now = 1000000000000ll;

static void pass(double seconds)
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

/* the ports whose gamepad the window says the player is away from */
static unsigned pads_away;
static int pads_told;
void PORT_HOST_CALL port_gamepad_away(unsigned ports);
void PORT_HOST_CALL port_gamepad_away(unsigned ports)
{
	pads_away = ports;
	pads_told++;
}

/* the game's read of the window's port */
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

static uint32_t *event_of(uint32_t kind)
{
	uint32_t *event = library.events[library.next_event++ % 64];
	memset(event, 0, 56);
	event[0] = kind;
	return event;
}
static void push_window(int what)
{
	event_of(0x200)[3] = (uint32_t)what;
}
/* the title bar's cross */
static void push_cross(void)
{
	push_window(14);
	event_of(0x100);
}
static void push_focus(int gained)
{
	library.flags = gained ? library.flags | FLAG_FOCUS : library.flags & ~FLAG_FOCUS;
	push_window(gained ? 12 : 13);
}
static void push_key(unsigned position, int down)
{
	event_of(down ? 0x300 : 0x301)[4] = position;
}
static void push_button(int button, int down)
{
	event_of(down ? 0x401 : 0x402)[4] = (uint32_t)button;
}
static void push_motion(int x, int y)
{
	uint32_t *event = event_of(0x400);
	event[7] = (uint32_t)x;
	event[8] = (uint32_t)y;
}
static void push_wheel(int y)
{
	event_of(0x403)[5] = (uint32_t)y;
}

#define KEY_A 4
#define KEY_D 7
#define KEY_SPACE 44

/* a small frame, so the hundreds of runs below take seconds */
#define WIDTH 64
#define HEIGHT 48
static unsigned char frame[WIDTH * HEIGHT * 4];

/* a frame, a sixtieth of a second after the last */
static int present(void)
{
	pass(1.0 / 60);
	return port_window_present(frame, WIDTH, HEIGHT, WIDTH * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

/* ---- a part in its own process, its lines on the standard error kept ---- */

static int said_file = -1;

/* how many of the lines said so far have these words in them */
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

static void run_part(void (*part)(void))
{
	int status = 0;
	pid_t child;
	fflush(stdout);
	child = fork();
	if (child == 0)
	{
		char name[] = "/tmp/window-test-XXXXXX", text[4096];
		int own = dup(2);
		ssize_t length;
		off_t at = 0;
		said_file = mkstemp(name);
		unlink(name);
		dup2(said_file, 2);
		failures = 0;
		setenv("HALO2_PORT_WINDOW", "1", 1);
		frame[0] = 1; /* a picture with something in it */
		part();
		fflush(stdout);
		while ((length = pread(said_file, text, sizeof(text), at)) > 0)
		{
			if (write(own, text, (size_t)length) != length)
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

/* ---- a player's first hour ---- */

static void frames(double seconds)
{
	long long until = clock_now + (long long)(seconds * 1e9);
	while (clock_now < until)
		present();
}

#define KEY_F11 68
static void full_screen_and_back(void)
{
	int width, height;
	push_key(KEY_F11, 1);
	push_key(KEY_F11, 0);
	frames(1);
	push_key(KEY_F11, 1);
	push_key(KEY_F11, 0);
	frames(3);
	my_get_size(NULL, &width, &height); /* the desktop's change made by now, looked at or not */
}

/* ---- the parts ---- */

#include "window_test_library_player.h"
#include "window_test_library_title.h"
#include "window_test_library_display.h"
#include "window_test_library_close.h"
#include "window_test_library_calls.h"

int main(int argc, char **argv)
{
	static void (*const parts[])(void) = {part_focus, part_pads, part_pads_beside, part_pads_fourth,
		part_pads_no_focus, part_script,
		part_notes, part_hours, part_no_size, part_no_size_later, part_no_surface, part_sharp_half, part_needs_another,
		part_wrong_kind, part_missing, part_system,
		part_tap, part_loads, part_dark, part_loads_rate, part_loads_without,
		part_place, part_place_without, part_unplugged, part_unplugged_without,
		part_display_gone, part_display_gone_without,
		part_late_mouse, part_placed_pointer, part_pointer_back, part_capture_fails_once,
		part_minimised_rest, part_minimised_rest_wayland, part_minimised_rest_asked, part_size_while_minimised,
		part_scaled, part_scaled_card, part_scaled_processor, part_scaled_surface,
		part_return_click,
		part_follow, part_close_level, part_close_twice, part_close_elsewhere, part_close_shared, part_close_loading,
		part_close_opening, part_sleep,
		part_unseen, part_unseen_asked, part_unseen_asked_here, part_unseen_not, part_unseen_none,
		part_refresh, part_refresh_unknown,
		part_wayland, part_wayland_not_there, part_wayland_other, part_wayland_driver, part_no_wayland};
	unsigned i;
	if (argc > 1 && strcmp(argv[1], "threads") == 0)
		return threads();
	for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
		run_part(parts[i]);
	every();
	printf("done %d\n", failures);
	return failures != 0;
}
