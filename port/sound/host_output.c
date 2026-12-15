/* The bounded queue between the mixer and a host sound output, and the
   thread that feeds the host from it, so the mixer never waits for a host
   device and the game's sound clock stays the host clock. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The queue holds 200 ms unless HALO2_PORT_SOUND_QUEUE_MS asks for 10 to
   2000. When the mixer brings more than fits, the oldest frames give way,
   so the host never falls further behind the mixer than that. */
enum { default_queue_ms = 200, least_queue_ms = 10, most_queue_ms = 2000 };
/* An idle queue counts an underrun only when it stayed empty this much
   longer than the host's own reserve lasts (in microseconds). */
enum { idle_margin_us = 10000 };
/* Closing waits this long for the thread beyond the sound still queued. */
enum { close_grace_ms = 2000 };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;   /* frames or the close, for the thread */
static pthread_cond_t ended = PTHREAD_COND_INITIALIZER;  /* the thread is done */
static const struct sound_host *host;
static pthread_t thread;
static int16_t *ring;
static unsigned capacity, first, count;
static int closing, failed, finished, abandoned;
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

void sound_host_underrun(void)
{
    pthread_mutex_lock(&lock);
    add(&underruns, 1);
    pthread_mutex_unlock(&lock);
}

/* The thread: whatever is queued goes to the host in writes of at most
   ten milliseconds, oldest first. The lock is never held while the host
   is called. After the close it plays what is left, then ends. */
static void *feed(void *unused)
{
    int16_t chunk[2 * sound_host_period];
    unsigned long streamed = 0; /* frames since the host's reserve last ran out */
    unsigned long reserve_us = host->held / (sound_output_rate / 1000) * 1000 + idle_margin_us;
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        uint64_t idle = count ? 0 : monotonic_us();
        while (!count && !closing)
            pthread_cond_wait(&wake, &lock);
        if (!count)
            break;
        if (idle && host->held && streamed >= host->held && monotonic_us() - idle > reserve_us) {
            add(&underruns, 1);
            streamed = 0;
        }
        unsigned frames = count < sound_host_period ? count : sound_host_period;
        unsigned part = capacity - first < frames ? capacity - first : frames;
        memcpy(chunk, ring + 2 * first, part * 2 * sizeof(*ring));
        memcpy(chunk + 2 * part, ring, (frames - part) * 2 * sizeof(*ring));
        first = (first + frames) % capacity;
        count -= frames;
        pthread_mutex_unlock(&lock);
        int ok = host->play(chunk, frames);
        pthread_mutex_lock(&lock);
        if (!ok) {
            failed = 1;
            break;
        }
        add(&streamed, frames);
    }
    finished = 1;
    pthread_cond_broadcast(&ended);
    pthread_mutex_unlock(&lock);
    return NULL;
}

/* The mixer's write: a copy into the queue under a short lock. */
static int queue_write(const int16_t *stereo, unsigned frames)
{
    pthread_mutex_lock(&lock);
    int ok = !failed;
    if (ok && frames) {
        if (frames > capacity) {
            add(&dropped, frames - capacity);
            stereo += 2 * (frames - capacity);
            frames = capacity;
        }
        if (frames > capacity - count) {
            unsigned excess = frames - (capacity - count);
            first = (first + excess) % capacity;
            count -= excess;
            add(&dropped, excess);
        }
        unsigned end = (first + count) % capacity;
        unsigned part = capacity - end < frames ? capacity - end : frames;
        memcpy(ring + 2 * end, stereo, part * 2 * sizeof(*ring));
        memcpy(ring, stereo + 2 * part, (frames - part) * 2 * sizeof(*ring));
        count += frames;
        pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

/* The end of a run: the thread plays what is queued, the host plays what
   it holds and is released, and the counts are reported if any is not
   zero. A thread stuck in its host is left behind after the grace time. */
static void queue_close(void)
{
    struct timespec deadline;
    pthread_mutex_lock(&lock);
    closing = 1;
    pthread_cond_signal(&wake);
    unsigned long wait_ms = close_grace_ms + (unsigned long)count * 1000 / sound_output_rate;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += wait_ms / 1000;
    deadline.tv_nsec += (long)(wait_ms % 1000) * 1000000;
    if (deadline.tv_nsec >= 1000000000) {
        deadline.tv_nsec -= 1000000000;
        ++deadline.tv_sec;
    }
    while (!finished && pthread_cond_timedwait(&ended, &lock, &deadline) != ETIMEDOUT)
        ;
    int done = finished, played = !failed;
    unsigned long lost = underruns, gone = dropped;
    const struct sound_host *output = host;
    pthread_mutex_unlock(&lock);
    if (done) {
        pthread_join(thread, NULL);
        output->finish(played);
        free(ring);
    } else {
        abandoned = 1;
        pthread_detach(thread);
        fprintf(stderr, "sound: %s output did not finish, left behind\n", output->name);
    }
    if (lost || gone)
        fprintf(stderr, "sound: %s output: %lu underruns, %lu frames dropped\n", output->name, lost, gone);
    if (done) {
        ring = NULL;
        host = NULL;
    }
}

const struct sound_sink *sound_host_start(const struct sound_host *output)
{
    static const struct sound_sink sink = {queue_write, queue_close};
    const char *setting = getenv("HALO2_PORT_SOUND_QUEUE_MS");
    long ms = setting && *setting ? strtol(setting, NULL, 10) : default_queue_ms;
    if (ms < least_queue_ms) ms = least_queue_ms;
    if (ms > most_queue_ms) ms = most_queue_ms;
    if (!abandoned) {
        capacity = (unsigned)(ms * sound_output_rate / 1000);
        ring = malloc((size_t)capacity * 2 * sizeof(*ring));
        host = output;
        first = count = 0;
        closing = failed = finished = 0;
        underruns = dropped = 0;
        if (ring && !pthread_create(&thread, NULL, feed, NULL))
            return &sink;
        free(ring);
        ring = NULL;
        host = NULL;
    }
    output->finish(0);
    return NULL;
}
