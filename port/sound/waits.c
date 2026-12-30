/* What waits.h describes: whether the game's thread is in a long call of the
   graphics driver, and the game's own routine for its waits called meanwhile.

   The clock thread, which mixes, can run that routine because it is short. It
   asks for the next piece of a sound and does not wait until it is read. The
   longest of 1,000 calls took 5 ms, also while a map was loaded. */
#define _GNU_SOURCE
#include "waits.h"
#include <pthread.h>

/* waits_game.cpp. Only a program that holds the game has it. */
extern void sound_game_update_waiting(void) __attribute__((weak));

/* The game's thread plays, or it waits, or it waits and the clock thread is
   in the game's routine. Only the game's thread leaves and enters the first,
   only the clock thread the last. */
enum { game_plays, game_waits, clock_updating_sound };
static int state;
static unsigned wait_count; /* how often the game's thread went into a wait: tells one long wait from many short ones */
static unsigned depth;      /* how many pairs it is in, one in another; no other thread touches this */
static unsigned long game;  /* the game's thread: the one of the last work call outside the clock's routine */
static int game_known;
static unsigned long kept;  /* how often the routine was called */
static pthread_mutex_t keeping = PTHREAD_MUTEX_INITIALIZER; /* held while the routine runs */

/* A wait this long is no picture's usual one, so a game that runs well never
   has its routine called. The game usually has the piece that plays in
   hand and one more. A short queue can run dry during the delay. */
enum { long_wait_ms = 60 };

#ifdef _WIN32
static unsigned long this_thread(void) { return port_host_thread_id(); }
#else
static unsigned long this_thread(void) { return (unsigned long)pthread_self(); }
#endif

static int on_game_thread(void)
{
    return __atomic_load_n(&game_known, __ATOMIC_ACQUIRE) && __atomic_load_n(&game, __ATOMIC_RELAXED) == this_thread();
}

void sound_waits_here(void)
{
    /* the routine makes the work call as well, and that does not make the clock's thread the game's */
    if (__atomic_load_n(&state, __ATOMIC_ACQUIRE) == clock_updating_sound || on_game_thread())
        return;
    __atomic_store_n(&game, this_thread(), __ATOMIC_RELAXED);
    __atomic_store_n(&game_known, 1, __ATOMIC_RELEASE);
}

void sound_game_waits(void)
{
    if (!on_game_thread() || depth++)
        return;
    __atomic_add_fetch(&wait_count, 1, __ATOMIC_RELAXED);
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
        /* the clock's thread is in the routine: until it is done */
        pthread_mutex_lock(&keeping);
        pthread_mutex_unlock(&keeping);
    }
}

void sound_waits_tick(unsigned ms)
{
    static unsigned previous_wait_count, waited_ms;
    /* Read the state before the wait count. The game increments the count before it announces a wait.
       Reading the count first could pair the old count with a new wait and give it the previous wait's
       elapsed time. */
    int waiting = __atomic_load_n(&state, __ATOMIC_ACQUIRE) == game_waits;
    unsigned current_wait_count = __atomic_load_n(&wait_count, __ATOMIC_RELAXED);
    if (!waiting || current_wait_count != previous_wait_count) {
        previous_wait_count = current_wait_count;
        waited_ms = 0;
        return;
    }
    waited_ms += ms;
    if (waited_ms < long_wait_ms || !sound_game_update_waiting)
        return;
    waited_ms = long_wait_ms;
    pthread_mutex_lock(&keeping);
    int waits = game_waits;
    if (__atomic_compare_exchange_n(&state, &waits, clock_updating_sound, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        /* The game could have left one wait and entered another since the tick began.
           Now that it cannot leave, check that this is still the wait we timed. */
        unsigned claimed = __atomic_load_n(&wait_count, __ATOMIC_RELAXED);
        if (claimed == current_wait_count) {
            sound_game_update_waiting(); /* it leaves at once when its last turn is less than a tick of the game ago */
            ++kept;
        } else {
            previous_wait_count = claimed;
            waited_ms = 0;
        }
        __atomic_store_n(&state, game_waits, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&keeping);
}

unsigned long sound_waits_kept(void)
{
    return kept;
}
