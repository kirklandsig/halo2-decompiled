/* What routing.c and bus.c share: a source's routes, and the ways to add a
   block of it to a sum. */
#ifndef PORT_SOUND_ROUTING_H
#define PORT_SOUND_ROUTING_H

#include "state.h"

/* What a headroom setting leaves of a bin: half of it at each step. */
static inline double bin_headroom(DWORD bits)
{
    return 1.0 / (1u << (bits < 7 ? bits : 7));
}

/* The bins that are the input of another buffer. Bin 14 is the impulse. */
static inline int submix_bin(DWORD bin)
{
    return bin >= 11 && bin < 31 && bin != 14;
}

static inline int buffer_receives(LPDIRECTSOUNDBUFFER b, DWORD bin)
{
    return b->input_bin == bin && (b->flags & (DSBCAPS_FXIN | DSBCAPS_FXIN2)) &&
           b->playing && !b->paused;
}

/* Which channel of the input a sum's two sides take: each its own, or both the same one. */
enum output_side { both_ears, left_channel, right_channel };

/* A path's gain for one block: TO, or a glide from FROM to TO over TOTAL
   frames of which DONE came in the blocks before (routing a gain that has
   arrived, or that does not glide, has DONE == TOTAL == 0). */
struct path_gain {
    struct sound_pair from, to;
    unsigned done, total;
};

static inline struct path_gain plain_gain(struct sound_pair gain)
{
    return (struct path_gain){gain, gain, 0, 0};
}

/* A voice can feed another buffer, a numbered bus, the rooms or the speakers.
   Only a buffer playing its own samples starts at its first audible gain. */
struct route_source {
    const struct voice_settings *voice;
    unsigned channels;
    LPDIRECTSOUNDBUFFER source, output;
    struct sound_split (*bands)[2];
    struct sound_glide *glide;
    int own_samples;
};

void sound_accumulate(struct sound_pair *dest, const struct sound_pair *in, unsigned frames,
                      struct sound_pair gain, enum output_side ch);
void sound_add_bus(LPDIRECTSOUNDBUFFER b, const struct sound_pair *direct, const struct sound_pair *room,
                   unsigned frames, const struct path_gain *gain, enum output_side ch);
void sound_route_paths(struct sound_mix *mix, const struct route_source *input,
                       const struct sound_pair *direct, const struct sound_pair *room, unsigned frames);

#endif
