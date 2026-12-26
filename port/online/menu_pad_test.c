/* A host test of menu_pad.c. The input calls below take the place of
   the runtime, so no game or input devices are needed. */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int polls, offset_ok, refused, retry;
static int free_port;                 /* what a claim gives: -1, none is free */

/* On Windows a text stream turns each CRLF into a single byte.
   Reopening it seeks by bytes of the original file. */
static FILE *script(const char *path, const char *mode)
{
	static char lines[] = "pad 1 plug\r\npad 1 plug\r\n";
	static char text[] = "pad 1 plug\npad 1 plug\n";
	(void)path;
	polls++;
	return strchr(mode, 'b') ? fmemopen(lines, sizeof(lines) - 1, "r") :
		fmemopen(text, sizeof(text) - 1, "r");
}

static int seek_line(FILE *file, long offset, int origin)
{
	if (polls == 2)
		offset_ok = offset == 24;
	return fseek(file, offset, origin);
}

static int pause_for(const struct timespec *duration, struct timespec *left)
{
	if (polls == 2)
		pthread_exit(NULL);
	if (refused && !retry++)
	{
		errno = EINVAL;
		return -1;
	}
	return nanosleep(duration, left);
}

#define constructor unused
#define fopen script
#define fseek seek_line
#define nanosleep pause_for
#include "menu_pad.c"
#undef nanosleep
#undef fseek
#undef fopen
#undef constructor

static int calls, done;
static unsigned char sequence[3];
int PORT_HOST_CALL port_host_fault_stack(void) { return 0; }
void PORT_HOST_CALL port_host_interrupt(void) { abort(); }
int PORT_HOST_CALL port_gamepad_claim(void) { return free_port; }
void PORT_HOST_CALL port_gamepad_backend_calls(void (PORT_HOST_CALL *read)(int), void (PORT_HOST_CALL *send)(void))
{
	(void)read;
	(void)send;
}
void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short bits, const unsigned char analog[8],
	short lx, short ly, short rx, short ry)
{
	(void)port; (void)lx; (void)ly; (void)rx; (void)ry;
	if (calls < 3)
		sequence[calls] = analog[0] ? 1 : bits ? 2 : 0;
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
	refused = 1;
	menu_pad_sleep(0.001);
	refused = 0;
	printf("%s stop on a permanent sleep error\n", retry == 1 ? "PASS" : "FAIL");
	if (pthread_create(&thread, NULL, read_pad, NULL))
		return 2;
	menu_pad_line(line);
	__atomic_store_n(&done, 1, __ATOMIC_RELEASE);
	pthread_join(thread, NULL);
	int tapped = calls == 3 && sequence[0] == 1 && sequence[1] == 2 && sequence[2] == 0;
	printf("%s first button, next button, release\n", tapped ? "PASS" : "FAIL");
	int told = no_port_is_told();
	printf("%s no port free for a second gamepad\n", told ? "PASS" : "FAIL");
	return !tapped || !offset_ok || retry != 1 || !told;
}
