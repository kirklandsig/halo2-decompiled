/* What routing.c and bus.c share: the bins, a source on its way to them, and
   the calls that add a block of it to a sum. */
#ifndef PORT_SOUND_ROUTING_H
#define PORT_SOUND_ROUTING_H

#include "state.h"

/* These bins have special uses in the sound device. The game names
   many of them in include/sound_mixbins.h. Bins 0 through 9 feed the
   speakers and bin 10 feeds the rooms. Bins 11 through 30 feed the
   buffers that listen to them, except for the impulse bin. The game
   sends its speech by radio to bin 13. Bin 31 feeds the one buffer
   assigned to a stream. */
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

/* Which channel of the input the two sides of a sum take: each its own, or
   both the same one. A mono bus can already carry different gains for each ear.
   A stereo voice sends its left and right channels in turn, in list order. */
enum output_side { both_ears, left_channel, right_channel };

/* A path's gain for one block: TO, or a glide from FROM to TO over TOTAL
   frames, of which DONE came in the blocks before. A gain that does not
   glide, or has arrived, has DONE == TOTAL. */
struct path_gain {
    struct sound_pair from, to;
    unsigned done, total;
};

static inline struct path_gain plain_gain(struct sound_pair gain)
{
    return (struct path_gain){gain, gain, 0, 0};
}

/* Whose block it is that sound_route_paths routes: a buffer's, a stream's, an
   input buffer's or a talker's. What one does not have is NULL. */
struct route_source {
    const struct voice_settings *voice;
    unsigned channels;
    LPDIRECTSOUNDBUFFER source;     /* the buffer that plays it, with its place and what stands between */
    LPDIRECTSOUNDBUFFER output;     /* the buffer that a stream plays into */
    struct sound_split (*bands)[2]; /* what the filter for what stands between keeps */
    struct sound_glide *glide;
    int own_samples;                /* a buffer's own: its glides begin with its first level that is heard */
};

/* Adds FRAMES from IN to DEST after applying GAIN to each side.
   CH selects which input channel each side takes. Skipping a side with
   zero gain leaves the sum bit for bit unchanged with SSE2 double
   arithmetic. Wider x87 registers can change the last bits. */
void sound_accumulate(struct sound_pair *dest, const struct sound_pair *in, unsigned frames,
                      struct sound_pair gain, enum output_side ch);
void sound_add_bus(LPDIRECTSOUNDBUFFER b, const struct sound_pair *direct, const struct sound_pair *room,
                   unsigned frames, const struct path_gain *gain, enum output_side ch);
void sound_route_paths(struct sound_mix *mix, const struct route_source *input,
                       const struct sound_pair *direct, const struct sound_pair *room, unsigned frames);

#endif
