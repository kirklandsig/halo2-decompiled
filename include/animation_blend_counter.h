/* A timed blend moves the pose from the previous animation toward the new one or back again.
   The counter tracks game ticks and the blend curve turns progress into a weight. */

#ifndef ANIMATION_BLEND_COUNTER_H
#define ANIMATION_BLEND_COUNTER_H

#include "base_definitions.h"

/* The state of one timed blend. Each tick moves progress_ticks by one toward duration_ticks or zero.
   A duration of zero disables blending. animation_state.h names the values of curve_type
   (e_animation_blend_curve) and the bits of blend_flags (k_animation_blend_counts_up_flag and
   k_animation_blend_has_finished_flag).
   This is the signed tick view of s_animation_blend_counter and s_unit_animation_slot. */
struct s_blend_counter
{
	char progress_ticks;
	char duration_ticks;
	char curve_type;
	byte blend_flags;
};

/* The orientation of one node in a pose, defined in animation_blend_counter.cpp. It has the layout of
   s_animation_node_orientation, but the blend reads the translation as three reals. */
struct s_blend_orientation;

/* Sets the duration and direction of a blend, with duration in seconds. Pass 1 for counts_up to
   count toward full weight or 0 toward zero. Rounds duration to at most 127 ticks and stores one
   tick less. One tick or less disables blending. A new blend starts one tick along. Changing an
   existing blend rescales its progress. Repeating the same stored duration and direction leaves
   the counter alone, even if finished. */
void __fastcall animation_blend_counter_set(s_blend_counter *counter, char counts_up, real duration);

/* Returns true when it processes a tick of an enabled, unfinished blend, including the final tick.
   Progress moves one tick toward the endpoint and stops there. The counter marks the blend
   finished even if progress already starts at the endpoint. Disabled or finished counters
   return false. */
bool __fastcall animation_blend_counter_advance(s_blend_counter *counter);

/* Returns the seconds until progress reaches its endpoint, or zero when the blend is disabled. */
real __fastcall animation_blend_seconds_remaining(s_blend_counter const *counter);

/* Returns the weight of the new pose from 0 to 1 after the blend curve, or zero when the blend is disabled. */
real __fastcall animation_blend_get_weight(s_blend_counter const *counter);

/* Blends the nodes in the mask, or all of them without one, from previous_orientations toward orientations by the
   counter's weight. It writes the result to orientations and normalizes the resulting quaternions.
   A disabled counter leaves orientations alone. */
void __fastcall animation_blend_node_orientations(
	s_blend_counter const *counter, long node_count, dword const *node_mask,
	s_blend_orientation const *previous_orientations,
	s_blend_orientation *orientations);

#endif
