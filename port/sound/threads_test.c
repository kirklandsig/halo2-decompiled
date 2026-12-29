/* Tests the sound threads' alternate signal stacks and stack overflows on
   Linux and their priorities on Windows, for test_threads.py. "clock" makes a
   device on the real clock with the output that the settings name, and its
   clock's thread mixes (mixer.c). "feed" starts the queue of the host outputs
   (host_output.c) with an output of the test's own, and the queue's thread
   plays a block. Each thread comes by at visit(), which looks, on that thread:

     stack      for its alternate signal stack, which the runtime needs to
                report a stack overflow, and gives its bytes or 0 (Linux)
     priority   for its priority (urgent.h; Windows)
     overflow   for nothing: it uses up the thread's stack, and the program
                ends by the fault, with the runtime's report on the standard
                error if the alternate signal stack is enabled (Linux)

   The first two print CLOCK_THREAD or FEED_THREAD with the word and what was
   found, then DONE. "clock" first prints LIVE, with 1 if a host output queue
   exists and 0 if not. The queue can still be waiting for a device to open.
   The clock's thread starts only with a queue. It keeps ticking if the output fails. */
#include "checks.h"
#include "host_output.h"
#include "voice_source.h"
#include <pthread.h>
#ifdef _WIN32
#include <dlfcn.h>
#else
#include <signal.h>
#endif
#include <stdio.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(IDirectSound_Release, 4);

enum { wait_ms = 10000, stack_array_bytes = 2048 };

static int overflow;
static volatile int deeper = 1;
static int entered, seen;
static long measured;
#ifdef _WIN32
static const char *const what = "priority";
static unsigned long this_thread(void) { return port_host_thread_id(); }
#else
static const char *const what = "stack";
static unsigned long this_thread(void) { return (unsigned long)pthread_self(); }
#endif
static unsigned long main_thread;

/* Calls itself until the thread's stack is used up. */
static int deep(int level)
{
    volatile char stack_array[stack_array_bytes];
    stack_array[0] = (char)level;
    if (!deeper)
        return 0;
    return deep(level + 1) + stack_array[0];
}

/* Records the sound thread's alternate signal stack size on Linux or its priority on Windows.
   Acts only on the first call off the main thread and uses up the stack if an overflow was requested. */
static void visit(void)
{
    if (this_thread() == main_thread || __sync_lock_test_and_set(&entered, 1))
        return;
#ifdef _WIN32
    enum { priority_lookup_failed = -100 };
    void *system = dlopen("kernel32.dll", RTLD_NOW);
    void *(__stdcall *self)(void) = dlsym(system, "GetCurrentThread");
    int (__stdcall *priority)(void *) = dlsym(system, "GetThreadPriority");
    measured = self && priority ? priority(self()) : priority_lookup_failed;
#else
    stack_t now;
    measured = sigaltstack(NULL, &now) == 0 && !(now.ss_flags & SS_DISABLE) ? (long)now.ss_size : 0;
#endif
    __atomic_store_n(&seen, 1, __ATOMIC_RELEASE);
    if (overflow)
        deep(0);
}

/* Calls visit() on the clock's thread, where the mixer calls sound_voice_mix
   for each block. On Linux the linker sends that call to __wrap_sound_voice_mix,
   which then calls the real function (test_threads.py asks for the wrap). The
   Windows program is linked without voice_source.c, so the sound_voice_mix here
   takes its place and mixes nothing. */
#ifdef _WIN32
void SOUND_VOICE_CALL sound_voice_mix(struct sound_mix *mix, unsigned frames)
{
    (void)mix;
    (void)frames;
    visit();
}
#else
void SOUND_VOICE_CALL __real_sound_voice_mix(struct sound_mix *mix, unsigned frames);
void SOUND_VOICE_CALL __wrap_sound_voice_mix(struct sound_mix *mix, unsigned frames)
{
    visit();
    __real_sound_voice_mix(mix, frames);
}
#endif

/* Calls visit() on the queue thread and discards the samples.
   Returns 1 to tell the queue that the host accepts every frame. */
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

/* Returns 1 if the other thread reaches visit() and no overflow is requested.
   Waits for up to wait_ms sleeps of one millisecond each for the thread to arrive.
   An overflow should end the program. If it survives another wait_ms sleeps,
   report a failure and return 0. */
static int waited(void)
{
    for (unsigned ms = 0; ms < wait_ms && !__atomic_load_n(&seen, __ATOMIC_ACQUIRE); ++ms)
        test_pause_ms(1);
    int came = __atomic_load_n(&seen, __ATOMIC_ACQUIRE);
    if (!came || !overflow)
        return came;
    for (unsigned ms = 0; ms < wait_ms; ++ms)
        test_pause_ms(1);
    printf("FAIL the thread's stack was not used up\n");
    return 0;
}

static int clock_thread(void)
{
#ifndef _WIN32
    test_real_clock();
#endif
    LPDIRECTSOUND device = NULL;
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device) {
        printf("FAIL no device\n");
        return 1;
    }
    printf("LIVE %d\n", sound_output_live());
    fflush(stdout);
    int came = waited();
    if (came)
        printf("CLOCK_THREAD %s %ld\n", what, measured);
    else if (!overflow)
        printf("FAIL the clock thread rendered nothing\n");
    IDirectSound_Release(device);
    return !came;
}

static int feed_thread(void)
{
    static const struct sound_host host = {"test", play, finish, 0, sound_host_reserve, NULL};
    static int16_t block[2 * sound_host_period];
    const struct sound_sink *sink = sound_host_start(&host, NULL);
    if (!sink) {
        printf("FAIL no queue\n");
        return 1;
    }
    sink->write(block, sound_host_period);
    int came = waited();
    if (came)
        printf("FEED_THREAD %s %ld\n", what, measured);
    else if (!overflow)
        printf("FAIL the queue's thread played nothing\n");
    sink->close();
    return !came;
}

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[1], "clock") && strcmp(argv[1], "feed")) ||
        (strcmp(argv[2], what) && strcmp(argv[2], "overflow"))) {
        printf("usage: threads_test clock|feed %s|overflow\n", what);
        return 2;
    }
    main_thread = this_thread();
    overflow = !strcmp(argv[2], "overflow");
    int code = strcmp(argv[1], "clock") ? feed_thread() : clock_thread();
    printf("DONE\n");
    fflush(stdout);
    return code;
}
