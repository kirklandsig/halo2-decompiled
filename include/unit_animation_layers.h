/* A unit blends lip movements from its speech and fades between 13 named poses. */

#ifndef UNIT_ANIMATION_LAYERS_H
#define UNIT_ANIMATION_LAYERS_H

#include "base_definitions.h"

struct s_sound_animation_curve_set;
struct s_unit_animation_periodic_layer;

/* Convert stored weights to pose weights. Both scales start at 1/128. */
extern real g_unit_animation_periodic_weight_scale;
extern real g_unit_animation_channel_weight_scale;

/* From zero, a sound adds 0.000033 per tick for four ticks, then 0.15 per tick up to 1.
   Without a sound the layer loses 0.075 per tick. Return true for a sound or any remaining curve weight. */
bool __fastcall unit_animation_periodic_layer_update(long object_index);

/* Store time in seconds even for missing or unsupported curves. Blend toward the samples by blend
   and keep the twelve largest weights by magnitude. filter_scripted_curves omits curves 18 through 20. */
void __fastcall unit_animation_sound_curves_blend(
	s_sound_animation_curve_set *set, s_unit_animation_periodic_layer *layer, real time, real blend,
	bool filter_scripted_curves);

/* Eases a fraction with 3t^2 - 2t^3 and keeps the result within 0 to 1. */
real __fastcall smoothstep(real fraction);

/* Blend to channel 0 to 12, or fade all out for NONE. Without a blend animation nothing changes.
   A nonpositive duration applies weights immediately and indexes the weights array even for NONE,
   clearing the high byte of the stored channel in that case. */
void __fastcall unit_animation_channel_blend_set(long object_index, short channel, real target_weight, real seconds);

/* Advance one tick. Return true through the final tick and false when no blend is running. */
bool __fastcall unit_animation_channel_blend_update(long object_index);

/* Requires the blend animation and at least one nonzero channel weight. */
bool __fastcall unit_animation_channel_blend_active(long object_index);

/* Clears the unit's three overlay channels, the stored weapon names and the animations that were looked
   up. */
void __fastcall unit_animation_overlay_channels_reset(long object_index);

/* Gets the mode and the set of the unit's base animation. Returns false, with NONE for both, when none
   plays. */
bool __fastcall unit_animation_get_current_names(long object_index, long *mode_name, long *action_name);

/* Tells whether an action overlay of the unit, or one of the weapon in its other hand, is still playing. */
bool __fastcall unit_animation_overlay_is_playing(long object_index);

#endif
