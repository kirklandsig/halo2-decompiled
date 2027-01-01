/* Tests when the clock thread updates sound during short and long waits
   for the graphics driver (waits.c), for test_threads.py.
   A stand-in replaces the game's routine. The test supplies the clock ticks
   so the simulated waits do not depend on machine load. The last thread
   check uses a real sleep to let the game return during an update.
   Prints CHECK lines, then DONE. */
#define _GNU_SOURCE
#include "waits.h"
#include "../runtime/monotonic.h"
#include <pthread.h>
#include <stdio.h>
#include <time.h>

enum { patience_ms = 10000 }; /* how long the test waits for a routine that is not called */

/* CALLS counts the calls of the routine. INSIDE is set while it is at work. TOGETHER is set if it was ever
   at work while the game played. PLAYING is 0 while the game waits for the driver. */
static int calls, inside, together, playing = 1;
/* SLOW asks the routine to sleep for 60 ms. CAME_BACK is set after sound_game_back returns.
   WORK_CALL_INSIDE makes the routine call sound_waits_here as the work call would. */
static int slow, came_back, work_call_inside;

void sound_game_update_waiting(void)
{
    __atomic_store_n(&inside, 1, __ATOMIC_SEQ_CST);
    ++calls;
    if (work_call_inside)
        sound_waits_here(); /* the game's routine makes the work call as well */
    if (slow) {
        enum { slow_update_ms = 60, nanoseconds_per_ms = 1000000 };
        const struct timespec moment = {0, slow_update_ms * nanoseconds_per_ms};
        nanosleep(&moment, NULL);
        together |= __atomic_load_n(&came_back, __ATOMIC_SEQ_CST);
    }
    together |= __atomic_load_n(&playing, __ATOMIC_SEQ_CST);
    __atomic_store_n(&inside, 0, __ATOMIC_SEQ_CST);
}

static void check(const char *name, int good)
{
    printf("CHECK %s %s (%d calls)\n", good ? "ok" : "FAIL", name, calls);
}

/* COUNT ticks of 10 ms. Gives how often the routine was called in them. */
static int ticks(int count)
{
    int before = calls;
    while (count--)
        sound_waits_tick(10);
    return calls - before;
}

static void wait_for_driver(void)
{
    __atomic_store_n(&playing, 0, __ATOMIC_SEQ_CST);
    sound_game_waits();
}

/* Ends the simulated driver wait and marks the game as playing again. */
static void back(void)
{
    sound_game_back();
    __atomic_store_n(&playing, 1, __ATOMIC_SEQ_CST);
}

#ifdef __linux__
/* Change waits after the clock has counted 60 ms, just before it claims the wait.
   Both parts of this test run on the game's thread so the order is exact. */
static int change_wait;
int __real_pthread_mutex_lock(pthread_mutex_t *lock);
int __wrap_pthread_mutex_lock(pthread_mutex_t *lock)
{
    if (change_wait) {
        change_wait = 0;
        back();
        wait_for_driver();
    }
    return __real_pthread_mutex_lock(lock);
}
#endif

/* Advance the clock from its own thread. */
static void *advance_clock(void *tick_count)
{
    ticks(*(const int *)tick_count);
    return NULL;
}

/* Leave a nested wait open on a thread whose waits the clock must ignore. */
static void *wait_off_game_thread(void *unused)
{
    (void)unused;
    sound_game_waits();
    sound_game_waits();
    sound_game_back();
    return NULL;
}

int main(void)
{
    pthread_t thread;
    wait_for_driver();
    check("nothing before the first work call", ticks(20) == 0);
    back();
    sound_waits_here();
    check("a game that plays is left alone", ticks(20) == 0);
    int short_ones = 0;
    for (int i = 0; i < 100; ++i) {
        wait_for_driver();
        short_ones += ticks(1);
        back();
        wait_for_driver();
        back();
    }
    check("many short waits are no long one", !short_ones);
    ticks(1);
    wait_for_driver();
    /* The first tick only notices the wait. The next six count its 60 ms, so the seventh calls the routine. */
    int early = ticks(6), then = ticks(1), after = ticks(10);
    back();
    check("a long one is kept company from its 60th millisecond on", !early && then == 1 && after == 10);
    check("and no more once the game is back", ticks(20) == 0);
#ifdef __linux__
    wait_for_driver();
    ticks(6);
    change_wait = 1;
    early = ticks(6); /* The change itself, then 50 ms in the new wait. */
    then = ticks(1);
    check("a wait that starts during the tick gets its own 60 ms", !change_wait && !early && then == 1);
    back();
#endif
    wait_for_driver();
    sound_game_waits();
    ticks(10);
    sound_game_back();
    int still = ticks(1);
    back();
    check("pairs in one another count as one", still == 1 && ticks(20) == 0);
    if (pthread_create(&thread, NULL, wait_off_game_thread, NULL) || pthread_join(thread, NULL))
        return 1;
    check("a wait of another thread's is none of the game's", ticks(20) == 0);
    int ten = 10, one = 1;
    wait_for_driver();
    work_call_inside = 1;
    int before = calls;
    if (pthread_create(&thread, NULL, advance_clock, &ten) || pthread_join(thread, NULL))
        return 1;
    int updated = calls > before;
    work_call_inside = 0;
    back();
    int alone = ticks(20);
    wait_for_driver();
    int again = ticks(10);
    back();
    check("the routine's own work call, on the clock's thread, does not make that the game's",
          updated && !alone && again > 0);
    /* The game tries to come back while the routine is at work. */
    wait_for_driver();
    ticks(10);
    slow = 1;
    if (pthread_create(&thread, NULL, advance_clock, &one))
        return 1;
    int64_t late = port_monotonic_ms() + patience_ms;
    int began;
    while (!(began = __atomic_load_n(&inside, __ATOMIC_SEQ_CST)) && port_monotonic_ms() < late)
        ;
    sound_game_back();
    __atomic_store_n(&came_back, 1, __ATOMIC_SEQ_CST);
    int waited = !__atomic_load_n(&inside, __ATOMIC_SEQ_CST);
    __atomic_store_n(&playing, 1, __ATOMIC_SEQ_CST);
    if (pthread_join(thread, NULL))
        return 1;
    check("the game's thread waits for the routine's end, the two never run together", began && waited && !together);
    check("each call is counted", sound_waits_kept() == (unsigned long)calls);
    printf("DONE\n");
    return 0;
}
