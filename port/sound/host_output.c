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
#include "../runtime/host_faults.h" /* port_host_fault_stack */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The queue holds 200 ms unless HALO2_PORT_SOUND_QUEUE_MS asks for 40 to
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
   leaves no gap. The least is four of the device clock's 10 ms blocks: a
   queue that holds fewer has the thread's next wake come after the queue
   is full whenever a busy host holds the thread up a little (a minute of
   blocks every 10 ms, at a load near 120, from a device on the host's
   clock: 10 ms dropped a fifth of the frames, 20 ms 0.7%, 30 ms up to
   0.15%, 40 ms none in about twenty runs). A setting that is not a whole
   number of milliseconds gives the default, and one outside the limits
   the nearer limit; either is said once on standard error. */
enum { default_queue_ms = 200, least_queue_ms = 40, most_queue_ms = 10000 };
/* The default is measured for the whole game, not only for these outputs'
   tests: the device keeps up through it in the first campaign level on a
   busy host (on Linux 1,500 s and twice 1,800 s with no dry spell; the
   Windows build under Wine 1,300 s and 1,500 s with none, and twice
   1,500 s with one dry spell of 1 or 2 ms, the output's thread held up
   58 or 64 ms, while the test's stand-in device, 15 parts in a million
   fast until it was fixed, had already taken 14 to 20 ms of the lead), so
   a script that starts the game may leave
   HALO2_PORT_SOUND_QUEUE_MS unset where it finds whole_game_queue_ms here
   (the window's demo script looks for this name), and the output takes
   its default. */
enum { whole_game_queue_ms = default_queue_ms };
/* A hold is looked at again this often (in microseconds), so a burst that
   came during it ends it. */
enum { hold_check_us = 10000 };
/* A queue that stayed empty this much longer than the host's reserve lasts
   (in microseconds) has let the host run dry. */
enum { idle_margin_us = 10000 };
/* Closing waits this long for the thread beyond the sound still queued. */
enum { close_grace_ms = 2000 };

/* Following the device's own clock. A sound card plays by a clock of its
   own, a little fast or slow against the host's (tens of parts in a
   million are usual, a few thousand are seen), so the queue drains or
   fills at that rate: through the default 200 ms, a device a thousand
   parts in a million off would run dry, or have the oldest frames skipped,
   about every 100 s. The thread watches the level, what is queued plus
   what the host still holds (as far as the output can tell), averaged
   over windows of 5 s of the frames it hands on (four leads, when that is
   longer); the first window after the host starts, or after the queue
   held its frames back for the lead again (it had run empty) or skipped
   its oldest frames, gives the level to keep. When two windows running
   find the level moved the same way by more than a quarter of the lead (and
   at least one host write), the thread leaves out single frames (the
   level grew: the device plays slow) or repeats them (it fell: the device
   plays fast), spread through its writes and at most two in each, at a
   rate of a tenth of the distance beyond an eighth of the lead each second,
   until the level is back within an eighth. A device that keeps the
   host's clock never moves the level that far, so the host gets every
   frame as the mixer made it. HALO2_PORT_SOUND_FOLLOW=0 turns it off.
   Through a queue shorter than about 80 ms the host's own buffer holds
   most of the level, and a device that plays fast takes it down to where
   the host runs dry now and then; each dry spell gives the level back (the
   device waits), so the level hardly moves and the drift shows only as
   short underruns there, which following cannot see. */
enum { follow_window_frames = 5 * sound_output_rate, follow_most_per_write = 2 };
static const double follow_gain = 0.1; /* frames a second for each frame of distance */
struct follow {
    int settled;            /* the level to keep is known */
    double level;           /* that level, in frames */
    double sum;             /* this window's levels, added up */
    unsigned long samples;  /* how many */
    unsigned long frames;   /* the frames handed on in this window */
    int strikes;            /* windows running beyond the start: + the level grew, - it fell */
    int active;
    double rate;            /* frames left out (+) or repeated (-) for each frame handed on */
    double owed;            /* left out (+) or repeated (-) still to come */
};
static int follow_on;
static int skipped; /* the oldest frames gave way: the level starts again */
static unsigned long left_out, repeated;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;   /* frames, the close or an output, for the thread */
static pthread_cond_t ended = PTHREAD_COND_INITIALIZER;  /* the thread is done with its output */
static const struct sound_host *host;
static pthread_t thread;
static int thread_started;
static unsigned outputs; /* outputs started; the thread serves each in turn */
static int16_t *ring;
static unsigned width = 2; /* samples a frame: the output's channels, set at its start */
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
    skipped = 1;
}

static void follow_restart(struct follow *f)
{
    memset(f, 0, sizeof(*f));
}

/* The end of a window: its mean level is the level to keep, or is held
   against it (under the lock). */
static void follow_window(struct follow *f)
{
    double start = lead / 4.0 > sound_host_period ? lead / 4.0 : sound_host_period;
    double level = f->sum / f->samples;
    f->sum = 0;
    f->samples = f->frames = 0;
    if (!f->settled) {
        f->level = level;
        f->settled = 1;
        return;
    }
    double off = level - f->level, distance = off < 0 ? -off : off;
    if (!f->active) {
        int way = distance <= start ? 0 : off > 0 ? 1 : -1;
        if (!way || (way > 0) != (f->strikes > 0))
            f->strikes = way;
        else
            f->strikes += way;
        f->active = f->strikes >= 2 || f->strikes <= -2;
    } else if (distance < start / 2) {
        f->active = f->strikes = 0;
        f->owed = 0;
    }
    f->rate = f->active ? (off > 0 ? 1 : -1) * (distance - start / 2) * follow_gain / sound_output_rate : 0;
}

/* Takes in frames from the head of the queue into chunk as out frames:
   the same, or with in - out of them left out, or out - in repeated,
   spread evenly through them (under the lock). in is more than the
   frames changed. */
static void gather(int16_t *chunk, unsigned in, unsigned out)
{
    int16_t from[sound_output_most * (sound_host_period + follow_most_per_write)];
    int16_t *to = in == out ? chunk : from;
    unsigned part = capacity - first < in ? capacity - first : in;
    memcpy(to, ring + width * first, part * width * sizeof(*ring));
    memcpy(to + width * part, ring, (in - part) * width * sizeof(*ring));
    first = (first + in) % capacity;
    count -= in;
    if (in == out)
        return;
    unsigned changes = in > out ? in - out : out - in, next = 1, at = in / (changes + 1), made = 0;
    for (unsigned i = 0; i < in; ++i) {
        int here = next <= changes && i == at;
        if (here)
            at = ++next * in / (changes + 1);
        if (here && in > out)
            continue;
        for (int times = here ? 2 : 1; times; --times, ++made)
            memcpy(chunk + width * made, from + width * i, width * sizeof(*chunk));
    }
    if (in > out)
        add(&left_out, changes);
    else
        add(&repeated, changes);
}

void sound_host_underrun(void)
{
    pthread_mutex_lock(&lock);
    add(&underruns, 1);
    pthread_mutex_unlock(&lock);
}

/* A device that went and comes again (host_output.h). A line for each, at
   most lost_said_most in a process, so a device that comes and goes all
   evening does not fill the log. */
enum { again_us = 1000000, lost_said_most = 8 };
static uint64_t asked_us; /* when a device was last asked for */
static unsigned lost_said;

static void say_device(const char *output, const char *text)
{
    if (lost_said < lost_said_most)
        fprintf(stderr, "sound: %s output: %s%s\n", output, text,
                lost_said + 1 == lost_said_most ? " (more of this is not said)" : "");
    ++lost_said;
}

void sound_host_device_lost(const char *output)
{
    asked_us = monotonic_us();
    say_device(output, "the sound device stopped, looking for one every second");
}

int sound_host_device_due(void)
{
    uint64_t now = monotonic_us();
    if (now - asked_us < again_us)
        return 0;
    asked_us = now;
    return 1;
}

void sound_host_device_back(const char *output)
{
    say_device(output, "a sound device is there, playing on it");
}

/* One output (under the lock, which it gives up while it calls the host):
   whatever is queued goes to the host in writes of at most ten
   milliseconds, oldest first, once the oldest frame is the lead old.
   After the close it plays what is left at once, then says it is done. */
static void serve(void)
{
    int16_t chunk[sound_output_most * sound_host_period];
    unsigned long streamed = 0; /* frames since the host's reserve last ran out */
    unsigned long dry_us = frames_us(host->reserve) + idle_margin_us;
    unsigned long lead_us = frames_us(lead);
    unsigned long window = 4ul * lead > follow_window_frames ? 4ul * lead : follow_window_frames;
    int holding = 1; /* the host is dry: the next frames wait for the lead */
    const struct sound_host *output = host; /* the same until the close is done */
    struct follow follow;
    follow_restart(&follow);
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
            follow_restart(&follow);
        }
        if (skipped) {
            /* the oldest frames gave way: the level starts again (a host
               that ran dry while it was fed, its thread or write held up,
               keeps its level: no frame was lost, and the device is only
               behind by the time it was dry) */
            skipped = 0;
            follow_restart(&follow);
        }
        /* this write's frames: as queued, or with frames left out (change
           above 0) or repeated (below 0) */
        unsigned frames = count < sound_host_period ? count : sound_host_period;
        int change = 0;
        if (follow.active) {
            follow.owed += follow.rate * frames;
            if (follow.owed > 2 * follow_most_per_write)
                follow.owed = 2 * follow_most_per_write;
            if (follow.owed < -2 * follow_most_per_write)
                follow.owed = -2 * follow_most_per_write;
            change = follow.owed >= follow_most_per_write ? follow_most_per_write
                   : follow.owed <= -follow_most_per_write ? -follow_most_per_write
                   : (int)follow.owed;
            unsigned most = (unsigned)(sound_host_period + change), changes = change < 0 ? -change : change;
            unsigned in = count < most ? count : most;
            if (change && in > changes) {
                follow.owed -= change;
                frames = in - change;
            } else {
                change = 0;
            }
        }
        gather(chunk, frames + change, frames);
        pthread_mutex_unlock(&lock);
        int ok = output->play(chunk, frames);
        unsigned host_has = ok == 1 && follow_on && output->holding ? output->holding() : 0;
        pthread_mutex_lock(&lock);
        if (!ok) {
            failed = 1;
            break;
        }
        if (ok == sound_host_lost) {
            /* nothing plays: the lead is held back for the next device */
            streamed = 0;
            holding = 1;
            continue;
        }
        add(&streamed, frames);
        if (follow_on && host_has != sound_host_unknown && !closing) {
            follow.sum += (double)count + host_has;
            ++follow.samples;
            follow.frames += frames;
            if (follow.frames >= window)
                follow_window(&follow);
        }
    }
    finished = 1;
    pthread_cond_broadcast(&ended);
}

/* The thread: each output in turn, waiting in between. It never ends.
   It takes the runtime's alternate signal stack first (Linux), so a stack
   overflow on it, in a host library's write for one, is reported and not
   only ends the run. */
static void *feed(void *unused)
{
    unsigned served = 0;
    (void)unused;
    port_host_fault_stack();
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
static int queue_write(const int16_t *samples, unsigned frames)
{
    pthread_mutex_lock(&lock);
    int ok = !failed;
    if (ok && frames) {
        if (frames > capacity - count) {
            /* Too much: the newest lead's worth stays. */
            if (frames >= lead) {
                drop_oldest(count);
                add(&dropped, frames - lead);
                samples += width * (frames - lead);
                frames = lead;
            } else {
                drop_oldest(count + frames - lead);
            }
        }
        unsigned end = (first + count) % capacity;
        unsigned part = capacity - end < frames ? capacity - end : frames;
        memcpy(ring + width * end, samples, part * width * sizeof(*ring));
        memcpy(ring, samples + width * part, (frames - part) * width * sizeof(*ring));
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
    unsigned long lost = underruns, gone = dropped, out = left_out, again = repeated;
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
    if (out || again)
        fprintf(stderr, "sound: %s output: followed the device's clock: %lu frames left out, %lu repeated\n",
                output->name, out, again);
}

/* The queue's length in milliseconds (HALO2_PORT_SOUND_QUEUE_MS's note):
   digits only, a value past the most kept past it as it is read. */
static long queue_setting(void)
{
    static int told;
    const char *text = getenv("HALO2_PORT_SOUND_QUEUE_MS"), *digit = text;
    if (!text || !*text)
        return default_queue_ms;
    long ms = 0;
    for (; *digit >= '0' && *digit <= '9'; ++digit)
        ms = ms > most_queue_ms ? ms : ms * 10 + (*digit - '0');
    int number = digit != text && !*digit;
    long used = !number ? default_queue_ms
              : ms < least_queue_ms ? least_queue_ms : ms > most_queue_ms ? most_queue_ms : ms;
    if ((used != ms || !number) && !told) {
        fprintf(stderr, "sound: HALO2_PORT_SOUND_QUEUE_MS=%.40s is not a whole number of milliseconds from %d "
                "to %d, using %ld\n", text, least_queue_ms, most_queue_ms, used);
        told = 1;
    }
    return used;
}

const struct sound_sink *sound_host_start(const struct sound_host *output)
{
    static const struct sound_sink sink = {queue_write, queue_close};
    const char *follow = getenv("HALO2_PORT_SOUND_FOLLOW");
    long ms = queue_setting();
    unsigned samples = sound_output_channels();
    int16_t *queue = malloc((size_t)(ms * sound_output_rate / 1000) * samples * sizeof(*ring));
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
            width = samples;
            host = output;
            first = count = 0;
            newest_us = 0;
            closing = failed = finished = starved = 0;
            underruns = dropped = left_out = repeated = 0;
            skipped = 0;
            follow_on = !(follow && !strcmp(follow, "0"));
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
