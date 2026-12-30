/* Chooses where the mixer's frames go and how many speakers they use.
   Start at sound_output_open. It selects a wave file, a system output or
   silence from the settings. For a system output, open_host runs open_wanted
   on the queue's thread (host_output.c). That thread asks about the speakers
   and opens the output so neither call can hold up the game for long. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include "wave_file.h"
#include "../runtime/host_settings.h"
#include <stdio.h>
#include <string.h>

/* The thread that opens or closes the output sets it. Other threads may look whether there is one. */
static const struct sound_sink *sink;
/* CHANNELS fixes the number of samples per frame at 2 or 6, or leaves
   the choice to the host when it is 0. Only the thread that opens the output sets it.
   With automatic detection, the mixer fixes it at 2 for a wave file,
   for no output or when it stops waiting for the host.
   DETECTED holds the host's answer separately. A late answer must
   never change the channel count of a device or file opened since. */
static unsigned channels = 2;
static unsigned detected = 2;

/* What HALO2_PORT_SOUND_CHANNELS says: 6 speakers, 2, or 0 for auto and for
   nothing, where the host is asked. Anything else is 2, and is said once. */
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

unsigned sound_output_channels(void)
{
    unsigned fixed = __atomic_load_n(&channels, __ATOMIC_RELAXED);
    return fixed ? fixed : __atomic_load_n(&detected, __ATOMIC_RELAXED);
}

void sound_fold_down(int16_t *pair, const int16_t *six, unsigned frames)
{
    enum { surround = 181, half = 128, whole = 256 }; /* 0.707, 0.5 and 1 */
    for (unsigned i = 0; i < frames; ++i, six += sound_output_most_channels)
        for (unsigned side = 0; side < 2; ++side) {
            long others = (six[speaker_center] + (long)six[speaker_rear_left + side]) * surround + six[speaker_low] * half;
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

/* Lists the system outputs in the order auto tries them. See host_output.h
   for what each call does. A Linux build can omit either output. Its name
   stays in the table, but its open function is NULL, so the search skips it. */
struct output_entry {
    const char *name;               /* in HALO2_PORT_SOUND_OUTPUT */
    const struct sound_host *host;
    int (*open)(void);
    unsigned (*speakers)(void);     /* NULL: the system cannot be asked */
    const char *unavailable;        /* said when it was asked for by name and its library cannot be used */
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
     "sound: PulseAudio unavailable, using silence. Set HALO2_PORT_SOUND_OUTPUT to auto or install the version of "
     "libpulse.so.0 that matches this build of the game.\n"},
    {"alsa", &sound_alsa_host, sound_alsa_open, sound_alsa_speakers,
     "sound: ALSA unavailable, using silence. Set HALO2_PORT_SOUND_OUTPUT to auto or install the version of "
     "libasound.so.2 that matches this build of the game.\n"},
};
#endif

enum { output_count = sizeof(outputs) / sizeof(outputs[0]) };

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
        sound_tell_where("sound: auto output: %s\n", strcmp(choice, "silence") ? choice :
            "silence, as no way to the speakers opened: check-pc, beside the program, says what is missing");
    told = choice;
}

/* What a host says of its speakers, or 0 where it cannot be asked. */
static unsigned ask_speakers(const struct output_entry *output)
{
    return output->speakers ? output->speakers() : 0;
}

/* Returns true if SPEAKERS, the answer of the speaker query, says that the
   query timed out. Reports the timeout once per process. The connection may
   still be starting. When auto has other outputs to try, this check comes
   before the open, because opening a silent server can hold up the search
   for the others. */
static int server_is_silent(const struct output_entry *output, unsigned speakers)
{
    static int told;
    if (speakers != sound_host_silent)
        return 0;
    if (!told++)
        fprintf(stderr, "sound: %s output: the sound server does not answer\n", output->name);
    return 1;
}

/* Tries the outputs in table order while the queue waits for a host
   in auto mode. Returns 1 when an output opens and takes over the queue,
   or 0 if none opens. Later retries use only the output that opens,
   even if the device goes away. */
static int open_any(void)
{
    for (unsigned i = 0; i < output_count; ++i) {
        const struct output_entry *output = &outputs[i];
        if (!output->open || (output_count > 1 && server_is_silent(output, ask_speakers(output))) ||
            output->open() <= 0)
            continue;
        sound_host_change(output->host, output->open);
        return 1;
    }
    return 0;
}

/* What open_wanted leaves for open_host: the last output tried, which is the
   one that opened or waits, if any does, and the queue to it. */
static const struct output_entry *tried;
static const struct sound_sink *opened;

/* Opens the output WANTED, or for "auto" the first of the table that opens,
   on the queue's thread.
   - With automatic speaker detection, ask each output before opening it.
     Use six channels if it reports six speakers and two otherwise.
     When auto has several outputs to try, ask even with a fixed channel
     count so a server that fails to answer can be skipped.
   - If no device opens but an output can try again, the queue starts and
     waits for a host. The card or server may be absent, the server may
     fail to answer, or another program may have the card. The queue keeps
     the requested channel count or uses stereo for automatic detection.
     It starts with the requested output or, for auto, the first output
     that can try again. Auto then takes the first output that opens.
   - If no output opens or can try again, the device stays silent. */
static void open_wanted(const char *wanted)
{
    int automatic = !strcmp(wanted, "auto"), ask = !__atomic_load_n(&channels, __ATOMIC_RELAXED);
    const struct output_entry *waits = NULL;
    tried = NULL;
    opened = NULL;
    for (unsigned i = 0; i < output_count && !opened; ++i) {
        if (!automatic && strcmp(wanted, outputs[i].name))
            continue;
        tried = &outputs[i];
        if (!tried->open)
            continue;
        unsigned speakers = ask || (automatic && output_count > 1) ? ask_speakers(tried) : 0;
        if (automatic && server_is_silent(tried, speakers)) {
            waits = waits ? waits : tried;
            continue;
        }
        if (ask)
            __atomic_store_n(&detected, speakers == 6 ? 6 : 2, __ATOMIC_RELAXED);
        int open_result = tried->open();
        if (open_result > 0)
            opened = sound_host_start(tried->host, tried->open);
        else if (!open_result && !waits)
            waits = tried;
        if (!opened && ask)
            __atomic_store_n(&detected, 2, __ATOMIC_RELAXED);
    }
    if (!opened && waits) {
        tried = waits;
        opened = sound_host_start(waits->host, automatic ? open_any : waits->open);
    }
}

/* Returns a queue for the named output or, for "auto", any available
   output. Returns NULL for silence. If the host takes too long to answer,
   the queue can start in silence and play when the host opens.
   Report the automatic choice, an unknown or unavailable output, or a
   timeout. A named output that opens needs no choice report. */
static const struct sound_sink *open_host(const char *name)
{
    const struct sound_sink *later; /* a queue for a host that has not answered yet, or NULL */
    if (!sound_host_call(open_wanted, name, channels ? channels : 2, &later)) {
        if (!channels)
            __atomic_store_n(&channels, 2, __ATOMIC_RELAXED);
        sound_tell_where("%s", later ? "sound: no answer from the sound host yet, silence until it opens\n"
                                     : "sound: no answer from the sound host, using silence. Start the game again; if it "
                                       "stays silent, restart the PC\n");
        return later;
    }
    int automatic = !strcmp(name, "auto");
    if (automatic)
        tell_choice(opened ? tried->name : "silence");
    else if (!tried)
        fprintf(stderr, "sound: no output named %s, using silence. HALO2_PORT_SOUND_OUTPUT takes " OUTPUT_NAMES "\n", name);
    else if (!opened)
        sound_tell_where("%s", tried->unavailable);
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

/* Returns whether the mixer feeds a host output, even while its queue waits for a device. */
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
        sound_tell_where("sound: output stopped, using silence. Start the game again to have sound\n");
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
