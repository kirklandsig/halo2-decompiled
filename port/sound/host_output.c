/* Passes sound from the mixer to the host through a bounded queue.
   Start at queue_write for the mixer, which never waits for the device.
   On the writer thread, feed handles calls and starts serve for each
   output. serve sends frames and retries after a loss.
   See sound_host_call for an open that takes too long.
   The thread waits between outputs to avoid a thread exit racing
   process exit under Wine. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include "clock_follow.h"
#include "urgent.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */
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
/* demo_sound.py looks for this name to leave the queue at its game default. */
enum { whole_game_queue_ms = default_queue_ms };
/* In a hold the thread keeps the queued frames back until the oldest is as
   late as the lead. It looks again this often (in microseconds), so a burst
   that fills the lead, or the close, ends it. The wait before a lost
   host is tried again looks for the close as often. */
enum { hold_check_us = 10000 };
/* Assume the host ran dry if the wait for a full period exceeded
   the duration of its reserve by this margin (in microseconds). */
enum { idle_margin_us = 10000 };
/* Leave room to add the queue duration even with a 32-bit unsigned long. */
enum { max_frame_age_us = 1000000000 };
/* After a stall or overflow, catch_up looks at the queue every
   CATCH_UP_WRITES writes, CATCH_UP_LOOKS times unless another stall or
   overflow changes the count. ALSA's way to a sound server can say for a
   second after a standstill that it holds nothing, so there are more looks. */
enum { catch_up_writes = 20, catch_up_looks = 10 };
/* Closing waits this long for the thread beyond the sound still to play
   (the wave output gives a block that does not come back 2 s itself). */
enum { close_grace_ms = 3000 };
/* Wait this long for the host call. If it has started an output, keep
   waiting for the answer. Otherwise try to queue sound for later. */
enum { call_patience_ms = 5000 };
/* One look of these waits counts for at most this long, however long it
   lasted: a PC that slept, or a program that was held, in the middle of one
   (Windows's steady clock counts the sleep) has not used it up. */
enum { look_ms = 50 };
/* A host that failed is tried again this often. */
enum { reopen_ms = 1000 };

static int follow_on;
static int frames_gave_way; /* the oldest frames were dropped: following the card's clock has to start anew */
static unsigned long drift_left_out, drift_repeated;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER; /* frames, the close, an output or a call, for the thread */
static const struct sound_host *host; /* the current host, which can change on retry */
static int (*open_again)(void);       /* opens its host again after a failure, when it can be */
static pthread_t thread;
static int thread_started;
static unsigned outputs; /* outputs started; the thread serves each in turn */
static int16_t *ring;
static unsigned width = 2; /* samples a frame: the output's channels, set at its start */
static unsigned capacity, first, count;
static unsigned lead;      /* target delay in frames between mixing and playback */
static uint64_t newest_us; /* when the newest queued frame came */
/* CLOSING: the output is to end. FAILED: no host will take the sound any more, so the
   mixer's next write returns 0. FINISHED: the thread is done with the output. */
static int closing, failed, finished;
static void (*call)(const char *); /* a call for the thread to make, until it has come back */
static const char *call_name;
static int answered;       /* it has */
/* The thread was given up on in a host's call: what it holds is its own to give back. */
static int thread_abandoned;
/* The game went on before the call came back: its queue is there and waits for a host. */
static int open_pending;
static int starved; /* the thread waits for frames: the write that makes a period whole wakes it */
/* How far the host plays behind the mixer (sound_host_behind), in frames. The
   thread looks after each successful write unless the output is closing.
   It ignores an age longer than the queue. The mean moves part of the way
   to each accepted measurement, so one late write has little effect.
   It approaches a new device's delay in about two seconds. */
enum { behind_parts = 50 };
static double behind;
static unsigned long underruns, dropped, stops;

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
   clock, and setting that back in the middle would hold the sound, or the
   close, for as long. */
static void rest(unsigned long us)
{
    const struct timespec pause = {0, (long)us * 1000};
    pthread_mutex_unlock(&lock);
    nanosleep(&pause, NULL);
#ifdef PORT_APP
    port_app_wait();
#endif
    pthread_mutex_lock(&lock);
}

/* Waits for DONE to be set and returns whether it was set, under the lock.
   Each poll counts at most look_ms milliseconds toward the timeout of US microseconds,
   so a sleeping PC need not use up the wait. */
static int wait_for(const int *done, unsigned long us, unsigned long poll_us)
{
    uint64_t before = port_monotonic_us();
    for (unsigned long waited = 0; !*done && waited < us;) {
        rest(poll_us);
        waited += (unsigned long)port_monotonic_spent_us(&before, look_ms * 1000);
    }
    return *done;
}

/* Estimates how long ago the oldest queued frame was due. Treat the
   newest frame as due when it arrives and the frames before it as due
   one after another before that. The mixer can still be catching up. */
static unsigned long oldest_age_us(void)
{
    uint64_t since = port_monotonic_us() - newest_us;
    return (since > max_frame_age_us ? max_frame_age_us : (unsigned long)since) + frames_us(count);
}

/* The oldest queued frames give way (under the lock). */
static void drop_oldest(unsigned frames)
{
    first = (first + frames) % capacity;
    count -= frames;
    add(&dropped, frames);
    frames_gave_way = 1;
}

/* Removes IN frames from the head of the queue and writes OUT frames
   to CHUNK. The caller holds the lock and must supply more input frames
   than the absolute difference between IN and OUT.
   If the counts differ, skip or repeat frames at even intervals. */
static void gather(int16_t *chunk, unsigned in, unsigned out)
{
    int16_t from[sound_output_most_channels * (sound_host_period + follow_most_per_write)];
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
        add(&drift_left_out, changes);
    else
        add(&drift_repeated, changes);
}

void sound_host_underrun(void)
{
    pthread_mutex_lock(&lock);
    add(&underruns, 1);
    pthread_mutex_unlock(&lock);
}

/* Updates the average playback delay after a write, under the lock.
   Add the frames in the queue, the frames the host holds and the age
   of the newest frame in frames. Together they estimate how long ago
   the mixer produced the frame heard now.
   Ignore an age longer than the whole queue. It can mean the program
   stopped or the PC slept. The Windows clock counts sleep, so such
   a delay tells us nothing about the host. */
static void look_behind(unsigned host_has)
{
    uint64_t age_us = port_monotonic_us() - newest_us;
    if (age_us > frames_us(capacity))
        return;
    double age = age_us * (sound_output_rate / 1e6);
    behind += (count + host_has + age - behind) / behind_parts;
}

unsigned sound_host_first_writes(void)
{
    enum { least = 3, most = sound_host_reserve / sound_host_period };
    pthread_mutex_lock(&lock);
    unsigned writes = lead / sound_host_period;
    pthread_mutex_unlock(&lock);
    return writes < least ? least : writes > most ? most : writes;
}

unsigned sound_host_behind(void)
{
    pthread_mutex_lock(&lock);
    unsigned frames = host || open_pending ? (unsigned)(behind + 0.5) : 0;
    pthread_mutex_unlock(&lock);
    return frames;
}

/* Closes the output and opens it again, every reopen_ms until the host
   takes it. That is needed when a write failed (the device went away, or
   the server ended), when no host has opened yet but an output can
   try again, and when one opened after the game had stopped waiting
   for it. The queue takes the mixer's frames
   meanwhile and keeps the newest. The open goes by the channels the queue
   has, and not by a late host's own answer. 0 when the close came first, or
   for an output that cannot be opened again: the mixer's next write then
   ends it (under the lock, given up for the host's calls). */
static int reopen(const struct sound_host *output)
{
    int opened = 0;
    failed = !open_again;
    pthread_mutex_unlock(&lock);
    output->finish(0);
    pthread_mutex_lock(&lock);
    while (!opened && !failed && !wait_for(&closing, reopen_ms * 1000ul, hold_check_us)) {
        pthread_mutex_unlock(&lock);
        opened = sound_output_channels() == width && open_again() > 0;
        pthread_mutex_lock(&lock);
    }
    return opened;
}

/* Returns 1 when the oldest queued frame is at least LEAD_US old.
   Otherwise sleep for at most hold_check_us and return 0 so the caller
   checks again. A burst from the mixer can fill the lead sooner. */
static int lead_ready(unsigned long lead_us)
{
    unsigned long age = oldest_age_us();
    if (age >= lead_us)
        return 1;
    unsigned long wait = lead_us - age;
    rest(wait < hold_check_us ? wait : hold_check_us);
    return 0;
}

/* The next write's frames, at most a host write's, with a few left out or
   repeated where the device's clock asks for it (under the lock). */
static unsigned prepare_chunk(struct clock_follow *follow, int16_t *chunk)
{
    int change = sound_follow_change(follow, count);
    unsigned most = (unsigned)(sound_host_period + change), in = count < most ? count : most;
    gather(chunk, in, in - change);
    return in - change;
}

enum silence_notice { no_loss, silent, recovered };

/* Hands CHUNK to the host, or silence in its place while an app closes the game. Returns 1 if the host takes every frame. */
static int play_chunk(const struct sound_host *output, const int16_t *chunk, unsigned frames)
{
#ifdef PORT_APP
    static const int16_t silence[sound_output_most_channels * sound_host_period];
    port_app_output_begin();
    int ok = output->play(port_app_closing() ? silence : chunk, frames);
    port_app_output_end();
    return ok;
#else
    return output->play(chunk, frames);
#endif
}

/* Writes CHUNK to the host and returns 1 if the host takes every frame.
   HOST_HAS receives the host's count of frames still to play, which may
   be sound_host_unknown. It receives 0 if the write fails or the host
   has no counting function. Release the lock for the host calls.
   Report the first loss and recovery, including a device that opens
   after the game stops waiting for it. */
static int write_chunk(const struct sound_host *output, const int16_t *chunk, unsigned frames,
                       enum silence_notice *silence, unsigned *host_has)
{
    pthread_mutex_unlock(&lock);
    int ok = play_chunk(output, chunk, frames), first_loss = !ok && open_again && *silence == no_loss;
    if (first_loss) {
        sound_tell_where("sound: %s output: no sound device now, silence until one opens. Plug in or switch on "
                         "speakers or headphones: the sound comes by itself\n", output->name);
        *silence = silent;
    } else if (ok && *silence == silent) {
        sound_tell_where("sound: %s output: a sound device opened, playing on it\n", output->name);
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
    unsigned long streamed;          /* frames sent since start, long wait or write failure */
    int holding;                     /* wait for the lead before sending frames unless closing */
    unsigned late;                   /* writes until catch_up's last look after a stall or overflow */
    unsigned least_queued, most_held; /* since the last check, the least in the queue and the most in the host.
                                        Use the reserve when the host gives no count. */
    struct clock_follow follow;
};

/* Tries to reopen the output and returns 1 if it opens.
   Update the host and reset the checks for dropped frames.
   Keep at most the usual lead from the frames that arrive meanwhile,
   since a new device holds nothing. */
static int reopen_served(struct serving *now)
{
    int open = reopen(now->output);
    now->output = host;
    if (count > lead)
        drop_oldest(count - lead);
    frames_gave_way = 0;
    now->late = 0;
    return open;
}

/* Waits for a full period and returns 1 when frames are ready to send.
   On close, send even a partial period. Return 0 when the queue drains
   or the game abandons the thread.
   The mixer can send less than a full period. A stream with an active
   oscillator can split its own block into steps. When a packet needs a
   callback and its pitch varies, the mixer can also end the whole block
   at a step boundary (sound_stream_interval in stream.c). A step lasts
   32 frames. The wave output holds ten writes regardless of their
   length, so full writes give it the most sound to play.
   When the wait ends with frames to send, the queue counts an underrun
   if the wait exceeds the reserve duration by more than 10 ms, it has sent
   at least a reserve since the last reset and the host does not report
   its own underruns. */
static int wait_for_frames(struct serving *now)
{
    uint64_t idle = count >= sound_host_period ? 0 : port_monotonic_us();
    while (count < sound_host_period && !closing) {
        starved = 1;
        pthread_cond_wait(&wake, &lock);
        starved = 0;
    }
    if (!count || thread_abandoned)
        return 0;
    if (idle && port_monotonic_us() - idle > frames_us(now->output->reserve) + idle_margin_us) {
        if (now->output->queue_counts_underruns && now->streamed >= now->output->reserve)
            add(&underruns, 1);
        now->streamed = 0;
        now->holding = 1;
    }
    return 1;
}

/* Drops excess queued frames under the lock once the host plays again.
   Between checks, record the fewest frames in the queue and the most
   frames the host holds, which can be the whole lead. Drop what is
   there beyond the usual lead if it is more than a quarter of the lead.
   A smaller backlog can remain if the level stays within the
   correction threshold in clock_follow.c. */
static void catch_up(struct serving *now, unsigned host_has)
{
    if (!now->late)
        return;
    if (now->late % catch_up_writes == 0) { /* the way to the next look begins */
        now->least_queued = count;
        now->most_held = host_has;
    }
    if (count < now->least_queued)
        now->least_queued = count;
    if (host_has > now->most_held)
        now->most_held = host_has;
    if (--now->late % catch_up_writes)
        return;
    unsigned keep = now->most_held < lead ? lead - now->most_held : 0;
    if (now->least_queued <= keep + lead / 4)
        return;
    drop_oldest(now->least_queued - keep);
    frames_gave_way = 0;
    sound_follow_restart(&now->follow);
}

/* Serve one output under the queue lock. On close, drain without waiting
   for the lead and ask the device to finish unless the thread was abandoned. */
static void serve(void)
{
    int16_t chunk[sound_output_most_channels * sound_host_period];
    unsigned long lead_us = frames_us(lead), stall_us = frames_us(2 * sound_host_period);
    if (stall_us < lead_us / 5)
        stall_us = lead_us / 5;
    struct serving now = {.output = host, .silence = open_pending ? silent : no_loss, .holding = 1};
    int open = !open_pending;
    open_pending = 0;
    if (!open) /* a host that opened late is opened once more */
        open = reopen_served(&now);
    sound_follow_restart(&now.follow);
    while (open && wait_for_frames(&now)) {
        if (now.holding && !closing) {
            if (!lead_ready(lead_us))
                continue;
            now.holding = 0;
            sound_follow_restart(&now.follow);
        }
        if (frames_gave_way) {
            /* the oldest frames gave way: the level starts again (a host
               that ran dry while it was fed, its thread or write held up,
               keeps its level: no frame was lost, and the device is only
               behind by the time it was dry) */
            frames_gave_way = 0;
            now.late = catch_up_writes * catch_up_looks;
            sound_follow_restart(&now.follow);
        }
        unsigned frames = prepare_chunk(&now.follow, chunk);
        unsigned host_has;
        uint64_t began = port_monotonic_us();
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
        unsigned holds = now.output->holding && host_has != sound_host_unknown ? host_has : now.output->reserve;
        look_behind(holds);
        if (follow_on && host_has != sound_host_unknown)
            sound_follow_look(&now.follow, lead, count, host_has, frames);
        /* A card can stall without overflowing the queue. A burst from the
           mixer alone, or two periods together on a long queue, is normal. */
        if (port_monotonic_us() - began >= stall_us)
            now.late = now.late % catch_up_writes + catch_up_writes * catch_up_looks; /* the look under way goes on */
        catch_up(&now, holds);
    }
    if (open) {
        int played = !thread_abandoned;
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

/* Runs host calls and serves outputs one at a time. The thread waits
   between jobs and never exits.
   If a call returns late and the mixer still has a queue, serve handles
   the output it opens. If the call opens nothing, the next mixer write
   ends that queue. If the game abandons the thread, the thread releases
   what it holds when it returns and can take another job.
   On Linux the thread first installs the runtime's alternate signal
   stack. This lets the runtime report a stack overflow, for example
   during a host library's write, before the program ends. */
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
            closing |= thread_abandoned; /* nobody took the output it opened */
            if (open_pending && !host) { /* it opened none: the mixer's next write ends the queue */
                open_pending = 0;
                failed = finished = 1;
            }
        }
        if (served != outputs) {
            served = outputs;
            serve();
        }
        if (thread_abandoned) {
            clear_output();
            thread_abandoned = 0;
        }
    }
    return NULL;
}

/* Starts the writer thread if needed and returns 1 if it is running.
   The caller holds the lock. The first call or output starts the thread. */
static int thread_runs(void)
{
    if (!thread_started && !pthread_create(&thread, NULL, feed, NULL)) {
        pthread_detach(thread);
        thread_started = 1;
    }
    return thread_started;
}

/* Returns the queue length in milliseconds. Use the default for a
   missing or invalid setting. Limit a valid number to the allowed range.
   Accept only decimal digits. Stop accumulating once the value exceeds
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
    underruns = dropped = drift_left_out = drift_repeated = stops = 0;
    frames_gave_way = 0;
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
    if (!thread_abandoned && !host && thread_runs()) {
        call = function;
        call_name = name;
        answered = 0;
        pthread_cond_signal(&wake);
        wait_for(&answered, call_patience_ms * 1000ul, 1000);
        while (host && !answered) /* it has just started an output: the answer is on its way */
            rest(1000);
        came = answered;
        if (!came) {
            open_pending = make_queue(channels);
            thread_abandoned = !open_pending;
            if (open_pending)
                *later = &queue;
        }
    }
    pthread_mutex_unlock(&lock);
    return came;
}

/* Copies the mixer's frames into the queue under a short lock.
   Returns 1 even if overflow forces the queue to discard older frames.
   Returns 0 when the output has failed and the mixer must close it. */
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
        newest_us = port_monotonic_us();
        if (starved && count >= sound_host_period)
            pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

/* Ends a run. The thread drains the queue, asks the host to finish playback,
   releases it and goes back to waiting. An app closing the game sends
   silence instead. With no host yet, discard the queue without waiting
   or reporting counts. Otherwise report nonzero counts, but stops only
   when there is more than one. A thread stuck in
   its host is left behind after the grace time: no output starts until it
   has come back. */
static void queue_close(void)
{
    pthread_mutex_lock(&lock);
    const char *name = host ? host->name : NULL;
    closing = 1;
    pthread_cond_signal(&wake);
    /* (a call still out has nothing of this queue's to play: not waited for) */
    int done = name ? wait_for(&finished, close_grace_ms * 1000ul + frames_us(count + host->reserve), 1000) : finished;
    unsigned long lost = underruns, gone = dropped, out = drift_left_out, again = drift_repeated, stopped = stops;
    if (done || !name)
        clear_output();
    thread_abandoned = !done;
    open_pending = 0;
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

const struct sound_sink *sound_host_start(const struct sound_host *output, int (*again)(void))
{
    pthread_mutex_lock(&lock);
    /* (with an open pending the queue is there, and the mixer writes to it) */
    int started = !thread_abandoned && !host && (open_pending || (thread_runs() && make_queue(sound_output_channels())));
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
