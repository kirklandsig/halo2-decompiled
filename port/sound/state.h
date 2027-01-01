/* Defines the records and functions that the sound device's files share.
   Start at struct IDirectSound for the device and its lists of buffers and
   streams. Their records are just above it. The settings that the game
   gives them come first. The C++ tests also see the step lengths and rate scale. */
#ifndef PORT_SOUND_STATE_H
#define PORT_SOUND_STATE_H

#include <sound_device.h>

struct sound_vector { float x, y, z; };

/* DISTANCE gives meters per world unit for the close-range speaker
   blend. The game supplies its own Doppler shift in the pitch. */
struct listener_settings {
    struct sound_vector position, forward, up;
    float distance, doppler, rolloff;
};

/* The levels at which a sound's lows and highs come through, and the step of
   the one-pole filter that parts them (sound_bands_set). */
struct sound_bands { double low, high, step; };

/* Where a buffer's sound stands and what is between it and the listener.
   MINIMUM and MAXIMUM are its near and far distances. DOPPLER and
   CONE_VOLUME are only kept: the mixer reads neither.
   ROOM_LEVELS is worked out from ENVIRONMENT when the game sets that
   (sound_room_levels), and not in every block: first the direct path's
   levels, then those of the way to the rooms. It lies on an 8-byte
   boundary, so C and the C++ tests agree on every field. */
struct source_settings {
    struct sound_vector position;
    float minimum, maximum, rolloff, doppler;
    int own_rolloff, environment_set;
    LONG cone_volume;
    struct sound_bands room_levels[2];
    DSI3DL2BUFFER environment;
};

/* A voice's own level and its list of up to eight bins with a level each.
   LEVELS and GAIN are the volumes of the pairs and of the voice as gains
   (sound_level). They are set with the volumes, and not worked out in every
   block. GAIN counts only where VOLUME is not 0: a voice whose volume was
   never set has neither. The two are last and lie on an 8-byte boundary, so
   C and the C++ tests agree on them. */
struct voice_settings {
    LONG volume;
    DWORD headroom;
    DWORD count;
    int routed;     /* the game gave a list, which may be empty */
    DSMIXBINVOLUMEPAIR pairs[8];
    DSFILTERDESC filter;
    double levels[8];
    double gain;
};

/* The oscillators and the release advance every 32 samples. The game
   counts both times in units of 512 samples. FlushEx needs the duration
   of a release unit, which is 15 chip frames to the attack's 16. */
enum { sound_step_frames = 32, sound_attack_frames = 16 * sound_step_frames,
       sound_release_frames = 15 * sound_step_frames };

/* The player's step is its rate in hertz times rate_scale, rounded to the nearest integer. */
enum { rate_scale = 4096 };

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
/* The game keeps 4 bytes of an address, and the Mac's are longer. What it needs for that has a name here and does
   nothing on the other systems: an object that the game hands back, for a comparison, and a method for the game's
   table (game_calls.h there). */
#define PORT_MAC_OBJECT(object) (object)
#define PORT_MAC_SLOT(result, name, parameters, arguments)
#define PORT_CALL_SLOT(name) name
#endif

/* A call of the game's by the symbol that the game's compiled files ask for.
   On x86 the symbol includes the name and the parameter byte count. On ARM
   it is the name alone, with a leading underscore on macOS.
   It takes its type from the header, so the compiler checks the definition
   against that. */
#define ENTRY(name, bytes) __typeof__(name) name PORT_SYMBOL(name, "_" #name "@" #bytes)
#define METHOD __attribute__((thiscall))

/* A frame is one sample of each channel. The game's packed samples come in
   blocks of so many frames (samples.c). */
enum { sound_packed_frames = 64 };

struct sound_format {
    WAVEFORMATEX wave;
    WORD samples_per_block;     /* sound_packed_frames, or 0: whole samples */
};

/* The samples of a buffer or a packet. */
struct sound_span {
    const BYTE *data;
    DWORD bytes;
    uint64_t frames;
    const struct sound_span *following; /* next queued packet, for the four samples ahead */
};

/* The last packed block unpacked into the cache: COUNT frames from DATA.
   Reading one frame directly from another block's header leaves the cache unchanged. */
struct sound_block {
    const BYTE *data;
    unsigned count;
    int16_t sample[sound_packed_frames][2];
};

/* samples.c */
int sound_format_supported(const struct sound_format *format);
struct sound_span sound_span(const struct sound_format *format, const BYTE *data, DWORD bytes);
void sound_sample(const struct sound_format *format, const struct sound_span *span,
                  uint64_t frame, struct sound_block *block, int16_t out[2]);
void sound_samples(const struct sound_format *format, const struct sound_span *span, uint64_t first,
                   unsigned count, struct sound_block *block, int16_t (*out)[2]);

/* How far a sound is played: PHASE counts in parts of a source frame, with
   FRAME_UNIT to one frame, and each frame of the output adds STEP. In this
   unit the step of every whole rate in hertz is a whole number. */
enum { frame_unit = sound_output_rate * rate_scale };
struct sound_player {
    uint64_t phase, step;
    struct sound_block block;
    int16_t past[3][2]; /* last three frames of packets already returned */
};

struct sound_pair { double left, right; };

/* The most frames that are mixed at a time, and the number of rooms. */
enum { sound_block_frames = 256, sound_rooms = 2 };

/* The sums of one block: the speakers' and what each room takes in. With six
   speakers DRY is the front pair, CENTER_LOW has the center on its left and
   the low frequency on its right, and REAR is the rear pair. With two
   speakers the last two are NULL. */
struct sound_mix {
    struct sound_pair dry[sound_block_frames];
    struct sound_pair send[sound_rooms][sound_block_frames];
    struct sound_pair *center_low, *rear;
    unsigned frames; /* a short buffer can end before the block does */
};

/* A wall or a feedback line keeps the last output of its low-pass. */
struct sound_split { double low; };

/* Advances the one-pole filter by one sample and gives its low band.
   Inline, since the rooms take this step for every line and frame, and a 32-bit function
   gives its double back through the x87 unit's stack, which is slow beside the SSE2 arithmetic. */
static inline double sound_low_band(struct sound_split *s, double input, double step)
{
    s->low = step * input + (1 - step) * s->low;
    return s->low;
}

/* Sets a filter's saved value to zero if it is too small for a normal float.
   Call this once per block. Otherwise the value may never reach zero because
   each step rounds back to the same number. A processor can take a hundred
   times as long to work with numbers that small. */
static inline void sound_settle(double *kept)
{
    if (fabs(*kept) < FLT_MIN)
        *kept = 0;
}
void sound_bands_set(struct sound_bands *bands, double low, double high, double hz, unsigned rate); /* environment.c */

/* The game's volumes are hundredths of a decibel. At this one and below it
   there is silence, at 0 the full level. sound_level gives the gain. */
enum { sound_silent = -6400 };
double sound_level(double volume); /* routing.c */

/* filter.c */
struct sound_biquad {
    double b0, b1, b2, a1, a2;
    double x1, x2, y1, y2;
    double band_gain; /* for a voice peak, applied to y1 - y2 */
};
/* Filters one sample: gives the output, and keeps the last two inputs and outputs for the next step.
   Inline for the same reason as sound_low_band. */
static inline double sound_biquad_step(struct sound_biquad *s, double x)
{
    double y = s->b0 * x + s->b1 * s->x1 + s->b2 * s->x2 - s->a1 * s->y1 - s->a2 * s->y2;
    s->x2 = s->x1;
    s->x1 = x;
    s->y2 = s->y1;
    s->y1 = y;
    return y;
}
void sound_peak_set(struct sound_biquad *s, double hz, double gain, double quality);
void sound_biquad_settle(struct sound_biquad *s);
int sound_biquad_rings(const struct sound_biquad *s);

struct sound_filter {
    DSFILTERDESC applied;
    double shift;
    unsigned channels, stages;
    struct sound_biquad section[2][2]; /* by channel, then by stage */
};
void sound_filter_apply(struct sound_filter *filter, const DSFILTERDESC *desc, unsigned channels,
                        double shift, struct sound_pair *samples, unsigned frames);
int sound_filter_tail(const struct sound_filter *filter);

/* distortion.c: what speech by radio goes through, ON once the game has set it */
struct sound_distortion {
    int on;
    double level;
    struct sound_biquad equalizer[2];   /* one before the distortion curve and one after it */
};
void sound_distortion_set(struct sound_distortion *distortion, const DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *desc);
void sound_distortion_apply(struct sound_distortion *distortion, struct sound_pair *samples, unsigned frames);
int sound_distortion_tail(const struct sound_distortion *distortion);

/* What an input buffer takes in during a block (bus.c), for its direct path
   and for its way to the rooms. While every input brings the same block for
   both, SAMPLES holds both sums. The first input that brings two sets
   ROOM_APART (sound_add_bus). When the filters have different states,
   render_buses also separates the sums before filtering.
   The other flags: PENDING, the sums hold something still to be rendered.
   ORDERED, order_bus has put the buffer into this block's list, which NEXT
   links. CONSUMED, render_buses has reached the buffer, so it takes in
   nothing more in this block. TAIL, its filters still sound with nothing
   coming in. */
struct sound_bus {
    struct sound_pair samples[sound_block_frames], room[sound_block_frames];
    struct sound_filter direct_filter, room_filter;
    struct sound_split bands[2][2]; /* by path (direct, rooms), then by channel */
    LPDIRECTSOUNDBUFFER next;
    int pending, ordered, consumed, tail, room_apart;
};

/* The gains of a voice on their way to new values (routing.c). A buffer, a
   stream and a talker each keep one of these. A route is one line of the
   voice's list. It has three paths: one to its speakers or its input buffer,
   and one to each room, which the rooms' bin uses. The paths for loss
   between a placed sound and the listener follow the route paths. That
   loss has two ways, the direct one and the one to the rooms, and each way
   has a path for its filter's gains and one for its filter's step. */
enum { glide_routes = 8, route_paths = 1 + sound_rooms, first_loss_path = route_paths * glide_routes,
       loss_ways = 2, loss_paths = 2, glide_paths = first_loss_path + loss_ways * loss_paths };
struct sound_glide {
    struct sound_pair to[glide_paths], from[glide_paths]; /* where it goes, and where it set out */
    unsigned frames[glide_paths], done[glide_paths];      /* the glide's length, and what is rendered of it */
    DWORD bin[glide_routes];
    uint32_t known;     /* one bit per path with a gain to start a glide from,
                           including zero for a silent route or a new talker route */
    uint64_t at;        /* the device's frame after that block */
    uint64_t moved_at;  /* the device's frame at the voice's last move, or at its first block after a gap */
};

/* A placed buffer keeps the last input samples for the delay and the
   delayed samples for the ears' short filters (ears.c). */
enum { ear_delay = 30, ear_history = 30, ear_groups = 10 };
struct ear_settings {
    struct sound_pair delay, weight[ear_groups + 1]; /* one weight per group boundary */
};

struct sound_ears {
    struct sound_pair input[ear_delay], delayed[ear_history];
    struct ear_settings from, to;
    unsigned done;
    int angle, tail;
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
    struct sound_split bands[2][2]; /* by path (direct, rooms), then by channel */
    int playing, paused, looping, source_tail;
    struct sound_glide glide;
    struct sound_ears ears;    /* the two ears; six speakers have them in front and behind */
};

struct stream_methods;
struct sound_packet;
struct IDirectSoundStream {
    /* first the address of the methods' table, as the game's calls find it (stream.c) */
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
    /* AGE is the frames played since the voice started. The oscillators' and the envelope's starts count in it. */
    uint64_t age, lfo_start[2], envelope_start, release_frames;
    double cutoff_shift, previous_amplitude, amplitude, release_gain;
    LPDIRECTSOUNDBUFFER output;
    port_dsstream_callback callback;
    void *context;
    DWORD flags, capacity, count, pause;
    struct sound_packet *first, *last;
    uint64_t flush_at, empty_at; /* the device's frames at which a flush is due, and the queue ran dry */
    int flushing, closing, end_of_segment, source_tail;
    struct sound_glide glide;
};

/* The effects image that the game loads (effects.c): fifteen effects, as
   sound_effects_create_input_voices expects, each with a memory that the game
   reads and writes. Its size holds a 16-bit offset and a 16-bit length added
   up, which is what sound_driver_apply_effect_blocks asks of it. */
enum { effect_count = 15, state_bytes = 2 * 65536 };
struct sound_image {
    LPDSEFFECTIMAGEDESC descriptor;
    DSEFFECTIMAGELOC location;
    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION settings[effect_count];
    struct sound_reverb *rooms[sound_rooms];
    struct sound_distortion distortion;
    DWORD state[effect_count][state_bytes / sizeof(DWORD)];
};
struct IDirectSound {
    unsigned references;
    uint64_t frame;
    /* The game's pace, for the glides (routing.c): it commits its deferred
       settings once a frame of its own. The device's frame at the last
       commit, and the frames between the last two. */
    uint64_t committed_at, pace;
    int places_and_glides;  /* the game has selected the positional processing */
    int flush_due;          /* a stream waits for a flush without a release */
    DWORD headroom[32];
    struct listener_settings listener, staged;
    LPDIRECTSOUNDBUFFER buffers;
    LPDIRECTSOUNDSTREAM streams;
    struct sound_image *image;
};

extern struct IDirectSound sound_device; /* device.c */

/* common.c. One lock holds the whole device, and a thread may take it again
   while it has it. Taking it with sound_lock_and_mix first mixes all that is
   due, so a change that follows counts from this moment on. During rendering,
   a packet callback can take the lock again. Its changes count from the
   current render frame even if the clock is ahead.

   The game makes some 70 calls a picture in a fight, in bursts of a few
   milliseconds, and each that mixes ends a block there. A block costs every sound
   that plays the working out of its gains, however few frames it has. So there
   are two cheaper ways to take the lock:

   sound_lock_and_mix_if_step_due mixes only if at least one step of the
   oscillators (sound_step_frames) is due or a flush waits. Then it mixes all that
   is due. It is for a call that sets or asks one thing about a sound or the
   listener. So a setting can count from up to 0.7 ms before the call, and an
   answer can be that old.

   sound_lock_without_mixing is for a call that may change nothing the mixer
   reads. Before a change, use sound_mix_if_step_due if the change can
   take effect up to one step early. Use sound_mix_update(0) for a change
   that needs the exact frame, such as a pause or resume. */
void sound_lock_without_mixing(void);
void sound_lock_and_mix(void);
void sound_lock_and_mix_if_step_due(void);
void sound_pump(void);
void sound_close_at_exit(void);
void sound_unlock(void);
uint64_t sound_now(void);
void sound_copy_format(struct sound_format *out, const WAVEFORMATEX *wave);
void sound_set_bins(struct voice_settings *voice, const DSMIXBINS *bins);
void sound_set_levels(struct voice_settings *voice, const DSMIXBINS *bins);
void sound_set_volume(struct voice_settings *voice, LONG volume);
void sound_voice_properties(const struct voice_settings *voice, DSVOICEPROPS *properties);

/* samples.c */
void sound_resample(const struct sound_format *format, struct sound_player *player,
                    const struct sound_span *span, const struct sound_span *next,
                    struct sound_pair *samples, unsigned frames);

/* mixer.c */
void sound_mix_start(void);
void sound_mix_stop(void);
void sound_mix_update(int callbacks);
void sound_mix_if_step_due(void);
uint64_t sound_frames_due(void);
double sound_format_pitch(const struct sound_format *format);
uint64_t sound_rate(double pitch);
uint64_t sound_seek(const struct sound_format *format, DWORD offset);
DWORD sound_cursor(const struct sound_format *format, uint64_t phase, const struct sound_span *span);
unsigned sound_mix_span(const struct sound_format *format, struct sound_player *player,
                        const struct sound_span *span, const struct sound_span *next,
                        struct sound_pair *samples, unsigned frames);

/* routing.c */
void sound_route(struct sound_mix *mix, const struct voice_settings *voice, unsigned channels,
                 LPDIRECTSOUNDBUFFER source, const struct sound_pair *samples, unsigned frames);
void sound_glide_joins(struct sound_glide *glide, unsigned route, DWORD bin);
void sound_talker_route(struct sound_mix *mix, const struct voice_settings *voice, struct sound_glide *glide,
                        const struct sound_pair *samples, unsigned frames);
void sound_stream_route(LPDIRECTSOUNDSTREAM stream, struct sound_mix *mix, const struct sound_pair *samples,
                        unsigned frames);

/* environment.c */
void sound_room_levels(struct source_settings *source);
int sound_environment_tail(const struct sound_split bands[2][2]);

/* reverb.c */
void sound_room_set(struct sound_image *image, DWORD effect);
void sound_room_reset(struct sound_image *image);
double sound_room_rolloff(unsigned room);
void sound_room_mix(struct sound_mix *mix, unsigned frames);

/* bus.c, buffer.c, effects.c */
void sound_room_return(struct sound_mix *mix, unsigned room, const struct sound_pair *wet,
                       const struct sound_pair *wet_behind, unsigned frames);
void sound_bus_mix(struct sound_mix *mix, unsigned frames);
void sound_buffer_mix(LPDIRECTSOUNDBUFFER buffer, struct sound_mix *mix, unsigned frames);
void sound_image_dispose(void);

/* modulation.c */
unsigned sound_modulate(LPDIRECTSOUNDSTREAM stream, unsigned frames);
double sound_attack_gain(LPDIRECTSOUNDSTREAM stream, uint64_t age);
void sound_shape(LPDIRECTSOUNDSTREAM stream, struct sound_pair *samples, unsigned frames, uint64_t at);

/* stream.c */
void sound_stream_mix(LPDIRECTSOUNDSTREAM stream, struct sound_mix *mix, unsigned frames);
unsigned sound_stream_interval(LPDIRECTSOUNDSTREAM stream, unsigned frames);
void sound_stream_notify(void);
void sound_stream_sync(void);
int sound_stream_feeds_buffer(LPDIRECTSOUNDBUFFER buffer);
void sound_stream_release(LPDIRECTSOUNDSTREAM stream);

/* A setting of a place or of the listener. One that is written at once
   changes the present value and the staged one, a deferred one only the
   staged one, which counts from the game's next commit on. */
#define SPATIAL_WRITE(object, current, field, value, apply) do { \
    sound_lock_without_mixing(); \
    (object)->staged.field = (value); \
    if ((apply) == DS3D_IMMEDIATE) { \
        sound_mix_if_step_due(); \
        (object)->current.field = (object)->staged.field; \
    } \
    sound_unlock(); \
} while (0)

/* Any other setting: a change of one value under the lock. Where the value
   stays as it is there is nothing to mix first. */
#define STORE(field, value) do { \
    sound_lock_without_mixing(); \
    if ((field) != (value)) { \
        sound_mix_if_step_due(); \
        (field) = (value); \
    } \
    sound_unlock(); \
} while (0)

#endif
#endif
