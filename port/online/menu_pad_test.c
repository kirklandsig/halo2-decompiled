/* A host test of menu_pad.c. The input calls below take the place of
   the runtime, so no game or input devices are needed. */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int polls, offset_ok, sleep_refused, sleep_attempts;
static int free_port;                 /* what a claim gives: -1, none is free */

static char crlf_lines[] = "pad 1 plug\r\npad 1 plug\r\n";

/* Opens the same two commands on every poll. Binary mode gives the
   original CRLF bytes. Text mode gives one newline byte per line,
   as on Windows. When the file reopens, the seek offset must count
   the bytes of the original file. */
static FILE *script(const char *path, const char *mode)
{
	static char text[] = "pad 1 plug\npad 1 plug\n";
	(void)path;
	polls++;
	return strchr(mode, 'b') ? fmemopen(crlf_lines, sizeof(crlf_lines) - 1, "r") :
		fmemopen(text, sizeof(text) - 1, "r");
}

static int seek_line(FILE *file, long offset, int origin)
{
	if (polls == 2)
		offset_ok = offset == (long)sizeof(crlf_lines) - 1;
	return fseek(file, offset, origin);
}

/* Takes the place of nanosleep. On the second poll of the file it ends the
   calling thread, since menu_pad_thread polls forever. While "sleep_refused" is
   set it counts the calls in sleep_attempts, and the first one fails with
   EINVAL. */
static int pause_for(const struct timespec *duration, struct timespec *left)
{
	if (polls == 2)
		pthread_exit(NULL);
	if (sleep_refused && !sleep_attempts++)
	{
		errno = EINVAL;
		return -1;
	}
	return nanosleep(duration, left);
}

/* menu_pad.c is compiled into this file with its file and sleep calls
   replaced. "constructor" becomes "unused", so menu_pad_begin does not run
   before main, and main starts the thread itself. */
#define constructor unused
#define fopen script
#define fseek seek_line
#define nanosleep pause_for
#include "menu_pad.c"
#undef nanosleep
#undef fseek
#undef fopen
#undef constructor

static int calls, done, read_registrations;
enum button_state { RELEASED, A_PRESSED, DIGITAL_PRESSED };
static enum button_state sequence[3];
int PORT_HOST_CALL port_host_fault_stack(void) { return 0; }
void PORT_HOST_CALL port_host_interrupt(void) { abort(); }
int PORT_HOST_CALL port_gamepad_claim(void) { return free_port; }
void PORT_HOST_CALL port_gamepad_backend_calls(void (PORT_HOST_CALL *read)(int), void (PORT_HOST_CALL *send)(void))
{
	if (read == menu_pad_before_read && !send)
		read_registrations++;
}
void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short bits, const unsigned char analog[8],
	short lx, short ly, short rx, short ry)
{
	(void)port; (void)lx; (void)ly; (void)rx; (void)ry;
	if (calls < 3)
		sequence[calls] = analog[0] ? A_PRESSED : bits ? DIGITAL_PRESSED : RELEASED;
	calls++;
}

static void *read_pad(void *unused)
{
	const struct timespec step = {0, 1000000};
	(void)unused;
	while (!__atomic_load_n(&done, __ATOMIC_ACQUIRE))
	{
		menu_pad_before_read(0);
		nanosleep(&step, NULL);
	}
	return NULL;
}

/* a gamepad that finds every port taken is not in, and the line says so */
static int no_port_is_told(void)
{
	FILE *errors = stderr;
	char *told = NULL;
	size_t length;
	int plugged, good;
	free_port = -1;
	stderr = open_memstream(&told, &length);
	plugged = menu_pad_plug(1);
	fclose(stderr);
	stderr = errors;
	free_port = 0;
	good = !plugged && menu_pads[1].port < 0 && strstr(told, "pad 2: no port is free") && !strstr(told, "plugged into");
	free(told);
	return good;
}

/* Check that the first read presses the directional pad, the next two
   see A down and the pad is idle by the fifth read. Check that steering
   ends both when its reads run out and when the script stops it. */
static int reads_and_releases(void)
{
	struct menu_pad *pad = menu_pads;
	pad->tap_buttons[0] = menu_pad_button_named("dpad-up");
	pad->tap_buttons[1] = menu_pad_button_named("a-button");
	pad->tap_next = 0;
	pad->tap_count = 2;
	pad->state = MENU_PAD_PENDING;
	calls = 0;
	menu_pad_before_read(0);
	if (calls != 1 || sequence[0] != DIGITAL_PRESSED)
		return 0;
	menu_pad_before_read(0);
	if (calls != 2 || sequence[1] != A_PRESSED)
		return 0;
	menu_pad_before_read(0);
	if (calls != 2)  /* The third read sees A down for the second time. */
		return 0;
	menu_pad_before_read(0);
	menu_pad_before_read(0);
	if (calls != 3 || sequence[2] != RELEASED || pad->state != MENU_PAD_IDLE)
		return 0;
	calls = 0;
	pad->steer.bits = 1;
	pad->steer_new = pad->steer_left = 1;
	menu_pad_before_read(0);
	menu_pad_before_read(0);
	pad->steer_left = 2;
	menu_pad_steer_end(pad);
	menu_pad_before_read(0);
	return calls == 3 && sequence[0] == DIGITAL_PRESSED && sequence[1] == RELEASED && sequence[2] == RELEASED;
}

/* The first plug, both file polls and the tap each install the read callback.
   A valid steer line installs it again, while an invalid line leaves it alone. */
static int registers_for_reads(void)
{
	char steer[] = "steer 1000 left -1 1", too_few[] = "steer 0", too_many[] = "steer 1001";
	const int before_steer = 1 + 2 + 1; /* plug, polls, tap */
	if (read_registrations != before_steer || menu_pad_whole_line(too_few) || menu_pad_whole_line(too_many))
		return 0;
	/* Continue a run of steer lines so this one adds no start message. */
	menu_pads[0].steers = 1;
	menu_pads[0].steer_last = menu_pad_now();
	if (read_registrations != before_steer || !menu_pad_whole_line(steer))
		return 0;
	return read_registrations == before_steer + 1 && menu_pads[0].steer_left == 1000 &&
		menu_pads[0].steer.sticks[0] == -32767 && menu_pads[0].steer.sticks[1] == 32767;
}

int main(void)
{
	pthread_t thread;
	char line[] = "tap a-button dpad-down";
	clock_gettime(CLOCK_MONOTONIC, &menu_pad_start);
	menu_pad_taps = 1;
	if (pthread_create(&thread, NULL, menu_pad_thread, NULL) || pthread_join(thread, NULL))
		return 2;
	printf("%s resume after two CRLF lines\n", offset_ok ? "PASS" : "FAIL");
	polls = 0;
	sleep_refused = 1;
	menu_pad_sleep(0.001);
	sleep_refused = 0;
	printf("%s stop on a permanent sleep error\n", sleep_attempts == 1 ? "PASS" : "FAIL");
	if (pthread_create(&thread, NULL, read_pad, NULL))
		return 2;
	menu_pad_line(line);
	__atomic_store_n(&done, 1, __ATOMIC_RELEASE);
	pthread_join(thread, NULL);
	int tapped = calls == 3 && sequence[0] == A_PRESSED && sequence[1] == DIGITAL_PRESSED && sequence[2] == RELEASED;
	printf("%s first button, next button, release\n", tapped ? "PASS" : "FAIL");
	int released = reads_and_releases();
	if (!released)
		fprintf(stderr, "FAIL tap duration or steering release\n");
	int registered = registers_for_reads();
	if (!registered)
		fprintf(stderr, "FAIL gamepad read callback or steering limits\n");
	int told = no_port_is_told();
	printf("%s no port free for a second gamepad\n", told ? "PASS" : "FAIL");
	return !tapped || !offset_ok || sleep_attempts != 1 || !told || !released || !registered;
}
