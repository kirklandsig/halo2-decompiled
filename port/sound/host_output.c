/* The mixer fills a bounded queue without waiting for the device. One
   thread opens the host, feeds it and tries again after a loss. It waits
   between outputs to avoid a thread exit racing process exit under Wine. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include "urgent.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../runtime/host_settings.h"
#include "../runtime/monotonic.h"

/* Half the queue absorbs pauses in the mixer. The other half takes early
   frames and lets a slower host fall behind. On overflow discard the
   oldest frames down to the usual lead. */
enum { default_queue_ms = 200, least_queue_ms = 40, most_queue_ms = 10000 };
/* demo.py looks for this name to leave the queue at its game default. */
enum { whole_game_queue_ms = default_queue_ms };
/* A hold is looked at again this often (in microseconds), so a burst that
   came during it, or the close, ends it. */
enum { hold_check_us = 10000 };
/* A queue that stayed empty this much longer than the host's reserve lasts
   (in microseconds) has let the host run dry. */
enum { idle_margin_us = 10000 };
/* Closing waits this long for the thread beyond the sound still to play
   (the wave output gives a block that does not come back 2 s itself). */
enum { close_grace_ms = 3000 };
/* The game waits this long for a host's answer and its open together, and
   then goes on in silence until the host has opened. */
enum { call_patience_ms = 5000 };
/* One look of these waits counts for at most this long, however long it
   lasted: a PC that slept, or a program that was held, in the middle of one
   (Windows's steady clock counts the sleep) has not used it up. */
enum { look_ms = 50 };
/* A host that failed is tried again this often. */
enum { reopen_ms = 1000 };

/* Follow the card's clock by watching how much sound waits in the queue
   and in the host. Persistent drift calls for dropping or repeating a few
   frames. A jump in the host alone can mean a switch to a device with a
   different delay. In that case move the target with it. */
enum { follow_window_frames = 5 * sound_output_rate, follow_most_per_write = 2 };
static const double follow_gain = 0.1; /* frames a second for each frame of distance */
static const double follow_jump = 1.5;
struct follow {
    int settled;            /* the level to keep is known */
    double level;           /* that level, in frames */
    double queued, held;    /* this window's levels, added up: the queue's part and the host's */
    unsigned long samples;  /* how many */
    unsigned long frames;   /* the frames handed on in this window */
    int strikes;            /* windows running beyond the start: + the level grew, - it fell */
    int active;
    double rate;            /* frames left out (+) or repeated (-) for each frame handed on */
    double owed;            /* left out (+) or repeated (-) still to come */
    struct follow_parts { double queued, held; } past[2]; /* the last two windows' means, the older first */
    int known;              /* how many of them there are */
    int moved;              /* the device's own delay changed: the next window says to what */
    double before;          /* the host's part before that */
};
static int follow_on;
static int skipped; /* the oldest frames gave way: the level starts again */
static unsigned long left_out, repeated;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER; /* frames, the close, an output or a call, for the thread */
static const struct sound_host *host; /* the output the thread serves, until its close */
static int (*open_again)(void);       /* opens its host again after a failure, when it can be */
static pthread_t thread;
static int thread_started;
static unsigned outputs; /* outputs started; the thread serves each in turn */
static int16_t *ring;
static unsigned width = 2; /* samples a frame: the output's channels, set at its start */
static unsigned capacity, first, count;
static unsigned lead;      /* frames the host plays behind the mixer */
static uint64_t newest_us; /* when the newest queued frame came */
static int closing, failed, finished;
static void (*call)(const char *); /* a call for the thread to make, until it has come back */
static const char *call_name;
static int answered;       /* it has */
static int left;           /* the thread was given up on in a host's call: what it holds is its own to give back */
static int late;           /* the game went on before the call came back: its queue is there and waits for a host */
static int starved; /* the thread waits for frames: the next write wakes it */
/* How far the host plays behind the mixer (sound_host_behind), in frames. The
   thread looks after each write a host takes; the mean moves a part of the
   way to each look, so one write that came late does not show in it, and is
   at a new device's own delay about two seconds after a change of devices. */
enum { behind_parts = 50 };
static double behind;
static unsigned long underruns, dropped, stops;

/* Microseconds, so no time needs a 64-bit division. */
static uint64_t monotonic_us(void)
{
    struct timespec now = port_monotonic_time();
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

/* A short sleep with the lock given up. The waits here are made of these,
   timed on the monotonic clock: a wait on a condition ends by the wall
   clock, so one the user set back in the middle held the sound, or the
   close, for as long as it was set back. */
static void rest(unsigned long us)
{
    const struct timespec pause = {0, (long)us * 1000};
    pthread_mutex_unlock(&lock);
    nanosleep(&pause, NULL);
    pthread_mutex_lock(&lock);
}

/* Until the thread sets DONE, US at most: whether it did (under the lock). */
static int wait_for(const int *done, unsigned long us)
{
    uint64_t before = monotonic_us();
    for (unsigned long waited = 0; !*done && waited < us;) {
        rest(1000);
        uint64_t now = monotonic_us();
        waited += now - before < look_ms * 1000 ? (unsigned long)(now - before) : look_ms * 1000ul;
        before = now;
    }
    return *done;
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
    double jump = follow_jump * f->frames * follow_most_per_write / sound_host_period;
    struct follow_parts now = {f->queued / f->samples, f->held / f->samples};
    double level = now.queued + now.held;
    f->queued = f->held = 0;
    f->samples = f->frames = 0;
    if (f->moved) {
        f->level += now.held - f->before;
        f->moved = f->known = 0;
    } else if (f->known) {
        const struct follow_parts *then = &f->past[2 - f->known];
        double by = fabs(now.held - then->held);
        if (by > jump && fabs(now.queued - then->queued) < by / 2) {
            f->before = then->held;
            f->moved = 1;
            return;
        }
    }
    f->past[0] = f->past[1];
    f->past[1] = now;
    f->known += f->known < 2;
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
    /* Copy the runs between changes. For a repeat, both runs include
       the chosen frame. For a skip, neither does. */
    unsigned changes = in > out ? in - out : out - in, start = 0, made = 0;
    for (unsigned i = 1; i <= changes; ++i) {
        unsigned at = i * in / (changes + 1);
        unsigned run = at - start + (in < out);
        memcpy(chunk + width * made, from + width * start, run * width * sizeof(*chunk));
        made += run;
        start = at + (in > out);
    }
    memcpy(chunk + width * made, from + width * start, (in - start) * width * sizeof(*chunk));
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

/* After a write, with what the host then held (under the lock): the frame
   that is heard now was the mixer's newest as long ago as it takes to play
   what is queued and what the host holds, and as the newest frame is old. */
static void look_behind(unsigned host_has)
{
    double age = (monotonic_us() - newest_us) * (sound_output_rate / 1e6);
    behind += (count + host_has + age - behind) / behind_parts;
}

unsigned sound_host_behind(void)
{
    pthread_mutex_lock(&lock);
    unsigned frames = host || late ? (unsigned)(behind + 0.5) : 0;
    pthread_mutex_unlock(&lock);
    return frames;
}

/* The host failed a write: its device went away, or its server ended, or
   none opened yet (an output whose library is here starts all the same,
   and waits); or it
   opened after the game had stopped waiting for it. The output is closed
   and opened again, every reopen_ms until the host takes it, so the game
   has its sound back when the host does; the queue takes the mixer's
   frames meanwhile and keeps the newest. The open goes by the channels the
   queue has: a host that opened late did it with its own answer, which the
   game no longer goes by. 0 when the close came first, or for an output
   that cannot be opened again: the mixer's next write then ends it (under
   the lock, given up for the host's calls). */
static int reopen(const struct sound_host *output)
{
    int opened = 0;
    failed = !open_again;
    pthread_mutex_unlock(&lock);
    output->finish(0);
    pthread_mutex_lock(&lock);
    while (!opened && !failed && !closing) {
        for (unsigned waited = 0; waited < reopen_ms * 1000 && !closing; waited += hold_check_us)
            rest(hold_check_us);
        if (!closing) {
            pthread_mutex_unlock(&lock);
            opened = sound_output_channels() == width && open_again() > 0;
            pthread_mutex_lock(&lock);
        }
    }
    return opened;
}

/* A burst still coming from the mixer can fill the lead before the wait
   ends. Recheck its age after at most hold_check_us. */
static int lead_ready(unsigned long lead_us)
{
    unsigned long age = oldest_age_us();
    if (age >= lead_us)
        return 1;
    unsigned long wait = lead_us - age;
    rest(wait < hold_check_us ? wait : hold_check_us);
    return 0;
}

/* Positive change skips frames, negative change repeats them. */
static unsigned prepare_chunk(struct follow *follow, int16_t *chunk)
{
    unsigned frames = count < sound_host_period ? count : sound_host_period;
    int change = 0;
    if (follow->active) {
        follow->owed += follow->rate * frames;
        if (follow->owed > 2 * follow_most_per_write)
            follow->owed = 2 * follow_most_per_write;
        if (follow->owed < -2 * follow_most_per_write)
            follow->owed = -2 * follow_most_per_write;
        change = follow->owed >= follow_most_per_write ? follow_most_per_write
               : follow->owed <= -follow_most_per_write ? -follow_most_per_write
               : (int)follow->owed;
        unsigned most = (unsigned)(sound_host_period + change), changes = change < 0 ? -change : change;
        unsigned in = count < most ? count : most;
        if (change && in > changes) {
            follow->owed -= change;
            frames = in - change;
        } else {
            change = 0;
        }
    }
    gather(chunk, frames + change, frames);
    return frames;
}

enum silence_notice { no_loss, silent, recovered };

/* Keep the lock off the host calls. Report the first loss and recovery,
   including a device that opens after the game stops waiting for it. */
static int write_chunk(const struct sound_host *output, const int16_t *chunk, unsigned frames,
                       enum silence_notice *silence, unsigned *host_has)
{
    pthread_mutex_unlock(&lock);
#ifdef PORT_APP
    port_app_output_begin();
#endif
    int ok = output->play(chunk, frames), first_loss = !ok && open_again && *silence == no_loss;
#ifdef PORT_APP
    port_app_output_end();
#endif
    if (first_loss) {
        fprintf(stderr, "sound: %s output: no sound device now, silence until one opens. Plug in or switch on "
                "speakers or headphones: the sound comes by itself\n", output->name);
        *silence = silent;
    } else if (ok && *silence == silent) {
        fprintf(stderr, "sound: %s output: a sound device opened, playing on it\n", output->name);
        *silence = stops ? recovered : no_loss;
    }
    *host_has = ok && output->holding ? output->holding() : 0;
    pthread_mutex_lock(&lock);
    return ok;
}

/* One output as it is served. */
struct serving {
    const struct sound_host *output; /* the same until the close is done, but for a wait that ends with another
                                        output's host (sound_host_change) */
    enum silence_notice silence;     /* what was said of a time without sound */
    unsigned long streamed;          /* frames since the host's reserve last ran out */
    int holding;                     /* the host is dry: the next frames wait for the lead */
    struct follow follow;
};

static int reopen_served(struct serving *now)
{
    int open = reopen(now->output);
    now->output = host;
    return open;
}

/* Wait for the mixer's next frames. 0 when the close came and nothing is left
   to play. A host that has played all it held meanwhile is dry: where it does
   not tell so itself, the queue counts the underrun. */
static int wait_for_frames(struct serving *now)
{
    uint64_t idle = count ? 0 : monotonic_us();
    while (!count && !closing) {
        starved = 1;
        pthread_cond_wait(&wake, &lock);
        starved = 0;
    }
    if (!count || left)
        return 0;
    if (idle && monotonic_us() - idle > frames_us(now->output->reserve) + idle_margin_us) {
        if (now->output->held && now->streamed >= now->output->held)
            add(&underruns, 1);
        now->streamed = 0;
        now->holding = 1;
    }
    return 1;
}

/* What was queued here and held by the host after a write, for the clock's
   next window. */
static void follow_sample(struct follow *follow, unsigned frames, unsigned host_has)
{
    follow->queued += count;
    follow->held += host_has;
    ++follow->samples;
    follow->frames += frames;
    if (follow->frames >= (4ul * lead > follow_window_frames ? 4ul * lead : follow_window_frames))
        follow_window(follow);
}

/* Serve one output under the queue lock. On close, drain without waiting
   for the lead and let the device finish the frames it has taken. */
static void serve(void)
{
    int16_t chunk[sound_output_most * sound_host_period];
    unsigned long lead_us = frames_us(lead);
    struct serving now = {.output = host, .silence = late ? silent : no_loss, .holding = 1};
    int open = !late;
    late = 0;
    if (!open) /* a host that opened late is opened once more */
        open = reopen_served(&now);
    follow_restart(&now.follow);
    while (open && wait_for_frames(&now)) {
        if (now.holding && !closing) {
            if (!lead_ready(lead_us))
                continue;
            now.holding = 0;
            follow_restart(&now.follow);
        }
        if (skipped) {
            /* the oldest frames gave way: the level starts again (a host
               that ran dry while it was fed, its thread or write held up,
               keeps its level: no frame was lost, and the device is only
               behind by the time it was dry) */
            skipped = 0;
            follow_restart(&now.follow);
        }
        unsigned frames = prepare_chunk(&now.follow, chunk);
        unsigned host_has;
        if (!write_chunk(now.output, chunk, frames, &now.silence, &host_has)) {
            add(&stops, 1);
            open = reopen_served(&now);
            now.streamed = 0;
            now.holding = 1;
            continue;
        }
        add(&now.streamed, frames);
        if (closing)
            continue;
        look_behind(now.output->holding && host_has != sound_host_unknown ? host_has : now.output->reserve);
        if (follow_on && host_has != sound_host_unknown)
            follow_sample(&now.follow, frames, host_has);
    }
    if (open) {
        int played = !left;
        pthread_mutex_unlock(&lock);
        now.output->finish(played);
        pthread_mutex_lock(&lock);
    }
    finished = 1;
}

/* The output is over (under the lock): the next one can start. */
static void clear_output(void)
{
    free(ring);
    ring = NULL;
    host = NULL;
}

/* The thread: each call into a host and each output in turn, waiting in
   between. It never ends. A host's call that it was given up on in may
   come back later: it then gives back what it holds, and is there again.
   It takes the runtime's alternate signal stack first (Linux), so a stack
   overflow on it, in a host library's write for one, is reported and not
   only ends the run. */
static void *feed(void *unused)
{
    unsigned served = 0;
    (void)unused;
    port_host_fault_stack();
    sound_thread_first(sound_card_priority);
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!call && served == outputs)
            pthread_cond_wait(&wake, &lock);
        if (call) {
            void (*function)(const char *) = call;
            const char *name = call_name;
            pthread_mutex_unlock(&lock);
            function(name);
            pthread_mutex_lock(&lock);
            call = NULL;
            answered = 1;
            closing |= left; /* nobody took the output it opened */
            if (late && !host) { /* it opened none: the mixer's next write ends the queue */
                late = 0;
                failed = finished = 1;
            }
        }
        if (served != outputs) {
            served = outputs;
            serve();
        }
        if (left) {
            clear_output();
            left = 0;
        }
    }
    return NULL;
}

/* Started once, at the first call or output (under the lock). */
static int thread_runs(void)
{
    if (!thread_started && !pthread_create(&thread, NULL, feed, NULL)) {
        pthread_detach(thread);
        thread_started = 1;
    }
    return thread_started;
}

/* Accept only decimal digits. Stop accumulating once the value exceeds
   the maximum, but check every remaining character. */
static long queue_setting(void)
{
    static int told;
    const char *text = port_setting("HALO2_PORT_SOUND_QUEUE_MS"), *digit = text;
    if (!text)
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

/* An empty queue for frames of so many samples (under the lock); 0
   without the memory for it. */
static int make_queue(unsigned samples)
{
    int follow = !port_setting_off("HALO2_PORT_SOUND_FOLLOW");
    long ms = queue_setting();
    capacity = (unsigned)(ms * sound_output_rate / 1000);
    lead = capacity / 2;
    width = samples;
    ring = malloc((size_t)capacity * samples * sizeof(*ring));
    first = count = 0;
    newest_us = 0;
    behind = lead;
    closing = failed = finished = starved = 0;
    underruns = dropped = left_out = repeated = stops = 0;
    skipped = 0;
    follow_on = follow;
    return ring != NULL;
}

static int queue_write(const int16_t *samples, unsigned frames);
static void queue_close(void);
static const struct sound_sink queue = {queue_write, queue_close};

int sound_host_call(void (*function)(const char *), const char *name, unsigned channels,
                    const struct sound_sink **later)
{
    pthread_mutex_lock(&lock);
    int came = 0;
    *later = NULL;
    if (!left && !host && thread_runs()) {
        call = function;
        call_name = name;
        answered = 0;
        pthread_cond_signal(&wake);
        came = wait_for(&answered, call_patience_ms * 1000ul);
        if (!came) {
            late = make_queue(channels);
            left = !late;
            if (late)
                *later = &queue;
        }
    }
    pthread_mutex_unlock(&lock);
    return came;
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

/* The end of a run: the thread plays what is queued, lets the host play
   what it holds, releases it and goes back to waiting, and the counts are
   reported if any is not zero. A thread stuck in its host is left behind
   after the grace time: no output starts until it has come back. */
static void queue_close(void)
{
    pthread_mutex_lock(&lock);
    const char *name = host ? host->name : NULL;
    closing = 1;
    pthread_cond_signal(&wake);
    /* (a call still out has nothing of this queue's to play: not waited for) */
    int done = name ? wait_for(&finished, close_grace_ms * 1000ul + frames_us(count + host->reserve)) : finished;
    unsigned long lost = underruns, gone = dropped, out = left_out, again = repeated, stopped = stops;
    if (done || !name)
        clear_output();
    left = !done;
    late = 0;
    pthread_mutex_unlock(&lock);
    if (!name)
        return;
    if (!done)
        fprintf(stderr, "sound: %s output did not finish, left behind\n", name);
    if (lost || gone)
        fprintf(stderr, "sound: %s output: %lu underruns, %lu frames dropped\n", name, lost, gone);
    if (out || again)
        fprintf(stderr, "sound: %s output: followed the device's clock: %lu frames left out, %lu repeated\n",
                name, out, again);
    if (stopped > 1)
        fprintf(stderr, "sound: %s output: the host stopped %lu times\n", name, stopped);
}

const struct sound_sink *sound_host_start(const struct sound_host *output)
{
    return sound_host_start_reopening(output, NULL);
}

const struct sound_sink *sound_host_start_reopening(const struct sound_host *output, int (*again)(void))
{
    pthread_mutex_lock(&lock);
    /* (late: the queue is there, and the mixer writes to it) */
    int started = !left && !host && (late || (thread_runs() && make_queue(sound_output_channels())));
    if (started) {
        host = output;
        open_again = again;
        ++outputs;
        pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
    if (started)
        return &queue;
    output->finish(0);
    return NULL;
}

void sound_host_change(const struct sound_host *output, int (*again)(void))
{
    pthread_mutex_lock(&lock);
    host = output;
    open_again = again;
    pthread_mutex_unlock(&lock);
}
