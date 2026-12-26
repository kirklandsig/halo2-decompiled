/* Updates the sound layer and the blend of 13 named channels on each tick. */

#ifndef UNIT_ANIMATION_LAYERS_H
#define UNIT_ANIMATION_LAYERS_H

#include "base_definitions.h"

struct s_sound_animation_curve_set;
struct s_unit_animation_periodic_layer;

/* From zero, a sound adds 0.000033 per tick for four ticks, then 0.15 per tick up to a weight of 1. */
bool __fastcall unit_animation_periodic_layer_update(long object_index);

/* Samples the curves at time in seconds and blends toward them by blend. Keeps up to twelve weights with
   the largest absolute values. Setting filter_scripted_curves omits curves 18 through 20. */
void __fastcall unit_animation_sound_curves_blend(
	s_sound_animation_curve_set *set, s_unit_animation_periodic_layer *layer, real time, real blend, bool filter_scripted_curves);

/* Eases a fraction with 3t^2 - 2t^3 and keeps the result within 0 to 1. */
real __fastcall smoothstep(real fraction);

/* Blends toward one of 13 channels over time in seconds. */
void __fastcall unit_animation_channel_blend_set(long object_index, short channel, real target_weight, real seconds);

/* Moves the 13 channel weights a tick closer to the wanted channel. Returns false when no blend is
   running. */
bool __fastcall unit_animation_channel_blend_update(long object_index);

bool __fastcall unit_animation_channel_blend_active(long object_index);

/* Clears the unit's three overlay channels, the stored weapon names and the animations that were looked
   up. */
void __fastcall unit_animation_overlay_channels_reset(long object_index);

/* Gets the mode and the set of the unit's base animation. Returns false, with NONE for both, when none
   plays. */
bool __fastcall unit_animation_get_current_names(long object_index, long *mode_name, long *action_name);

/* Tells whether an action overlay of the unit, or one of the weapon in its other hand, is still playing. */
bool __fastcall unit_animation_overlay_is_playing(long object_index);

extern real g_unit_animation_periodic_weight_scale;
extern real g_unit_animation_channel_weight_scale;

#endif
