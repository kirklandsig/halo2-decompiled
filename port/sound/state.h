/* Shared state of the silent device and the game-facing parameter records. */
#ifndef PORT_SOUND_STATE_H
#define PORT_SOUND_STATE_H

#include <sound_device.h>

struct sound_vector { float x, y, z; };

struct listener_settings {
    struct sound_vector position, forward, up;
    float distance, doppler, rolloff;
};

struct source_settings {
    struct sound_vector position;
    float minimum, maximum, rolloff, doppler;
    LONG cone_volume;
    DSI3DL2BUFFER environment;
};

struct voice_settings {
    LONG volume;
    DWORD headroom;
    DWORD count;
    DSMIXBINVOLUMEPAIR pairs[8];
    DSFILTERDESC filter;
};

#ifndef __cplusplus

#include <stdint.h>
#include <string.h>

/* The object files from the eight sound callers supply the suffix on each
   export. Redeclaring the header's type also checks the C definition. */
#define ENTRY(name, bytes) __typeof__(name) name __asm__("_" #name "@" #bytes)
#define METHOD __attribute__((thiscall))

struct sound_format {
    WAVEFORMATEX wave;
    WORD samples_per_block;
};

struct IDirectSoundBuffer {
    struct IDirectSoundBuffer *next;
    struct sound_format format;
    struct voice_settings voice;
    struct source_settings spatial, staged;
    DWORD flags, input_bin, size;
    BYTE *allocation, *data;
    double position;
    uint64_t updated;
    int playing, paused, looping;
};

struct stream_methods;
struct sound_packet;
struct IDirectSoundStream {
    const struct stream_methods *methods;
    struct IDirectSoundStream *next;
    struct sound_format format;
    struct voice_settings voice;
    LONG pitch;
    double rate;
    DSLFODESC lfo[2];
    DSENVELOPEDESC envelope;
    LPDIRECTSOUNDBUFFER output;
    port_dsstream_callback callback;
    void *context;
    DWORD flags, capacity, count, pause;
    struct sound_packet *first, *last;
    uint64_t updated, flush_at;
    int flushing, closing, end_of_segment;
};

/* function_191420 expects fifteen maps. function_21f960 adds a 16-bit
   byte offset to a 16-bit byte length before checking a map's word count. */
enum { effect_count = 15, state_bytes = 2 * 65536 };
struct sound_image {
    LPDSEFFECTIMAGEDESC descriptor;
    DSEFFECTIMAGELOC location;
    DWORD flags;
    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION settings[effect_count];
    DWORD state[effect_count][state_bytes / sizeof(DWORD)];
};
struct IDirectSound {
    unsigned references;
    int light_spatial;
    DWORD headroom[32];
    struct listener_settings listener, staged;
    LPDIRECTSOUNDBUFFER buffers;
    LPDIRECTSOUNDSTREAM streams;
    struct sound_image *image;
};

extern struct IDirectSound sound_device;
void sound_lock(void);
void sound_unlock(void);
uint64_t sound_now(void);
void sound_copy_format(struct sound_format *out, const WAVEFORMATEX *wave);
double sound_byte_rate(const struct sound_format *format);
void sound_set_bins(struct voice_settings *voice, const DSMIXBINS *bins);
void sound_set_levels(struct voice_settings *voice, const DSMIXBINS *bins);
void sound_voice_properties(const struct voice_settings *voice, DSVOICEPROPS *properties);

void sound_buffer_advance(LPDIRECTSOUNDBUFFER buffer, uint64_t now);
void sound_stream_work(uint64_t now);
void sound_stream_sync(uint64_t now);
int sound_stream_feeds_buffer(LPDIRECTSOUNDBUFFER buffer, uint64_t now);
void sound_stream_release(LPDIRECTSOUNDSTREAM stream);
void sound_image_dispose(void);

/* An immediate write changes the committed and pending values together.
   A deferred write becomes visible at the driver's next commit. */
#define SPATIAL_WRITE(object, current, field, value, apply) do { \
    sound_lock(); \
    (object)->staged.field = (value); \
    if ((apply) == DS3D_IMMEDIATE) \
        (object)->current.field = (object)->staged.field; \
    sound_unlock(); \
} while (0)

#define STORE(field, value) do { \
    sound_lock(); \
    (field) = (value); \
    sound_unlock(); \
} while (0)

#endif
#endif
