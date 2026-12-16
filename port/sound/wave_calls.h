/* The wave calls of a Windows host's multimedia library: one loader, for
   the sound device's wave output (output_windows.c) and for any other host
   code that plays or records through the same calls (the voice engine's
   headset in port/online may use it). Windows only. */
#ifndef PORT_SOUND_WAVE_CALLS_H
#define PORT_SOUND_WAVE_CALLS_H

#ifdef _WIN32
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The library's calls are standard calls that answer 0 when they worked. */
#define SOUND_WAVE_CALL __stdcall

/* A block of samples as the calls take it (32 bytes): the samples and
   their size, the size recorded into it, a word of the caller's, the
   state the system sets, a repeat count, and two links of the system's
   own. */
struct sound_wave_block {
    char *samples;
    uint32_t size, recorded;
    uintptr_t caller;
    uint32_t state, repeats;
    struct sound_wave_block *link;
    uintptr_t system;
};

/* Plain samples, as the open calls read them: their kind, channels, rate,
   bytes a second, bytes a frame (every channel's sample), bits a sample,
   and a trailing size that plain samples leave at zero. */
struct sound_wave_shape {
    uint16_t kind, channels;
    uint32_t rate, bytes_per_second;
    uint16_t frame_bytes, bits, trailing;
};

/* Plain samples are kind 1. A block's state: the system is done with it
   (1), it is prepared (2), the system holds it (0x10). The device number
   of all ones is the system's default device; no notice is kind 0. */
enum {
    sound_wave_plain = 1,
    sound_wave_done = 1,
    sound_wave_prepared = 2,
    sound_wave_held = 0x10,
    sound_wave_no_notice = 0
};
#define SOUND_WAVE_DEFAULT_DEVICE 0xffffffffu

typedef unsigned (SOUND_WAVE_CALL *sound_wave_open_call)(void **device, unsigned which,
                                                         const struct sound_wave_shape *shape, uintptr_t notice,
                                                         uintptr_t word, uint32_t flags);
typedef unsigned (SOUND_WAVE_CALL *sound_wave_block_call)(void *device, struct sound_wave_block *block,
                                                          unsigned size);
typedef unsigned (SOUND_WAVE_CALL *sound_wave_device_call)(void *device);

/* The calls, each NULL when the library lacks it: playing (open, prepare
   and unprepare a block, write it, reset, close, pause, restart), then
   recording (open, prepare and unprepare a block, add it, start, reset,
   close). */
struct sound_wave_calls {
    sound_wave_open_call out_open;
    sound_wave_block_call out_prepare, out_unprepare, out_write;
    sound_wave_device_call out_reset, out_close, out_pause, out_restart;
    sound_wave_open_call in_open;
    sound_wave_block_call in_prepare, in_unprepare, in_add;
    sound_wave_device_call in_start, in_reset, in_close;
};

/* The calls of the library named (NULL or empty: the system's own
   multimedia library), found once a process and kept: the library is
   never unloaded, so no thread of its own can still be running its code
   after it is gone (a test's stand-in, built with the runtime's host
   layer, ended its device thread a few instructions after letting the
   close return, and unloading it then crashed the program now and then).
   NULL when the library does not load, or when four other libraries were
   loaded first. Safe to call from any thread. */
const struct sound_wave_calls *sound_wave_calls(const char *library);

#ifdef __cplusplus
}
#endif

#endif
#endif
