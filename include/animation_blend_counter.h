/* The counter that times the blend from one animation pose to the next: it runs for a number of game
   ticks, and its position gives the weight with which the nodes of two poses are mixed. */

#ifndef ANIMATION_BLEND_COUNTER_H
#define ANIMATION_BLEND_COUNTER_H

#include "base_definitions.h"

struct s_blend_counter;
struct s_blend_orientation;

// Duration is in seconds. The blend runs toward full weight when counts_up is set.
void __fastcall animation_blend_counter_set(s_blend_counter *counter, char counts_up, real duration);

// Returns true on the final tick and false on subsequent ticks.
bool __fastcall animation_blend_counter_advance(s_blend_counter *counter);

real __fastcall animation_blend_seconds_remaining(s_blend_counter const *counter);

// Apply the blend curve to the fraction of ticks and clamp the weight to [0, 1].
real __fastcall animation_blend_get_weight(s_blend_counter const *counter);

/* Blends the nodes in the mask, or all of them without one, from previous_orientations toward orientations by the
   counter's weight. The result replaces orientations, with its quaternions normalized again. */
void __fastcall animation_blend_node_orientations(
	s_blend_counter const *counter, long node_count, dword const *node_mask, s_blend_orientation const *previous_orientations,
	s_blend_orientation *orientations);

#endif
