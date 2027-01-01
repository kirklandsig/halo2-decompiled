/* The driver of test.py's host outputs part. It writes a stream through the
   selected output in the mixer's blocks of at most 256 frames and prints
   what it saw. In steps mode the commands control opening and closing.
   Built for Linux, Windows and macOS. Start at main to see how it selects
   a mode. steps runs a list of commands. All modes send their frames
   through put, which times each write.

   Its modes:
     replay FILE [paced]  the frames of a stereo wave file (the mixer's own
                          output), all at once or at the rate they play
     burst FRAMES         numbered frames, all at once
     gap                  100 ms of numbered frames, 300 ms of nothing, 100 ms more
     passes FRAMES MS,... [SPREAD]
                          Repeat the list of pass lengths in milliseconds.
                          Each pass writes all numbered frames due by the
                          real clock, at once or spread over SPREAD ms.
     six FRAMES           Write six channels at once (HALO2_PORT_SOUND_CHANNELS=6).
                          Frame i holds i % 7000, -(i % 5000), 3 * i % 4000,
                          12345 and 5 * i % 3000 - 1500 on both rear channels.
                          At multiples of 100 the front left holds 20000
                          and both rear channels hold 32000.
     steps STEP...        Exercise a host that fails or recovers.
       open, close        Open or close the output and print the time taken (ms).
       write:MS           Round MS up to a multiple of 10 ms. Try to write
                          480 numbered frames every 10 ms. Numbering continues
                          across steps and devices even if the output stops.
       behind             Print the delay in frames.
       sleep:MS           Wait MS ms. Both open and sleep print the channel count.
     Linux also accepts:
       set:NAME=VALUE     Change an environment setting for subsequent calls.
       wall:SECONDS       Read the wall clock SECONDS ahead. A deadline based
                          on that reading simulates a clock set back during a wait.
       nap:MS             After MS ms, advance the steady clock by an hour to
                          simulate a machine that sleeps during the next steps.
   A numbered stereo frame holds bits 0 to 14 on the left and 15 to 30 on the right.
   Options before the mode:
     pieces N       Write up to N numbered frames at a time, as the mixer
                    can do when checking for packet callbacks during
                    pitch modulation (stream.c). Use 256 for N < 1 or N > 256.
     silent         Replace the samples with zeros on every channel.
     wait MS        Stay alive after close so a library thread can keep running.
                    Applies to modes other than steps.
     limit SECONDS  Exit with status 5 after this long. The timer thread
                    starts before the test. Under Wine the program can fault
                    if it exits while one of its threads is starting. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { block = 256, long_write_us = 20000, frames_per_ms = sound_output_rate / 1000 };

/* The writes, the longest in microseconds, and those over 20 ms. */
static unsigned long writes, longest_us, long_writes;
static int stopped, silent;
static unsigned piece = block; /* the numbered frames of one write, at most */

#ifdef __linux__
/* now_us reads the real clock. The Linux test wraps the program's other
   __clock_gettime64 calls so wall and nap can set them ahead. The
   stand-in libraries keep their own clock calls. */
int __real___clock_gettime64(clockid_t which, struct timespec *now);
#define real_gettime __real___clock_gettime64
#else
#define real_gettime clock_gettime
#endif

/* Converts a clock reading or interval to whole microseconds. */
static uint64_t timespec_us(struct timespec time)
{
    return (uint64_t)time.tv_sec * 1000000u + (unsigned long)(time.tv_nsec / 1000);
}

/* Converts a sleep duration in microseconds to seconds and nanoseconds. */
static struct timespec timespec_from_us(uint64_t us)
{
    struct timespec duration = {(time_t)(us / 1000000), (long)(us % 1000000) * 1000};
    return duration;
}

#ifdef _WIN32
/* The Windows program's nanosleeps pass through this wrapper. A nonzero SOUND_TEST_TICK_US
   rounds the requested duration up to a whole number of ticks. The test
   uses 15,625 us to simulate a coarse timer. The game asks for 1 ms. */
int __real_port_host_nanosleep(const struct timespec *wait, struct timespec *left);
int __wrap_port_host_nanosleep(const struct timespec *wait, struct timespec *left);
int __wrap_port_host_nanosleep(const struct timespec *wait, struct timespec *left)
{
    const char *tick = getenv("SOUND_TEST_TICK_US");
    unsigned long us = tick ? strtoul(tick, NULL, 10) : 0;
    if (!us)
        return __real_port_host_nanosleep(wait, left);
    uint64_t ticks = (timespec_us(*wait) + us - 1) / us;
    struct timespec whole = timespec_from_us(ticks * us);
    return __real_port_host_nanosleep(&whole, left);
}
#endif

static uint64_t now_us(void)
{
    struct timespec now;
    real_gettime(CLOCK_MONOTONIC, &now);
    return timespec_us(now);
}

static void sleep_us(unsigned long us)
{
    struct timespec pause = timespec_from_us(us);
    nanosleep(&pause, NULL);
}

/* Sleep once for the time left before DEADLINE on the steady clock. */
static void sleep_until_us(uint64_t deadline)
{
    uint64_t now = now_us();
    if (deadline > now)
        sleep_us((unsigned long)(deadline - now));
}

/* The time limit's thread: running (said under the lock), then asleep. */
static pthread_mutex_t limit_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t limit_running = PTHREAD_COND_INITIALIZER;
static int limit_started;

static void *limit(void *seconds)
{
    pthread_mutex_lock(&limit_lock);
    limit_started = 1;
    pthread_cond_signal(&limit_running);
    pthread_mutex_unlock(&limit_lock);
    for (unsigned long left = (unsigned long)(uintptr_t)seconds; left; --left)
        sleep_us(1000000);
    printf("TIME LIMIT\n"); /* exit writes it out */
    exit(5);
    return NULL;
}

/* Starts the time limit thread and waits for it to signal that it runs.
   Returns 0 after the signal or -1 if the thread cannot be created. */
static int start_limit(unsigned long seconds)
{
    pthread_t thread;
    if (pthread_create(&thread, NULL, limit, (void *)(uintptr_t)seconds))
        return -1;
    pthread_detach(thread);
    pthread_mutex_lock(&limit_lock);
    while (!limit_started)
        pthread_cond_wait(&limit_running, &limit_lock);
    pthread_mutex_unlock(&limit_lock);
    return 0;
}

#ifdef __linux__
/* "wall" sets the wall clock's lead in seconds. Each "nap" adds an hour
   to the steady clock from the moment when that clock, without any nap, reaches
   nap_at in microseconds.
   Keep earlier naps so the output thread never sees the clock go back. */
static long wall_ahead;
enum { most_naps = 8, nap_s = 3600 };
static uint64_t nap_at[most_naps];
static unsigned naps;
int __wrap___clock_gettime64(clockid_t which, struct timespec *now)
{
    int answer = __real___clock_gettime64(which, now);
    if (!answer && which == CLOCK_REALTIME)
        now->tv_sec += wall_ahead;
    if (!answer && which == CLOCK_MONOTONIC) {
        uint64_t real = timespec_us(*now);
        for (unsigned i = __atomic_load_n(&naps, __ATOMIC_ACQUIRE); i--;)
            now->tv_sec += real >= nap_at[i] ? nap_s : 0;
    }
    return answer;
}
#endif

/* One write as the mixer makes it, timed. */
static void put(const int16_t *samples, unsigned frames, unsigned channels)
{
    int16_t expanded[6 * block];
    static const int16_t zeros[6 * block];
    if (stopped || !sound_output_active())
        return;
    if (silent)
        samples = zeros;
    else if (channels == 2 && sound_output_channels() == 6) {
        /* Preserve the stereo pair in front and leave the other speakers quiet. */
        memset(expanded, 0, 6 * frames * sizeof(*expanded));
        for (unsigned i = 0; i < frames; ++i)
            memcpy(expanded + 6 * i, samples + 2 * i, 2 * sizeof(*samples));
        samples = expanded;
    }
    uint64_t start = now_us();
    sound_output_write(samples, frames);
    unsigned long took = (unsigned long)(now_us() - start);
    if (took > longest_us)
        longest_us = took;
    if (took > long_write_us)
        ++long_writes;
    ++writes;
    if (!sound_output_active())
        stopped = 1;
}

/* Writes COUNT numbered frames starting at FIRST. A zero spread sends
   every piece at once. Otherwise time each piece from the same start
   so that one long sleep does not delay every subsequent piece. */
static void numbered(unsigned long first, unsigned long count, unsigned long spread_us)
{
    int16_t stereo[2 * block];
    uint64_t start = spread_us ? now_us() : 0;
    unsigned long pieces = (count + piece - 1) / piece;
    unsigned long share_us = pieces ? spread_us / pieces : 0;
    unsigned long done = 0;
    while (count) {
        unsigned frames = count < piece ? (unsigned)count : piece;
        for (unsigned i = 0; i < frames; ++i) {
            stereo[2 * i] = (int16_t)((first + i) & 0x7fff);
            stereo[2 * i + 1] = (int16_t)((first + i) >> 15);
        }
        put(stereo, frames, 2);
        first += frames;
        count -= frames;
        ++done;
        if (count && share_us)
            sleep_until_us(start + (uint64_t)share_us * done);
    }
}

/* Frames of six channels (the form above), in blocks. */
static void six(unsigned long count)
{
    static int16_t samples[6 * block];
    for (unsigned long at = 0; at < count;) {
        unsigned frames = count - at < block ? (unsigned)(count - at) : block;
        for (unsigned i = 0; i < frames; ++i, ++at) {
            int16_t *frame = samples + 6 * i;
            frame[0] = (int16_t)(at % 100 ? at % 7000 : 20000);
            frame[1] = (int16_t)-(long)(at % 5000);
            frame[2] = (int16_t)(3 * at % 4000);
            frame[3] = 12345;
            frame[4] = (int16_t)(at % 100 ? (long)(5 * at % 3000) - 1500 : 32000);
            frame[5] = frame[4];
        }
        put(samples, frames, 6);
    }
}

/* Plays a stereo wave file in test.py's capture format, all at once or at
   playback speed. Returns 0 if the file fails to open or the header is
   incomplete. Otherwise it returns 1 even if the output stops. */
static int replay(const char *path, int paced)
{
    enum { stereo_header_bytes = 44 };
    FILE *file = fopen(path, "rb");
    unsigned char header[stereo_header_bytes];
    int16_t stereo[2 * block];
    if (!file || fread(header, 1, sizeof(header), file) != sizeof(header)) {
        printf("NO FILE\n");
        if (file)
            fclose(file);
        return 0;
    }
    unsigned long sent = 0;
    uint64_t start = now_us();
    size_t frames;
    while ((frames = fread(stereo, 2 * sizeof(*stereo), block, file)) > 0) {
        if (paced)
            sleep_until_us(start + (uint64_t)(sent / frames_per_ms) * 1000);
        put(stereo, (unsigned)frames, 2);
        sent += frames;
    }
    fclose(file);
    printf("SENT %lu\n", sent);
    return 1;
}

/* Returns how many whole frames play in ELAPSED microseconds. It splits off
   the whole milliseconds first, so that the product does not overflow. */
static unsigned long frames_for_elapsed_us(unsigned long elapsed)
{
    return elapsed / 1000 * frames_per_ms + elapsed % 1000 * frames_per_ms / 1000;
}

/* Each pass renders the time since the last one with numbered frames,
   as the mixer does on the game's calls and its own clock ticks
   (port/sound/docs/mixing.md). */
static void passes(unsigned long total, const char *lengths, unsigned long spread_ms)
{
    uint64_t start = now_us(), due = start;
    unsigned long sent = 0, count = 0, late_us = 0;
    const char *next = lengths;
    while (sent < total) {
        char *end;
        unsigned long ms = strtoul(next, &end, 10);
        next = *end == ',' ? end + 1 : lengths;
        due += (uint64_t)(ms ? ms : 1) * 1000;
        sleep_until_us(due);
        uint64_t now = now_us();
        if (now > due && now - due > late_us)
            late_us = (unsigned long)(now - due);
        unsigned long elapsed = (unsigned long)(now - start);
        unsigned long frames = frames_for_elapsed_us(elapsed);
        if (frames > total)
            frames = total;
        numbered(sent, frames - sent, spread_ms * 1000);
        sent = frames;
        ++count;
    }
    printf("PASSES %lu %lu\n", count, late_us);
    printf("SENT %lu\n", sent);
}

#ifdef __linux__
/* Sets an environment variable from NAME=VALUE, allowing an empty value.
   With only_name it adds missing names before the first open so later steps
   change existing settings while the output thread may be reading others. */
static void set_name(const char *step, int only_name)
{
    char name[64];
    const char *value = strchr(step, '=');
    size_t length = value ? (size_t)(value - step) : 0;
    if (!length || length >= sizeof(name))
        return;
    memcpy(name, step, length);
    name[length] = 0;
    if (only_name)
        setenv(name, "", 0);
    else
        setenv(name, value + 1, 1);
}
#endif

static int steps(int count, char **step)
{
    unsigned long sent = 0, device = 0;
    unsigned channels = 0;
#ifdef __linux__
    for (int i = 0; i < count; ++i)
        if (!strncmp(step[i], "set:", 4))
            set_name(step[i] + 4, 1);
#endif
    for (int i = 0; i < count; ++i) {
        const char *value = strchr(step[i], ':');
        unsigned long number = value ? strtoul(value + 1, NULL, 10) : 0;
        uint64_t start = now_us();
        if (!strcmp(step[i], "open")) {
            stopped = 0;
            sound_output_open();
            channels = sound_output_channels();
            printf("OPEN %lu %d %lu %u\n", ++device, sound_output_active(), (unsigned long)(now_us() - start) / 1000,
                   channels);
        } else if (!strcmp(step[i], "close")) {
            sound_output_close();
            channels = 0;
            printf("CLOSE %lu %lu\n", device, (unsigned long)(now_us() - start) / 1000);
        } else if (!strncmp(step[i], "write:", 6)) {
            unsigned long first = sent;
            for (unsigned long ms = 0; ms < number; ms += 10) {
                sleep_until_us(start + (uint64_t)ms * 1000);
                numbered(sent, sound_host_period, 0);
                sent += sound_host_period;
            }
            printf("WROTE %lu %lu %lu %d\n", device, first, sent, sound_output_active());
        } else if (!strcmp(step[i], "behind")) {
            printf("BEHIND %u\n", sound_output_behind());
        } else if (!strncmp(step[i], "sleep:", 6)) {
            sleep_us(number * 1000);
            printf("SLEPT %lu %u\n", device, sound_output_channels());
            if (channels && channels != sound_output_channels())
                return 0; /* a late answer must never change an open device */
#ifdef __linux__
        } else if (!strncmp(step[i], "set:", 4)) {
            set_name(step[i] + 4, 0);
        } else if (!strncmp(step[i], "wall:", 5)) {
            wall_ahead = (long)number;
        } else if (!strncmp(step[i], "nap:", 4) && naps < most_naps) {
            nap_at[naps] = start + (uint64_t)number * 1000;
            __atomic_store_n(&naps, naps + 1, __ATOMIC_RELEASE);
#endif
        } else {
            printf("UNKNOWN STEP %s\n", step[i]);
            return 0;
        }
        fflush(stdout);
    }
    return 1;
}

/* Reports the number of writes, the longest time taken and the count over 20 ms. */
static void report_writes(void)
{
    printf("WRITES %lu %lu %lu\n", writes, longest_us, long_writes);
}

int main(int argc, char **argv)
{
    unsigned long wait_ms = 0;
    for (;;) {
        if (argc > 1 && !strcmp(argv[1], "silent")) {
            silent = 1;
            --argc;
            ++argv;
        } else if (argc > 2 && !strcmp(argv[1], "pieces")) {
            piece = (unsigned)strtoul(argv[2], NULL, 10);
            piece = piece && piece < block ? piece : block;
            argc -= 2;
            argv += 2;
        } else if (argc > 2 && !strcmp(argv[1], "wait")) {
            wait_ms = strtoul(argv[2], NULL, 10);
            argc -= 2;
            argv += 2;
        } else if (argc > 2 && !strcmp(argv[1], "limit")) {
            if (start_limit(strtoul(argv[2], NULL, 10))) {
                printf("NO LIMIT\n");
                return 2;
            }
            argc -= 2;
            argv += 2;
        } else {
            break;
        }
    }
    if (argc < 2) {
        printf("usage: outputs_test [silent] [pieces N] [wait MS] [limit SECONDS] replay FILE [paced] | burst FRAMES | gap | "
               "passes FRAMES MS,... [SPREAD] | six FRAMES | steps STEP...\n");
        return 2;
    }
    if (!strcmp(argv[1], "steps")) {
        int ok = steps(argc - 2, argv + 2);
        report_writes();
        printf("DONE\n");
        return ok ? 0 : 2;
    }
    sound_output_open();
    printf("ACTIVE %d\n", sound_output_active());
    int ok = 1;
    if (!strcmp(argv[1], "replay") && argc > 2)
        ok = replay(argv[2], argc > 3 && !strcmp(argv[3], "paced"));
    else if (!strcmp(argv[1], "burst") && argc > 2)
        numbered(0, strtoul(argv[2], NULL, 10), 0);
    else if (!strcmp(argv[1], "passes") && argc > 3)
        passes(strtoul(argv[2], NULL, 10), argv[3], argc > 4 ? strtoul(argv[4], NULL, 10) : 0);
    else if (!strcmp(argv[1], "six") && argc > 2 && sound_output_channels() == 6)
        six(strtoul(argv[2], NULL, 10));
    else if (!strcmp(argv[1], "gap")) {
        enum { burst_frames = 100 * frames_per_ms };
        numbered(0, burst_frames, 0);
        sleep_us(300000);
        numbered(burst_frames, burst_frames, 0);
    } else
        ok = 0;
    report_writes();
    if (stopped)
        printf("STOPPED\n");
    sound_output_close();
    if (wait_ms)
        sleep_us(wait_ms * 1000);
    printf("DONE\n");
    return ok ? 0 : 2;
}
