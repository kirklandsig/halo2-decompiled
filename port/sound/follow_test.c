/* Checks that the sound queue (host_output.c) keeps pace with a card that plays
   a little too fast or too slow. test.py runs it and judges the counts.
   The runs retry and answer check two waits instead: the queue's for a lost
   device, and the game's for a host that answers late.

   Start at main at the end of the file. In a run with PPM and SECONDS, the main
   thread supplies frames and advances the clock between writes. It calls settled
   to wait until the queue's thread sleeps or needs more frames. On that thread,
   play simulates the card and any hour the PC spends asleep.

       follow_test PPM SECONDS [on|off [A:MS:B|asleep:A|stands:A:MS[:MUTE]]]
       follow_test retry
       follow_test answer

     PPM           how fast the card plays: parts in a million faster than the clock, or
                   slower, below 0
     SECONDS       how long: the queue is brought 480 frames every 10 ms of the clock
     on, off       whether the queue follows the card
     A:MS:B        the player changes devices: from second A to second B the sound goes to
                   one that plays all of it MS later (a wireless one), at the same pace
     asleep:A      the PC sleeps for an hour in the first write from second A on: the clock
                   counts it, and nothing plays meanwhile
     stands:A:MS   the card stops playing for MS milliseconds starting with the first
                   write at or after second A. Frames keep arriving, as they can when
                   a PC's sound server is busy. The card reports that it holds nothing
                   during the stop and for MUTE milliseconds afterward, as ALSA can
                   when it passes sound to a server
     retry         how long a closed device waits for its next try, by a coarse clock
     answer        a host that starts its output before the game's wait runs out
                   and returns afterward, by the same clock

   The queue is built in, and gets a clock that only this program moves on and a card with
   a buffer of the usual reserve. Apart from the PC's sleep, the clock moves on only when
   the queue's thread sleeps or waits for frames. So nothing here depends on how busy the
   machine is: the same run gives the same counts every time.

   Without retry and answer it prints two lines of measurements followed by DONE.
   The measurements count frames except for the number of times the card runs dry.

     BEHIND        how far the queue's answer to "how far behind the mixer does the host
                   play" was from what the queue and the card really held, at most; the
                   least and the most held; the last amount measured. Standstills are left
                   out, and so are the first settle_s seconds and as many after each change
                   of devices and each standstill, with its MUTE
     FOLLOW        the frames brought, taken by the card, left out, repeated and dropped,
                   and the times the card ran dry */
#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>

static int own_clock(clockid_t which, struct timespec *now);
static int own_sleep(const struct timespec *time, struct timespec *left);
#define clock_gettime own_clock
#define nanosleep own_sleep
#include "host_output.c"

/* The clock in microseconds, and when the queue's thread wakes (0: it is
   not asleep). */
static pthread_mutex_t clock_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t moved = PTHREAD_COND_INITIALIZER;
static uint64_t now_us = 1000000, wakes;
/* The length of the clock's tick in the runs retry and answer. There each sleep moves the
   clock on itself, by whole ticks. 0 in the other runs, where the main thread moves the clock. */
static unsigned tick_us;
/* Set while the call to the host has not started its output yet: the sleeps wait for that. */
static int starting;

static int own_clock(clockid_t which, struct timespec *now)
{
    (void)which;
    pthread_mutex_lock(&clock_lock);
    now->tv_sec = (time_t)(now_us / 1000000);
    now->tv_nsec = (long)(now_us % 1000000) * 1000;
    pthread_mutex_unlock(&clock_lock);
    return 0;
}

static void sleep_until(uint64_t when)
{
    pthread_mutex_lock(&clock_lock);
    wakes = when;
    while (now_us < when)
        pthread_cond_wait(&moved, &clock_lock);
    wakes = 0;
    pthread_mutex_unlock(&clock_lock);
}

static int own_sleep(const struct timespec *time, struct timespec *left)
{
    (void)left;
    uint64_t us = (uint64_t)time->tv_sec * 1000000 + time->tv_nsec / 1000;
    if (!tick_us) {
        sleep_until(now_us + us);
        return 0;
    }
    while (__atomic_load_n(&starting, __ATOMIC_ACQUIRE))
        sched_yield();
    pthread_mutex_lock(&clock_lock);
    now_us += (us + tick_us - 1) / tick_us * tick_us;
    pthread_mutex_unlock(&clock_lock);
    return 0;
}

unsigned sound_output_channels(void)
{
    return 2;
}

/* The device: how long it takes for a frame, and when all it holds will have
   played, both in microseconds of the test's clock. The queue's thread
   updates PLAY_END. */
static double frame_us = 1e6 / sound_output_rate, play_end;
static unsigned long taken, dry;
static unsigned carried; /* the frames of a write that waits for room */
/* The change of devices: from when to when, and how much later it plays. */
static uint64_t away_from = ~(uint64_t)0, away_to;
static unsigned later;
/* When the PC sleeps, once (0: never). */
static uint64_t sleeps_from;
enum { sleep_s = 3600 };
/* When the device stops (0 means never), how long it stops and how long afterward it reports
   an empty buffer. mute_to is the time when it resumes reporting the actual frame count. */
static uint64_t stands_from, stand_us, mute_us, mute_to;

/* How long the queue's answer may take to be at a new delay. */
enum { settle_s = 3 };

static double unplayed(void)
{
    return play_end > now_us ? (play_end - now_us) / frame_us : 0;
}

static int play(const int16_t *samples, unsigned frames)
{
    (void)samples;
    if (taken && play_end < now_us)
        ++dry;
    carried = frames;
    if (sleeps_from && now_us >= sleeps_from) {
        pthread_mutex_lock(&clock_lock);
        now_us += sleep_s * 1000000ull;
        play_end += sleep_s * 1e6;
        sleeps_from = 0;
        pthread_mutex_unlock(&clock_lock);
    }
    if (stands_from && now_us >= stands_from) {
        play_end += stand_us;
        mute_to = now_us + stand_us + mute_us;
        stands_from = 0;
    }
    while (unplayed() && unplayed() + frames > sound_host_reserve)
        sleep_until(now_us + 1 + (uint64_t)((unplayed() + frames - sound_host_reserve) * frame_us));
    play_end = (play_end > now_us ? play_end : now_us) + frames * frame_us;
    taken += frames;
    carried = 0;
    return 1;
}

/* Returns the extra delay in frames while the replacement device is playing, otherwise zero. */
static unsigned extra_delay(void)
{
    return now_us >= away_from && now_us < away_to ? later : 0;
}

static unsigned holding(void)
{
    if (now_us < mute_to)
        return 0;
    return (unsigned)unplayed() + extra_delay();
}

static void finish(int played)
{
    (void)played;
}

static const struct sound_host device = {"test", play, finish, 0, sound_host_reserve, holding};

/* Stands in for the host's open when the queue tries it again. Always succeeds. */
static int available(void)
{
    return 1;
}

enum { coarse_tick_us = 15625 };

/* follow_test retry: calls the queue's reopen directly, with no queue thread, on a clock
   with coarse ticks. reopen has to measure its wait by that clock. Counting the length of its
   sleeps would keep the player waiting over half a second more. Prints RETRY:
   whether the device was opened, and after how many microseconds. */
static int retry(void)
{
    uint64_t before = now_us;
    tick_us = coarse_tick_us;
    open_again = available;
    pthread_mutex_lock(&lock);
    int opened = reopen(&device);
    pthread_mutex_unlock(&lock);
    printf("RETRY %d %llu\nDONE\n", opened, (unsigned long long)(now_us - before));
    return 0;
}

/* Returns how many frames play before one made now: those in the queue, in the
   write that waits for room and in the device, and the delay of a device that
   plays later. The test counts them itself, to hold the queue's own answer
   against. Called just after a write, so the newest frame has no age to add. */
static double really_behind(void)
{
    pthread_mutex_lock(&lock);
    unsigned queued = count;
    pthread_mutex_unlock(&lock);
    return queued + carried + unplayed() + extra_delay();
}

static int settling(uint64_t since)
{
    return now_us >= since && now_us < since + settle_s * 1000000ull;
}

/* Waits until the queue's thread sleeps or needs more frames for a full period.
   Returns the time when the thread wakes, or zero if it waits for more frames. */
static uint64_t settled(void)
{
    for (;;) {
        pthread_mutex_lock(&lock);
        int waits = starved && count < sound_host_period;
        pthread_mutex_unlock(&lock);
        pthread_mutex_lock(&clock_lock);
        uint64_t when = wakes > now_us ? wakes : 0;
        pthread_mutex_unlock(&clock_lock);
        if (when || waits)
            return when;
        sched_yield();
    }
}

static const int16_t frames[2 * sound_host_period];
static const struct sound_sink *output; /* what start_slowly started */
static uint64_t comes_back;             /* when it ends */

/* The call to the host: it starts an output, and ends after the game's wait. */
static void start_slowly(const char *name)
{
    (void)name;
    output = sound_host_start(&device, NULL);
    __atomic_store_n(&starting, 0, __ATOMIC_RELEASE);
    while (port_monotonic_us() < comes_back)
        sched_yield();
}

/* follow_test answer: the game's wait for a host runs out in the moment between the
   output's start and the end of the call that started it. The answer is then on its
   way: the game must take that output, and not make a queue for a late one in its
   place. Prints ANSWER: whether the call's answer came, whether there is a queue for
   later, and how many frames of ten writes the device took. */
static int answer(void)
{
    enum { ends_after_us = 2 * coarse_tick_us, writes = 10 };
    const struct sound_sink *later_queue;
    tick_us = coarse_tick_us;
    starting = 1;
    comes_back = now_us + call_patience_ms * 1000ull + ends_after_us;
    int came = sound_host_call(start_slowly, "test", 2, &later_queue);
    for (int i = 0; came && i < writes; ++i)
        output->write(frames, sound_host_period);
    if (came)
        settled();
    printf("ANSWER %d %d %lu\nDONE\n", came, later_queue != NULL, taken);
    fflush(stdout);
    _Exit(0); /* without an answer the call never ends: the clock stands still */
}

/* Returns 1 if each correction waits until the queue has enough frames
   and the first write with enough frames applies the whole correction. */
static int short_writes(void)
{
    for (int change = -follow_most_per_write; change <= follow_most_per_write; ++change) {
        struct clock_follow follow = {.active = 1, .owed = change};
        unsigned minimum = (unsigned)abs(change) + 1;
        for (unsigned queued = 0; queued < minimum; ++queued)
            if (sound_follow_change(&follow, queued) != 0 || follow.owed != change)
                return 0;
        if (sound_follow_change(&follow, minimum) != change || follow.owed != 0)
            return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (!short_writes()) {
        fprintf(stderr, "FAIL clock correction on a short write\n");
        return 1;
    }
    if (argc == 2 && !strcmp(argv[1], "retry"))
        return retry();
    if (argc == 2 && !strcmp(argv[1], "answer"))
        return answer();
    if (argc < 3) {
        printf("usage: follow_test retry | answer | PPM SECONDS [on|off [A:MS:B|asleep:A|stands:A:MS[:MUTE]]]\n");
        return 2;
    }
    frame_us = 1e6 / (sound_output_rate * (1 + atof(argv[1]) * 1e-6));
    setenv("HALO2_PORT_SOUND_FOLLOW", argc > 3 && !strcmp(argv[3], "off") ? "0" : "1", 1);
    unsetenv("HALO2_PORT_SOUND_QUEUE_MS");
    const struct sound_sink *sink = sound_host_start(&device, NULL);
    if (!sink) {
        printf("NO QUEUE\n");
        return 2;
    }
    if (argc > 4 && !strncmp(argv[4], "asleep:", 7)) {
        sleeps_from = now_us + strtoul(argv[4] + 7, NULL, 10) * 1000000ull;
    } else if (argc > 4 && !strncmp(argv[4], "stands:", 7)) {
        char *end;
        stands_from = now_us + strtoul(argv[4] + 7, &end, 10) * 1000000ull;
        stand_us = *end ? strtoul(end + 1, &end, 10) * 1000ull : 0;
        mute_us = *end ? strtoul(end + 1, NULL, 10) * 1000ull : 0;
    } else if (argc > 4) {
        char *end;
        away_from = now_us + strtoul(argv[4], &end, 10) * 1000000ull;
        later = (unsigned)(*end ? strtoul(end + 1, &end, 10) : 0) * (sound_output_rate / 1000);
        away_to = now_us + (*end ? strtoul(end + 1, NULL, 10) : 0) * 1000000ull;
    }
    unsigned long passes = strtoul(argv[2], NULL, 10) * 100;
    uint64_t started = now_us;
    double furthest = 0, least = 1e9, most = 0, held = 0;
    for (unsigned long pass = 0; pass < passes; ++pass) {
        sink->write(frames, sound_host_period);
        settled();
        if (now_us >= mute_to && !settling(started) && !settling(away_from) && !settling(away_to) &&
            !settling(mute_to)) {
            held = really_behind();
            double wrong = fabs(sound_host_behind() - held);
            furthest = wrong > furthest ? wrong : furthest;
            least = held < least ? held : least;
            most = held > most ? held : most;
        }
        uint64_t next = now_us + 10000, when;
        do {
            when = settled();
            pthread_mutex_lock(&clock_lock);
            now_us = when && when < next ? when : next;
            pthread_cond_broadcast(&moved);
            pthread_mutex_unlock(&clock_lock);
        } while (now_us < next);
        settled();
    }
    pthread_mutex_lock(&lock);
    printf("BEHIND %.0f %.0f %.0f %.0f\n", furthest, least, most, held);
    printf("FOLLOW %lu %lu %lu %lu %lu %lu\nDONE\n", passes * sound_host_period, taken, drift_left_out, drift_repeated, dropped,
           dry);
    pthread_mutex_unlock(&lock);
    fflush(stdout);
    _Exit(0); /* the queue's thread stays asleep on a clock that has stopped */
}
