/* The two sides of one frame, for the resampler, filters and sums.
   Each side follows the scalar calculation in order. The builds keep
   multiplication and addition separate even on machines with FMA. */
#ifndef PORT_SOUND_LANES_H
#define PORT_SOUND_LANES_H

#include "state.h"

/* a left and a right number in one register, and in memory, where a pair lies as doubles do and not always on 16 bytes */
typedef double lanes __attribute__((vector_size(16)));
typedef double lanes_in_memory __attribute__((vector_size(16), aligned(4), may_alias));

static inline lanes lanes_from(const struct sound_pair *pair)
{
    return *(const lanes_in_memory *)pair;
}

static inline void lanes_to(struct sound_pair *pair, lanes value)
{
    *(lanes_in_memory *)pair = value;
}

#endif
