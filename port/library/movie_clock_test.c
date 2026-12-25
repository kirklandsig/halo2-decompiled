/* The clock of the film checks (movie_film_test.c). The film player and
   its fixture look at the clock, sleep, and start and join a thread by
   four calls of the host's; the linker puts the four below in their place
   (--wrap, test.py), so the player's object is the one the port links.

   Time here is a number. One thread of the two runs at a time. When it
   sleeps, joins another or ends, the thread that wakes first runs next,
   and only then does the clock move on, to the moment that thread asked
   for. A look at the clock takes LOOK_NS of it, so a caller that asks again
   and again without a sleep gets on too. How long the host takes for all
   this, and which thread it would have run first, is nowhere in it: the same
   film gives the same times and counts on an idle machine and on a busy one.

   film_clock_host() leaves the host's own clock and threads in place. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "movie_clock_test.h"

int __real_clock_gettime(clockid_t which, struct timespec *now);
int __real_nanosleep(const struct timespec *time, struct timespec *left);
int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*start)(void *), void *given);
int __real_pthread_join(pthread_t thread, void **result);
int __wrap_clock_gettime(clockid_t which, struct timespec *now);
int __wrap_nanosleep(const struct timespec *time, struct timespec *left);
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*start)(void *), void *given);
int __wrap_pthread_join(pthread_t thread, void **result);

enum { most_threads = 8, look_ns = 10000 };
enum place { unused, running, asleep, joining, ended };
static struct {
    enum place place;
    uint64_t wakes, turn; /* asleep: until when; of two for the same moment the first asleep goes first */
    int joined;           /* joining: the thread it waits for */
    pthread_t thread;
    void *(*start)(void *);
    void *given;
} threads[most_threads] = {{.place = running}}; /* the first is the program's own */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t handed = PTHREAD_COND_INITIALIZER;
static uint64_t now_ns = 1000000000000ull, turns;
static int host_clock;
static __thread int me;

void film_clock_host(void)
{
    host_clock = 1;
}

void film_clock_ahead(unsigned ms)
{
    pthread_mutex_lock(&lock);
    now_ns += ms * 1000000ull;
    pthread_mutex_unlock(&lock);
}

void film_host_sleep(unsigned ms)
{
    struct timespec time = {ms / 1000, (long)(ms % 1000) * 1000000};
    __real_nanosleep(&time, NULL);
}

/* Under the lock, by a thread that has just left RUNNING: the next one's turn. */
static void hand_on(void)
{
    int i, next = -1;
    for (i = 0; i < most_threads; ++i)
        if (threads[i].place == asleep &&
            (next < 0 || threads[i].wakes < threads[next].wakes ||
             (threads[i].wakes == threads[next].wakes && threads[i].turn < threads[next].turn)))
            next = i;
    if (next < 0) {
        fputs("film clock: every thread waits for another\n", stderr);
        abort();
    }
    if (threads[next].wakes > now_ns)
        now_ns = threads[next].wakes;
    threads[next].place = running;
    pthread_cond_broadcast(&handed);
}

static void sleeps(int i, uint64_t until)
{
    threads[i].place = asleep;
    threads[i].wakes = until;
    threads[i].turn = ++turns;
}

static void wait_for_turn(void)
{
    while (threads[me].place != running)
        pthread_cond_wait(&handed, &lock);
}

int __wrap_clock_gettime(clockid_t which, struct timespec *now)
{
    if (host_clock || which != CLOCK_MONOTONIC)
        return __real_clock_gettime(which, now);
    /* No turn is given away here: the caller may hold a lock of its own. */
    pthread_mutex_lock(&lock);
    now_ns += look_ns;
    now->tv_sec = (time_t)(now_ns / 1000000000);
    now->tv_nsec = (long)(now_ns % 1000000000);
    pthread_mutex_unlock(&lock);
    return 0;
}

int __wrap_nanosleep(const struct timespec *time, struct timespec *left)
{
    if (host_clock)
        return __real_nanosleep(time, left);
    pthread_mutex_lock(&lock);
    sleeps(me, now_ns + (uint64_t)time->tv_sec * 1000000000 + (uint64_t)time->tv_nsec);
    hand_on();
    wait_for_turn();
    pthread_mutex_unlock(&lock);
    return 0;
}

static void *started(void *given)
{
    void *result;
    int i;
    me = (int)(intptr_t)given;
    pthread_mutex_lock(&lock);
    wait_for_turn();
    pthread_mutex_unlock(&lock);
    result = threads[me].start(threads[me].given);
    pthread_mutex_lock(&lock);
    threads[me].place = ended;
    for (i = 0; i < most_threads; ++i)
        if (threads[i].place == joining && threads[i].joined == me)
            sleeps(i, now_ns);
    hand_on();
    pthread_mutex_unlock(&lock);
    return result;
}

/* The new thread's turn comes when its maker first sleeps. */
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*start)(void *), void *given)
{
    int i, failed;
    if (host_clock)
        return __real_pthread_create(thread, attributes, start, given);
    pthread_mutex_lock(&lock);
    for (i = 0; i < most_threads && threads[i].place != unused; ++i)
        ;
    if (i == most_threads) {
        fputs("film clock: more threads than it has room for\n", stderr);
        abort();
    }
    threads[i].start = start;
    threads[i].given = given;
    failed = __real_pthread_create(thread, attributes, started, (void *)(intptr_t)i);
    if (!failed) {
        threads[i].thread = *thread;
        sleeps(i, now_ns);
    }
    pthread_mutex_unlock(&lock);
    return failed;
}

int __wrap_pthread_join(pthread_t thread, void **result)
{
    int i, failed;
    if (host_clock)
        return __real_pthread_join(thread, result);
    pthread_mutex_lock(&lock);
    for (i = 0; i < most_threads; ++i)
        if (threads[i].place != unused && i != 0 && pthread_equal(threads[i].thread, thread))
            break;
    if (i < most_threads && threads[i].place != ended) {
        threads[me].place = joining;
        threads[me].joined = i;
        hand_on();
        wait_for_turn();
    }
    pthread_mutex_unlock(&lock);
    failed = __real_pthread_join(thread, result);
    pthread_mutex_lock(&lock);
    if (i < most_threads)
        threads[i].place = unused;
    pthread_mutex_unlock(&lock);
    return failed;
}
