/* port: a stand-in for the client library of a desktop's sound server, for
   headset_server_test.c: the server is not there at first, comes, goes away
   and comes back. The microphone hears a room that hums and nobody who
   speaks, so nothing is ever to be sent. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stddef.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* the server's times in seconds, from the first time it was asked for; and
   how long it takes over an answer until it has come. The microphone's and the
   earpiece's threads ask at the same moment */
static const double comes = 1, goes = 4, comes_back = 5;
enum { first_answer_us = 600000 };
static double begun;
static pthread_once_t asked_first = PTHREAD_ONCE_INIT;
int stand_in_blocks[2][2];           /* [play, record][before it went, after it came back] */
int stand_in_open, stand_in_asked;

static void begin(void)
{
	begun = now();
}

struct pa_simple
{
	int record;
	double opened;
};

struct pa_simple *pa_simple_new(const char *a, const char *b, int direction, const char *c, const char *d, const void *e,
	const void *f, const void *g, int *h)
{
	struct pa_simple *s;
	(void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h;
	__sync_fetch_and_add(&stand_in_asked, 1);
	pthread_once(&asked_first, begin);
	if (now() - begun < comes)
	{
		usleep(first_answer_us);
		return NULL;
	}
	if (now() - begun > goes && now() - begun < comes_back)
		return NULL;
	s = malloc(sizeof(*s));
	s->record = direction == 2;
	s->opened = now();
	__sync_fetch_and_add(&stand_in_open, 1);
	return s;
}

void pa_simple_free(struct pa_simple *s)
{
	__sync_fetch_and_sub(&stand_in_open, 1);
	free(s);
}

/* 20 ms of sound played or recorded; -1 for a stream of the server that went */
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
		samples[i] = i & 1 ? 75 : -75;         /* the hum: 38 decibels */
	return block(s);
}

int pa_simple_write(struct pa_simple *s, const void *data, size_t size, int *e)
{
	(void)data; (void)size; (void)e;
	return block(s);
}
