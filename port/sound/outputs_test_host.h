/* Simulates playback and device failures for test.py without a sound card
   or a server. The three libraries share this code: outputs_test_alsa.c,
   outputs_test_pulse.c and, for Windows, outputs_test_wave.c.

   Start with setup, which runs each time the output opens. It reads the
   settings for the recording, the pace, failed writes and the held write, and
   resets the playback clock. SOUND_STAND_IN_LOSE is read once for each load of
   the library. The other settings are read by the calls that use them.
   Each write that schedules playback calls take to set the time when the
   last frame finishes. A stuck Windows device accepts blocks without
   scheduling them. ahead uses the finish time and the PC's clock to count
   the frames still to play.

   The settings come from the environment.

   SOUND_STAND_IN_RECORD=FILE   the frames taken go there as raw 16-bit words,
       the calls to FILE.calls, one a line, and the steps of the question for
       the speakers to FILE.speakers. A write that comes after the device has
       played everything is a line too. On Windows a pause can log the gap
       before the write. The line says "underrun" (the kernel library's) or
       "dry", with how long the device had nothing, the frames it took before,
       how long since the write before, and the most it held in hand after any
       of the last ten writes. All times are in microseconds.
       The gap and the peak reserve help distinguish a delayed writer
       from an output that keeps too little sound queued.
   SOUND_STAND_IN_APPEND=1      each device opened adds to the recording and call log
       Each close line gives the frame count for that device.
   SOUND_STAND_IN_DELAY_MS=N    it says that each sound is heard N ms after it
       has played it, as a wireless headset's is
   SOUND_STAND_IN_SLOW=N        plays N times slower
   SOUND_STAND_IN_PPM=N         plays N parts per million faster. Negative values
       slow playback. Values outside -99999 through 99999 count as zero.
   SOUND_STAND_IN_REFUSE=alsa, pulse or wave refuses the device; six (alsa and
       wave) only a format of more than two channels
   SOUND_STAND_IN_FAIL_AFTER=N  every write after the first N fails; 0: none;
       all: every write
   SOUND_STAND_IN_HOLD=N:MS     the write after the first N is held up so long
   SOUND_STAND_IN_STALL=WHAT:MS a call takes so much longer: the device's open
       (open), and in the Linux libraries the question for the speakers (ask)
       or the last sound's wait (drain); several with commas between
   SOUND_STAND_IN_LOSE=N:MS:HOW simulates one device loss lasting MS milliseconds.
       The write, stuck and shape modes trigger the loss on the write after
       the first N. The other modes start with the device unavailable.
       During the loss, attempts to open the device fail except in the
       shape and halfway modes. HOW selects the behavior.
         write    the next write fails, as on a card that was pulled out;
         stuck    (wave) writes are taken and nothing plays any more. Reset,
                  unprepare and close fail. The device writes a pattern into
                  the retained blocks and marks them done after the next device
                  can open, exposing premature reuse or release.
         shape    (kernel library) the device opens again at once, but refuses
                  its format until the time has gone by;
         absent   there is none from the start;
         taken    (wave) the same, with the answer for a device of another program's;
         halfway  (wave) the same, but it opens and then refuses to be held still
   SOUND_STAND_IN_LOST          20 digits, all 0 from the test: until when there
       is no device, in microseconds on the monotonic clock. The stand-in writes
       over these digits in the environment itself. The Linux outputs let their
       library go with the device, and this file's memory with it, so the time
       is kept here
   SOUND_STAND_IN_SPEAKERS      what the host says of its speakers. The server:
       its sink's channel map ("1,2,3,7,5,6"), fail to refuse the connection,
       never to give no answer. The kernel library: the device's fewest and
       most channels and the maps it offers ("2-8/3,4/3,4,5,6,7,8"), or fail.
       Windows: the mix format's channels and its hexadecimal mask ("6:3f"),
       none for no default device, or fail. Unset, a stereo host.
       FILE.speakers gets the steps only when this is set. Each step is
       appended by itself, with or without SOUND_STAND_IN_APPEND, so the log
       survives a library unload between the query and playback. */
#ifndef PORT_SOUND_OUTPUTS_TEST_HOST_H
#define PORT_SOUND_OUTPUTS_TEST_HOST_H

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../runtime/monotonic.h"

enum { rate = 48000, max_speaker_positions = 8 };
/* A frame's bytes, from the device's open: the stereo pair's 4 unless it
   asks for six channels. */
static unsigned frame_bytes = 4;

static FILE *frames_file, *calls_file;
static unsigned slow;
/* SOUND_STAND_IN_PPM, and the part of a microsecond carried from one
   write's time to the next. Rounding down each write can make the device
   run fast. At zero PPM a full 480-frame block takes exactly 10,000
   microseconds at normal speed. */
static long ppm;
static double carry_us;
/* The frames given a time to play and those times added up, listed at the
   close ("pace", frames and microseconds) so a test can see the pace kept
   to the microsecond. */
static unsigned long paced_frames;
static double paced_us;
static unsigned long fail_after, writes, taken;
static int fail_all;
static uint64_t play_end; /* when everything taken will have played, in microseconds */
static int started;
/* A paused device (the wave calls') plays nothing and keeps its place:
   what it takes then plays from the restart on. */
static int paused;
static uint64_t paused_at;
/* When the output's previous write came (0: none yet), and what the device
   held in hand after each of its last writes, in microseconds. */
static uint64_t last_write;
enum { in_hand_writes = 10 };
static unsigned long in_hand[in_hand_writes];
static unsigned in_hand_next;
/* Listed at the close ("least"): the least left to play at an unpaused
   write after the first second of sound, in microseconds (how near it was
   to running dry), and the smallest write before the last since this device opened. */
static unsigned long least_left;
static unsigned least_written, last_written;
/* SOUND_STAND_IN_HOLD: the write after hold_after is held hold_ms. */
static unsigned long hold_after, hold_ms, writes_seen;

/* One sleep for as long as a number of frames plays at the device's pace
   (under Wine a run of short sleeps lasts far longer than their sum). */
static void sleep_frames(unsigned long frames)
{
    unsigned long us = ppm ? (unsigned long)(frames * 1e6 * slow / (rate * (1 + ppm * 1e-6)))
                           : frames * 1000 / (rate / 1000) * slow;
    const struct timespec pause = {(time_t)(us / 1000000), (long)(us % 1000000) * 1000 + 1000};
    nanosleep(&pause, NULL);
}

static void note(const char *text)
{
    if (calls_file) {
        fwrite(text, 1, strlen(text), calls_file);
        fwrite("\n", 1, 1, calls_file);
        fflush(calls_file);
    }
}

static void setup(void)
{
    const char *record = getenv("SOUND_STAND_IN_RECORD");
    frame_bytes = 4;
    const char *factor = getenv("SOUND_STAND_IN_SLOW");
    const char *fail = getenv("SOUND_STAND_IN_FAIL_AFTER");
    const char *hold = getenv("SOUND_STAND_IN_HOLD");
    const char *pace = getenv("SOUND_STAND_IN_PPM");
    const char *append = getenv("SOUND_STAND_IN_APPEND");
    if (record && *record && !frames_file) {
        char name[1024];
        int adding = append && !strcmp(append, "1");
        frames_file = fopen(record, adding ? "ab" : "wb");
        snprintf(name, sizeof(name), "%s.calls", record);
        calls_file = fopen(name, adding ? "a" : "w");
    }
    slow = factor && atoi(factor) > 0 ? (unsigned)atoi(factor) : 1;
    ppm = pace ? strtol(pace, NULL, 10) : 0;
    if (ppm <= -100000 || ppm >= 100000)
        ppm = 0;
    carry_us = 0;
    paced_frames = 0;
    paced_us = 0;
    fail_after = fail ? strtoul(fail, NULL, 10) : 0;
    fail_all = fail && !strcmp(fail, "all");
    writes = taken = 0;
    play_end = 0;
    started = 0;
    last_write = 0;
    memset(in_hand, 0, sizeof(in_hand));
    in_hand_next = 0;
    least_left = ~0ul;
    least_written = last_written = ~0u;
    hold_after = hold_ms = writes_seen = 0;
    if (hold && *hold) {
        char *end;
        hold_after = strtoul(hold, &end, 10);
        hold_ms = *end == ':' ? strtoul(end + 1, NULL, 10) : 0;
    }
}

/* Sleeps MS milliseconds in one call. Under Wine a sleep of one millisecond
   can last a few, so many short ones would take too long. */
static void sleep_ms(unsigned long ms)
{
    const struct timespec pause = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000};
    nanosleep(&pause, NULL);
}

/* SOUND_STAND_IN_HOLD's one held write (on the output's thread). */
static void held_up(void)
{
    if (hold_ms && ++writes_seen == hold_after + 1) {
        char line[64];
        snprintf(line, sizeof(line), "hold %lu %lu", hold_ms, taken);
        note(line);
        sleep_ms(hold_ms);
    }
}

/* Sleeps for the specified number of milliseconds for each entry in
   SOUND_STAND_IN_STALL whose name matches WHAT. */
static void stall(const char *what)
{
    size_t length = strlen(what);
    for (const char *at = getenv("SOUND_STAND_IN_STALL"); at; at = strchr(at, ',')) {
        at += *at == ',';
        if (!strncmp(at, what, length) && at[length] == ':')
            sleep_ms(strtoul(at + length + 1, NULL, 10));
    }
}

static int refused(const char *kind)
{
    const char *refuse = getenv("SOUND_STAND_IN_REFUSE");
    return refuse && !strcmp(refuse, kind);
}

/* SOUND_STAND_IN_SPEAKERS, or NULL when unset. */
static const char *speakers_setting(void)
{
    const char *setting = getenv("SOUND_STAND_IN_SPEAKERS");
    return setting && *setting ? setting : NULL;
}

/* Appends TEXT, one step of the speaker query, to FILE.speakers. Does nothing
   unless SOUND_STAND_IN_SPEAKERS and SOUND_STAND_IN_RECORD are set. */
static void log_speaker_step(const char *text)
{
    const char *record = getenv("SOUND_STAND_IN_RECORD");
    char name[1024];
    if (!speakers_setting() || !record || !*record)
        return;
    snprintf(name, sizeof(name), "%s.speakers", record);
    FILE *file = fopen(name, "a");
    if (file) {
        fprintf(file, "%s\n", text);
        fclose(file);
    }
}

/* Reads up to max_speaker_positions comma-separated positions into OUT and returns the count. */
static inline unsigned numbers(const char *text, unsigned *out)
{
    unsigned count = 0;
    while (text && *text && count < max_speaker_positions) {
        char *end;
        out[count++] = (unsigned)strtoul(text, &end, 10);
        if (end == text)
            return count - 1;
        text = *end == ',' ? end + 1 : NULL;
    }
    return count;
}

static int failing(void)
{
    return fail_all || (fail_after && ++writes > fail_after);
}

static void finish(const char *what)
{
    char line[96];
    if (paced_frames) {
        snprintf(line, sizeof(line), "pace %lu %.0f", paced_frames, paced_us);
        note(line);
    }
    if (least_left != ~0ul) {
        snprintf(line, sizeof(line), "least %lu %u", least_left, least_written);
        note(line);
    }
    snprintf(line, sizeof(line), "%s %lu", what, taken);
    note(line);
    if (frames_file)
        fclose(frames_file);
    if (calls_file)
        fclose(calls_file);
    frames_file = calls_file = NULL;
}

/* These settings simulate one device loss per run (SOUND_STAND_IN_LOSE above).
   gone says the device is lost. gone_until gives its return time in
   microseconds. It stays set after recovery so lost_now cannot trigger
   another loss. */
enum { lose_none, lose_write, lose_stuck, lose_absent };
enum { deadline_digits = 20 };
static int lose_how, lose_read, lose_taken, lose_halfway, lose_shape, gone, stuck;
static unsigned long lose_after, lose_ms, lose_writes;
static uint64_t gone_until;

static char *saved_deadline_text(void)
{
    char *place = getenv("SOUND_STAND_IN_LOST");
    return place && strlen(place) == deadline_digits ? place : NULL;
}

/* Returns the time until which the device is lost, as an earlier load of this
   library saved it in SOUND_STAND_IN_LOST, or 0 if none is saved. It reads the
   digits by hand because the Windows build's headers have no call that reads
   a 64-bit number. */
static uint64_t lost_before(void)
{
    const char *place = saved_deadline_text();
    uint64_t time = 0;
    while (place && *place >= '0' && *place <= '9')
        time = time * 10 + (uint64_t)(*place++ - '0');
    return time;
}

/* Sets the device's return time to lose_ms from now. Also writes it over the
   digits of SOUND_STAND_IN_LOST in the environment, if they are there, so a
   reload can resume the same wait. */
static void save_loss_deadline(void)
{
    gone_until = port_monotonic_us() + (uint64_t)lose_ms * 1000;
    char *place = saved_deadline_text();
    if (place)
        snprintf(place, deadline_digits + 1, "%0*llu", deadline_digits, (unsigned long long)gone_until);
}

/* Read the loss settings once per library load and resume any wait saved by the previous load. */
static void read_loss_setting(void)
{
    const char *setting = getenv("SOUND_STAND_IN_LOSE");
    char *end;
    if (lose_read)
        return;
    lose_read = 1;
    gone_until = lost_before();
    if (gone_until)
        gone = 1;
    if (!setting || !*setting)
        return;
    lose_after = strtoul(setting, &end, 10);
    lose_ms = *end == ':' ? strtoul(end + 1, &end, 10) : 0;
    if (*end != ':')
        return;
    const char *how = end + 1;
    lose_taken = !strcmp(how, "taken");
    lose_halfway = !strcmp(how, "halfway");
    lose_shape = !strcmp(how, "shape");
    if (!strcmp(how, "write") || lose_shape)
        lose_how = lose_write;
    else if (!strcmp(how, "stuck"))
        lose_how = lose_stuck;
    else
        lose_how = lose_absent;
    if (lose_how == lose_absent && !gone) {
        gone = 1;
        save_loss_deadline();
    }
}

/* Counts writes until the device fails and returns 1 if it is lost.
   The device stays lost here even after the deadline. On the next
   attempt to open or configure it, still_gone checks the deadline. */
static int lost_now(void)
{
    if (!gone && (lose_how == lose_write || lose_how == lose_stuck) && !gone_until && lose_writes++ >= lose_after) {
        char line[64];
        gone = 1;
        stuck = lose_how == lose_stuck;
        save_loss_deadline();
        snprintf(line, sizeof(line), "gone %lu", taken);
        note(line);
    }
    return gone;
}

/* Returns whether the simulated device is still lost. */
static int still_gone(void)
{
    read_loss_setting();
    if (gone && port_monotonic_us() >= gone_until)
        gone = stuck = 0;
    return gone;
}

/* Estimates how many frames remain if playback continues at the device's
   pace. Counts at most one minute of playback. Uses the current time
   even when the device is paused. */
static unsigned long ahead(void)
{
    uint64_t now = port_monotonic_us();
    enum { minute_us = 60 * 1000000 };
    unsigned long left = play_end > now + minute_us ? minute_us : play_end > now ? (unsigned long)(play_end - now) : 0;
    if (ppm)
        return (unsigned long)(left * (rate * (1 + ppm * 1e-6)) / 1e6 / slow);
    return left / slow * (rate / 1000) / 1000;
}

/* SOUND_STAND_IN_DELAY_MS, 0 when unset. */
static inline unsigned long headset_ms(void)
{
    const char *setting = getenv("SOUND_STAND_IN_DELAY_MS");
    return setting ? strtoul(setting, NULL, 10) : 0;
}

/* Returns the playback time of these frames in whole microseconds.
   Carries the fraction into the next call and adds the frames and
   whole microseconds to the totals reported at close. */
static unsigned long play_us(unsigned long frames)
{
    double us = frames * 1e6 * slow / (rate * (1 + ppm * 1e-6)) + carry_us;
    unsigned long whole = (unsigned long)us;
    carry_us = us - whole;
    paced_frames += frames;
    paced_us += whole;
    return whole;
}

/* Caps logged durations at the same value on 32-bit and 64-bit hosts. */
static unsigned long logged_us(uint64_t duration)
{
    const unsigned long max_logged_us = 4000000000ul;
    return duration > max_logged_us ? max_logged_us : (unsigned long)duration;
}

/* Returns 1 and logs WHAT if playback has started, the device is running
   and the last frame's finish time has passed. Returns 0 otherwise.
   The log gives the time without sound, the number of frames taken,
   the time since the last write and the most playback time left after
   any of the last ten writes. Times are in microseconds. */
static int ran_dry(const char *what)
{
    uint64_t now = port_monotonic_us();
    if (!started || paused || now <= play_end)
        return 0;
    char line[128];
    uint64_t dry = now - play_end, gap = last_write ? now - last_write : 0;
    unsigned long most = 0;
    for (unsigned i = 0; i < in_hand_writes; ++i)
        most = in_hand[i] > most ? in_hand[i] : most;
    snprintf(line, sizeof(line), "%s %lu %lu %lu %lu", what, logged_us(dry), taken, logged_us(gap), most);
    note(line);
    return 1;
}

/* Schedules the frames after those already taken and records them if
   DATA is nonnull and the recording file is open.
   With ROOM zero it takes the frames at once. Otherwise it sleeps until
   the frames fit in the buffer or the buffer is empty.
   In a minute of steady playback this costs the output thread about
   100 wakeups per second, compared with 750 when it polls every millisecond. */
static void take(const void *data, unsigned frames, unsigned long room)
{
    unsigned long unplayed;
    while (room && (unplayed = ahead()) != 0 && unplayed + frames > room)
        sleep_frames(unplayed + frames - room);
    uint64_t now = paused ? paused_at : port_monotonic_us();
    uint64_t left = play_end > now ? play_end - now : 0;
    if (taken >= rate && !paused && left < least_left)
        least_left = (unsigned long)left;
    if (last_written < least_written)
        least_written = last_written;
    last_written = frames;
    play_end = now + left + play_us(frames);
    started = 1;
    taken += frames;
    /* a paused device holds all it took; a playing one what is still to play */
    uint64_t held_us = play_end - now;
    in_hand[in_hand_next] = logged_us(held_us);
    in_hand_next = (in_hand_next + 1) % in_hand_writes;
    last_write = paused ? port_monotonic_us() : now;
    if (frames_file && data)
        fwrite(data, frame_bytes, frames, frames_file);
}

static inline void drained(void)
{
    unsigned long unplayed;
    while ((unplayed = ahead()) != 0)
        sleep_frames(unplayed);
}

#endif
