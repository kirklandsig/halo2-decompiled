/* Choose the mixer width and sink. For live output, ask each available
   host about its speakers before opening the device on its own thread. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include "wave_file.h"
#include "../runtime/host_settings.h"
#include <stdio.h>
#include <string.h>

static const struct sound_sink *sink;
/* Only the mixer sets the width. Zero lets the host choose it. */
static unsigned channels = 2;
static unsigned detected = 2;

/* HALO2_PORT_SOUND_CHANNELS=6 asks for six speakers and 2 for the stereo
   pair; nothing, or auto, has a host output ask its host how many speakers
   it has (0 here; a wave file has no host and takes the pair); anything
   else gives the pair and is said once. */
static unsigned channel_setting(void)
{
    static int told;
    const char *text = port_setting("HALO2_PORT_SOUND_CHANNELS");
    if (!text || !strcmp(text, "auto"))
        return 0;
    if (!strcmp(text, "2"))
        return 2;
    if (!strcmp(text, "6"))
        return 6;
    if (!told)
        fprintf(stderr, "sound: HALO2_PORT_SOUND_CHANNELS=%.40s is not 2 or 6, using 2\n", text);
    told = 1;
    return 2;
}

/* The host can still answer a question after its device closed. Keep its
   answer separate from the width of a new device or wave file. */
unsigned sound_output_channels(void)
{
    unsigned fixed = __atomic_load_n(&channels, __ATOMIC_RELAXED);
    return fixed ? fixed : __atomic_load_n(&detected, __ATOMIC_RELAXED);
}

void sound_fold_down(int16_t *pair, const int16_t *six, unsigned frames)
{
    enum { surround = 181, half = 128, whole = 256 }; /* 0.707, 0.5 and 1 */
    for (unsigned i = 0; i < frames; ++i, six += sound_output_most)
        for (unsigned side = 0; side < 2; ++side) {
            long others = (six[speaker_centre] + (long)six[speaker_rear_left + side]) * surround + six[speaker_low] * half;
            long sum = six[speaker_front_left + side] + others / whole;
            *pair++ = (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
        }
}

void sound_tell_folded(const char *output)
{
    static int told;
    if (!told++)
        fprintf(stderr, "sound: %s output: the device takes no six channels, playing them as two\n", output);
}

/* The host outputs, in the order auto tries them, each with its question
   to the host about its speakers and the line an explicit choice prints
   when its library cannot be used. On ELF hosts each output's file may be left
   out of a build; its entry is then skipped. */
struct output_entry {
    const char *name;
    const struct sound_host *host;
    int (*open)(void);
    unsigned (*speakers)(void);
    const char *unavailable;
};
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
#define OUTPUT_NAMES "auto or aaudio"
extern const struct sound_host sound_aaudio_host;
extern int sound_aaudio_open(void);
static const struct output_entry outputs[] = {
    {"aaudio", &sound_aaudio_host, sound_aaudio_open, NULL, "sound: AAudio unavailable\n"},
};
#elif defined(_WIN32)
#define OUTPUT_NAMES "auto or windows"
static const struct output_entry outputs[] = {
    {"windows", &sound_windows_host, sound_windows_open, sound_windows_speakers,
     "sound: Windows wave output unavailable, using silence. Restart the PC, and see whether other programs play sound\n"},
};
#elif defined(__APPLE__) && !defined(PORT_SOUND_LINUX_OUTPUTS)
/* (the Mac's harness for the Linux outputs' fixtures, port/macos/sound/build.py, asks for their table) */
#include "../macos/sound/coreaudio.h"
#define OUTPUT_NAMES "auto or coreaudio"
static const struct output_entry outputs[] = {
    {"coreaudio", &sound_coreaudio_host, sound_coreaudio_open, sound_coreaudio_speakers,
     "sound: CoreAudio output unavailable, using silence\n"},
};
#else
#define OUTPUT_NAMES "auto, pulse or alsa"
extern const struct sound_host sound_pulse_host __attribute__((weak));
extern const struct sound_host sound_alsa_host __attribute__((weak));
extern int sound_pulse_open(void) __attribute__((weak));
extern int sound_alsa_open(void) __attribute__((weak));
extern unsigned sound_pulse_speakers(void) __attribute__((weak));
extern unsigned sound_alsa_speakers(void) __attribute__((weak));
static const struct output_entry outputs[] = {
    {"pulse", &sound_pulse_host, sound_pulse_open, sound_pulse_speakers,
     "sound: PulseAudio unavailable, using silence. Set HALO2_PORT_SOUND_OUTPUT to auto, and install its 32-bit library: "
     "check-pc.sh names the package\n"},
    {"alsa", &sound_alsa_host, sound_alsa_open, sound_alsa_speakers,
     "sound: ALSA unavailable, using silence. Set HALO2_PORT_SOUND_OUTPUT to auto, and install its 32-bit library: "
     "check-pc.sh names the package\n"},
};
#endif

/* The channels an output plays when the setting asks the host: six when
   its host says it has the six speakers, else the pair (the host has
   fewer, or cannot say). */
static unsigned host_channels(const struct output_entry *output)
{
    return output->speakers && output->speakers() == 6 ? 6 : 2;
}

/* Six channels chosen from the host's answer are said once a process, and
   again only when another output takes them. The pair is not said. */
static void tell_speakers(const char *output)
{
    static const char *told;
    if (sound_output_channels() != 6)
        return;
    if (!told || strcmp(told, output))
        fprintf(stderr, "sound: %s output: the host has six speakers, using 6 channels\n", output);
    told = output;
}

/* auto's choice is said once a process, and again only if it changes
   when the device is made again. */
static void tell_choice(const char *choice)
{
    static const char *told;
    if (!told || strcmp(told, choice))
        fprintf(stderr, "sound: auto output: %s\n", strcmp(choice, "silence") ? choice :
            "silence, as no way to the speakers opened: check-pc, beside the program, says what is missing");
    told = choice;
}

/* auto's look while it waits, on the queue's thread: the first output of
   the table whose host opens takes the queue over, and is the one that is
   looked for from then on, also when it is lost later. */
static int open_any(void)
{
    for (unsigned i = 0; i < sizeof(outputs) / sizeof(outputs[0]); ++i)
        if (outputs[i].open && outputs[i].open() > 0) {
            sound_host_change(outputs[i].host, outputs[i].open);
            return 1;
        }
    return 0;
}

static const struct output_entry *tried; /* the last output tried: the one that opened or waits, if any does */
static const struct sound_sink *opened;

/* HALO2_PORT_SOUND_OUTPUT names one output, or auto: the first of the
   table that opens. With none open, but a library here (no sound card or
   no sound server yet, or another program has the device), the output
   named, or for auto the first with a library, starts all the same and
   waits for its host, auto for any of them; only without a library there
   is silence for good. When the channel setting asks, each output tried
   asks its host first and opens with what it answers; with no output open
   the device has the pair. Made on the outputs' thread. */
static void open_wanted(const char *wanted)
{
    int automatic = !strcmp(wanted, "auto"), ask = !__atomic_load_n(&channels, __ATOMIC_RELAXED);
    const struct output_entry *waits = NULL;
    tried = NULL;
    opened = NULL;
    for (unsigned i = 0; i < sizeof(outputs) / sizeof(outputs[0]) && !opened; ++i) {
        if (!automatic && strcmp(wanted, outputs[i].name))
            continue;
        tried = &outputs[i];
        if (!tried->open)
            continue;
        if (ask)
            __atomic_store_n(&detected, host_channels(tried), __ATOMIC_RELAXED);
        int came = tried->open();
        if (came > 0)
            opened = sound_host_start(tried->host, tried->open);
        else if (!came && !waits)
            waits = tried;
        if (!opened && ask)
            __atomic_store_n(&detected, 2, __ATOMIC_RELAXED);
    }
    if (!opened && waits) {
        tried = waits;
        opened = sound_host_start(waits->host, automatic ? open_any : waits->open);
    }
}

/* The output NAME says, or NULL for silence, which is said. */
static const struct sound_sink *open_host(const char *name)
{
    const struct sound_sink *later;
    if (!sound_host_call(open_wanted, name, channels ? channels : 2, &later)) {
        if (!channels)
            __atomic_store_n(&channels, 2, __ATOMIC_RELAXED);
        fputs(later ? "sound: no answer from the sound host yet, silence until it opens\n"
                    : "sound: no answer from the sound host, using silence. Start the game again; if it stays "
                      "silent, restart the PC\n", stderr);
        return later;
    }
    int automatic = !strcmp(name, "auto");
    if (automatic)
        tell_choice(opened ? tried->name : "silence");
    else if (!tried)
        fprintf(stderr, "sound: no output named %s, using silence. HALO2_PORT_SOUND_OUTPUT takes " OUTPUT_NAMES "\n", name);
    else if (!opened)
        fputs(tried->unavailable, stderr);
    if (opened && !channels)
        tell_speakers(tried->name);
    return opened;
}

void sound_output_open(void)
{
    const char *path = port_setting("HALO2_PORT_SOUND_WAV");
    const char *name = port_setting("HALO2_PORT_SOUND_OUTPUT");
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
    if (!getenv("HALO2_PORT_SOUND_OUTPUT")) /* empty means silence, on a phone too */
        name = "auto";
#endif
    if (name && !strcmp(name, "off"))
        name = NULL;
    unsigned asked = channel_setting();
    if (!asked && (path || !name))
        asked = 2;
    __atomic_store_n(&channels, asked, __ATOMIC_RELAXED);
    __atomic_store_n(&detected, 2, __ATOMIC_RELAXED);
    if (path)
        sound_wave_open(path, channels, &sink);
    else if (name)
        __atomic_store_n(&sink, open_host(name), __ATOMIC_RELAXED);
}

int sound_output_active(void)
{
    /* A decoder can ask while the mixer closes a failed output. */
    return __atomic_load_n(&sink, __ATOMIC_RELAXED) != NULL;
}

/* A host output plays on the host's clock (the mixer then renders on its
   own clock too); a wave file takes the frames whenever they come. */
int sound_output_live(void)
{
    const struct sound_sink *current = __atomic_load_n(&sink, __ATOMIC_RELAXED);
    return current && current != &sound_wave_sink;
}

unsigned sound_output_behind(void)
{
    return sound_output_live() ? sound_host_behind() : 0;
}

void sound_output_write(const int16_t *frames, unsigned count)
{
    if (sink && !sink->write(frames, count)) {
        fputs("sound: output stopped, using silence. Start the game again to have sound\n", stderr);
        sound_output_close();
    }
}

void sound_output_close(void)
{
    if (sink) {
        sink->close();
        __atomic_store_n(&sink, NULL, __ATOMIC_RELAXED);
    }
}
