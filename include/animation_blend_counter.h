/* The counter that times the blend from one animation pose to the next: it runs for a number of game
   ticks, and its position gives the weight with which the nodes of two poses are mixed. */

#ifndef ANIMATION_BLEND_COUNTER_H
#define ANIMATION_BLEND_COUNTER_H

#include "base_definitions.h"

struct s_blend_counter;
struct s_blend_orientation;

/* Starts a blend of x seconds, upward if flag is set. */
void __fastcall animation_blend_counter_set(s_blend_counter *counter, char counts_up, real duration);

/* Moves the counter one tick toward its end; false if there is no blend or it has finished before. */
bool __fastcall animation_blend_counter_advance(s_blend_counter *counter);

real __fastcall animation_blend_seconds_remaining(s_blend_counter const *counter);

/* The weight of the blend: value / count shaped by curve_type and clamped to [0, 1]. The types 1 and 2
   ease in and out (cubic and quintic), 3 and 4 only out (quadratic and cubic); any other is linear. */
real __fastcall animation_blend_get_weight(s_blend_counter const *counter);

/* Blends the nodes in the mask, or all of them without one, from previous_orientations toward orientations by the
   counter's weight. The result replaces orientations, with its quaternions normalized again. */
void __fastcall animation_blend_node_orientations(
	s_blend_counter const *p, long count, dword const *mask, s_blend_orientation const *previous_orientations,
	s_blend_orientation *orientations);

#endif
