/* For the test of stand_in_clock.c: waits a tenth of a second in each of the
   ways the port has, and says how far the steady clock went meanwhile. It does
   so twice; between the two it says "go", reads a line, during which the test
   moves the clock, and says how many seconds went by. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <time.h>

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

static void sleeps(long nanoseconds)
{
	const struct timespec t = {0, nanoseconds};
	nanosleep(&t, NULL);
}

/* a time on the steady clock, less than a second from now */
static struct timespec after(long nanoseconds)
{
	struct timespec until;
	clock_gettime(CLOCK_MONOTONIC, &until);
	until.tv_nsec += nanoseconds;
	if (until.tv_nsec >= 1000000000)
	{
		until.tv_sec++;
		until.tv_nsec -= 1000000000;
	}
	return until;
}

/* a condition nobody signals, waited for until a time on the steady clock */
static void waits(pthread_cond_t *condition, pthread_mutex_t *mutex, long nanoseconds)
{
	const struct timespec until = after(nanoseconds);
	pthread_mutex_lock(mutex);
	while (pthread_cond_timedwait(condition, mutex, &until) == 0)
		;
	pthread_mutex_unlock(mutex);
}

/* a lock that is held already, asked for until a time on the steady clock */
static void waits_for_a_lock(pthread_mutex_t *held, long nanoseconds)
{
	const struct timespec until = after(nanoseconds);
	pthread_mutex_clocklock(held, CLOCK_MONOTONIC, &until);
}

int main(void)
{
	pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_t held = PTHREAD_MUTEX_INITIALIZER;
	pthread_cond_t condition;
	pthread_condattr_t steady;
	double from;
	char line[8];
	int turn;
	pthread_mutex_lock(&held);
	pthread_condattr_init(&steady);
	pthread_condattr_setclock(&steady, CLOCK_MONOTONIC);
	pthread_cond_init(&condition, &steady);
	setvbuf(stdout, NULL, _IONBF, 0);
	for (turn = 0; turn < 2; turn++)
	{
		from = now();
		sleeps(100000000);
		printf("%.3f ", now() - from);
		from = now();
		waits(&condition, &mutex, 100000000);
		printf("%.3f ", now() - from);
		from = now();
		waits_for_a_lock(&held, 100000000);
		printf("%.3f ", now() - from);
		if (turn == 0)
		{
			from = now();
			printf("go\n");
			if (!fgets(line, sizeof(line), stdin))
				return 1;
			sleeps(200000000);
			printf("%.0f ", now() - from);
		}
	}
	return 0;
}
