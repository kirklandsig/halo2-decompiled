/* Mix bins and the paths from a source to speakers, rooms and input
   buffers. Includes the loss through walls and the filter for each ear.
   See sums.h for the calls that add samples to a mix. */
#ifndef PORT_SOUND_ROUTING_H
#define PORT_SOUND_ROUTING_H

#include "state.h"
#include "sums.h"

/* These bins have special uses in the sound device. The game names
   many of them in include/sound/sound_mixbins.h. Bins 0 through 9 feed the
   speakers and bin 10 feeds the rooms. The direct bins and bins 6
   through 9 feed the same four corners, but only bins 6 through 9 take
   the front and rear shares of a placed sound. Bins 11 through 30 feed
   the buffers that listen to them, except for the impulse bin, which
   goes to both front speakers at half its level. The game sends its
   speech by radio to bin 13. Bin 31 feeds the one buffer assigned to
   a stream. */
enum {
    bin_direct_front_left = 0, bin_direct_front_right = 1, bin_center = 2, bin_low = 3,
    bin_direct_rear_left = 4, bin_direct_rear_right = 5,
    bin_front_left = 6, bin_front_right = 7, bin_rear_left = 8, bin_rear_right = 9,
    bin_last_speaker = bin_rear_right, bin_rooms = 10, bin_first_input = 11, bin_radio = 13, bin_impulse = 14,
    bin_own_buffer = 31, bins = 32
};

/* Each step of headroom halves the bin's level, up to seven steps. */
enum { max_headroom_bits = 7 };
static inline double bin_headroom(DWORD bits)
{
    return 1.0 / (1u << (bits < max_headroom_bits ? bits : max_headroom_bits));
}

/* Whether BIN feeds the input buffers that listen to it. */
static inline int submix_bin(DWORD bin)
{
    return bin >= bin_first_input && bin < bin_own_buffer && bin != bin_impulse;
}

static inline int buffer_receives(LPDIRECTSOUNDBUFFER b, DWORD bin)
{
    return b->input_bin == bin && (b->flags & (DSBCAPS_FXIN | DSBCAPS_FXIN2)) &&
           b->playing && !b->paused;
}

/* A buffer, stream, input buffer or talker supplies one block to
   sound_route_paths. A buffer may supply BANDS even without wall loss. */
struct route_source {
    const struct voice_settings *voice;
    unsigned channels;
    LPDIRECTSOUNDBUFFER source;     /* the buffer that plays it: its place, and what is between that and the listener */
    LPDIRECTSOUNDBUFFER output;     /* the buffer that a stream plays into */
    struct sound_split (*bands)[2]; /* the state of the filters for what is between SOURCE and the listener */
    struct sound_glide *glide;
    int own_samples;                /* a buffer's own: its glides begin with its first nonzero send */
};

/* Wall loss on the path to the listener or the rooms. GAINS holds the
   gain for the whole signal on the left and the extra gain for its low
   band on the right. Both sides of STEP hold the low-pass filter step. */
struct way_loss { struct path_gain gains, step; };

enum { ear_half_turn = 60 };
/* Delays and filters IN for each ear and writes the result to OUT.
   ANGLE counts three-degree steps from ahead, negative to the left.
   Stereo uses the full half-turn on each side. On six speakers both
   pairs use the same angle, at most a quarter-turn from ahead.
   STARTING clears the history and applies ANGLE immediately. Otherwise
   a new angle glides in over 256 frames. Returns true if ANGLE
   changed and STARTING is false. */
int sound_ear_filter(struct sound_ears *ears, int angle, int starting,
                     const struct sound_pair *in, struct sound_pair *out, unsigned frames);

void sound_add_bus(LPDIRECTSOUNDBUFFER b, const struct sound_pair *direct, const struct sound_pair *room,
                   unsigned frames, const struct path_gain *gain, enum input_channel ch);
void sound_room_shape(const struct way_loss loss[loss_ways], struct sound_split bands[loss_ways][2],
                      const struct sound_pair *direct, const struct sound_pair *room,
                      struct sound_pair output[loss_ways][sound_block_frames], unsigned frames); /* environment.c */
void sound_route_paths(struct sound_mix *mix, const struct route_source *input,
                       const struct sound_pair *direct, const struct sound_pair *room, unsigned frames);

#endif
