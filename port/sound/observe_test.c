/* Test-only observations and a controllable clock on the host side of the ABI. */
#include "checks.h"

uint64_t __real_sound_now(void);
static int use_test_clock;
static uint64_t current;

uint64_t __wrap_sound_now(void)
{
    return use_test_clock ? current : __real_sound_now();
}

void test_clock(DWORD ms)
{
    current = (uint64_t)ms * 1000000;
    use_test_clock = 1;
}
void test_advance(DWORD ms) { current += (uint64_t)ms * 1000000; }
void test_real_clock(void) { use_test_clock = 0; }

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

int test_device_count(void) { return sound_device.references; }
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
int test_light_spatial(void) { return sound_device.light_spatial; }
DWORD test_stream_flags(LPDIRECTSOUNDSTREAM s) { return s->flags; }
DWORD test_bin_headroom(DWORD bin) { return sound_device.headroom[bin]; }
const struct listener_settings *test_listener(void) { return &sound_device.listener; }
const struct source_settings *test_source(LPDIRECTSOUNDBUFFER b) { return &b->spatial; }
const struct voice_settings *test_buffer_voice(LPDIRECTSOUNDBUFFER b) { return &b->voice; }
const struct voice_settings *test_stream_voice(LPDIRECTSOUNDSTREAM s) { return &s->voice; }
DWORD test_cursor(LPDIRECTSOUNDBUFFER b) { return (DWORD)b->position; }
LONG test_pitch(LPDIRECTSOUNDSTREAM s) { return s->pitch; }
const DSLFODESC *test_lfo(LPDIRECTSOUNDSTREAM s, DWORD index) { return &s->lfo[index]; }
const DSENVELOPEDESC *test_envelope(LPDIRECTSOUNDSTREAM s) { return &s->envelope; }
LPDIRECTSOUNDBUFFER test_output(LPDIRECTSOUNDSTREAM s) { return s->output; }
const DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *test_effect(DWORD index) { return &sound_device.image->settings[index]; }
const DSEFFECTIMAGELOC *test_location(void) { return &sound_device.image->location; }
