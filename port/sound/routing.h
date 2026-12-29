/* What routing.c, bus.c and environment.c share: the bins, a source on its way
   to them, the gains it has on that way, and the calls that add a block of it
   to a sum. */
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
    bin_direct_front_left = 0, bin_direct_front_right = 1, bin_centre = 2, bin_low = 3,
    bin_direct_rear_left = 4, bin_direct_rear_right = 5,
    bin_front_left = 6, bin_front_right = 7, bin_rear_left = 8, bin_rear_right = 9,
    bin_last_speaker = bin_rear_right, bin_rooms = 10, bin_first_input = 11, bin_radio = 13, bin_impulse = 14,
    bin_own_buffer = 31, bins = 32
};

/* What a headroom setting leaves of a bin: half of it at each step. */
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

/* Whose block it is that sound_route_paths routes: a buffer's, a stream's, an
   input buffer's or a talker's. What one does not have is NULL. */
struct route_source {
    const struct voice_settings *voice;
    unsigned channels;
    LPDIRECTSOUNDBUFFER source;     /* the buffer that plays it: its place, and what is between that and the listener */
    LPDIRECTSOUNDBUFFER output;     /* the buffer that a stream plays into */
    struct sound_split (*bands)[2]; /* the state of the filters for what is between SOURCE and the listener */
    struct sound_glide *glide;
    int own_samples;                /* a buffer's own: its glides begin with its first level that is heard */
};

/* What is lost on one way between a placed sound and the listener, or the
   rooms, in one block. The LEFT of GAINS is the gain of the sound itself, the
   RIGHT that of its low band, and both sides of STEP are the band's step. */
struct way_loss { struct path_gain gains, step; };

void sound_add_bus(LPDIRECTSOUNDBUFFER b, const struct sound_pair *direct, const struct sound_pair *room,
                   unsigned frames, const struct path_gain *gain, enum output_side ch);
void sound_room_shape(const struct way_loss loss[loss_ways], struct sound_split bands[loss_ways][2],
                      const struct sound_pair *direct, const struct sound_pair *room,
                      struct sound_pair output[loss_ways][sound_block_frames], unsigned frames); /* environment.c */
void sound_route_paths(struct sound_mix *mix, const struct route_source *input,
                       const struct sound_pair *direct, const struct sound_pair *room, unsigned frames);

#endif
