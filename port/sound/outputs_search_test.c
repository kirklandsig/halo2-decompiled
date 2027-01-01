/* The queue search checks the lead, the log and the waits for retries.
   At the other end of the same calls, check that each real output can
   lose its device, release it and play fresh sound on the next one.
   The mixer stays at six speakers. A stereo replacement must still
   play the center channel. Each frame is numbered across devices.

   Limits outside the search
   Steps                          Why left for a decision
   open, driver never returns     Only that call can release its handle safely.
   write, driver lies about play  The same answers come from working speakers.
   write, slow partial replies    Each AAudio timeout covers one call. A shared deadline needs testing on a headset.

   Run on 64-bit Linux. Add -DPORT_ANDROID_TEST -D'__INTRODUCED_IN(x)='
   -idirafter "$NDK/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include"
   for the phone too. Use the NDK's headers and the app test's AAudio.

   clang -O2 -DSOUND_SEARCH -D__stdcall= -Dclock_gettime=read_clock -Dnanosleep=advance \
     -rdynamic -Wl,--wrap=dlopen port/sound/outputs_search_test.c port/sound/outputs_test_wave.c \
     port/sound/outputs_test_alsa.c port/sound/outputs_test_pulse.c port/sound/alsa.c port/sound/pulse.c \
     port/sound/output.c port/sound/wave_file.c port/sound/host_output.c port/sound/clock_follow.c \
     -lm -pthread -ldl -o build/output_search && build/output_search */
#define _GNU_SOURCE
#include "../window/window_test_search.h"
#include "../runtime/monotonic.h"
#include "../runtime/host_settings.h"
#include <dlfcn.h>

/* Use the Windows width of long for the wave records on both sides.
   The system headers above and the clock keep their native types. */
#define _WIN32
#define long int
#include "output_windows.c"
#undef long
#undef _WIN32

/* Find the Linux stand-ins in this program. */
void *__real_dlopen(const char *, int);
void *__wrap_dlopen(const char *path, int flags)
{
    (void)path;
    return __real_dlopen(NULL, flags);
}
int port_host_fault_stack(void) { return 0; }

static uint64_t us;
void wave_tick(void);
int wave_running(void);
int alsa_running(void);
int pulse_running(void);
int reject_write, stop_playing;
static int freeze; /* add an hour to the next simulated wait */
static const char *fault;

int read_clock(clockid_t which, struct timespec *t)
{
    (void)which;
    *t = (struct timespec){us / 1000000, us % 1000000 * 1000};
    return 0;
}

int advance(const struct timespec *t, struct timespec *left)
{
    (void)left;
    us += t->tv_sec * 1000000ull + t->tv_nsec / 1000;
    if (freeze)
        us += 3600000000ull;
    freeze = 0;
    wave_tick();
    return 0;
}

enum action { play_more, remove_device, stereo, six, dry, nap, delayed, close_device, frozen, stuck, wrong_rate };
static const char *const names[] = {"play", "unplug", "pair", "six", "dry", "sleep", "wait-2s", "close", "frozen", "stuck", "44100"};
enum layout { surround_output, stereo_output, stereo_after_bad_rate };
static enum layout layout;
static int absent, delay_write;
static unsigned number, received, center_channel;

/* Check what reached the library, including the center at 181/256
   after a fold. PulseAudio itself handles the speaker change. */
void heard(const int16_t *data, unsigned frames, unsigned channels, int server)
{
    if (delay_write) {
        us += 2000000;
        delay_write = 0;
        wave_tick();
    }
    if (channels != (layout != surround_output && !server ? 2 : 6))
        fault = "wrong speaker count";
    for (unsigned i = 0; i < frames; ++i, data += channels) {
        int center = channels == 2 ? 181 : 0;
        if (data[0] != center + (int)received || data[1] != center - (int)received ||
            (channels == 6 && data[center_channel] != 256))
            fault = "wrong frame or missing center";
        received++;
    }
}

#ifdef PORT_ANDROID_TEST
/* Use the phone test's one-frame writes. Pick the device again only
   when the output opens. Fail a write halfway through a block. */
#define device phone
#define wrong_rate phone_rate
#include "../android/host/audio_test.c"
#undef wrong_rate
#undef device

static int phone_write(AAudioStream *s, const void *data, int32_t frames, int64_t timeout)
{
    if (reject_write && frames <= sound_host_period / 2)
        return AAUDIO_ERROR_DISCONNECTED;
    if (stop_playing) {
        us += timeout / 1000;
        return 0;
    }
    heard(data, 1, channels, 0);
    if (fault)
        return AAUDIO_ERROR_DISCONNECTED;
    return AAudioStream_write(s, data, frames, timeout);
}

static int phone_streams;
static aaudio_result_t open_phone_stream(AAudioStreamBuilder *builder, AAudioStream **stream)
{
    if (absent)
        return AAUDIO_ERROR_UNAVAILABLE;
    aaudio_result_t result = AAudioStreamBuilder_openStream(builder, stream);
    if (result == AAUDIO_OK)
        phone_streams++;
    return result;
}

#define AAudioStreamBuilder_openStream open_phone_stream
#define AAudioStream_write phone_write
#define play phone_play
#define device_channels phone_channels
#include "android/aaudio.c"
#undef device_channels
#undef play
#undef AAudioStream_write
#undef AAudioStreamBuilder_openStream

static int phone_open(void)
{
    opens = 2; /* Skip the app test's one scheduled failure. */
    phone = layout == stereo_after_bad_rate ? phone_rate : layout == stereo_output ? refuse_six : surround;
    return sound_aaudio_open();
}

static int phone_running(void) { return phone_streams - closed; }
#endif

struct adapter {
    const struct sound_host *output;
    int (*open)(void);
    int (*running)(void);
    int choices;
};
static const struct adapter adapters[] = {
    /* Only the phone can return a stream whose rate differs from the request. */
    {&sound_alsa_host, sound_alsa_open, alsa_running, wrong_rate},
    {&sound_pulse_host, sound_pulse_open, pulse_running, wrong_rate},
    {&sound_windows_host, sound_windows_open, wave_running, wrong_rate},
#ifdef PORT_ANDROID_TEST
    {&sound_aaudio_host, phone_open, phone_running, wrong_rate + 1},
#endif
};
static const struct adapter *test;
static int live, playing;

static void finish_device(int drain)
{
    uint64_t before = us;
    test->output->finish(drain);
    if (us - before > 3100000)
        fault = "close took too long";
    live = playing = 0;
    if (test->running())
        fault = "device left open";
}

static void open_device_again(void)
{
    int pair = layout != surround_output;
    setenv("SOUND_STAND_IN_SPEAKERS", pair ? "2-2" : "6-6", 1);
    const char *name = test->output == &sound_windows_host ? "wave" : test->output->name;
    /* ALSA accepts six even on a pair. Windows refuses the format. */
    int refuses_six = pair && test->output == &sound_windows_host;
    setenv("SOUND_STAND_IN_REFUSE", absent ? name : refuses_six ? "six" : "", 1);
    live = test->open() > 0;
    if (live != !absent || live != test->running())
        fault = "wrong result of open";
}

static void write_block(void)
{
    int16_t data[6 * sound_host_period] = {0};
    for (unsigned i = 0; i < sound_host_period; ++i) {
        data[6 * i] = number + i;
        data[6 * i + 1] = -(int)(number + i);
        data[6 * i + 2] = 256;
    }
    received = number;
#ifdef PORT_ANDROID_TEST
    played = number;
#endif
    uint64_t before = us;
    int was_to_freeze = freeze, ok = test->output->play(data, sound_host_period);
    if (was_to_freeze && !freeze)
        before += 3600000000ull;
    number += sound_host_period;
    if (us - before > 2020000)
        fault = "write never gives up";
    if (ok && !stop_playing && (reject_write || received != number))
        fault = "lost frames or missed disconnect";
    if (!ok) {
        if (!fault && !reject_write && !stop_playing)
            fault = "working device refused sound";
        finish_device(0);
    } else {
        playing = 1;
        if (test->output->holding)
            test->output->holding();
    }
    if (!freeze) /* else fill the device, so that a write has to wait */
        us += 10000;
    wave_tick();
}

/* A replacement disconnects the old handle. The next attempt gets
   the new format. A stuck wave device holds its blocks. The other
   outputs stop taking frames. */
static void step(int action)
{
    if (action == close_device) {
        finish_device(1);
        return;
    }
    if (action == dry || action == nap) {
        us += action == dry ? 300000 : 3600000000ull;
        wave_tick();
    }
    reject_write = action == remove_device || action == stereo || action == six || action == wrong_rate;
    if (reject_write) {
        absent = action == remove_device;
        if (live)
            write_block();
        layout = action == wrong_rate ? stereo_after_bad_rate : action == stereo ? stereo_output : surround_output;
        reject_write = 0;
    }
    if (!live)
        open_device_again();
    if (!live)
        return;
    delay_write = action == delayed;
    stop_playing = action == stuck;
    freeze = action == frozen;
    for (int i = 0; live && i < (stop_playing || freeze ? 12 : 1); ++i)
        write_block();
    if (stop_playing && live)
        fault = "driver took a reserve and stopped";
    stop_playing = freeze = 0;
}

static const char *replay(struct path p, unsigned *key)
{
    us = 1000000;
    number = absent = delay_write = freeze = 0;
    layout = surround_output;
    fault = NULL;
    setenv("SOUND_STAND_IN_SPEAKERS", "6-6", 1);
    unsetenv("SOUND_STAND_IN_REFUSE");
    if (test->output == &sound_alsa_host && sound_alsa_speakers() != 6)
        return "no surround device";
    open_device_again();
    for (int i = 0; i < p.length && !fault; i++)
        step(p.steps[i]);
    /* Whether the next block starts a stream matters on an underrun.
       The wave output also tracks its place in the ring and the pause. */
    *key = layout + 3 * (absent + 2 * live + 4 * playing);
    if (test->output == &sound_windows_host && live)
        *key += 24 * (next + wave_blocks * (paused + 2 * count_pending(wave_blocks)));
    absent = 0;
    if (!live)
        open_device_again();
    for (int i = 0; live && !fault && i < 12; ++i)
        write_block();
    finish_device(1);
    return fault;
}

int main(void)
{
    setenv("HALO2_PORT_SOUND_OUTPUT", "off", 1);
    setenv("HALO2_PORT_SOUND_CHANNELS", "6", 1);
    unsetenv("HALO2_PORT_SOUND_WAV");
    sound_output_open();
    int failures = 0;
    for (unsigned i = 0; i < sizeof adapters / sizeof *adapters; ++i) {
        test = &adapters[i];
        center_channel = test->output == &sound_alsa_host ? 4 : 2;
        printf("%s ", test->output->name);
        failures += search(names, test->choices, 6, replay);
    }
    return failures != 0;
}
