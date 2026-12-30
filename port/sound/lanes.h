/* Hold the left and right samples of one frame in a vector so the
   resampler, filters and sums can work on both at once.
   Each side follows the scalar calculation in order. The builds keep
   multiplication and addition separate even on machines with FMA. */
#ifndef PORT_SOUND_LANES_H
#define PORT_SOUND_LANES_H

#include "state.h"

/* lanes holds both samples in one register, left first. */
typedef double lanes __attribute__((vector_size(16)));

/* lanes_in_memory lets lanes_from and lanes_to access a sound_pair as a
   vector even when its doubles have only 4-byte alignment on a 32-bit host. */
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
