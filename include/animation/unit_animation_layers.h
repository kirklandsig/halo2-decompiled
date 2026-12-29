/* A unit blends lip movements from its speech and fades between 13 named poses. The first is the sound layer
   (s_unit_animation_periodic_layer), the second the channel blend. Three more functions reset the overlays
   that play on top of the base animation, name the base animation and tell whether the action or offhand
   overlay is playing. */

#ifndef UNIT_ANIMATION_LAYERS_H
#define UNIT_ANIMATION_LAYERS_H

#include "base_definitions.h"

struct s_sound_animation_curve_set;
struct s_unit_animation_periodic_layer;

/* Convert stored weights to pose weights. Both scales start at 1/128. */
extern real g_unit_animation_periodic_weight_scale;
extern real g_unit_animation_channel_weight_scale;

/* Advances the sound layer one tick. Returns true while the layer has a sound or a curve still has weight.
   The layer's own weight alone does not count. From zero, a sound adds 0.000033 to the layer's
   weight per tick for four ticks, then 0.15 per tick up to 1. Without a sound the layer loses
   0.075 per tick. */
bool __fastcall unit_animation_periodic_layer_update(long object_index);

/* Sample a sound's curves at the given time in seconds. Each curve gives the weight of one frame of
   periodic_animation. Blend these weights with those of the previous sample.
   Store the time even for missing or unsupported curve data. Expect at most 24 curves.
   blend is the fraction of the way from the previous weight to the new sample. The layer keeps up
   to twelve weights of greatest magnitude. filter_scripted_curves omits curves 18 through 20. */
void __fastcall unit_animation_sound_curves_blend(
	s_sound_animation_curve_set *set, s_unit_animation_periodic_layer *layer, real time, real blend,
	bool filter_scripted_curves);

/* Eases a fraction with 3t^2 - 2t^3 and keeps the result within 0 to 1. */
real __fastcall smoothstep(real fraction);

/* Start a blend to one of the 13 poses (channel 0 to 12), or fade all of them out for NONE. Without a blend
   animation nothing changes. A nonpositive duration applies weights immediately and indexes the weights array
   even for NONE, clearing the high byte of the stored channel in that case. */
void __fastcall unit_animation_channel_blend_set(long object_index, short channel, real target_weight, real seconds);

/* Advances the channel blend one tick and returns true through its final tick. Returns false when
   no blend is running. Applies the elapsed fraction of the blend to the weights left by the previous tick. */
bool __fastcall unit_animation_channel_blend_update(long object_index);

/* Tells whether the channel blend shows anything: it has its animation and at least one nonzero weight. */
bool __fastcall unit_animation_channel_blend_active(long object_index);

/* Clear the three overlay channels, stored weapon names, cached poses and ride overlays.
   Reset the stance request delay. */
void __fastcall unit_animation_overlay_channels_reset(long object_index);

/* Return true and write the requested mode and set names if the base channel has a clip,
   even when paused. The mode describes the unit's stance, such as crouching or flying.
   The set names the action. The animation graph lists the unit's animations and may
   supply a different set from the one requested.
   Without a clip, return false and write NONE to both outputs. */
bool __fastcall unit_animation_get_current_names(long object_index, long *mode_name, long *set_name);

/* Tells whether an action overlay of the unit, or one of the weapon in its other hand, is still playing. */
bool __fastcall unit_animation_overlay_is_playing(long object_index);

#endif
