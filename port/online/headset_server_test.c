/* port: the headset on a POSIX desktop whose sound server is not there at
   first, comes, goes away and comes back (headset_server_test.py). Built
   twice: as a stand-in for the sound server's client library (-DSTAND_IN),
   and as the program that runs the headset over it. The microphone hears a
   room that hums and nobody who speaks, so nothing is ever to be sent. */
#define _GNU_SOURCE
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
#ifdef STAND_IN
/* the server's times, from the first time it was asked for, in seconds */
static const double comes = 1, goes = 4, comes_back = 5;
static double begun;
int stand_in_blocks[2][2];           /* [play, record][before it went, after it came back] */
int stand_in_open, stand_in_asked;
struct pa_simple { int record; double opened; };
struct pa_simple *pa_simple_new(const char *a, const char *b, int direction, const char *c, const char *d, const void *e,
	const void *f, const void *g, int *h)
{
	struct pa_simple *s;
	(void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h;
	__sync_fetch_and_add(&stand_in_asked, 1);
	if (!begun)
		begun = now();
	if (now() - begun < comes || (now() - begun > goes && now() - begun < comes_back))
		return NULL;
	s = malloc(sizeof(*s));
	s->record = direction == 2;
	s->opened = now();
	__sync_fetch_and_add(&stand_in_open, 1);
	return s;
}
void pa_simple_free(struct pa_simple *s) { __sync_fetch_and_sub(&stand_in_open, 1); free(s); }
static int block(struct pa_simple *s)
{
	usleep(20000);
	if (now() - begun > goes && s->opened - begun < comes_back)
		return -1;
	stand_in_blocks[s->record][now() - begun > goes]++;
	return 0;
}
int pa_simple_read(struct pa_simple *s, void *data, size_t size, int *e)
{
	short *samples = data;
	size_t i;
	(void)e;
	for (i = 0; i < size / sizeof(*samples); i++)
		samples[i] = i & 1 ? 75 : -75;         /* 38 decibels */
	return block(s);
}
int pa_simple_write(struct pa_simple *s, const void *data, size_t size, int *e) { (void)data; (void)size; (void)e; return block(s); }
#else
#include <dlfcn.h>
#include "online_host.h"
#include "voice_sound.h"
int main(void)
{
	void *library = dlopen(getenv("PORT_ONLINE_HEADSET_LIBRARY"), RTLD_NOW);
	int (*blocks)[2] = library ? dlsym(library, "stand_in_blocks") : NULL, *open = library ? dlsym(library, "stand_in_open") : NULL;
	int *asked = library ? dlsym(library, "stand_in_asked") : NULL, bad, sent = 0, i;
	unsigned char frame[PORT_VOICE_HEADSET_SIZE];
	double before;
	if (!blocks)
		return 2;
	setenv("PORT_ONLINE_HEADSET_MICROPHONE", "host", 1);
	setenv("PORT_ONLINE_HEADSET_EARPIECE", "host", 1);
	port_voice_sound_settings();
	for (i = 0; i < 800; i++)
	{
		usleep(10000);
		sent += port_voice_sound_capture(1, NULL, frame);
	}
	unsetenv("PORT_ONLINE_HEADSET_MICROPHONE");
	unsetenv("PORT_ONLINE_HEADSET_EARPIECE");
	before = now();
	port_voice_sound_settings();
	printf("  20 ms blocks played %d, recorded %d before the sound server went; %d and %d after it came back; asked %d times; "
		"closed in %.0f ms with %d left open\n", blocks[0][0], blocks[1][0], blocks[0][1], blocks[1][1], *asked,
		(now() - before) * 1000, *open);
	bad = blocks[0][0] < 50 || blocks[1][0] < 50;
	printf("  %s: the headset plays and records once the sound server is there\n", bad ? "FAIL" : "ok  ");
	i = blocks[0][1] < 50 || blocks[1][1] < 50 || *open;
	printf("  %s: and again once it is back\n", i ? "FAIL" : "ok  ");
	bad = bad || i;
	printf("  %s: a room in which nobody speaks is not sent (%d frames)\n", sent ? "FAIL" : "ok  ", sent);
	bad = bad || sent;
	return bad;
}
#endif
