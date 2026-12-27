/* Gives sound tests a clock they control and access to the device's private state through observe_test.c.
   C++ tests call the device as the game does and use CHECK to report results.
   C tests have the game's calls by their symbols. */
#ifndef PORT_SOUND_CHECKS_H
#define PORT_SOUND_CHECKS_H
#ifdef __cplusplus
#include <xtl.h>
#elif !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* the clocks and the sleep, in strict C */
#endif
#include "state.h"

/* The buffer play flag and the compressed block format used by the game. */
enum { play_looping = 1, adpcm_bytes_per_channel = 36, adpcm_frames_per_block = 64 };

#ifdef __cplusplus
extern "C" {
#endif
/* ---- the clock and the device, from outside (observe_test.c) ---- */

void __cdecl test_clock(DWORD ms); /* from here on the test moves the time */
void __cdecl test_advance(DWORD ms);
void __cdecl test_at_frame(DWORD frame);
DWORD __cdecl test_mix_frame(void);
int __cdecl test_pulse_attempts(void);
int __cdecl test_sink_open(void);
void __cdecl test_real_clock(void);
/* Returns the total number of frames in the data. Writes up to COUNT
   of them into OUT, with two shorts per frame. */
DWORD __cdecl test_samples(const WAVEFORMATEX *wave, const BYTE *data, DWORD size, short *out, DWORD count);
void __cdecl test_watch_free(void *address);
int __cdecl test_freed(void); /* 1 if the address has been freed since test_watch_free, 0 otherwise */
int __cdecl test_device_references(void);
int __cdecl test_buffer_count(void);
int __cdecl test_stream_count(void);
DWORD __cdecl test_stream_flags(LPDIRECTSOUNDSTREAM s);
int __cdecl test_places_and_glides(void);
DWORD __cdecl test_bin_headroom(DWORD bin);
const struct listener_settings *__cdecl test_listener(void);
const struct source_settings *__cdecl test_source(LPDIRECTSOUNDBUFFER b);
const struct voice_settings *__cdecl test_buffer_voice(LPDIRECTSOUNDBUFFER b);
const struct voice_settings *__cdecl test_stream_voice(LPDIRECTSOUNDSTREAM s);
DWORD __cdecl test_cursor(LPDIRECTSOUNDBUFFER b);
LONG __cdecl test_pitch(LPDIRECTSOUNDSTREAM s);
DWORD __cdecl test_rate(LPDIRECTSOUNDSTREAM s); /* samples a second, times 4096 */
const DSLFODESC *__cdecl test_lfo(LPDIRECTSOUNDSTREAM s, DWORD index);
const DSENVELOPEDESC *__cdecl test_envelope(LPDIRECTSOUNDSTREAM s);
LPDIRECTSOUNDBUFFER __cdecl test_output(LPDIRECTSOUNDSTREAM s);
const DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *__cdecl test_effect(DWORD index);
const DSEFFECTIMAGELOC *__cdecl test_location(void);
#ifdef __cplusplus
int __cdecl printf(const char *, ...);
}

/* ---- the tests in C++ ---- */

static int failed;
static void check(const char *name, bool pass, int line)
{
    printf("%s %s line %d\n", pass ? "PASS" : "FAIL", name, line);
    if (!pass)
        ++failed;
}
#define CHECK(call, expr) check(#call, !!(expr), __LINE__)
static int finish()
{
    printf("DONE\n");
    return failed != 0;
}

static LPDIRECTSOUND open_device()
{
    LPDIRECTSOUND sound = NULL;
    HRESULT hr = DirectSoundCreate(NULL, &sound, NULL);
    CHECK(DirectSoundCreate, SUCCEEDED(hr) && sound);
    return sound;
}

static DSBUFFERDESC buffer_desc(WAVEFORMATEX *format, DWORD size)
{
    DSBUFFERDESC desc = {};
    desc.dwSize = sizeof(desc);
    desc.lpwfxFormat = format;
    desc.dwBufferBytes = size;
    return desc;
}

static LPDIRECTSOUNDSTREAM open_stream(LPDIRECTSOUND sound, WAVEFORMATEX *wave, DWORD capacity,
                                       port_dsstream_callback callback = NULL, void *context = NULL)
{
    DSSTREAMDESC desc = {};
    desc.lpwfxFormat = wave;
    desc.dwMaxAttachedPackets = capacity;
    desc.lpfnCallback = callback;
    desc.lpvContext = context;
    LPDIRECTSOUNDSTREAM stream = NULL;
    HRESULT hr = IDirectSound_CreateSoundStream(sound, &desc, &stream, NULL);
    CHECK(IDirectSound_CreateSoundStream, SUCCEEDED(hr) && stream);
    return stream;
}

static DWORD buffer_status(LPDIRECTSOUNDBUFFER b)
{
    DWORD status = ~0ul;
    b->GetStatus(&status);
    return status;
}

static DWORD stream_status(LPDIRECTSOUNDSTREAM s)
{
    DWORD status = ~0ul;
    HRESULT hr = s->GetStatus(&status);
    CHECK(stream.GetStatus, SUCCEEDED(hr));
    return status;
}
#else
/* ---- the tests in C: they write the sounds or numbers that test.py judges ---- */

#include "routing.h"
#include <string.h>
#include <time.h>
#include "../runtime/monotonic.h"

/* The stream's calls, in the slots the game's compiled callers use. */
struct stream_calls {
    void *unused0;
    void (METHOD *release)(LPDIRECTSOUNDSTREAM);
    void *unused2;
    HRESULT (METHOD *status)(LPDIRECTSOUNDSTREAM, DWORD *);
    HRESULT (METHOD *submit)(LPDIRECTSOUNDSTREAM, XMEDIAPACKET *, XMEDIAPACKET *);
    void (METHOD *discontinuity)(LPDIRECTSOUNDSTREAM);
    void (METHOD *flush)(LPDIRECTSOUNDSTREAM);
};

static inline const struct stream_calls *test_stream_calls(LPDIRECTSOUNDSTREAM s)
{
    return (const void *)s->methods;
}

static inline void test_pause_ms(unsigned ms)
{
    struct timespec wait = {ms / 1000, (long)(ms % 1000) * 1000000};
    while (nanosleep(&wait, &wait))
        ;
}

/* Two channels, each sample I as its side's function gives it. */
static inline void test_fill_pairs(int16_t *out, unsigned frames, int16_t (*left)(unsigned), int16_t (*right)(unsigned))
{
    for (unsigned i = 0; i < frames; ++i) {
        out[2 * i] = left(i);
        out[2 * i + 1] = right(i);
    }
}

/* The effects image numbers its two rooms in reverse order. */
enum { first_room_effect = 9, second_room_effect = 8, crosstalk_effect = 10 };

ENTRY(XAudioDownloadEffectsImage, 16);
ENTRY(XAudioSetEffectData, 12);

/* Loads the effects image with EFFECT as the reverb index.
   Returns 1 if the call succeeds and supplies an image.
   As in the game, test_set_room then supplies the effect description. */
static inline int test_load_effects(unsigned effect)
{
    DSEFFECTIMAGELOC location = {.dwI3DL2ReverbIndex = effect, .dwCrosstalkIndex = crosstalk_effect};
    LPDSEFFECTIMAGEDESC image = NULL;
    return XAudioDownloadEffectsImage("room", &location, XAUDIO_DOWNLOADFX_XBESECTION, &image) == S_OK && image;
}

static inline void test_set_room(unsigned effect, const port_dsi3dl2reverb *settings)
{
    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION room;
    memset(&room, 0, sizeof(room));
    room.effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
    room.I3DL2Reverb = *settings;
    XAudioSetEffectData(effect, &room, NULL);
}

/* The same placed voice and delayed reflection let the position and level
   tests measure each route from its recorded samples. */
enum { test_room_delay = 3 * sound_output_rate / 20 };

/* Fill a sound with samples at least 3000 from zero, the odd ones negative. */
static inline void test_fill_level_samples(int16_t *samples, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        int value = (int)(3000 + (i * 7919u) % 5000u);
        samples[i] = (int16_t)(i % 2 ? -value : value);
    }
}

/* The first room: one reflection of its input at full level, test_room_delay
   frames later. ROLLOFF is its loss over distance. */
static inline void test_set_reflection(float rolloff)
{
    test_set_room(first_room_effect, &(const port_dsi3dl2reverb){
        .flDecayTime = 1, .flDecayHFRatio = 1, .flReflectionsDelay = (float)test_room_delay / sound_output_rate,
        .lReverb = -10000, .flHFReference = 5000, .flRoomRolloffFactor = rolloff});
}

/* Loads the first room with one full-level reflection. Returns zero if the image fails to load. */
static inline int test_load_reflection(void)
{
    if (!test_load_effects(first_room_effect))
        return 0;
    test_set_reflection(0);
    return 1;
}

ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(IDirectSoundBuffer_SetMixBins, 8);
ENTRY(IDirectSoundBuffer_SetMinDistance, 12);
ENTRY(IDirectSoundBuffer_SetMaxDistance, 12);
ENTRY(IDirectSoundBuffer_SetRolloffFactor, 12);

/* Make a mono 3D buffer on the game's four corners and room bin, or return NULL.
   FLT_MAX keeps the sound at full level at every distance. */
static inline LPDIRECTSOUNDBUFFER test_create_placed_voice(WAVEFORMATEX *format, float farthest)
{
    DSMIXBINVOLUMEPAIR pairs[] = {{bin_front_left, 0}, {bin_rear_left, 0}, {bin_front_right, 0},
                                  {bin_rear_right, 0}, {bin_rooms, 0}};
    DSMIXBINS routes = {sizeof(pairs) / sizeof(pairs[0]), pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_CTRL3D, 0, format, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (!b)
        return NULL;
    IDirectSoundBuffer_SetMixBins(b, &routes);
    IDirectSoundBuffer_SetMaxDistance(b, farthest, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetMinDistance(b, farthest == FLT_MAX ? FLT_MAX : 1, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetRolloffFactor(b, farthest != FLT_MAX, DS3D_IMMEDIATE);
    return b;
}
#endif
#endif
