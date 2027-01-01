/* Tests player voices and voice mail for test_threads.py.
   Start at unit() for the "unit" checks of the talkers' mix and queues.
   The checks share one clock and run in the order listed there.
   For "device FILE", start at device(). It records the device on the test clock
   and compares a talker on the left with a game buffer playing the same samples
   on the right, frame by frame. Both modes print PASS or FAIL lines and DONE. */
#include "checks.h"
#include "voice_source.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum {
    most_frames = 60000, ratio = sound_output_rate / sound_voice_rate,
    samples_per_ms = sound_voice_rate / 1000, frames_per_ms = sound_output_rate / 1000,
    block_ms = 20, samples_per_block = block_ms * samples_per_ms, frames_per_block = block_ms * frames_per_ms,
    lead_ms = 120, lead_samples = lead_ms * samples_per_ms, lead_frames = lead_ms * frames_per_ms,
    restart_samples = 60 * samples_per_ms,
    restart_check_frames = restart_samples * ratio + 600, /* include the fading tail and silence after it */
    batches_per_second = 12, frames_per_batch = sound_output_rate / batches_per_second
};

static const DWORD front_left = 0, front_right = 1, center = 2;
static int failures;
static double left[most_frames], right[most_frames];
static struct sound_mix mix;

static void check(const char *name, int pass, const char *detail)
{
    printf("%s test.voice.%s %s\n", pass ? "PASS" : "FAIL", name, detail ? detail : "");
    if (!pass)
        ++failures;
}

/* Known samples: two unrelated sequences. */
static int16_t first_signal(unsigned i) { return (int16_t)((i * 7919u) % 20001u - 10000); }
static int16_t second_signal(unsigned i) { return (int16_t)((i * 104729u) % 16001u - 8000); }

static void fill(int16_t *out, unsigned count, int16_t (*signal)(unsigned))
{
    for (unsigned i = 0; i < count; ++i)
        out[i] = signal(i);
}

/* A sample of what follows a word that broke off: its last 10 ms backwards,
   down to nothing. */
enum { tail_samples = 10 * samples_per_ms };
static int tail_sample(const int16_t *s, unsigned count, unsigned index)
{
    return index < tail_samples ? (int16_t)(s[count - 1 - index] * (int)(tail_samples - index) / (tail_samples + 1)) : 0;
}

/* Expected value of an 8 kHz mono voice at output frame FRAME.
   Interpolate in a straight line, hold the last sample to its end,
   then fade the last 10 ms backwards. A silent ending gives a silent fade. */
static double expected(const int16_t *s, unsigned count, unsigned frame)
{
    uint64_t phase = (uint64_t)frame * sound_voice_rate * rate_scale;
    uint64_t index = phase / frame_unit;
    unsigned fraction = (unsigned)(phase % frame_unit);
    if (index >= count) {
        int a = tail_sample(s, count, (unsigned)index - count), b = tail_sample(s, count, (unsigned)index - count + 1);
        return a + (b - a) * (double)(frame % ratio) / ratio;
    }
    int a = s[index], b = index + 1 < count ? s[index + 1] : a;
    double value = a;
    if (fraction) {
        double share = (double)fraction / frame_unit;
        value += (b - a) * share;
    }
    return value;
}

static void silent_frames(unsigned frames)
{
    sound_voice_mix(NULL, frames);
    sound_device.frame += frames;
}

/* Lets 10 ms pass without output, so that the fades of earlier talks are over,
   then feeds the talker. */
static void talk(unsigned talker, const int16_t *samples, unsigned count)
{
    silent_frames(tail_samples * ratio);
    sound_voice_feed(talker, samples, count);
}

/* Renders frames through the source alone, in the mixer's blocks. */
static void mix_frames(unsigned frames)
{
    unsigned at = 0;
    while (at < frames) {
        unsigned count = frames - at < sound_block_frames ? frames - at : sound_block_frames;
        memset(&mix, 0, sizeof(mix));
        sound_voice_mix(&mix, count);
        for (unsigned i = 0; i < count; ++i) {
            left[at + i] = mix.dry[i].left;
            right[at + i] = mix.dry[i].right;
        }
        sound_device.frame += count;
        at += count;
    }
}

static void route(unsigned talker, unsigned count, const DWORD *bins, const LONG *volumes)
{
    DSMIXBINVOLUMEPAIR pairs[glide_routes];
    DSMIXBINS list = {count, pairs};
    for (unsigned i = 0; i < count; ++i) {
        pairs[i].dwMixBin = bins[i];
        pairs[i].lVolume = volumes ? volumes[i] : 0;
    }
    sound_voice_route(talker, &list);
}

/* Gives the first frame whose error exceeds tolerance * (1 + |want(frame)|),
   or -1 if all frames pass. Zero tolerance requires an exact match. */
static long differs(const double *side, unsigned frames, double (*want)(unsigned), double tolerance)
{
    for (unsigned i = 0; i < frames; ++i) {
        double w = want(i);
        if (tolerance ? fabs(side[i] - w) > tolerance * (1 + fabs(w)) : side[i] != w)
            return (long)i;
    }
    return -1;
}

static const int16_t *signal_a, *signal_b;
static unsigned count_a, count_b, start_a;
static double gain_a = 1;
static double want_a(unsigned f) { return f < start_a ? 0 : gain_a * expected(signal_a, count_a, f - start_a); }
static double want_b(unsigned f) { return expected(signal_b, count_b, f); }
static double want_zero(unsigned f)
{
    (void)f;
    return 0;
}

/* The source and these checks compute the same sums, but a 32-bit build
   may keep either in the x87 unit's wider registers: a last-bit difference
   is allowed. */
static const double close = 1e-9;

static void verdict(const char *name, long at_left, long at_right)
{
    char detail[96];
    snprintf(detail, sizeof(detail), "(first difference: left %ld, right %ld)", at_left, at_right);
    check(name, at_left < 0 && at_right < 0, detail);
}

/* What two speakers get of a list with both front bins, one rear bin (REAR)
   and the center: the root of the squares of a side's front and rear, and
   1/sqrt(2) of the center on each side. */
static void placed_levels(const LONG *volumes, unsigned rear, double out[2])
{
    double level[4];
    for (unsigned i = 0; i < 4; ++i)
        level[i] = pow(10, volumes[i] / 2000.0);
    for (unsigned side = 0; side < 2; ++side)
        out[side] = (rear == 4 + side ? sqrt(level[side] * level[side] + level[2] * level[2]) : level[side]) +
                    0.7071067811865475 * level[3];
}

static char detail_of[128];

enum { tone_amplitude = 9000, tone_hz = 200 };
/* Maximum slope per output frame, with 2 * pi * tone_hz / sound_output_rate rounded up. */
static const double tone_step = tone_amplitude * 0.0262;

/* Gives the unit sine at voice sample I before applying the volume or fade. */
static inline __attribute__((always_inline)) double tone_wave(unsigned i)
{
    return sin(2 * 3.14159265358979 * tone_hz * i / sound_voice_rate);
}

/* Fills one second of continuous tone at the voice engine's sample rate. */
static void fill_tone(int16_t *out)
{
    for (unsigned i = 0; i < sound_voice_rate; ++i)
        out[i] = (int16_t)lrint(tone_amplitude * tone_wave(i));
}

enum { word_samples = 200 * samples_per_ms, pause_samples = 100 * samples_per_ms };

/* Gives sample I of a repeating word and pause. The word is a tone
   that rises from silence and fades back to it. */
static int16_t speech(unsigned i)
{
    double at = i % (word_samples + pause_samples) / (double)word_samples;
    return at >= 1 ? 0 : (int16_t)lrint(tone_amplitude * sin(3.14159265358979 * at) * tone_wave(i));
}

/* Checks that a late talker catches up by trimming pauses without breaking
   words or introducing abrupt steps. The queue starts with 420 ms and gets
   20 ms every 20 ms. After eight seconds it must hold 80 to 120 ms.
   At least 25 words must have been heard by then, each with more than 98 percent
   of its energy. The loudest sample must come near the tone's 9,000, and no step
   may be more than 5 percent steeper than the tone's own.
   A second run starts with a full second of continuous tone to force cuts during speech. */
static void late_talk(void)
{
    static int16_t more[sound_voice_rate];
    enum { queued_samples = word_samples + pause_samples + lead_samples,
           speech_limit = 600 * samples_per_ms + 2 * samples_per_block };
    unsigned at = 0, words = 0, frames_until_word_end = 0;
    double last = 0, steepest = 0, loudest = 0, whole = 0, played = 0, least = 1;
    for (unsigned i = 0; i < word_samples; ++i)
        whole += ratio * pow(speech(i), 2);
    route(12, 1, &front_left, NULL);
    sound_voice_enable(12, 1);
    for (unsigned i = 0; i < queued_samples; ++i)
        more[i] = speech(at++);
    talk(12, more, queued_samples);
    unsigned initial_held = sound_voice_held(12);
    for (unsigned block = 0; block < 8000 / block_ms; ++block) {
        mix_frames(frames_per_block);
        for (unsigned i = 0; i < frames_per_block; ++i) {
            steepest = fmax(steepest, fabs(left[i] - last));
            loudest = fmax(loudest, fabs(left[i]));
            last = left[i];
            if (fabs(left[i]) > 3000)
                frames_until_word_end = 40 * frames_per_ms; /* a word goes on through the tone's own zeros */
            else if (frames_until_word_end && !--frames_until_word_end) {
                ++words;
                least = fmin(least, played / whole);
                played = 0;
            }
            played += left[i] * left[i];
        }
        for (unsigned i = 0; i < samples_per_block; ++i)
            more[i] = speech(at++);
        sound_voice_feed(12, more, samples_per_block);
    }
    unsigned final_held = sound_voice_held(12);
    snprintf(detail_of, sizeof(detail_of),
             "(held %u, then %u; steepest step %.0f, loudest %.0f, %u words, the least whole %.3f)",
             initial_held, final_held, steepest, loudest, words, least);
    check("late_talk_catches_up_in_its_pauses",
          initial_held == queued_samples && final_held <= lead_samples && final_held >= 80 * samples_per_ms, detail_of);
    check("late_talk_keeps_its_words",
          loudest > 8900 && steepest < tone_step * 1.05 && words >= 25 && least > 0.98, detail_of);
    sound_voice_enable(12, 0);
    sound_voice_enable(12, 1);
    fill_tone(more);
    talk(12, more, sound_voice_rate);
    last = steepest = 0;
    for (unsigned block = 0; block < 2000 / block_ms; ++block) {
        mix_frames(frames_per_block);
        for (unsigned i = 0; i < frames_per_block; ++i) {
            steepest = fmax(steepest, fabs(left[i] - last));
            last = left[i];
        }
        sound_voice_feed(12, more, samples_per_block);
    }
    snprintf(detail_of, sizeof(detail_of), "(held %u; steepest step %.0f)", sound_voice_held(12), steepest);
    check("very_late_talk_without_pauses_comes_down",
          sound_voice_held(12) <= speech_limit && steepest < tone_step * 1.5, detail_of);
    sound_voice_enable(12, 0);
}

/* Checks that batches of speech arriving with varying network delays
   cause at most three mid-word breaks, all in the first ten seconds of playback. */
static void late_batches(void)
{
    static int16_t more[sound_voice_rate];
    enum { delay_limit_frames = 100 * frames_per_ms };
    unsigned number = 1, sent = 0, breaks = 0, late_breaks = 0;
    route(13, 1, &front_left, NULL);
    sound_voice_enable(13, 1);
    uint64_t start = sound_device.frame, arrival_frame = 0, send_frame = 0;
    for (unsigned ms = 0; ms < 60000; ms += 5) {
        while (arrival_frame <= sound_device.frame - start) {
            /* Convert output frames to 8 kHz samples and send only whole 20 ms blocks. */
            unsigned upto = (unsigned)(send_frame / frames_per_block * samples_per_block);
            unsigned count = upto - sent;
            for (unsigned i = 0; i < count; ++i)
                more[i] = speech(sent + i);
            if (count)
                sound_voice_feed(13, more, count);
            sent = upto;
            number = number * 1103515245u + 12345u;
            send_frame += frames_per_batch;
            arrival_frame = send_frame + (number >> 16) % delay_limit_frames;
        }
        unsigned held = sound_voice_held(13);
        mix_frames(5 * frames_per_ms);
        if (held && !sound_voice_held(13)) {
            int loud = 0;
            for (unsigned i = 1; i <= samples_per_block; ++i)
                loud |= abs(speech(sent - i)) > 1000;
            breaks += loud;
            late_breaks += loud && ms >= 10000;
        }
    }
    snprintf(detail_of, sizeof(detail_of), "(%u breaks, %u of them after the first ten seconds)", breaks, late_breaks);
    check("late_sends_stop_breaking_a_talk_up", breaks <= 3 && !late_breaks, detail_of);
    sound_voice_enable(13, 0);
}

/* A full game where everybody talks, and the four voices of voice mail:
   each keeps its own samples, side and level, and the mix is their sum. */
static void everybody_talks(void)
{
    enum { tone_samples = 200 * samples_per_ms, check_frames = 50 * frames_per_ms };
    static int16_t level[tone_samples];
    double want_all[2] = {0, 0};
    unsigned wrong = 0;
    silent_frames(2 * sound_output_rate);
    for (unsigned talker = 0; talker < sound_voice_talkers; ++talker) {
        const DWORD side = talker % 2;
        const LONG volume = -100 * (LONG)talker;
        route(talker, 1, &side, &volume);
        sound_voice_enable(talker, 0);
        sound_voice_enable(talker, 1);
        for (unsigned i = 0; i < tone_samples; ++i)
            level[i] = (int16_t)(500 + 100 * talker);
        sound_voice_feed(talker, level, tone_samples);
        want_all[side] += level[0] * pow(10, volume / 2000.0);
    }
    silent_frames(check_frames);
    mix_frames(check_frames);
    for (unsigned i = 0; i < check_frames; ++i)
        wrong += fabs(left[i] - want_all[0]) > 1e-6 || fabs(right[i] - want_all[1]) > 1e-6;
    snprintf(detail_of, sizeof(detail_of), "(%u frames wrong; %.1f for %.1f, %.1f for %.1f)", wrong, left[0], want_all[0],
             right[0], want_all[1]);
    check("all_twenty_at_once_are_their_sum", !wrong, detail_of);
    for (unsigned talker = 0; talker < sound_voice_talkers; ++talker)
        sound_voice_enable(talker, 0);
}

/* Checks how many milliseconds of playback remain, including the startup wait.
   A recent break in a word gives 0. No talk gives -1.
   The engine uses this result to decide when to give up on a missing piece. */
static void what_is_left(void)
{
    static int16_t tone[200 * samples_per_ms];
    int got[8];
    for (unsigned i = 0; i < 200 * samples_per_ms; ++i)
        tone[i] = i < 140 * samples_per_ms ? 5000 : 0;
    route(14, 1, &front_left, NULL);
    got[0] = sound_voice_left(14);
    sound_voice_enable(14, 1);
    got[1] = sound_voice_left(14);
    sound_voice_feed(14, tone, 60 * samples_per_ms);
    got[2] = sound_voice_left(14); /* 60 ms, and the 120 the talk waits */
    silent_frames(80 * frames_per_ms);
    got[3] = sound_voice_left(14); /* 80 ms later */
    sound_voice_feed(14, tone, 60 * samples_per_ms);
    got[4] = sound_voice_left(14); /* enough to start: only what it holds */
    silent_frames(50 * frames_per_ms);
    got[5] = sound_voice_left(14); /* 50 ms of it are played */
    silent_frames(100 * frames_per_ms);
    got[6] = sound_voice_left(14); /* dry in the middle of a word */
    silent_frames(sound_output_rate / 2);
    got[7] = sound_voice_left(14); /* half a second later the talk is over */
    snprintf(detail_of, sizeof(detail_of), "(%d %d %d %d %d %d %d %d)", got[0], got[1], got[2], got[3], got[4], got[5],
             got[6], got[7]);
    check("tells_what_is_left", got[0] == -1 && got[1] == -1 && got[2] == 180 && got[3] == 100 && got[4] == 120 &&
          got[5] == 70 && got[6] == 0 && got[7] == -1, detail_of);
    sound_voice_feed(14, tone + 80 * samples_per_ms, lead_samples);
    silent_frames(3 * lead_frames);
    int quiet = sound_voice_left(14);
    snprintf(detail_of, sizeof(detail_of), "(%d, held %u)", quiet, sound_voice_held(14));
    check("nothing_is_left_after_a_quiet_end", quiet == -1 && sound_voice_left(sound_voice_talkers) == -1, detail_of);
    sound_voice_enable(14, 0);
}

/* How the game sends the start of a talk: the first 60 ms at once and then
   80 or 100 ms every 83. It must play without a break. */
static void talk_begins(void)
{
    static int16_t more[sound_voice_rate];
    enum { checks_per_batch = 25, frames_per_check = frames_per_batch / checks_per_batch };
    unsigned sent = 0, breaks = 0;
    fill_tone(more);
    route(14, 1, &front_left, NULL);
    sound_voice_enable(14, 1);
    silent_frames(tail_samples * ratio);
    for (unsigned send = 0; send < 10; ++send) {
        unsigned sent_by_now = 60 * samples_per_ms + send * sound_voice_rate / batches_per_second;
        unsigned upto = sent_by_now / samples_per_block * samples_per_block, held;
        sound_voice_feed(14, more + sent, upto - sent);
        sent = upto;
        for (unsigned i = 0; i < checks_per_batch; ++i) {
            held = sound_voice_held(14);
            mix_frames(frames_per_check);
            breaks += held && !sound_voice_held(14);
        }
    }
    snprintf(detail_of, sizeof(detail_of), "(%u breaks in 0.8 s)", breaks);
    check("talk_begins_without_a_break", !breaks, detail_of);
    sound_voice_enable(14, 0);
}

/* Feed one sample short of the lead, then the last sample. Return whether playback
   started early and leave the second mixer block in left and right for the caller. */
static int feed_to_lead(unsigned talker, const int16_t *samples, unsigned lead)
{
    sound_voice_feed(talker, samples, lead - 1);
    mix_frames(sound_block_frames);
    int early = left[sound_block_frames - 1] != 0;
    sound_voice_feed(talker, samples + lead - 1, 1);
    mix_frames(sound_block_frames);
    return early;
}

/* Checks that the next talk starts with WAITS milliseconds queued after two
   mid-word breaks and a quiet ending. Between breaks the talker sends 200 ms
   followed by BLOCKS of 20 ms each. Each break adds 20 ms to the lead.
   The quiet ending removes 20 ms, as do six seconds of uninterrupted playback. */
static void long_talk(unsigned talker, unsigned blocks, unsigned waits, const char *name)
{
    static int16_t more[sound_voice_rate];
    for (unsigned i = 0; i < sound_voice_rate; ++i)
        more[i] = i < 400 * samples_per_ms ? 5000 : 0;
    route(talker, 1, &front_left, NULL);
    sound_voice_enable(talker, 1);
    talk(talker, more, lead_samples);
    silent_frames(2 * frames_per_batch);
    sound_voice_feed(talker, more, 200 * samples_per_ms);
    for (unsigned block = 0; block < blocks; ++block) {
        silent_frames(frames_per_block);
        sound_voice_feed(talker, more, samples_per_block);
    }
    silent_frames((200 + block_ms + 10) * frames_per_ms);
    sound_voice_feed(talker, more + 300 * samples_per_ms, 200 * samples_per_ms);
    silent_frames((200 + block_ms + 10) * frames_per_ms);
    int early = feed_to_lead(talker, more, waits * samples_per_ms);
    snprintf(detail_of, sizeof(detail_of), "(early %d, then %.0f)", early, left[sound_block_frames - 1]);
    check(name, !early && left[sound_block_frames - 1] != 0, detail_of);
    sound_voice_enable(talker, 0);
}

/* The two sounds the checks below play, and what a side has of one. */
static int16_t sound_a[9000], sound_b[9000];

static void expect_a(const int16_t *samples, unsigned count, unsigned start, double gain)
{
    signal_a = samples, count_a = count, start_a = start, gain_a = gain;
}

static void speakers_and_levels(void)
{
    const DWORD all[3] = {0, 1, 2};
    const LONG quieter = -600;
    fill(sound_a, 1000, first_signal);
    fill(sound_b, lead_samples, second_signal);

    /* two talkers, bins 0 and 1: each side is its talker alone */
    route(0, 1, &front_left, NULL);
    route(1, 1, &front_right, NULL);
    sound_voice_enable(0, 1);
    sound_voice_enable(1, 1);
    sound_voice_feed(0, sound_a, 1000);
    sound_voice_feed(1, sound_b, lead_samples);
    mix_frames(6000);
    expect_a(sound_a, 1000, 0, 1);
    signal_b = sound_b, count_b = lead_samples;
    verdict("two_talkers_bins_0_and_1", differs(left, 6000, want_a, close), differs(right, 6000, want_b, close));
    check("talkers_dry_after_playing", sound_voice_held(0) == 0 && sound_voice_held(1) == 0, NULL);

    /* bins 0, 1 and 2: each side gets the front and 1/sqrt(2) of the center */
    route(2, 3, all, NULL);
    sound_voice_enable(2, 1);
    talk(2, sound_a, lead_samples);
    mix_frames(6000);
    expect_a(sound_a, lead_samples, 0, 1 + 0.7071067811865475);
    verdict("bins_0_1_2", differs(left, 6000, want_a, close), differs(right, 6000, want_a, close));

    /* a pair's volume (hundredths of a decibel), and the center alone */
    route(3, 1, &front_left, &quieter);
    route(4, 1, &center, NULL);
    sound_voice_enable(3, 1);
    sound_voice_enable(4, 1);
    talk(3, sound_a, lead_samples);
    mix_frames(lead_frames);
    expect_a(sound_a, lead_samples, 0, pow(10, -600 / 2000.0));
    verdict("pair_volume_minus_6_db", differs(left, lead_frames, want_a, close), differs(right, lead_frames, want_zero, 0));
    talk(4, sound_a, lead_samples);
    mix_frames(lead_frames);
    expect_a(sound_a, lead_samples, 0, 0.7071067811865475);
    verdict("center_bin_both_sides", differs(left, lead_frames, want_a, close), differs(right, lead_frames, want_a, close));

    /* no bins given: front left and right at full volume */
    sound_voice_route(5, NULL);
    sound_voice_enable(5, 1);
    talk(5, sound_a, lead_samples);
    mix_frames(lead_frames);
    expect_a(sound_a, lead_samples, 0, 1);
    verdict("no_bins_both_fronts", differs(left, lead_frames, want_a, close), differs(right, lead_frames, want_a, close));
}

/* A talker never turned on ignores what it is fed and plays nothing. */
static void off_from_the_start(void)
{
    talk(6, sound_a, lead_samples);
    mix_frames(lead_frames);
    check("off_talker_ignores_feeding", sound_voice_held(6) == 0, NULL);
    verdict("off_talker_silent", differs(left, lead_frames, want_zero, 0), differs(right, lead_frames, want_zero, 0));
}

/* The start: less than 120 ms waits until its first sample has waited that
   long. A talk that broke off in the middle of a word goes on with 60 ms,
   and the sound comes up from silence over 5 ms. */
static void start_of_a_talk(void)
{
    route(7, 1, &front_left, NULL);
    sound_voice_enable(7, 1);
    sound_device.frame = 100000;
    sound_voice_feed(7, sound_a, lead_samples - 1);
    mix_frames(lead_frames - 1);
    check("short_talk_waits", sound_voice_held(7) == lead_samples - 1, NULL);
    /* Nothing has played yet. Go back to the moment of the feed and render the talk from there. */
    sound_device.frame -= lead_frames - 1;
    unsigned short_frames = lead_frames + (lead_samples - 1) * ratio + 100;
    mix_frames(short_frames);
    expect_a(sound_a, lead_samples - 1, lead_frames, 1);
    verdict("short_talk_plays_after_120_ms", differs(left, short_frames, want_a, close),
            differs(right, short_frames, want_zero, 0));

    enum { fade_samples = 5 * samples_per_ms };
    talk(7, sound_a, restart_samples - 1);
    mix_frames(sound_block_frames);
    int before_60_ms = left[sound_block_frames - 1] != 0;
    talk(7, sound_a + restart_samples - 1, 1);
    mix_frames(restart_check_frames);
    memcpy(sound_b, sound_a, restart_samples * sizeof(*sound_a));
    for (int i = 0; i < fade_samples; ++i)
        sound_b[i] = (int16_t)(sound_a[i] * i / fade_samples);
    expect_a(sound_b, restart_samples, 0, 1);
    check("a_break_is_not_over_too_soon", !before_60_ms, NULL);
    verdict("a_break_is_over_with_60_ms", differs(left, restart_check_frames, want_a, close), -1);
}

/* Checks that mid-word breaks lengthen the startup wait and quiet endings
   shorten it again down to the minimum. Continues the talker from
   start_of_a_talk, whose first restart after a break needs less sound. */
static void wait_follows_the_breaks(void)
{
    static const unsigned waits[7] = {60, 200, 180, 160, 140, 120, 120};
    static int16_t talked[sound_voice_rate];
    for (unsigned more = 0; more < 3; ++more) {
        talk(7, sound_a, restart_samples);
        silent_frames(restart_check_frames);
    }
    for (unsigned talk = 0; talk < 7; ++talk) {
        unsigned enough = waits[talk] * samples_per_ms, count = enough + 100 * samples_per_ms, first = 0;
        memset(talked, 0, sizeof(talked));
        for (unsigned i = 0; i < enough; ++i)
            talked[i] = 5000;
        int early = feed_to_lead(7, talked, enough);
        while (first < sound_block_frames && left[first] == 0)
            ++first;
        sound_voice_feed(7, talked + enough, count - enough);
        mix_frames(count * ratio);
        char name[64];
        snprintf(name, sizeof(name), "waits_for_%u_ms", waits[talk]);
        snprintf(detail_of, sizeof(detail_of), "(early %d, first frame %u, held %u)", early, first, sound_voice_held(7));
        check(name, !early && first <= ratio && sound_voice_held(7) == 0, detail_of);
    }
}

/* Another talk, more than half a second after one that broke off, has the
   whole wait. */
static void talk_after_a_broken_one(void)
{
    route(8, 1, &front_left, NULL);
    sound_voice_enable(8, 1);
    talk(8, sound_a, lead_samples);
    silent_frames(lead_frames + tail_samples * ratio + sound_output_rate / 2);
    sound_voice_feed(8, sound_a, restart_samples);
    mix_frames(sound_block_frames);
    check("a_talk_after_a_broken_one_waits", left[sound_block_frames - 1] == 0 &&
          sound_voice_held(8) == restart_samples, NULL);
    sound_voice_enable(8, 0);
}

/* Voice mail skips the catch-up cuts but still has a one-second queue.
   Feed 9,000 samples and check that the newest 8,000 play in order. */
static void one_second_limit(void)
{
    const unsigned mail = sound_voice_mail + 2;
    route(mail, 1, &front_left, NULL);
    fill(sound_a, 9000, first_signal);
    talk(mail, sound_a, 6000);
    sound_voice_feed(mail, sound_a + 6000, 3000);
    check("one_second_limit_held", sound_voice_held(mail) == sound_voice_rate, NULL);
    mix_frames(sound_voice_rate * ratio);
    expect_a(sound_a + 1000, sound_voice_rate, 0, 1);
    verdict("one_second_limit_oldest_give_way", differs(left, sound_voice_rate * ratio, want_a, close), -1);
}

/* Checks that talkers move on at the same pace with no output, where one call of
   the game can cover many mixer blocks. After 125 ms talker 9, which began at
   once, has played 1,000 of its 4,800 samples. The voice mail got only 60 ms of
   sound, so it waited 120 ms and has played the 40 samples of the last 5 ms. */
static void silent_pace(void)
{
    LPDIRECTSOUND sound = NULL;
    fill(sound_a, 4800, first_signal);
    test_clock(0);
    DirectSoundCreate(NULL, &sound, NULL);
    check("silent_device", sound && !sound_output_active(), NULL);
    sound_voice_enable(9, 1);
    sound_voice_enable(sound_voice_mail, 1);
    sound_voice_feed(9, sound_a, 4800);
    sound_voice_feed(sound_voice_mail, sound_a, 480);
    test_advance(125);
    sound_pump();
    check("silent_output_same_pace", sound_voice_held(9) == 3800, NULL);
    check("silent_mail_after_lead", sound_voice_held(sound_voice_mail) == 440, NULL);
    test_advance(500);
    check("silent_word_ran_dry", !sound_voice_held(9) && sound_voice_left(9) == 0, NULL);
    test_advance(500);
    check("silent_talk_over", sound_voice_left(9) == -1 && sound_voice_left(sound_voice_mail) == -1, NULL);
    IDirectSound_Release(sound);
}

static void turned_off(void)
{
    sound_voice_enable(10, 1);
    sound_voice_feed(10, sound_a, 1000);
    sound_voice_enable(10, 0);
    int dropped = sound_voice_held(10) == 0;
    sound_voice_enable(10, 1);
    sound_voice_feed(10, sound_a, 10);
    check("off_drops_what_it_holds", dropped && sound_voice_held(10) == 10, NULL);
    sound_voice_enable(10, 0);
}

/* Voice mail on the speakers needs no turning on, and plays on both fronts. */
static void voice_mail(void)
{
    /* Check the start on both speakers. Render the rest so the next test starts after the message. */
    enum { start_frames = 2980, message_samples = lead_samples };
    talk(sound_voice_mail + 1, sound_a, message_samples);
    mix_frames(message_samples * ratio + 100);
    expect_a(sound_a, message_samples, 0, 1);
    verdict("voice_mail_talker_on_from_the_start", differs(left, start_frames, want_a, close),
            differs(right, start_frames, want_a, close));
}

/* A talker who moves: the game's list changes in one step, and one bin of
   it gives way to another. */
static void moving_talker(void)
{
    enum { glide_check_frames = 100 * frames_per_ms };
    const DWORD before_bins[4] = {0, 1, 4, 2}, after_bins[4] = {0, 1, 5, 2};
    const LONG before[4] = {-40, -400, -530, -138}, after[4] = {-120, -260, -520, -150};
    sound_device.places_and_glides = 1; /* as the game selects it: levels glide */
    for (unsigned i = 0; i < 9000; ++i)
        sound_a[i] = 8000;
    route(11, 4, before_bins, before);
    sound_voice_enable(11, 1);
    talk(11, sound_a, 8000);
    double initial_gains[2], final_gains[2], steepest = 0, most = 0;
    placed_levels(before, 4, initial_gains);
    placed_levels(after, 5, final_gains);
    mix_frames(glide_check_frames);
    check("talk_starts_at_its_own_level", fabs(left[0] - 8000 * initial_gains[0]) < 1e-6 &&
          fabs(right[0] - 8000 * initial_gains[1]) < 1e-6 &&
          fabs(left[glide_check_frames - 1] - left[0]) < 1e-6 &&
          fabs(right[glide_check_frames - 1] - right[0]) < 1e-6, NULL);
    route(11, 4, after_bins, after);
    double last[2] = {left[glide_check_frames - 1], right[glide_check_frames - 1]};
    mix_frames(glide_check_frames);
    for (unsigned i = 0; i < glide_check_frames; ++i) {
        steepest = fmax(steepest, fmax(fabs(left[i] - last[0]), fabs(right[i] - last[1])));
        last[0] = left[i], last[1] = right[i];
    }
    /* The shortest glide takes one mixer block, so every step must be smaller than the loudest bin's
       whole level spread over a block. The third bin gives way to another and counts at its new level. */
    for (unsigned i = 0; i < 4; ++i)
        most = fmax(most, 8000 * pow(10, (i == 2 ? after[2] : fmax(before[i], after[i])) / 2000.0)
                          / sound_block_frames);
    snprintf(detail_of, sizeof(detail_of), "(the steepest step %.2f)", steepest);
    check("moving_talker_glides", steepest > 0 && steepest < most, detail_of);
    check("moving_talker_arrives", fabs(last[0] - 8000 * final_gains[0]) < 1e-6 &&
          fabs(last[1] - 8000 * final_gains[1]) < 1e-6, NULL);
    sound_voice_enable(11, 0);
    sound_device.places_and_glides = 0;
}

static void talker_out_of_range(void)
{
    sound_voice_enable(sound_voice_talkers, 1);
    sound_voice_feed(sound_voice_talkers, sound_a, 480);
    sound_voice_route(sound_voice_talkers, NULL);
    check("talker_out_of_range", sound_voice_held(sound_voice_talkers) == 0, NULL);
}

/* One after the other on one clock: a talk's wait goes by the breaks of the
   talks before it. */
static void unit(void)
{
    speakers_and_levels();
    off_from_the_start();
    start_of_a_talk();
    wait_follows_the_breaks();
    talk_after_a_broken_one();
    one_second_limit();
    late_talk();
    late_batches();
    talk_begins();
    what_is_left();
    long_talk(15, 310, 120, "wait_gets_shorter_in_a_long_talk");
    long_talk(14, 200, 140, "wait_stays_longer_in_a_short_talk");
    turned_off();
    voice_mail();
    moving_talker();
    everybody_talks();
    talker_out_of_range();
    silent_pace();
}

static int16_t quantized(double value)
{
    if (value >= 32767) return 32767;
    if (value <= -32768) return -32768;
    return (int16_t)lrint(value);
}

/* The whole device on the test clock: a game buffer of 48 kHz one-channel
   samples on bin 1 and the talker with the same samples on bin 0, started
   at the same moment between two of the mixer's updates. */
static void device(const char *capture)
{
    enum { before_play_ms = 100, after_play_ms = 150, first_play_frame = before_play_ms * frames_per_ms,
           recorded_frames = (before_play_ms + after_play_ms) * frames_per_ms };
    static int16_t samples[lead_samples]; /* its end is quiet, as a talk's is */
    fill(samples, 800, first_signal);
    test_clock(0);
    LPDIRECTSOUND sound = NULL;
    check("device_created", DirectSoundCreate(NULL, &sound, NULL) == S_OK && sound, NULL);
    /* A talker uses straight lines. Give the game buffer those exact
       samples at the output rate so both sides still check every frame. */
    static int16_t reference[lead_frames];
    for (unsigned i = 0; i < lead_frames; ++i)
        reference[i] = quantized(expected(samples, lead_samples, i));
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, sound_output_rate, 2 * sound_output_rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR to_right = {1, 0};
    DSMIXBINS right_only = {1, &to_right};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, &right_only, 0};
    LPDIRECTSOUNDBUFFER buffer = NULL;
    DirectSoundCreateBuffer(&desc, &buffer);
    check("buffer_created", buffer != NULL, NULL);
    if (!sound || !buffer)
        return;
    IDirectSoundBuffer_SetHeadroom(buffer, 0);
    IDirectSoundBuffer_SetBufferData(buffer, reference, sizeof(reference));
    route(0, 1, &front_left, NULL);
    sound_voice_enable(0, 1);
    test_advance(before_play_ms);
    sound_pump();
    /* the same moment: the clock does not move between the two calls */
    sound_voice_feed(0, samples, lead_samples);
    IDirectSoundBuffer_Play(buffer, 0, 0, 0);
    test_advance(after_play_ms);
    sound_pump();
    IDirectSoundBuffer_Release(buffer);
    IDirectSound_Release(sound);

    FILE *file = fopen(capture, "rb");
    unsigned char header[44];
    static int16_t stereo[2 * most_frames];
    size_t frames = 0;
    if (file && fread(header, 1, sizeof(header), file) == sizeof(header))
        frames = fread(stereo, 4, most_frames, file);
    if (file)
        fclose(file);
    char detail[128];
    long mismatch = -1, wrong = -1;
    unsigned heard = 0;
    for (size_t i = 0; i < frames; ++i) {
        if (stereo[2 * i] != stereo[2 * i + 1] && mismatch < 0)
            mismatch = (long)i;
        double want = i < first_play_frame ? 0 : expected(samples, lead_samples, (unsigned)(i - first_play_frame));
        if (stereo[2 * i] != quantized(want) && wrong < 0)
            wrong = (long)i;
        heard += stereo[2 * i] != 0;
    }
    snprintf(detail, sizeof(detail), "(%zu frames, %u heard, first left/right difference %ld, first wrong %ld)",
             frames, heard, mismatch, wrong);
    check("talker_and_game_buffer_frame_for_frame", frames == recorded_frames && heard > 4000 && mismatch < 0 &&
          wrong < 0, detail);
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "unit"))
        unit();
    else if (argc > 2 && !strcmp(argv[1], "device"))
        device(argv[2]);
    else {
        printf("usage: voice_source_test unit | device CAPTURE\n");
        return 2;
    }
    printf("DONE\n");
    return failures != 0;
}
