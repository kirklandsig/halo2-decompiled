/* A voice starts at the first sample, stays put while held and plays its
   last round once. At the end of a fade or a level it is silent. Its
   buffer is free within a step of the mixer. Every chunk comes back once, in
   order, even when a stop and the last sample share a picture.

   Replay the game's two-slot queue with a clock tick or a work call
   between submissions, a synchronized start, a fade or a channel reset.
   A clock tick alone can finish a packet. A work call, synchronous flush
   or release delivers callbacks. Search shortest orders first, then let
   each queue prefix play out. The menu search pairs a looping impulse
   with two music packet slots.
   The crowd at the end fills the game's mono channels.
   This test needs x86_64 for native pointers in sound buffers.

   clang -O2 -fms-extensions -Wno-ignored-attributes -Iport/platform -Wl,--wrap=sound_now \
     port/sound/playback_test.c port/sound/observe_test.c port/sound/common.c port/sound/device.c \
     port/sound/mixer.c port/sound/buffer.c port/sound/samples.c port/sound/modulation.c \
     port/sound/filter.c port/sound/routing.c port/sound/sums.c port/sound/environment.c \
     port/sound/ears.c port/sound/bus.c port/sound/reverb.c port/sound/distortion.c \
     port/sound/effects.c port/sound/waits.c port/sound/voice_source.c -Wl,--wrap=dlopen,--wrap=free \
     -lm -pthread -ldl -o build/playback_test && build/playback_test */
#include "checks.h"
#include "stream.c"
#include "routing.h"
#include <assert.h>
#include <math.h>
#include "../window/window_test_search.h"

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSound_Release, 4);
ENTRY(IDirectSound_SynchPlayback, 4);
ENTRY(IDirectSound_CreateSoundBuffer, 16);
ENTRY(IDirectSoundBuffer_GetStatus, 8);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_SetHeadroom, 8);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_Pause, 8);
ENTRY(IDirectSoundBuffer_SetCurrentPosition, 8);

int port_host_fault_stack(void) { return 0; }
void sound_music_prepare(void) {}
void sound_output_open(void) {}
void sound_output_close(void) {}
int sound_output_active(void) { return 1; }
int sound_output_live(void) { return 0; }
unsigned sound_output_channels(void) { return 2; }

enum { release_ticks = 9, fade_frames = 15 * release_ticks * 32,
       longest = 10 * sound_attack_frames, block = adpcm_bytes_per_channel };
static int16_t heard[23 * 15 * 32 + 1];
static int16_t expected[2 * longest + 1];
static unsigned written;
static const char *fault;

void sound_output_write(const int16_t *samples, unsigned frames)
{
    for (unsigned i = 0; i < frames; ++i) {
        if (written >= sizeof(heard) / sizeof(*heard) || samples[2 * i] != samples[2 * i + 1])
            fault = "unexpected stereo output";
        else
            heard[written++] = samples[2 * i];
    }
}

static LPDIRECTSOUND device;
static LPDIRECTSOUNDBUFFER voice;
static LPDIRECTSOUNDSTREAM stream;
static unsigned unit, now, held, fading, stopped;
static unsigned submitted, finished, returned, latest_end;
enum { fresh, just_ended, late, reset };
struct chunk {
    unsigned frames, played, bytes;
    DWORD done, status, result;
    BYTE data[longest / 64 * block];
};
static struct chunk chunks[max_steps];

static void WINAPI completed(void *context, void *token, DWORD result)
{
    if (returned >= submitted || token != &chunks[returned] || chunks[returned].status != result)
        fault = "extra, out-of-order or mismatched callback";
    else
        ++returned;
}

/* The packed mono blocks have a constant sample, different for each
   packet. With pitch zero each frame takes one output frame. */
static void feed(unsigned frames)
{
    struct chunk *c = &chunks[submitted++];
    *c = (struct chunk){.frames = frames, .result = XMEDIAPACKET_STATUS_PENDING};
    c->bytes = frames < 64 ? (frames ? 4 + frames / 2 : 0) : frames / 64 * block;
    for (unsigned i = 0; i < c->bytes; i += block) {
        unsigned value = submitted * 1024;
        c->data[i + 1] = value >> 8;
    }
    XMEDIAPACKET packet = {c->data, c->bytes, &c->done, &c->status, c, NULL};
    if (submit(stream, &packet, NULL) != S_OK)
        fault = "chunk refused, the driver would retry forever";
    else
        discontinuity(stream);
}

static void end_chunks(int discard)
{
    while (finished < submitted) {
        struct chunk *c = &chunks[finished];
        if (c->played != c->frames && !discard)
            break;
        c->result = discard ? (DWORD)E_FAIL : XMEDIAPACKET_STATUS_SUCCESS;
        ++finished;
    }
    if (finished == submitted) {
        latest_end = just_ended;
        fading = 0;
    }
}

/* The buffer question can come before a work call. If the requested
   buffer is busy, sound_voice_assign_channel fails and its caller stops
   the sound. With less than a step due, only a pending flush forces a mix. */
static void check(int callbacks)
{
    DWORD busy, flags;
    unsigned due = sound_frames_due();
    IDirectSoundBuffer_GetStatus(voice, &busy);
    unsigned count = submitted - finished;
    if (busy != (count && !held ? DSBSTATUS_PLAYING : 0) && !(due && due < sound_step_frames))
        fault = "wrong answer for the voice buffer";
    DWORD wanted = !fading && count < 2 ? DSSTREAMSTATUS_READY : 0;
    wanted |= held ? DSSTREAMSTATUS_PAUSED : count ? 1 << 16 : 0;
    if (status(stream, &flags) != S_OK || flags != wanted || stream->count != count)
        fault = "wrong stream status or queue length";
    if (returned > finished || (callbacks && returned != finished))
        fault = "missing or premature completion";
    for (unsigned i = 0; i < submitted; ++i) {
        struct chunk *c = &chunks[i];
        unsigned bytes = 0;
        if (i < finished)
            bytes = c->result == XMEDIAPACKET_STATUS_SUCCESS ? c->bytes : c->played * block / 64;
        if (c->status != c->result || c->done != bytes)
            fault = "wrong packet result or length";
    }
}

/* The straight tail starts at chip frame 11 R. */
static double fade_target(unsigned t)
{
    double line = 2.0 * (15 * release_ticks - t) / (2048 * release_ticks);
    return t >= 11 * release_ticks ? line : fmax(line, exp(-(double)t / (2 * release_ticks)));
}

/* The first chip frame holds. Each later one joins two targets. */
static double fade_level(unsigned left)
{
    unsigned elapsed = fade_frames - left, frame = elapsed / 32, k = elapsed % 32;
    double from = frame ? fade_target(frame - 1) : 1;
    return from + (fade_target(frame) - from) * k / 32;
}

static void advance(unsigned frames, int work)
{
    unsigned before = returned;
    now += frames;
    test_at_frame(now);
    written = 0;
    if (work)
        DirectSoundDoWork();
    for (unsigned i = 0; i < frames; ++i) {
        int sample = 0;
        if (latest_end == just_ended)
            latest_end = late;
        if (!held && finished < submitted) {
            sample = (finished + 1) * 1024;
            if (fading)
                sample = lrint(sample * fade_level(fading));
            ++chunks[finished].played;
            end_chunks(0);
            if (fading && !--fading)
                end_chunks(1);
        }
        expected[i] = sample;
    }
    check(work);
    sound_lock_and_mix();
    sound_unlock();
    if (!work && returned != before)
        fault = "clock delivered a game callback";
    if (written != frames)
        fault = "wrong output length";
    else if (memcmp(expected, heard, frames * sizeof(*heard)))
        fault = "wrong sample or fade";
}

enum action { one, many, empty, prepare, sync_start, tick, work, wait, fade, halt };
static const char *const names[] = {"short", "long", "empty", "hold", "sync", "clock", "work", "wait", "fade", "halt"};

static void start(void)
{
    test_clock(0);
    DirectSoundCreate(NULL, &device, NULL);
    DSBUFFERDESC buffer = {.dwFlags = DSBCAPS_MIXIN | DSBCAPS_CTRL3D};
    IDirectSound_CreateSoundBuffer(device, &buffer, &voice, NULL);
    XBOXADPCMWAVEFORMAT format = {{WAVE_FORMAT_XBOX_ADPCM, 1, 44100, 689 * block, block, 4, 2}, 64};
    DSSTREAMDESC desc = {.dwMaxAttachedPackets = 2, .lpwfxFormat = &format.wfx, .lpfnCallback = completed};
    IDirectSound_CreateSoundStream(device, &desc, &stream, NULL);
    IDirectSoundStream_SetHeadroom(stream, 0);
    IDirectSoundStream_SetPitch(stream, 0);
    IDirectSoundStream_SetOutputBuffer(stream, voice);
    DSMIXBINVOLUMEPAIR pair[] = {{0, 0}, {1, 0}};
    DSMIXBINS speakers = {2, pair};
    IDirectSoundStream_SetMixBins(stream, &speakers);
    DSENVELOPEDESC envelope = {.dwEG = DSEG_AMPLITUDE, .dwMode = DSEG_MODE_ATTACK,
                               .dwRelease = release_ticks, .dwSustain = 255};
    IDirectSoundStream_SetEG(stream, &envelope);
    now = held = fading = stopped = submitted = finished = returned = written = 0;
    latest_end = fresh;
    fault = NULL;
}

static void synchronize(void)
{
    IDirectSoundStream_Pause(stream, DSSTREAMPAUSE_SYNCHPLAYBACK);
    IDirectSound_SynchPlayback(device);
    held = 0;
}

static void step(enum action action)
{
    switch (action) {
    case one: case many: case empty:
        if (stopped || submitted - returned == 2)
            return;
        unsigned large = unit == 1 ? 3 : longest;
        feed(action == empty ? 0 : action == one ? unit : large);
        end_chunks(0);
        break;
    case prepare:
        if (submitted == returned && !stopped) {
            IDirectSoundStream_Pause(stream, DSSTREAMPAUSE_PAUSE);
            held = 1;
        }
        break;
    case sync_start:
        if (held && submitted > finished)
            synchronize();
        break;
    case tick: advance(unit, 0); return;
    case work: advance(unit, 1); return;
    case wait: advance(unit == 1 ? 4 : fade_frames, 1); return;
    case fade:
        if (stopped || submitted == returned)
            return;
        if (held)
            IDirectSoundStream_Pause(stream, DSSTREAMPAUSE_RESUME);
        held = 0;
        stopped = 1;
        IDirectSoundStream_FlushEx(stream, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
        if (submitted > finished)
            fading = fade_frames;
        break;
    case halt:
        flush(stream);
        end_chunks(1);
        if (submitted)
            latest_end = reset;
        stopped = 0;
        IDirectSoundStream_Pause(stream, DSSTREAMPAUSE_RESUME);
        held = 0;
        break;
    }
    if (!fault)
        check(action == halt);
}

/* The two lengths still to play, pending callbacks, hold, stop and
   remaining fade determine the next step. Distinguish a fresh start,
   an immediate or late refill and a reuse after a halt.
   A short queue always ends before the fade can run out. */
static const char *replay(struct path path, unsigned *key)
{
    start();
    for (int i = 0; i < path.length && !fault; ++i)
        step(path.steps[i]);
    /* Count up to nine ticks of fade, or just whether it is active in
       the single-frame search. Each packet has zero to ten ticks left
       or is absent. Empty queues use the four end states instead. */
    enum { lengths = 12, empty_base = 3 * 2 * 11 * lengths * lengths };
    *key = (finished - returned) * 2 + held;
    *key = *key * 11 + stopped + (unit == 1 ? !!fading : (fading + unit - 1) / unit);
    if (finished == submitted)
        *key = empty_base + *key * 4 + latest_end;
    else
        for (unsigned i = finished; i < finished + 2; ++i)
            *key = *key * lengths + (i < submitted ? 1 + (chunks[i].frames - chunks[i].played) / unit : 0);
    if (!fault) {
        if (held)
            synchronize();
        advance(unit == 1 ? 7 : 2 * longest + 1, 1);
        if (submitted != returned)
            fault = "the wait for the last packet never ended";
    }
    test_watch_free(stream);
    IDirectSound_Release(device);
    if (!test_freed() || test_buffer_count() || test_stream_count() || submitted != returned)
        return fault ? fault : "the device kept a voice or a packet";
    return fault;
}

/* The impulse runs in a loop. A menu pause holds it while music in a
   class that plays through a pause continues. Two samples at the mix
   rate make a missed restart or a repeated sample audible in one step. */
enum menu_step { pause_menu, resume_menu, rewind_curve, music_packet, mix_one, mix_late, new_level };

static const char *menu(struct path path, unsigned *key)
{
    test_clock(0);
    DirectSoundCreate(NULL, &device, NULL);
    WAVEFORMATEX mono = {WAVE_FORMAT_PCM, 1, 48000, 48000, 1, 8, 0};
    DSBUFFERDESC desc = {.lpwfxFormat = &mono};
    LPDIRECTSOUNDBUFFER impulse;
    IDirectSound_CreateSoundBuffer(device, &desc, &impulse, NULL);
    BYTE curve[] = {129, 130};
    IDirectSoundBuffer_SetBufferData(impulse, curve, sizeof(curve));
    IDirectSoundBuffer_SetHeadroom(impulse, 0);
    IDirectSoundBuffer_Play(impulse, 0, 0, play_looping);

    WAVEFORMATEX pcm = {WAVE_FORMAT_PCM, 2, 44100, 176400, 4, 16, 0};
    DSSTREAMDESC music = {.dwMaxAttachedPackets = 2, .lpwfxFormat = &pcm};
    IDirectSound_CreateSoundStream(device, &music, &stream, NULL);
    IDirectSoundStream_SetHeadroom(stream, 0);
    IDirectSoundStream_SetPitch(stream, 0);
    int16_t pairs[2][4] = {{1, 1, 2, 2}, {3, 3, 4, 4}};
    DWORD state[2] = {0}, untouched = 123;
    unsigned paused = 0, cursor = 0, left = 0, at = 0, first = 0;
    fault = NULL;
    now = 0;
    for (int i = 0; i < path.length && !fault; ++i) {
        unsigned action = path.steps[i];
        switch (action) {
        case pause_menu: case resume_menu:
            paused = action == pause_menu;
            IDirectSoundBuffer_Pause(impulse, paused ? DSBPAUSE_PAUSE : DSBPAUSE_RESUME);
            break;
        case rewind_curve:
            if (!paused) {
                IDirectSoundBuffer_SetCurrentPosition(impulse, 0);
                cursor = 0;
            }
            break;
        case music_packet:
            if (left < 2) {
                unsigned slot = (first + left) % 2;
                XMEDIAPACKET packet = {pairs[slot], sizeof(pairs[slot]), NULL, state + slot, NULL, NULL};
                if (submit(stream, &packet, NULL) != S_OK)
                    fault = "lost music packet";
                discontinuity(stream);
                ++left;
            } else {
                XMEDIAPACKET extra = {pairs[0], sizeof(pairs[0]), NULL, &untouched, NULL, NULL};
                if (submit(stream, &extra, NULL) != E_FAIL || untouched != 123)
                    fault = "accepted a third music packet";
            }
            break;
        case mix_one: case mix_late: {
            unsigned frames = action == mix_one ? 1 : 5;
            now += frames;
            test_at_frame(now);
            written = 0;
            DirectSoundDoWork();
            for (unsigned j = 0; j < frames; ++j) {
                int sample = paused ? 0 : 256 * (1 + cursor);
                cursor ^= !paused;
                if (left) {
                    sample += pairs[first][2 * at];
                    if (++at == 2) {
                        --left;
                        first ^= 1;
                        at = 0;
                    }
                }
                if (written != frames || heard[j] != sample)
                    fault = "music or impulse lost its place";
            }
            break;
        }
        case new_level:
            flush(stream);
            first = at = left = 0;
            break;
        }
        DWORD busy, flags;
        IDirectSoundBuffer_GetStatus(impulse, &busy);
        if (test_cursor(impulse) != cursor || !!busy == paused)
            fault = "wrong impulse status or cursor";
        status(stream, &flags);
        if (!!(flags & stream_playing) != !!left || !!(flags & DSSTREAMSTATUS_READY) != (left < 2))
            fault = "music status disagrees with playback";
        for (unsigned k = 0; k < 2; ++k)
            if ((state[first ^ k] == XMEDIAPACKET_STATUS_PENDING) != (k < left))
                fault = "wrong music slot returned";
    }
    *key = (((left * 2 + first) * 2 + at) * 2 + paused) * 2 + cursor;
    test_watch_free(stream->first);
    flush(stream);
    if (left && !test_freed())
        fault = "flush kept a music packet";
    IDirectSound_Release(device);
    return fault;
}

/* The game gives the device at most 40 mono channels. Run five rounds
   of 40 starts, a pair of chunks each. In each round the first sound
   ends while the others fade. Its channel takes a new sound immediately.
   A level change cuts off all of them in the same picture. */
static int crowd(void)
{
    enum { channels = 40, starts = 200 };
    LPDIRECTSOUNDSTREAM active[channels];
    BYTE samples[block] = {10};
    DWORD result[channels][2];
    test_clock(0);
    DirectSoundCreate(NULL, &device, NULL);
    XBOXADPCMWAVEFORMAT format = {{WAVE_FORMAT_XBOX_ADPCM, 1, 44100, 689 * block, block, 4, 2}, 64};
    DSSTREAMDESC desc = {.dwMaxAttachedPackets = 2, .lpwfxFormat = &format.wfx};
    DSENVELOPEDESC envelope = {.dwEG = DSEG_AMPLITUDE, .dwMode = DSEG_MODE_ATTACK,
                               .dwRelease = release_ticks, .dwSustain = 255};
    for (unsigned i = 0; i < channels; ++i) {
        IDirectSound_CreateSoundStream(device, &desc, active + i, NULL);
        IDirectSoundStream_SetHeadroom(active[i], 0);
        IDirectSoundStream_SetPitch(active[i], 0);
        IDirectSoundStream_SetEG(active[i], &envelope);
    }
    fault = NULL;
    now = 0;
    for (unsigned base = 0; base < starts; base += channels) {
        for (unsigned i = 0; i < channels; ++i) {
            for (unsigned k = 0; k < 2; ++k) {
                XMEDIAPACKET p = {samples, i ? block : 4, NULL, &result[i][k], NULL, NULL};
                if (submit(active[i], &p, NULL) != S_OK)
                    fault = "a free channel refused a packet";
            }
            discontinuity(active[i]);
            if (i)
                IDirectSoundStream_FlushEx(active[i], 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
        }
        written = 0;
        test_at_frame(now + 2);
        DirectSoundDoWork();
        if (written != 2 || heard[0] != 400 || heard[1] != 400 || result[0][0] || result[0][1])
            fault = "a voice went missing";
        flush(active[0]);
        XMEDIAPACKET next = {samples, block, NULL, result[0], NULL, NULL};
        submit(active[0], &next, NULL);
        discontinuity(active[0]);
        test_at_frame(now + 3);
        for (unsigned i = 0; i < channels; ++i) {
            flush(active[i]);
            if (result[i][0] != (DWORD)E_FAIL || (i && result[i][1] != (DWORD)E_FAIL))
                fault = "level change kept a packet";
        }
        now += 4;
        test_at_frame(now);
        DirectSoundDoWork();
        if (written != 4 || heard[2] != 400 || heard[3])
            fault = "wrong sound across restart or level change";
    }
    IDirectSound_Release(device);
    puts(fault ? fault : "PASS 200 starts through 40 mono channels");
    return fault != NULL;
}

/* A packet boundary must sound like the middle of the recording. Returning
   the bytes lets the game reuse them at once. A halt or a gap must not
   leave a trace of the previous sound in the new one.

   Queue one or four samples, play one or five frames, or halt. The
   reference keeps the recording since the last halt or gap. At half
   a sample it uses the eight measured weights, with silence outside
   what has arrived. */
enum edge_action { single, four, frame, block_mix, stop };
static unsigned half_steps;

static const char *edges(struct path path, unsigned *key)
{
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 1, 24000 * half_steps, 48000 * half_steps, 2, 16, 0};
    DSSTREAMDESC desc = {.dwMaxAttachedPackets = 2, .lpwfxFormat = &wave};
    int16_t data[max_steps][4], tape[4 * max_steps + 8] = {0};
    DWORD result[max_steps];
    unsigned ends[max_steps], first = 0, queued = 0, end = 3, phase = 6;
    test_clock(0);
    DirectSoundCreate(NULL, &device, NULL);
    IDirectSound_CreateSoundStream(device, &desc, &stream, NULL);
    IDirectSoundStream_SetHeadroom(stream, 0);
    now = 0;
    fault = NULL;
    for (int i = 0; i < path.length && !fault; ++i) {
        unsigned action = path.steps[i];
        if (action <= four && queued - first < 2) {
            unsigned length = action == single ? 1 : 4;
            for (unsigned j = 0; j < length; ++j)
                tape[end++] = data[queued][j] = length == 1 ? 2048 : -4096;
            ends[queued] = end;
            XMEDIAPACKET p = {data[queued], 2 * length, NULL, result + queued, NULL, NULL};
            if (submit(stream, &p, NULL) != S_OK)
                fault = "refused a free packet slot";
            ++queued;
        } else if (action == stop) {
            flush(stream);
            first = queued;
            memset(tape, 0, sizeof(tape));
            end = 3;
            phase = 6;
        } else if (action == frame || action == block_mix) {
            unsigned frames = action == frame ? 1 : 5;
            written = 0;
            now += frames;
            test_at_frame(now);
            DirectSoundDoWork();
            for (unsigned j = 0; j < frames; ++j) {
                int sample = 0;
                if (phase < 2 * end) {
                    int16_t *p = tape + phase / 2;
                    sample = phase % 2 ? (1225 * (p[0] + p[1]) - 245 * (p[-1] + p[2]) +
                                          49 * (p[-2] + p[3]) - 5 * (p[-3] + p[4])) / 2048 : *p;
                    phase += half_steps;
                } else {
                    memset(tape, 0, sizeof(tape));
                    end = 3;
                    phase = 6;
                    first = queued;
                }
                if (written != frames || heard[j] != sample)
                    fault = "wrong sample at a packet edge";
            }
        }
        while (first < queued && phase >= 2 * ends[first]) {
            if (result[first] != XMEDIAPACKET_STATUS_SUCCESS)
                fault = "late packet return";
            memset(data[first++], 0, sizeof(data[0]));
        }
        if (stream->count != queued - first)
            fault = "wrong number of packets";
    }
    /* Keep the last three samples and the half step. Also keep the current
       sample and both lengths left, or how far past the end we are if empty.
       The next packet has one or four samples. */
    *key = phase % 2;
    for (unsigned j = 1; j <= 3; ++j)
        *key = *key * 3 + (tape[phase / 2 - j] > 0) + 2 * (tape[phase / 2 - j] < 0);
    *key = *key * 9 + (first == queued ? phase / 2 - end : 4 + ends[first] - phase / 2);
    *key = *key * 3 + (first == queued ? 0 : 1 + (tape[phase / 2] > 0));
    *key = *key * 5 + (first == queued ? 0 : end - ends[first]);
    IDirectSound_Release(device);
    return fault;
}

/* A pause keeps the voice at the same point of its pitch and level
   swings. Check the cutoff shift alongside the level. Changing
   the size of a mix must leave the result alone.

   Move one sample, one step or a quarter turn, pause, resume, or
   change the depths. Compare both oscillators with the four straight
   sides, including the delay. Only the phase and settings matter. */
enum wave_action { sample, step_wave, quarter, hold_wave, resume_wave, reverse };

static const char *waves(struct path path, unsigned *key)
{
    static int16_t data[32 * 32 * 2 * max_steps + 1];
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 1, 48000, 96000, 2, 16, 0};
    DSSTREAMDESC desc = {.dwMaxAttachedPackets = 1, .lpwfxFormat = &wave};
    XMEDIAPACKET packet = {data, sizeof(data), NULL, NULL, NULL, NULL};
    unsigned age = 0, start = 0, paused = 0;
    int sign = 1;
    test_clock(0);
    DirectSoundCreate(NULL, &device, NULL);
    IDirectSound_CreateSoundStream(device, &desc, &stream, NULL);
    IDirectSoundStream_SetPitch(stream, 0);
    submit(stream, &packet, NULL);
    now = 0;
    fault = NULL;
    for (int i = -1; i < path.length && !fault; ++i) {
        unsigned action = i < 0 ? reverse : path.steps[i];
        if (action == reverse) {
            start = age;
            if (i >= 0)
                sign = -sign;
            DSLFODESC pitch = {.dwLFO = 1, .dwDelay = 1, .dwDelta = 512, .lPitchModulation = sign * 8};
            DSLFODESC level = {.dwDelta = 512, .lAmplitudeModulation = sign * 8, .lFilterCutOffRange = sign * 16};
            IDirectSoundStream_SetLFO(stream, &pitch);
            IDirectSoundStream_SetLFO(stream, &level);
        } else if (action == hold_wave || action == resume_wave) {
            paused = action == hold_wave;
            IDirectSoundStream_Pause(stream, paused ? DSSTREAMPAUSE_PAUSE : DSSTREAMPAUSE_RESUME);
        } else {
            unsigned frames = action == sample ? 1 : action == step_wave ? 32 : 1024;
            written = 0;
            test_at_frame(now += frames);
            DirectSoundDoWork();
            if (!paused)
                age += frames;
        }
        if (stream->age != age)
            fault = "a pause moved the oscillator";
        if (paused)
            continue;
        unsigned tick = (age - start) / 32;
        double level = sign * (1 - abs((int)((tick + 32) % 128) - 64) / 32.0);
        double pitch = tick ? sign * (1 - abs((int)((tick + 31) % 128) - 64) / 32.0) : 0;
        if (sound_modulate(stream, 256) != 32 - (age - start) % 32 ||
            stream->player.step != sound_rate(256 * pitch) || stream->cutoff_shift != level ||
            !(fabs(20 * log10(stream->amplitude) - level) <= 1e-10))
            fault = "wrong pitch, level or corner";
        /* Probe every sample still to play in this step,
           even when a pause or a change of depth divided the block. */
        unsigned offset = (age - start) % 32;
        /* The pitch wave lags the level by exactly one step. */
        double from = pow(10, pitch / 20), to = pow(10, level / 20);
        struct sound_pair probe[32];
        for (unsigned j = 0; j < 32; ++j)
            probe[j] = (struct sound_pair){1, -1};
        sound_shape(stream, probe, 32 - offset, now);
        for (unsigned j = offset; j < 32; ++j) {
            double expected = ((32 - j) * from + j * to) / 32;
            if (fabs(probe[j - offset].left - expected) > 1e-12 || probe[j - offset].right != -probe[j - offset].left)
                fault = "wrong glide of oscillator level";
        }
    }
    age -= start;
    *key = (age % 4096 + (age < 32 ? 4096 : 0)) * 4 + 2 * paused + (sign < 0);
    IDirectSound_Release(device);
    return fault;
}

/* Start a release 13 samples into the level oscillator's first step.
   A pause holds the oscillator while the fade continues. The two
   clocks and the pause flag determine all future samples. */
enum glide_action { one_sample, chip_frame, pause_glide, resume_glide };

static const char *glides(struct path path, unsigned *key)
{
    start();
    IDirectSoundStream_SetLFO(stream, &(DSLFODESC){.dwDelta = 512, .lAmplitudeModulation = 64});
    feed(longest);
    test_at_frame(13);
    DirectSoundDoWork();
    IDirectSoundStream_FlushEx(stream, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
    unsigned elapsed = 0, played = 0;
    for (int i = 0; i < path.length && !fault; ++i) {
        unsigned action = path.steps[i];
        if (action == pause_glide || action == resume_glide) {
            held = action == pause_glide;
            IDirectSoundStream_Pause(stream, held ? DSSTREAMPAUSE_PAUSE : DSSTREAMPAUSE_RESUME);
            continue;
        }
        unsigned frames = action == one_sample ? 1 : 32;
        written = 0;
        test_at_frame(13 + elapsed + frames);
        DirectSoundDoWork();
        for (unsigned j = 0; j < frames; ++j, ++elapsed) {
            /* Nine steps stay on the rising side, a quarter dB per step. */
            unsigned age = 13 + played, tick = age / 32, k = age % 32;
            double from = tick ? pow(10, (tick - 1) / 80.0) : 1;
            double to = pow(10, tick / 80.0);
            double gain = (from + (to - from) * k / 32) * fade_level(fade_frames - elapsed);
            if (written != frames || heard[j] != (held ? 0 : lrint(1024 * gain)))
                fault = "wrong gain across a split or paused release";
            played += !held;
        }
    }
    /* Each clock counts at most nine whole steps and nine singles. */
    *key = ((elapsed / 32 * 10 + elapsed % 32) * 100 + played / 32 * 10 + played % 32) * 2 + held;
    IDirectSound_Release(device);
    return fault;
}

/* The driver uses 0.1 s on a channel and 0.25 s on reset. At the
   deadline a packet ending exactly there succeeds, a longer one gives
   back just the played bytes, and the work call delivers both results. */
static int deadline(unsigned ticks, unsigned extra)
{
    unsigned length = 15 * ticks * 32;
    static int16_t data[23 * 15 * 32 + 1];
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 1, 48000, 96000, 2, 16, 0};
    DSSTREAMDESC desc = {.dwMaxAttachedPackets = 1, .lpwfxFormat = &wave, .lpfnCallback = completed};
    DSENVELOPEDESC env = {.dwEG = DSEG_AMPLITUDE, .dwMode = DSEG_MODE_ATTACK, .dwSustain = 255, .dwRelease = ticks};
    struct chunk *c = chunks;
    XMEDIAPACKET p = {data, 2 * (length + extra), &c->done, &c->status, c, NULL};
    written = returned = 0;
    submitted = 1;
    fault = NULL;
    test_clock(0);
    DirectSoundCreate(NULL, &device, NULL);
    IDirectSound_CreateSoundStream(device, &desc, &stream, NULL);
    IDirectSoundStream_SetEG(stream, &env);
    submit(stream, &p, NULL);
    test_watch_free(stream->first);
    IDirectSoundStream_FlushEx(stream, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
    test_at_frame(length - 1);
    DirectSoundDoWork();
    if (returned || c->status != XMEDIAPACKET_STATUS_PENDING)
        fault = "early release";
    written = 0;
    test_at_frame(length);
    DWORD flags;
    status(stream, &flags);
    if (returned || flags != DSSTREAMSTATUS_READY || c->done != 2 * length ||
        c->status != (extra ? (DWORD)E_FAIL : XMEDIAPACKET_STATUS_SUCCESS))
        fault = "wrong status or byte count at release";
    DirectSoundDoWork();
    if (returned != 1 || !test_freed())
        fault = "missing callback or packet release";
    IDirectSound_Release(device);
    if (fault)
        printf("%s after submit %u, release %u, wait %u\n", fault, length + extra, ticks, length);
    return fault != NULL;
}

/* At step 1 and Q = 1 a click of 8 gives successive bands 8 and -4.
   The driver writes 0xd000 for half level. Signed, that is -12288,
   so the output adds -3/2 times half the preceding band. */
static int half_level(void)
{
    struct sound_filter filter = {0};
    DSFILTERDESC cut = {DSFILTER_MODE_PARAMEQ, 1, {0, 0xd000}};
    struct sound_pair click[3] = {{8, 8}};
    sound_filter_apply(&filter, &cut, 1, 0, click, 3);
    if (click[0].left != 8 || click[1].left != -6 || click[2].left != 3) {
        printf("half level click gave %g %g %g, expected 8 -6 3\n", click[0].left, click[1].left, click[2].left);
        return 1;
    }
    return 0;
}

/* At step 1 and Q = 0 the low output is the input. The last two
   inputs therefore give the band, even across a change of gain.
   Try clicks, gain changes and switching off from each state the search expands. */
static const char *peak_changes(struct path path, unsigned *key)
{
    static const DWORD words[] = {0, 0xd000, 0x2000};
    static const double gains[] = {0, -1.5, 1};
    struct sound_filter filter = {0};
    int last = 0, older = 0;
    *key = 0;
    for (int i = 0; i < path.length; ++i) {
        unsigned action = path.steps[i];
        int off = action == 6;
        unsigned setting = off ? 0 : action / 2;
        DSFILTERDESC desc = {off ? DSFILTER_MODE_BYPASS : DSFILTER_MODE_PARAMEQ, 0, {0, words[setting]}};
        int x = action % 2;
        struct sound_pair sample = {x, -x};
        sound_filter_apply(&filter, &desc, 1, 0, &sample, 1);
        double expected = x + gains[setting] * (last - older);
        if (sample.left != expected || sample.right != -expected)
            return "wrong band or gain";
        older = off ? 0 : last;
        last = x;
        *key = off ? 0 : 1 + 4 * setting + 2 * older + last;
    }
    return NULL;
}

/* A change of gain must not discard the band the voice has built up.
   Follow the integrators directly, including a cut and a zero gain,
   over the eight quality settings the driver can write. */
static int peaks(void)
{
    struct sound_filter filter = {0};
    const int gains[] = {8192, -12288, 0, 32767};
    double low = 0, band = 0;
    for (unsigned quality = 0; quality <= 7; ++quality) {
        double q = exp2(-(double)quality);
        for (unsigned part = 0; part < 4; ++part) {
            int gain = gains[part];
            DWORD word = gain & 0xffff;
            DSFILTERDESC desc = {DSFILTER_MODE_PARAMEQ, quality, {0xf000, word}};
            struct sound_pair block[37] = {{8000, -8000}};
            sound_filter_apply(&filter, &desc, 1, 0, block, 37);
            for (unsigned i = 0; i < 37; ++i) {
                double x = i ? 0 : 8000;
                double y = x + gain / 8192.0 * q * band;
                band += .5 * (x - low - q * band);
                low += .5 * band;
                if (!(fabs(block[i].left - y) <= 1e-7 && fabs(block[i].right + y) <= 1e-7)) {
                    printf("wrong peak at quality %u gain %d frame %u\n", quality, gain, i);
                    return 1;
                }
            }
        }
    }
    puts("PASS voice peaks at all eight quality settings");
    return 0;
}

/* The low nibble clips the predictor. The high one then subtracts
   30 using the larger step. Stereo PCM must keep the two sides apart. */
static void samples(void)
{
    BYTE codes[block] = {0xf8, 0x7f, 0, 0, 0xf7};
    struct sound_format packed = {{WAVE_FORMAT_XBOX_ADPCM, 1, 44100, 689 * block, block, 4, 2}, 64};
    struct sound_block cache = {0};
    struct sound_span span = sound_span(&packed, codes, block);
    int16_t out[3][2];
    sound_samples(&packed, &span, 0, 3, &cache, out);
    assert(out[0][0] == 32760 && out[1][0] == 32767 && out[2][0] == 32737);
    struct sound_format stereo = {{WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0}};
    BYTE pair[] = {1, 0, 2, 0};
    span = sound_span(&stereo, pair, sizeof(pair));
    sound_sample(&stereo, &span, 0, &cache, out[0]);
    assert(out[0][0] == 1 && out[0][1] == 2);
    sound_sample(&stereo, &span, 1, &cache, out[0]);
    assert(!out[0][0] && !out[0][1]);
}

/* A click 21 degrees to the right reaches the left ear 7.8 frames
   later, rounded to eight. Split the block before it gets there. */
static void direction(void)
{
    struct sound_ears ears;
    struct sound_pair click[sound_block_frames] = {{1, 1}}, out[sound_block_frames];
    sound_ear_filter(&ears, 7, 1, click, out, 1);
    assert(!out[0].left && fabs(out[0].right - 0.139433) < 1e-6);
    sound_ear_filter(&ears, 7, 0, click + 1, out, 8);
    assert(!out[6].left && fabs(out[7].left - 0.0376814) < 1e-6);

    sound_ear_filter(&ears, -7, 1, click, out, 1);
    assert(!out[0].right && fabs(out[0].left - 0.139433) < 1e-6);
}

/* A move takes two half blocks. Turning back midway starts from the
   gain reached so far. A click on the last frame measures the right
   ear's first tap without any delay or echo from the preceding block. */
static const char *turn(struct path path, unsigned *key)
{
    enum { half = sound_block_frames / 2 };
    struct sound_ears ears;
    struct sound_pair click[half] = {0}, out[half];
    unsigned side = 0, position = 0;
    sound_ear_filter(&ears, 0, 1, click, out, 1);
    click[half - 1].right = 1;
    for (int i = 0; i < path.length; ++i) {
        unsigned next = path.steps[i];
        int moved = sound_ear_filter(&ears, next * 30, 0, click, out, half);
        if (moved != (next != side))
            return "wrong movement reported";
        /* Eight halvings are exact in units of 1/256 of a turn to the side. */
        position = moved ? (position + next * 256) / 2 : next * 256;
        double gain = 0.001754 + (0.357039 - 0.001754) * position / 256;
        if (!(fabs(out[half - 1].right - gain) <= 1e-6))
            return "jump in the right ear";
        side = next;
    }
    *key = 2 * position + side;
    return NULL;
}

/* Only a level envelope in attack mode may change the gain. */
static void attack(void)
{
    start();
    DSENVELOPEDESC env = {.dwEG = DSEG_AMPLITUDE, .dwAttack = 1, .dwSustain = 255};
    IDirectSoundStream_SetEG(stream, &env);
    assert(sound_attack_gain(stream, 0) == 1);
    env.dwMode = DSEG_MODE_ATTACK;
    IDirectSoundStream_SetEG(stream, &env);
    assert(sound_attack_gain(stream, 256) == 0.5);
    flush(stream);
    assert(!stream->player.phase && stream->empty_at != sound_device.frame);
    IDirectSound_Release(device);
}

int main(void)
{
    samples();
    direction();
    attack();
    static const char *const directions[] = {"front", "right"};
    int failed = search(directions, 2, 8, turn);
    unit = 1;
    failed |= search(names, halt + 1, 10, replay);
    unit = sound_attack_frames;
    failed |= search(names, halt + 1, 8, replay);
    static const char *const actions[] = {"pause", "resume", "rewind", "music", "frame", "late", "halt"};
    failed |= search(actions, new_level + 1, 10, menu);
    static const char *const packets[] = {"single", "four", "frame", "block", "halt"};
    for (half_steps = 1; half_steps <= 7; half_steps += 6)
        failed |= search(packets, stop + 1, 10, edges);
    static const char *const controls[] = {"sample", "step", "quarter", "pause", "resume", "reverse"};
    failed |= search(controls, reverse + 1, 9, waves);
    static const char *const fade_steps[] = {"sample", "step", "pause", "resume"};
    failed |= search(fade_steps, resume_glide + 1, 9, glides);
    for (unsigned extra = 0; extra <= 1; ++extra) {
        failed |= deadline(9, extra);
        failed |= deadline(23, extra);
    }
    static const char *const changes[] = {"flat", "flat-click", "cut", "cut-click", "boost", "boost-click", "off"};
    failed |= search(changes, 7, 6, peak_changes);
    return failed | half_level() | peaks() | crowd();
}
