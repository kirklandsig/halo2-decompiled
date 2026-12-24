/* The sound folder's two threads and a stack overflow, for test.py: each
   takes the runtime's alternate signal stack first thing, so an overflow
   on it is reported before the run ends. "clock MODE" makes the device on
   the real clock with the host output the environment names, so the
   mixer's clock thread starts and renders; the test stands in front of
   the mixer's call to the speakers' voice (the link wraps it), which the
   thread that renders a block makes. "feed MODE" starts the host outputs'
   queue with an output of the test's own and writes one block, so the
   queue's thread plays it. MODE "stack" notes, on that thread, whether it
   has an alternate signal stack and its size, and prints CLOCK_THREAD or
   FEED_THREAD with "stack BYTES" (0 for none), then DONE. MODE "overflow"
   uses up that thread's stack there: the run then ends by the fault, and
   what the runtime said is on the standard error. It builds for Linux
   (on Windows the host layer keeps each thread's room itself). */
#define _GNU_SOURCE
#include "checks.h"
#include "host_output.h"
#include "voice_source.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(IDirectSound_Release, 4);

enum { wait_ms = 10000, frame_bytes = 2048 };

static pthread_t main_thread;
static int overflow;
static volatile int deeper = 1;
static int entered, seen;
static unsigned long stack_bytes;

/* Calls itself until the thread's stack is used up. */
static int deep(int level)
{
    volatile char frame[frame_bytes];
    frame[0] = (char)level;
    if (!deeper)
        return 0;
    return deep(level + 1) + frame[0];
}

/* On a thread that is not the test's own, once. */
static void visit(void)
{
    if (pthread_equal(pthread_self(), main_thread) || __sync_lock_test_and_set(&entered, 1))
        return;
    stack_t now;
    stack_bytes = sigaltstack(NULL, &now) == 0 && !(now.ss_flags & SS_DISABLE) ? (unsigned long)now.ss_size : 0;
    __atomic_store_n(&seen, 1, __ATOMIC_RELEASE);
    if (overflow)
        deep(0);
}

void SOUND_VOICE_CALL __real_sound_voice_mix(struct sound_mix *mix, unsigned frames);
void SOUND_VOICE_CALL __wrap_sound_voice_mix(struct sound_mix *mix, unsigned frames)
{
    visit();
    __real_sound_voice_mix(mix, frames);
}

static int play(const int16_t *samples, unsigned frames)
{
    (void)samples;
    (void)frames;
    visit();
    return 1;
}

static void finish(int played)
{
    (void)played;
}

/* Until the other thread has been by, or wait_ms. With an overflow asked
   for the run ends there, on that thread; if it has not after wait_ms
   more, 0. */
static int waited(void)
{
    struct timespec pause = {0, 1000000};
    for (unsigned ms = 0; ms < wait_ms && !__atomic_load_n(&seen, __ATOMIC_ACQUIRE); ++ms)
        nanosleep(&pause, NULL);
    int came = __atomic_load_n(&seen, __ATOMIC_ACQUIRE);
    if (!came || !overflow)
        return came;
    for (unsigned ms = 0; ms < wait_ms; ++ms)
        nanosleep(&pause, NULL);
    printf("FAIL the thread's stack was not used up\n");
    return 0;
}

static int clock_thread(void)
{
    test_real_clock();
    LPDIRECTSOUND device = NULL;
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device) {
        printf("FAIL no device\n");
        return 1;
    }
    printf("LIVE %d\n", sound_output_live());
    fflush(stdout);
    int came = waited();
    if (came)
        printf("CLOCK_THREAD stack %lu\n", stack_bytes);
    else if (!overflow)
        printf("FAIL the clock thread rendered nothing\n");
    IDirectSound_Release(device);
    return !came;
}

static int feed_thread(void)
{
    static const struct sound_host host = {"test", play, finish, 0, sound_host_reserve, NULL};
    static int16_t block[2 * sound_host_period];
    const struct sound_sink *sink = sound_host_start(&host);
    if (!sink) {
        printf("FAIL no queue\n");
        return 1;
    }
    sink->write(block, sound_host_period);
    int came = waited();
    if (came)
        printf("FEED_THREAD stack %lu\n", stack_bytes);
    else if (!overflow)
        printf("FAIL the queue's thread played nothing\n");
    sink->close();
    return !came;
}

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[1], "clock") && strcmp(argv[1], "feed")) ||
        (strcmp(argv[2], "stack") && strcmp(argv[2], "overflow"))) {
        printf("usage: threads_test clock|feed stack|overflow\n");
        return 2;
    }
    main_thread = pthread_self();
    overflow = !strcmp(argv[2], "overflow");
    int code = strcmp(argv[1], "clock") ? feed_thread() : clock_thread();
    printf("DONE\n");
    fflush(stdout);
    return code;
}
