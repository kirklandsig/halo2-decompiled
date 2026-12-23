/* port: the headset on a POSIX desktop whose sound server goes away and
   comes back (headset_server_test.py). Built twice: as a stand-in for the
   sound server's client library (-DSTAND_IN), whose streams fail one
   second after the first was opened, open again a second later and then
   go on; and as the program that runs the headset over it. */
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
static double begun;
int stand_in_blocks[2][2];           /* [play, record][before, after the server came back] */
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
	if (now() - begun > 1 && now() - begun < 2)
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
	if (now() - begun > 1 && s->opened - begun < 2)
		return -1;
	stand_in_blocks[s->record][now() - begun > 1]++;
	return 0;
}
int pa_simple_read(struct pa_simple *s, void *data, size_t size, int *e)
{
	size_t i;
	(void)e;
	for (i = 0; i < size; i++)
		((unsigned char *)data)[i] = 0;
	return block(s);
}
int pa_simple_write(struct pa_simple *s, const void *data, size_t size, int *e) { (void)data; (void)size; (void)e; return block(s); }
#else
#include <dlfcn.h>
int port_voice_sound_settings(void);
int main(void)
{
	void *library = dlopen(getenv("PORT_ONLINE_HEADSET_LIBRARY"), RTLD_NOW);
	int (*blocks)[2] = library ? dlsym(library, "stand_in_blocks") : NULL, *open = library ? dlsym(library, "stand_in_open") : NULL;
	int *asked = library ? dlsym(library, "stand_in_asked") : NULL, bad;
	double before;
	if (!blocks)
		return 2;
	setenv("PORT_ONLINE_HEADSET_MICROPHONE", "host", 1);
	setenv("PORT_ONLINE_HEADSET_EARPIECE", "host", 1);
	port_voice_sound_settings();
	sleep(6);
	unsetenv("PORT_ONLINE_HEADSET_MICROPHONE");
	unsetenv("PORT_ONLINE_HEADSET_EARPIECE");
	before = now();
	port_voice_sound_settings();
	printf("  20 ms blocks played %d, recorded %d before the sound server went; %d and %d after it came back; asked %d times; "
		"closed in %.0f ms with %d left open\n", blocks[0][0], blocks[1][0], blocks[0][1], blocks[1][1], *asked,
		(now() - before) * 1000, *open);
	bad = blocks[0][1] < 50 || blocks[1][1] < 50 || *open;
	printf("  %s: the headset plays and records again once the sound server is back\nheadset server test: %s\n", bad ? "FAIL" : "ok  ", bad ? "FAIL" : "pass");
	return bad;
}
#endif
