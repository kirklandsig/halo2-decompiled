/* Shared sound device storage and game-facing parameter records. */
#ifndef PORT_SOUND_STATE_H
#define PORT_SOUND_STATE_H

#include <sound_device.h>

struct sound_vector { float x, y, z; };

struct listener_settings {
    struct sound_vector position, forward, up;
    float distance, doppler, rolloff;
};

/* The levels a sound's lows and highs come through at, and the step of the
   one-pole filter that parts them (sound_bands_set). */
struct sound_bands { double low, high, step; };

/* ROOM_LEVELS holds the room settings' levels for each path, the direct
   one first (sound_room_levels), set with ENVIRONMENT, so the routing
   converts none of them a block. They start on an 8-byte boundary, so C
   and the C++ tests agree on every field. */
struct source_settings {
    struct sound_vector position;
    float minimum, maximum, rolloff, doppler;
    int own_rolloff, environment_set;
    LONG cone_volume;
    struct sound_bands room_levels[2];
    DSI3DL2BUFFER environment;
};

/* LEVELS holds each pair's volume as a gain (sound_level), set with the
   pairs, and GAIN the voice's own volume (sound_set_volume, the only
   writer of a VOLUME that is not 0), so the routing converts no volume a
   block. They are last and start on an 8-byte boundary, so C and the C++
   tests agree on them. */
struct voice_settings {
    LONG volume;
    DWORD headroom;
    DWORD count;
    int routed;
    DSMIXBINVOLUMEPAIR pairs[8];
    DSFILTERDESC filter;
    double levels[8];
    double gain;
};

#ifndef __cplusplus

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "output.h"
#include "../compat/symbol_names.h"
#ifdef __APPLE__
#include "../macos/sound/game_calls.h"
#define PORT_CALL_SLOT(name) name##_slot /* PORT_MAC_SLOT makes it */
#else
/* what the Mac needs where the game keeps 4 bytes of a longer address (game_calls.h there), and no other system does:
   an object that the game hands back, for a comparison, and a method for the game's table */
#define PORT_MAC_OBJECT(object) (object)
#define PORT_MAC_SLOT(result, name, parameters, arguments)
#define PORT_CALL_SLOT(name) name
#endif

/* The object files from the eight sound callers supply the suffix on each
   export. Redeclaring the header's type also checks the C definition. */
#define ENTRY(name, bytes) __typeof__(name) name PORT_SYMBOL(name, "_" #name "@" #bytes)
#define METHOD __attribute__((thiscall))

struct sound_format {
    WAVEFORMATEX wave;
    WORD samples_per_block;
};

struct sound_span {
    const BYTE *data;
    DWORD bytes;
    uint64_t frames;
};

struct sound_block {
    const BYTE *data;
    unsigned count;
    int16_t sample[64][2];
};

int sound_format_supported(const struct sound_format *format);
struct sound_span sound_span(const struct sound_format *format, const BYTE *data, DWORD bytes);
void sound_sample(const struct sound_format *format, const struct sound_span *span,
                  uint64_t frame, struct sound_block *block, int16_t out[2]);
void sound_samples(const struct sound_format *format, const struct sound_span *span, uint64_t first,
                   unsigned count, struct sound_block *block, int16_t (*out)[2]);

/* The phase denominator preserves exact integer source rates on a 48 kHz clock. */
enum { rate_scale = 4096, frame_unit = sound_output_rate * rate_scale };
struct sound_player {
    uint64_t phase, step;
    struct sound_block block;
};
struct sound_pair { double left, right; };
enum { sound_block_frames = 256, sound_rooms = 2 };
/* With six speakers (HALO2_PORT_SOUND_CHANNELS=6) DRY is the front pair,
   CENTRE_LOW has the centre on its left and the low frequency on its right,
   and REAR is the rear pair: each speaker bin goes to its own channel. With
   the stereo pair the last two are NULL. */
struct sound_mix {
    struct sound_pair dry[sound_block_frames];
    struct sound_pair send[sound_rooms][sound_block_frames];
    struct sound_pair *centre_low, *rear;
};
struct sound_split { double previous, low; };
/* Here, and not a call: on the 32-bit host a call returns its double through
   the x87 unit's stack even when the arithmetic is SSE2's, and the rooms take
   this step for every line and frame. */
static inline double sound_low_band(struct sound_split *s, double input, double step)
{
    s->low = step * (input + s->previous) + (1 - 2 * step) * s->low;
    s->previous = input;
    return s->low;
}
/* What a filter keeps, once a block: a value too small for a float is silence.
   Left alone it would never get to zero (among the smallest numbers each step
   rounds back to the same one), and a processor can take a hundred times as
   long over those. */
static inline void sound_settle(double *kept)
{
    if (fabs(*kept) < FLT_MIN)
        *kept = 0;
}
void sound_bands_set(struct sound_bands *bands, double low, double high, double hz);
double sound_level(double volume);

struct sound_biquad {
    double b0, b1, b2, a1, a2;
    double x1, x2, y1, y2;
};
struct sound_filter {
    DSFILTERDESC applied;
    double shift;
    unsigned channels, stages;
    struct sound_biquad section[2][2];
};
void sound_filter_apply(struct sound_filter *filter, const DSFILTERDESC *desc, unsigned channels,
                        double shift, struct sound_pair *samples, unsigned frames);
void sound_filter_apply_two(struct sound_filter *first, struct sound_filter *second, const DSFILTERDESC *desc,
                            unsigned channels, double shift, struct sound_pair *a, struct sound_pair *b,
                            unsigned frames);
int sound_filter_tail(const struct sound_filter *filter);

/* All contributors to a return share its filter and its frame history.
   Until ROOM_APART is set in a block, every input came with the same
   block for both paths, so the reflected sum is the direct sum, to the
   bit, and ROOM is not written (it stays zero). */
struct sound_bus {
    struct sound_pair samples[sound_block_frames], room[sound_block_frames];
    struct sound_filter direct_filter, room_filter;
    struct sound_split bands[2][2];
    LPDIRECTSOUNDBUFFER next;
    int pending, ordered, consumed, tail, room_apart;
};

/* A voice's gliding gains (routing.c), kept by a buffer, a stream and a
   talker:
   for each path of each of its routes (the route's own: its speakers or a
   bus; and a route to the rooms' bin has one for each room) the gain it is
   going to (TO), the gain it set out from when that last moved (FROM),
   the frames that glide takes and how many of them are rendered; the bin
   of each route, which paths the last block routed (KNOWN), the device's
   frame after that block (AT), and the device's frame at the voice's last
   move (or at its first block after a gap). */
enum { glide_routes = 8, glide_paths = 3 * glide_routes };
struct sound_glide {
    struct sound_pair to[glide_paths], from[glide_paths];
    unsigned frames[glide_paths], done[glide_paths];
    DWORD bin[glide_routes];
    uint32_t known;
    uint64_t at, moved_at;
};

struct IDirectSoundBuffer {
    struct IDirectSoundBuffer *next;
    struct sound_format format;
    struct voice_settings voice;
    struct source_settings spatial, staged;
    DWORD flags, input_bin;
    BYTE *allocation;
    struct sound_span samples;
    struct sound_player player;
    struct sound_filter filter;
    struct sound_bus bus;
    struct sound_split bands[2][2];
    int playing, paused, looping, source_tail;
    struct sound_glide glide;
};

struct stream_methods;
struct sound_packet;
struct IDirectSoundStream {
#ifdef __aarch64__
	DWORD methods, slots[7];
#else
    const struct stream_methods *methods;
#endif
    struct IDirectSoundStream *next;
    struct sound_format format;
    struct voice_settings voice;
    double pitch; /* from sound_format_pitch until the game sets one */
    struct sound_player player;
    struct sound_filter filter;
    DSLFODESC lfo[2];
    DSENVELOPEDESC envelope;
    uint64_t age, lfo_start[2], envelope_start, release_frames;
    double cutoff_shift, amplitude, release_gain;
    LPDIRECTSOUNDBUFFER output;
    port_dsstream_callback callback;
    void *context;
    DWORD flags, capacity, count, pause;
    struct sound_packet *first, *last;
    uint64_t flush_at, empty_at;
    int flushing, closing, end_of_segment, source_tail;
    struct sound_glide glide;
};

/* sound_effects_create_input_voices expects fifteen maps. sound_driver_apply_effect_blocks adds a 16-bit
   byte offset to a 16-bit byte length before checking a map's word count. */
enum { effect_count = 15, state_bytes = 2 * 65536 };
struct sound_image {
    LPDSEFFECTIMAGEDESC descriptor;
    DSEFFECTIMAGELOC location;
    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION settings[effect_count];
    struct sound_reverb *rooms[sound_rooms];
    DWORD state[effect_count][state_bytes / sizeof(DWORD)];
};
struct IDirectSound {
    unsigned references;
    uint64_t frame;
    /* The game's pace: the device's frame at the game's last commit of
       its deferred settings, and the frames between its last two (the
       game commits once a frame of its own; routing.c's glide). */
    uint64_t committed_at, pace;
    int places_and_glides, flush_due;
    DWORD headroom[32];
    struct listener_settings listener, staged;
    LPDIRECTSOUNDBUFFER buffers;
    LPDIRECTSOUNDSTREAM streams;
    struct sound_image *image;
};

extern struct IDirectSound sound_device;
/* Take the recursive lock and mix up to the current time before changing a voice. */
void sound_lock_and_mix(void);
void sound_pump(void);
void sound_close_at_exit(void);
void sound_unlock(void);
uint64_t sound_now(void);
void sound_copy_format(struct sound_format *out, const WAVEFORMATEX *wave);
void sound_set_bins(struct voice_settings *voice, const DSMIXBINS *bins);
void sound_set_levels(struct voice_settings *voice, const DSMIXBINS *bins);
void sound_set_volume(struct voice_settings *voice, LONG volume);
void sound_voice_properties(const struct voice_settings *voice, DSVOICEPROPS *properties);

void sound_mix_start(void);
void sound_mix_stop(void);
void sound_mix_update(int callbacks);
double sound_format_pitch(const struct sound_format *format);
uint64_t sound_rate(double pitch);
uint64_t sound_seek(const struct sound_format *format, DWORD offset);
DWORD sound_cursor(const struct sound_format *format, uint64_t phase, const struct sound_span *span);
unsigned sound_mix_span(const struct sound_format *format, struct sound_player *player,
                        const struct sound_span *span, const struct sound_span *next,
                        struct sound_pair *samples, unsigned frames);
void sound_route(struct sound_mix *mix, const struct voice_settings *voice, unsigned channels,
                 LPDIRECTSOUNDBUFFER source, const struct sound_pair *samples, unsigned frames);
void sound_glide_joins(struct sound_glide *glide, unsigned route, DWORD bin);
void sound_talker_route(struct sound_mix *mix, const struct voice_settings *voice, struct sound_glide *glide,
                        const struct sound_pair *samples, unsigned frames);
void sound_stream_route(LPDIRECTSOUNDSTREAM stream, struct sound_mix *mix, const struct sound_pair *samples,
                        unsigned frames);
void sound_room_levels(struct source_settings *source);
void sound_room_shape(const struct source_settings *source, struct sound_split bands[2][2], double distance,
                      const struct sound_pair *direct, const struct sound_pair *room,
                      struct sound_pair output[2][sound_block_frames], unsigned frames);
int sound_environment_tail(const struct sound_split bands[2][2]);
void sound_room_set(struct sound_image *image, DWORD effect);
void sound_room_reset(struct sound_image *image);
double sound_room_rolloff(unsigned room);
void sound_room_mix(struct sound_mix *mix, unsigned frames);
void sound_room_return(struct sound_mix *mix, unsigned room, const struct sound_pair *wet,
                       const struct sound_pair *wet_behind, unsigned frames);
void sound_bus_mix(struct sound_mix *mix, unsigned frames);
void sound_buffer_mix(LPDIRECTSOUNDBUFFER buffer, struct sound_mix *mix, unsigned frames);
void sound_stream_mix(LPDIRECTSOUNDSTREAM stream, struct sound_mix *mix, unsigned frames);
unsigned sound_stream_interval(LPDIRECTSOUNDSTREAM stream, unsigned frames);
unsigned sound_modulate(LPDIRECTSOUNDSTREAM stream, unsigned frames);
double sound_attack_gain(LPDIRECTSOUNDSTREAM stream, uint64_t age);
void sound_shape(LPDIRECTSOUNDSTREAM stream, struct sound_pair *samples, unsigned frames);
void sound_stream_notify(void);
void sound_stream_sync(void);
int sound_stream_feeds_buffer(LPDIRECTSOUNDBUFFER buffer);
void sound_stream_release(LPDIRECTSOUNDSTREAM stream);
void sound_image_dispose(void);

/* An immediate write changes the committed and pending values together.
   A deferred write becomes visible at the driver's next commit. */
#define SPATIAL_WRITE(object, current, field, value, apply) do { \
    sound_lock_and_mix(); \
    (object)->staged.field = (value); \
    if ((apply) == DS3D_IMMEDIATE) \
        (object)->current.field = (object)->staged.field; \
    sound_unlock(); \
} while (0)

#define STORE(field, value) do { \
    sound_lock_and_mix(); \
    (field) = (value); \
    sound_unlock(); \
} while (0)

#endif
#endif
