/* A voice starts at the first sample, stays put while held and plays its
   last round once. At the end of a fade or a level it is silent. Its
   buffer is free within a step of the mixer. Every chunk comes back once, in
   order, even when a stop and the last sample share a picture.

   Replay the game's two-slot queue with a clock tick or a work call
   between submissions, a synchronized start, a fade or a channel reset.
   The clock can finish a packet but only the game delivers its callback.
   Search shortest orders first, then let each prefix play out. The
   second search pairs a looping impulse with two music packet slots.
   The crowd at the end fills the game's mono channels.

   clang -O2 -fms-extensions -Wno-ignored-attributes -Iport/platform -Wl,--wrap=sound_now \
     port/sound/playback_test.c port/sound/observe_test.c port/sound/common.c port/sound/device.c \
     port/sound/mixer.c port/sound/buffer.c port/sound/samples.c port/sound/modulation.c \
     port/sound/filter.c port/sound/routing.c port/sound/sums.c port/sound/environment.c \
     port/sound/ears.c port/sound/bus.c port/sound/reverb.c port/sound/distortion.c \
     port/sound/effects.c port/sound/waits.c port/sound/voice_source.c -Wl,--wrap=dlopen,--wrap=free \
     -lm -pthread -ldl -o build/playback_test && build/playback_test */
#include "checks.h"
#include "stream.c"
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

enum { release_ticks = 9, fade_frames = release_ticks * sound_envelope_frames,
       longest = 10 * sound_envelope_frames, block = adpcm_bytes_per_channel };
static int16_t heard[2 * longest + 1];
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

/* The buffer question can come before a work call. It decides whether
   sound_voice_assign_channel drops a sound that needs this voice.
   Asking does not mix less than a step, so the answer can be that old. */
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
                sample = lrint((double)sample * fading / fade_frames);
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
    /* The fade has nine possible ticks, plus a stopped and a running
       state. Each packet has zero to ten ticks left or is absent.
       Empty queues use the four end states instead of packet lengths. */
    enum { lengths = 12, empty_base = 3 * 2 * 11 * lengths * lengths };
    *key = (finished - returned) * 2 + held;
    *key = *key * 11 + stopped + (unit == 1 ? !!fading : fading / unit);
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
    IDirectSound_Release(device);
    if (test_buffer_count() || test_stream_count() || submitted != returned)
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
    DWORD state[2] = {0};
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
    flush(stream);
    IDirectSound_Release(device);
    return fault;
}

/* The game gives the device at most 40 mono channels. Run 200 starts
   in that many slots, a pair of chunks each. The first sound ends
   while the others fade. Its channel takes a new sound immediately.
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

int main(void)
{
    unit = 1;
    int failed = search(names, halt + 1, 10, replay);
    unit = sound_envelope_frames;
    failed |= search(names, halt + 1, 8, replay);
    static const char *const actions[] = {"pause", "resume", "rewind", "music", "frame", "late", "halt"};
    failed |= search(actions, new_level + 1, 10, menu);
    return failed | crowd();
}
