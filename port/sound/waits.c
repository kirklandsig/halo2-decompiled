/* What waits.h describes: whether the game's thread is in a long call of
   the graphics driver, and the game's own routine for its waits called
   meanwhile.

   The clock's thread, which mixes, can make that call: the routine asks
   for the next piece of a sound and never waits until it is read. 1,000
   calls in a row, a map being loaded among them, took 5 ms at most. */
#define _GNU_SOURCE
#include "waits.h"
#include <pthread.h>

/* waits_game.cpp, in a program that holds the game */
extern void sound_game_update_waiting(void) __attribute__((weak));

/* The game's thread plays, or it waits, or it waits and the clock thread is
   in the game's routine. Only the game's thread leaves and enters the first,
   only the clock thread the last. */
enum { game_plays, game_waits, game_kept };
static int state;
static unsigned entered;  /* how often it went into a wait: tells one long wait from many short ones */
static unsigned depth;    /* the pairs it is in (its own) */
static unsigned long game; /* the thread of the last work call */
static int game_known;
static unsigned long kept;
static pthread_mutex_t keeping = PTHREAD_MUTEX_INITIALIZER; /* held while the routine runs */

/* A wait this long is no picture's usual one. The game has at least the
   piece that plays and mostly one more in hand then, so nothing is lost by
   the delay, and a game that runs well never comes here. */
enum { long_wait_ms = 60 };

static unsigned long this_thread(void)
{
#ifdef _WIN32
    return port_host_thread_id();
#else
    return (unsigned long)pthread_self();
#endif
}

static int on_game_thread(void)
{
    return __atomic_load_n(&game_known, __ATOMIC_ACQUIRE) && __atomic_load_n(&game, __ATOMIC_RELAXED) == this_thread();
}

void sound_waits_here(void)
{
    /* (the routine makes the work call too, on the clock's thread) */
    if (__atomic_load_n(&state, __ATOMIC_ACQUIRE) == game_kept || on_game_thread())
        return;
    __atomic_store_n(&game, this_thread(), __ATOMIC_RELAXED);
    __atomic_store_n(&game_known, 1, __ATOMIC_RELEASE);
}

void sound_game_waits(void)
{
    if (!on_game_thread() || depth++)
        return;
    __atomic_add_fetch(&entered, 1, __ATOMIC_RELAXED);
    __atomic_store_n(&state, game_waits, __ATOMIC_RELEASE);
}

void sound_game_back(void)
{
    if (!on_game_thread() || !depth || --depth)
        return;
    for (;;) {
        int waits = game_waits;
        if (__atomic_compare_exchange_n(&state, &waits, game_plays, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            return;
        pthread_mutex_lock(&keeping); /* the routine is at work: until it is done */
        pthread_mutex_unlock(&keeping);
    }
}

void sound_waits_tick(unsigned ms)
{
    static unsigned seen, waited;
    /* The state first: a wait counts itself before it says that it waits. The other way round, the start of a
       wait could be taken for a long one that is over. */
    int waiting = __atomic_load_n(&state, __ATOMIC_ACQUIRE) == game_waits;
    unsigned now = __atomic_load_n(&entered, __ATOMIC_RELAXED);
    if (!waiting || now != seen) {
        seen = now;
        waited = 0;
        return;
    }
    waited += ms;
    if (waited < long_wait_ms || !sound_game_update_waiting)
        return;
    waited = long_wait_ms;
    pthread_mutex_lock(&keeping);
    int waits = game_waits;
    if (__atomic_compare_exchange_n(&state, &waits, game_kept, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        sound_game_update_waiting(); /* at most once a tick of the game's, by its own clock */
        ++kept;
        __atomic_store_n(&state, game_waits, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&keeping);
}

unsigned long sound_waits_kept(void)
{
    return kept;
}
