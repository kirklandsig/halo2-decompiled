/* The device checks of the speakers' voice (voice_source.c), for test.py.
   "unit" calls the source's mix directly, block by block, on the device's
   own routing: the bins, levels, the start and dry rules, the 1 s limit,
   off, the silent output's pace and the voice mail talkers. "device FILE"
   runs the whole device on the test clock with a wave capture (FILE),
   linked with a mixer that makes the source's one call: a talker fed at
   the same moment a game buffer of the same samples starts to play gives
   the same samples, frame for frame. Prints PASS or FAIL lines and DONE. */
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

enum { most_frames = 60000, ratio = sound_output_rate / sound_voice_rate };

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

static void fill(int16_t *out, unsigned count, int16_t (*signal)(unsigned), unsigned from)
{
    for (unsigned i = 0; i < count; ++i)
        out[i] = signal(from + i);
}

/* The mixer's value of an 8 kHz one-channel voice at an output frame, as
   sound_mix_span interpolates it (the last sample held to its end). */
static double expected(const int16_t *s, unsigned count, unsigned frame)
{
    uint64_t phase = (uint64_t)frame * sound_voice_rate * rate_scale;
    uint64_t index = phase / frame_unit;
    unsigned fraction = (unsigned)(phase % frame_unit);
    if (index >= count)
        return 0;
    int a = s[index], b = index + 1 < count ? s[index + 1] : a;
    double value = a;
    if (fraction) {
        double share = (double)fraction / frame_unit;
        value += (b - a) * share;
    }
    return value;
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
    DSMIXBINVOLUMEPAIR pairs[8];
    DSMIXBINS list = {count, pairs};
    for (unsigned i = 0; i < count; ++i) {
        pairs[i].dwMixBin = bins[i];
        pairs[i].lVolume = volumes ? volumes[i] : 0;
    }
    sound_voice_route(talker, &list);
}

/* The first frame where a side differs from want(frame) by more than the
   tolerance (relative; 0: exactly), or -1. */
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
static double want_zero(unsigned f) { (void)f; return 0; }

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

static void unit(void)
{
    static int16_t a[9000], b[9000];
    const DWORD front_left = 0, front_right = 1, centre = 2;
    const DWORD all[3] = {0, 1, 2};

    /* two talkers, bins 0 and 1: each side is its talker alone */
    fill(a, 800, first_signal, 0);
    fill(b, 600, second_signal, 0);
    route(0, 1, &front_left, NULL);
    route(1, 1, &front_right, NULL);
    sound_voice_enable(0, 1);
    sound_voice_enable(1, 1);
    sound_voice_feed(0, a, 800);
    sound_voice_feed(1, b, 600);
    mix_frames(6000);
    signal_a = a, count_a = 800, start_a = 0, gain_a = 1;
    signal_b = b, count_b = 600;
    verdict("two_talkers_bins_0_and_1", differs(left, 6000, want_a, close), differs(right, 6000, want_b, close));
    check("talkers_dry_after_playing", sound_voice_held(0) == 0 && sound_voice_held(1) == 0, NULL);

    /* bins 0, 1 and 2: each side gets the front and 1/sqrt(2) of the centre */
    route(2, 3, all, NULL);
    sound_voice_enable(2, 1);
    sound_voice_feed(2, a, 480);
    mix_frames(3000);
    count_a = 480, gain_a = 1 + 0.7071067811865475;
    verdict("bins_0_1_2", differs(left, 3000, want_a, close), differs(right, 3000, want_a, close));

    /* a pair's volume (hundredths of a decibel), and the centre alone */
    {
        const LONG quieter = -600;
        route(3, 1, &front_left, &quieter);
        route(4, 1, &centre, NULL);
    }
    sound_voice_enable(3, 1);
    sound_voice_enable(4, 1);
    sound_voice_feed(3, a, 480);
    mix_frames(2880);
    gain_a = pow(10, -600 / 2000.0);
    verdict("pair_volume_minus_6_db", differs(left, 2880, want_a, close), differs(right, 2880, want_zero, 0));
    sound_voice_feed(4, a, 480);
    mix_frames(2880);
    gain_a = 0.7071067811865475;
    verdict("centre_bin_both_sides", differs(left, 2880, want_a, close), differs(right, 2880, want_a, close));

    /* no bins given: front left and right at full volume */
    sound_voice_route(5, NULL);
    sound_voice_enable(5, 1);
    sound_voice_feed(5, a, 480);
    mix_frames(2880);
    gain_a = 1;
    verdict("no_bins_both_fronts", differs(left, 2880, want_a, close), differs(right, 2880, want_a, close));

    /* a talker never turned on ignores what it is fed and plays nothing */
    sound_voice_feed(6, a, 480);
    mix_frames(2880);
    check("off_talker_ignores_feeding", sound_voice_held(6) == 0, NULL);
    verdict("off_talker_silent", differs(left, 2880, want_zero, 0), differs(right, 2880, want_zero, 0));

    /* the start: less than 60 ms waits until nothing more came for 60 ms */
    route(7, 1, &front_left, NULL);
    sound_voice_enable(7, 1);
    sound_device.frame = 100000;
    sound_voice_feed(7, a, 479);
    mix_frames(2879);
    check("short_talk_waits", sound_voice_held(7) == 479, NULL);
    sound_device.frame -= 2879;
    mix_frames(2880 + 479 * ratio + 100);
    count_a = 479, start_a = 2880, gain_a = 1;
    verdict("short_talk_plays_60_ms_after_its_last_frame", differs(left, 2880 + 479 * ratio + 100, want_a, close),
            differs(right, 2880 + 479 * ratio + 100, want_zero, 0));
    /* 60 ms starts at once; dry, it waits for 60 ms again */
    sound_voice_feed(7, a, 480);
    mix_frames(480 * ratio + 300);
    count_a = 480, start_a = 0;
    verdict("sixty_ms_starts_at_once", differs(left, 480 * ratio + 300, want_a, close), -1);
    sound_voice_feed(7, a, 100);
    mix_frames(2880 + 100 * ratio + 50);
    count_a = 100, start_a = 2880;
    verdict("dry_talker_waits_again", differs(left, 2880 + 100 * ratio + 50, want_a, close), -1);

    /* the 1 s limit: the oldest give way */
    route(8, 1, &front_left, NULL);
    sound_voice_enable(8, 1);
    fill(a, 9000, first_signal, 0);
    sound_voice_feed(8, a, 6000);
    sound_voice_feed(8, a + 6000, 3000);
    check("one_second_limit_held", sound_voice_held(8) == sound_voice_rate, NULL);
    mix_frames(sound_voice_rate * ratio);
    signal_a = a + 1000, count_a = sound_voice_rate, start_a = 0, gain_a = 1;
    verdict("one_second_limit_oldest_give_way", differs(left, sound_voice_rate * ratio, want_a, close), -1);

    /* the silent output moves a talker on at the same pace */
    sound_voice_enable(9, 1);
    sound_voice_feed(9, a, 4800);
    sound_voice_mix(NULL, 6000);
    unsigned after_6000 = sound_voice_held(9);
    sound_voice_mix(NULL, sound_output_rate);
    char detail[64];
    snprintf(detail, sizeof(detail), "(held %u, then %u)", after_6000, sound_voice_held(9));
    check("silent_output_same_pace", after_6000 == 4800 - 6000 / ratio && sound_voice_held(9) == 0, detail);

    /* turned off, a talker drops what it holds */
    sound_voice_enable(10, 1);
    sound_voice_feed(10, a, 1000);
    sound_voice_enable(10, 0);
    int dropped = sound_voice_held(10) == 0;
    sound_voice_enable(10, 1);
    sound_voice_feed(10, a, 10);
    check("off_drops_what_it_holds", dropped && sound_voice_held(10) == 10, NULL);
    sound_voice_enable(10, 0);

    /* voice mail on the speakers needs no turning on, and plays on both fronts */
    signal_a = a;
    sound_voice_feed(sound_voice_mail + 1, a, 480);
    mix_frames(2880 + 100);
    count_a = 480, start_a = 0;
    verdict("voice_mail_talker_on_from_the_start", differs(left, 2980, want_a, close), differs(right, 2980, want_a, close));

    /* out of range: nothing happens */
    sound_voice_enable(sound_voice_talkers, 1);
    sound_voice_feed(sound_voice_talkers, a, 480);
    sound_voice_route(sound_voice_talkers, NULL);
    check("talker_out_of_range", sound_voice_held(sound_voice_talkers) == 0, NULL);
}

static int16_t quantized(double value)
{
    if (value >= 32767) return 32767;
    if (value <= -32768) return -32768;
    return (int16_t)lrint(value);
}

/* The whole device on the test clock: a game buffer of 8 kHz one-channel
   samples on bin 1 and the talker with the same samples on bin 0, started
   at the same moment between two of the mixer's updates. */
static void device(const char *capture)
{
    static int16_t samples[800];
    fill(samples, 800, first_signal, 0);
    test_clock(0);
    LPDIRECTSOUND sound = NULL;
    check("device_created", DirectSoundCreate(NULL, &sound, NULL) == S_OK && sound, NULL);
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, sound_voice_rate, 2 * sound_voice_rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR to_right = {1, 0};
    DSMIXBINS right_only = {1, &to_right};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, &right_only, 0};
    LPDIRECTSOUNDBUFFER buffer = NULL;
    DirectSoundCreateBuffer(&desc, &buffer);
    check("buffer_created", buffer != NULL, NULL);
    if (!sound || !buffer)
        return;
    IDirectSoundBuffer_SetBufferData(buffer, samples, sizeof(samples));
    const DWORD front_left = 0;
    route(0, 1, &front_left, NULL);
    sound_voice_enable(0, 1);
    test_advance(100);
    sound_pump();
    /* the same moment: the clock does not move between the two calls */
    sound_voice_feed(0, samples, 800);
    IDirectSoundBuffer_Play(buffer, 0, 0, 0);
    test_advance(150);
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
        double want = i < 4800 ? 0 : expected(samples, 800, (unsigned)(i - 4800));
        if (stereo[2 * i] != quantized(want) && wrong < 0)
            wrong = (long)i;
        heard += stereo[2 * i] != 0;
    }
    snprintf(detail, sizeof(detail), "(%zu frames, %u heard, first left/right difference %ld, first wrong %ld)",
             frames, heard, mismatch, wrong);
    check("talker_and_game_buffer_frame_for_frame", frames == 12000 && heard > 4000 && mismatch < 0 && wrong < 0,
          detail);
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
