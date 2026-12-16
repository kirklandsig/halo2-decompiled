/* The bounded queue between the mixer and a host sound output, and the
   thread that feeds the host from it, so the mixer never waits for a host
   device and the game's sound clock stays the host clock. The thread is
   started with the first output and stays for the rest of the process,
   waiting between outputs: under Wine a process that ends while one of
   its threads is ending is now and then ended with a fault of Wine's own
   (2 runs in 1,200 of the sound test's Windows burst on a busy host, when
   the thread ended at each close), and a thread that waits does not. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The queue holds 200 ms unless HALO2_PORT_SOUND_QUEUE_MS asks for 10 to
   10000, and the host plays half of that (the lead) behind the mixer: the
   thread holds the first frames back until the oldest of them is the lead
   old, and holds them back again after the host has run dry, so a pause of
   the mixer shorter than the lead (the game renders its sound once a frame,
   in one piece) reaches the host with no gap. The other half takes frames
   brought ahead of the clock and a host that plays slower than it. When
   the mixer brings more than fits, the oldest frames give way down to the
   lead, so the host is never further behind than the setting, and after
   one skip it is back at the lead. A pause of the mixer longer than the
   lead leaves the host dry for the difference only: the mixer then renders
   the whole pause at once, in blocks, and the hold ends as soon as a lead's
   worth of it is in (its frames were due long before they came), so the
   host is then as far behind as the pause was, and a pause as long again
   leaves no gap. */
enum { default_queue_ms = 200, least_queue_ms = 10, most_queue_ms = 10000 };
/* A hold is looked at again this often (in microseconds), so a burst that
   came during it ends it. */
enum { hold_check_us = 10000 };
/* A queue that stayed empty this much longer than the host's reserve lasts
   (in microseconds) has let the host run dry. */
enum { idle_margin_us = 10000 };
/* Closing waits this long for the thread beyond the sound still queued. */
enum { close_grace_ms = 2000 };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;   /* frames, the close or an output, for the thread */
static pthread_cond_t ended = PTHREAD_COND_INITIALIZER;  /* the thread is done with its output */
static const struct sound_host *host;
static pthread_t thread;
static int thread_started;
static unsigned outputs; /* outputs started; the thread serves each in turn */
static int16_t *ring;
static unsigned capacity, first, count;
static unsigned lead;      /* frames the host plays behind the mixer */
static uint64_t newest_us; /* when the newest queued frame came */
static int closing, failed, finished, abandoned;
static int starved; /* the thread waits for frames: the next write wakes it */
static unsigned long underruns, dropped;

/* Microseconds, so no time needs a 64-bit division. */
static uint64_t monotonic_us(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000u + (unsigned long)(now.tv_nsec / 1000);
}

static void add(unsigned long *counter, unsigned long amount)
{
    *counter = amount > ~0ul - *counter ? ~0ul : *counter + amount;
}

/* The time a number of frames lasts, in microseconds. */
static unsigned long frames_us(unsigned long frames)
{
    enum { per_ms = sound_output_rate / 1000 };
    return frames / per_ms * 1000 + frames % per_ms * 1000 / per_ms;
}

/* The real-time deadline a wait on a condition takes. */
static struct timespec after_us(unsigned long us)
{
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += us / 1000000;
    deadline.tv_nsec += (long)(us % 1000000) * 1000;
    if (deadline.tv_nsec >= 1000000000) {
        deadline.tv_nsec -= 1000000000;
        ++deadline.tv_sec;
    }
    return deadline;
}

/* How long ago the oldest queued frame was due: the mixer renders up to
   the present, so the newest frame was due when it came, and the frames
   before it, one after another, before that. */
static unsigned long oldest_age_us(void)
{
    uint64_t since = monotonic_us() - newest_us;
    return (since > 1000000000u ? 1000000000ul : (unsigned long)since) + frames_us(count);
}

/* The oldest queued frames give way (under the lock). */
static void drop_oldest(unsigned frames)
{
    first = (first + frames) % capacity;
    count -= frames;
    add(&dropped, frames);
}

void sound_host_underrun(void)
{
    pthread_mutex_lock(&lock);
    add(&underruns, 1);
    pthread_mutex_unlock(&lock);
}

/* One output (under the lock, which it gives up while it calls the host):
   whatever is queued goes to the host in writes of at most ten
   milliseconds, oldest first, once the oldest frame is the lead old.
   After the close it plays what is left at once, then says it is done. */
static void serve(void)
{
    int16_t chunk[2 * sound_host_period];
    unsigned long streamed = 0; /* frames since the host's reserve last ran out */
    unsigned long dry_us = frames_us(host->reserve) + idle_margin_us;
    unsigned long lead_us = frames_us(lead);
    int holding = 1; /* the host is dry: the next frames wait for the lead */
    const struct sound_host *output = host; /* the same until the close is done */
    for (;;) {
        uint64_t idle = count ? 0 : monotonic_us();
        while (!count && !closing) {
            starved = 1;
            pthread_cond_wait(&wake, &lock);
            starved = 0;
        }
        if (!count)
            break;
        if (idle && monotonic_us() - idle > dry_us) {
            /* The host has played all it held. An output whose host does
               not tell has the queue count the underrun. */
            if (output->held && streamed >= output->held)
                add(&underruns, 1);
            streamed = 0;
            holding = 1;
        }
        if (holding && !closing) {
            /* The age is only an estimate while the mixer is still writing
               a burst (each block looks new as it comes), so the wait is
               looked at again every hold_check_us. The mixer's writes do
               not wake the thread, so they never wait for it; the close
               cuts the wait short. */
            unsigned long age = oldest_age_us();
            if (age < lead_us) {
                unsigned long wait = lead_us - age;
                struct timespec deadline = after_us(wait < hold_check_us ? wait : hold_check_us);
                pthread_cond_timedwait(&wake, &lock, &deadline);
                continue;
            }
            holding = 0;
        }
        unsigned frames = count < sound_host_period ? count : sound_host_period;
        unsigned part = capacity - first < frames ? capacity - first : frames;
        memcpy(chunk, ring + 2 * first, part * 2 * sizeof(*ring));
        memcpy(chunk + 2 * part, ring, (frames - part) * 2 * sizeof(*ring));
        first = (first + frames) % capacity;
        count -= frames;
        pthread_mutex_unlock(&lock);
        int ok = output->play(chunk, frames);
        pthread_mutex_lock(&lock);
        if (!ok) {
            failed = 1;
            break;
        }
        add(&streamed, frames);
    }
    finished = 1;
    pthread_cond_broadcast(&ended);
}

/* The thread: each output in turn, waiting in between. It never ends. */
static void *feed(void *unused)
{
    unsigned served = 0;
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (served == outputs)
            pthread_cond_wait(&wake, &lock);
        served = outputs;
        serve();
    }
    return NULL;
}

/* The mixer's write: a copy into the queue under a short lock. */
static int queue_write(const int16_t *stereo, unsigned frames)
{
    pthread_mutex_lock(&lock);
    int ok = !failed;
    if (ok && frames) {
        if (frames > capacity - count) {
            /* Too much: the newest lead's worth stays. */
            if (frames >= lead) {
                drop_oldest(count);
                add(&dropped, frames - lead);
                stereo += 2 * (frames - lead);
                frames = lead;
            } else {
                drop_oldest(count + frames - lead);
            }
        }
        unsigned end = (first + count) % capacity;
        unsigned part = capacity - end < frames ? capacity - end : frames;
        memcpy(ring + 2 * end, stereo, part * 2 * sizeof(*ring));
        memcpy(ring, stereo + 2 * part, (frames - part) * 2 * sizeof(*ring));
        count += frames;
        newest_us = monotonic_us();
        if (starved)
            pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

/* The end of a run: the thread plays what is queued and goes back to
   waiting, the host plays what it holds and is released, and the counts
   are reported if any is not zero. A thread stuck in its host is left
   behind after the grace time, and no later output starts. */
static void queue_close(void)
{
    pthread_mutex_lock(&lock);
    closing = 1;
    pthread_cond_broadcast(&wake);
    struct timespec deadline = after_us(close_grace_ms * 1000ul + frames_us(count));
    while (!finished && pthread_cond_timedwait(&ended, &lock, &deadline) != ETIMEDOUT)
        ;
    int done = finished, played = !failed;
    unsigned long lost = underruns, gone = dropped;
    const struct sound_host *output = host;
    int16_t *queued = ring;
    if (done) {
        ring = NULL;
        host = NULL;
    } else {
        abandoned = 1;
    }
    pthread_mutex_unlock(&lock);
    if (done) {
        output->finish(played);
        free(queued);
    } else {
        fprintf(stderr, "sound: %s output did not finish, left behind\n", output->name);
    }
    if (lost || gone)
        fprintf(stderr, "sound: %s output: %lu underruns, %lu frames dropped\n", output->name, lost, gone);
}

const struct sound_sink *sound_host_start(const struct sound_host *output)
{
    static const struct sound_sink sink = {queue_write, queue_close};
    const char *setting = getenv("HALO2_PORT_SOUND_QUEUE_MS");
    long ms = setting && *setting ? strtol(setting, NULL, 10) : default_queue_ms;
    if (ms < least_queue_ms) ms = least_queue_ms;
    if (ms > most_queue_ms) ms = most_queue_ms;
    int16_t *queue = malloc((size_t)(ms * sound_output_rate / 1000) * 2 * sizeof(*ring));
    pthread_mutex_lock(&lock);
    int started = 0;
    if (queue && !abandoned && !host) {
        if (!thread_started && !pthread_create(&thread, NULL, feed, NULL)) {
            pthread_detach(thread);
            thread_started = 1;
        }
        if (thread_started) {
            capacity = (unsigned)(ms * sound_output_rate / 1000);
            lead = capacity / 2;
            ring = queue;
            host = output;
            first = count = 0;
            newest_us = 0;
            closing = failed = finished = starved = 0;
            underruns = dropped = 0;
            ++outputs;
            pthread_cond_broadcast(&wake);
            started = 1;
        }
    }
    pthread_mutex_unlock(&lock);
    if (started)
        return &sink;
    free(queue);
    output->finish(0);
    return NULL;
}
