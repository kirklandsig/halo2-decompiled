/* Select a sample sink (stereo or six speakers, by the setting or by the
   host's own speakers) and publish complete PCM blocks to a wave file. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const struct sound_sink *sink;
/* Only the mixer sets the width. Zero lets the host choose it. */
static unsigned channels = 2;
static unsigned detected = 2;
/* A stereo file has the plain 44-byte header; six speakers take the
   extended format's 68 (its channel mask names the six). */
enum { wave_plain_header = 44, wave_extended_header = 68 };
static int wave_fd = -1;
static uint32_t bytes;

static unsigned wave_header_size(void)
{
    return channels == 2 ? wave_plain_header : wave_extended_header;
}

static void put32(unsigned char *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        p[i] = (unsigned char)(value >> (i * 8));
}

static int write_at(off_t offset, const void *data, size_t size)
{
    const unsigned char *p = data;
    while (size) {
        ssize_t n = pwrite(wave_fd, p, size, offset);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return 0;
        p += n;
        offset += n;
        size -= (size_t)n;
    }
    return 1;
}

/* The extended format (format tag 0xfffe, 22 more bytes): 16 valid bits,
   the speaker mask of front left, front right, centre, low frequency, rear
   left and rear right (0x3f), and the plain PCM subformat's identifier. */
static int wave_header(void)
{
    static const unsigned char pcm[16] = {1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
    unsigned char header[wave_extended_header] = {0};
    unsigned size = wave_header_size(), frame = 2 * channels;
    memcpy(header, "RIFF", 4);
    put32(header + 4, bytes + size - 8);
    memcpy(header + 8, "WAVEfmt ", 8);
    put32(header + 16, size - 28);
    header[20] = channels == 2 ? 1 : 0xfe;
    header[21] = channels == 2 ? 0 : 0xff;
    header[22] = (unsigned char)channels;
    put32(header + 24, sound_output_rate);
    put32(header + 28, sound_output_rate * frame);
    header[32] = (unsigned char)frame;
    header[34] = 16;
    if (channels != 2) {
        header[36] = 22;
        header[38] = 16;
        put32(header + 40, 0x3f);
        memcpy(header + 44, pcm, sizeof(pcm));
    }
    memcpy(header + size - 8, "data", 4);
    put32(header + size - 4, bytes);
    return write_at(0, header, size);
}

static int wave_write(const int16_t *frames, unsigned count)
{
    unsigned frame = 2 * channels;
    unsigned room = (UINT32_MAX - (wave_header_size() - 8) - bytes) / frame;
    unsigned taken = count < room ? count : room;
    if (!write_at((off_t)bytes + wave_header_size(), frames, taken * frame))
        return 0;
    /* A timed game run can end between mixer calls without releasing the device. */
    bytes += taken * frame;
    return wave_header() && taken == count;
}

static void wave_close(void)
{
    int ok = ftruncate(wave_fd, (off_t)bytes + wave_header_size()) == 0 && wave_header();
    if (close(wave_fd) || !ok)
        fputs("sound: could not finalize wave file\n", stderr);
    wave_fd = -1;
}

static const struct sound_sink wave_sink = {wave_write, wave_close};

/* The wave file a device of this process wrote last: a device made again
   goes on with it after the frames it holds, so the file keeps the whole
   run's sound (a file that is gone by then, or written with another number
   of channels, is made anew). */
static char wave_path[1024];
static unsigned wave_channels;

/* HALO2_PORT_SOUND_CHANNELS=6 asks for six speakers and 2 for the stereo
   pair; nothing, or auto, has a host output ask its host how many speakers
   it has (0 here; a wave file has no host and takes the pair); anything
   else gives the pair and is said once. */
static unsigned channel_setting(void)
{
    static int told;
    const char *text = getenv("HALO2_PORT_SOUND_CHANNELS");
    if (!text || !*text || !strcmp(text, "auto"))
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

void sound_output_open(void)
{
    const char *path = getenv("HALO2_PORT_SOUND_WAV");
    const char *name = getenv("HALO2_PORT_SOUND_OUTPUT");
    unsigned asked = channel_setting();
    if (!asked && ((path && *path) || !name || !*name))
        asked = 2;
    __atomic_store_n(&channels, asked, __ATOMIC_RELAXED);
    __atomic_store_n(&detected, 2, __ATOMIC_RELAXED);
    if (path && *path) {
        int again = !strcmp(path, wave_path) && wave_channels == channels;
        wave_fd = again ? open(path, O_WRONLY | O_CLOEXEC) : -1;
        if (wave_fd < 0) {
            bytes = 0;
            wave_fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
        }
        if (wave_fd >= 0 && wave_header()) {
            __atomic_store_n(&sink, &wave_sink, __ATOMIC_RELAXED);
            wave_path[0] = 0;
            if (strlen(path) < sizeof(wave_path))
                strcpy(wave_path, path);
            wave_channels = channels;
        } else {
            if (wave_fd >= 0) close(wave_fd);
            wave_fd = -1;
            fputs("sound: could not open wave output, using silence\n", stderr);
        }
    } else if (name && *name) {
        __atomic_store_n(&sink, sound_host_open(name), __ATOMIC_RELAXED);
    }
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
#ifdef _WIN32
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

/* Six channels chosen from the host's answer are said once a process (and
   again only when another output takes them); the pair, the old default,
   is not said. */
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

/* HALO2_PORT_SOUND_OUTPUT names one output, or auto: the first of the
   table that opens. With none open, but a library here (no sound card or
   no sound server yet, or another program has the device), the output
   named, or for auto the first with a library, starts all the same and
   waits for its host, auto for any of them; only without a library there
   is silence for good. When the channel setting asks, each output tried
   asks its host first and opens with what it answers; with no output open
   the device has the pair. Made on the outputs' thread. */
static const struct output_entry *tried; /* the last output tried: the one that opened or waits, if any does */
static const struct sound_sink *opened;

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
            opened = sound_host_start_reopening(tried->host, tried->open);
        else if (!came && !waits)
            waits = tried;
        if (!opened && ask)
            __atomic_store_n(&detected, 2, __ATOMIC_RELAXED);
    }
    if (!opened && waits) {
        tried = waits;
        opened = sound_host_start_reopening(waits->host, automatic ? open_any : waits->open);
    }
}

const struct sound_sink *sound_host_open(const char *name)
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
    return current && current != &wave_sink;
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
