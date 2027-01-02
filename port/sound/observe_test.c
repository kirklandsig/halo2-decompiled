/* What the tests see of the device from inside, and what they put in front of
   calls it makes (test_bench.py's OBSERVED; the linker's --wrap): a clock
   that they set, a watch on one block of memory until it is freed and, on
   Linux, a count of the tries to load PulseAudio's library. */
#include "checks.h"
#include <stdio.h>
#include <stdlib.h>

#ifndef _WIN32
static int pulse_attempts;
void *__real_dlopen(const char *name, int flags);

/* Counts attempts to load PulseAudio's library by the name "libpulse.so.0".
   If SOUND_TEST_HIDE_PULSE is set, those attempts return NULL.
   All other calls go to dlopen. */
void *__wrap_dlopen(const char *name, int flags)
{
    if (name && !strcmp(name, "libpulse.so.0")) {
        ++pulse_attempts;
        if (getenv("SOUND_TEST_HIDE_PULSE"))
            return NULL;
        void *library = __real_dlopen(name, flags);
        if (!library)
            puts("NO libpulse.so.0");
        return library;
    }
    return __real_dlopen(name, flags);
}

int test_pulse_attempts(void) { return pulse_attempts; }
#endif

int test_sink_open(void) { return sound_output_active(); }

/* The test clock, in nanoseconds. The test's main thread sets it while the mixer's thread may read it, so both use it by
   atomic calls. One of 64 bits needs an address that 8 divides. */
uint64_t __real_sound_now(void);
static int use_test_clock;
static uint64_t current __attribute__((aligned(8)));

uint64_t __wrap_sound_now(void)
{
    return __atomic_load_n(&use_test_clock, __ATOMIC_ACQUIRE) ? __atomic_load_n(&current, __ATOMIC_ACQUIRE) : __real_sound_now();
}

/* Sets the test clock to NS and selects it until test_real_clock is called. */
static void set_test_clock(uint64_t ns)
{
    __atomic_store_n(&current, ns, __ATOMIC_RELEASE);
    __atomic_store_n(&use_test_clock, 1, __ATOMIC_RELEASE);
}

void test_clock(DWORD ms) { set_test_clock((uint64_t)ms * 1000000); }
void test_advance(DWORD ms) { __atomic_add_fetch(&current, (uint64_t)ms * 1000000, __ATOMIC_RELEASE); }

/* Sets the test clock to the first moment at which FRAME frames are due. */
void test_at_frame(DWORD frame)
{
    set_test_clock(((uint64_t)frame * 1000000000 + sound_output_rate - 1) / sound_output_rate);
}

DWORD test_mix_frame(void) { return (DWORD)sound_device.frame; }
void test_real_clock(void) { __atomic_store_n(&use_test_clock, 0, __ATOMIC_RELEASE); }

/* Reads up to COUNT frames of a sound's data into OUT as pairs. Returns how
   many frames the data has in all, which can be more than COUNT. */
DWORD test_samples(const WAVEFORMATEX *wave, const BYTE *data, DWORD size, short *out, DWORD count)
{
    struct sound_format format = {0};
    struct sound_block block = {0};
    sound_copy_format(&format, wave);
    struct sound_span span = sound_span(&format, data, size);
    for (DWORD i = 0; i < count && i < span.frames; ++i)
        sound_sample(&format, &span, i, &block, out + 2 * i);
    return (DWORD)span.frames;
}

static void *watched;
static int freed;
void __real_free(void *address);

void test_watch_free(void *address)
{
    watched = address;
    freed = 0;
}

int test_freed(void) { return freed; }

void __wrap_free(void *address)
{
    if (address && address == watched) {
        ++freed;
        watched = NULL;
    }
    __real_free(address);
}

int test_device_references(void) { return sound_device.references; }

int test_buffer_count(void)
{
    int count = 0;
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next)
        ++count;
    return count;
}

int test_stream_count(void)
{
    int count = 0;
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next)
        ++count;
    return count;
}

int test_places_and_glides(void) { return sound_device.places_and_glides; }
DWORD test_stream_flags(LPDIRECTSOUNDSTREAM s) { return s->flags; }
DWORD test_bin_headroom(DWORD bin) { return sound_device.headroom[bin]; }
const struct listener_settings *test_listener(void) { return &sound_device.listener; }
const struct source_settings *test_source(LPDIRECTSOUNDBUFFER b) { return &b->spatial; }
const struct voice_settings *test_buffer_voice(LPDIRECTSOUNDBUFFER b) { return &b->voice; }
const struct voice_settings *test_stream_voice(LPDIRECTSOUNDSTREAM s) { return &s->voice; }
DWORD test_cursor(LPDIRECTSOUNDBUFFER b) { return sound_cursor(&b->format, b->player.phase, &b->samples); }
LONG test_pitch(LPDIRECTSOUNDSTREAM s) { return (LONG)s->pitch; }
DWORD test_rate(LPDIRECTSOUNDSTREAM s) { return (DWORD)s->player.step; }
const DSLFODESC *test_lfo(LPDIRECTSOUNDSTREAM s, DWORD index) { return &s->lfo[index]; }
const DSENVELOPEDESC *test_envelope(LPDIRECTSOUNDSTREAM s) { return &s->envelope; }
LPDIRECTSOUNDBUFFER test_output(LPDIRECTSOUNDSTREAM s) { return s->output; }
const DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *test_effect(DWORD index) { return &sound_device.image->settings[index]; }
const DSEFFECTIMAGELOC *test_location(void) { return &sound_device.image->location; }
