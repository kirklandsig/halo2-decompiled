/* Cutscene scripts can override the glow around bright areas of the screen. */

#ifndef BLOOM_OVERRIDES_H
#define BLOOM_OVERRIDES_H

#include "base_definitions.h"

/* During a cutscene, render_filter_bloom can use these settings from the game state.
   A real value of -1 keeps the corresponding argument or, for composite_alpha and
   blur_alpha_boost, the default. Both blending flags override their arguments together.
   The renderer clamps all real values except the pass count to [0, 1]. */
struct s_bloom_overrides
{
	bool is_enabled; /* While clear, the bloom pass ignores all overrides except reset_requested. */
	bool reset_requested; /* The next cutscene bloom pass clears all overrides. */
	byte unknown02[2];
	real blur_pass_count; /* A fraction narrows the last pass. Negative counts other than -1 become zero. */
	real brightness_threshold;
	real strength;
	real falloff; /* Each pass spreads the samples 1 + falloff times as far as the previous pass. */
	real brightness_weight; /* Gives brighter samples more weight in the blur. */
	bool source_blending_enabled; /* Reduces the added glow over bright areas. */
	bool discards_destination; /* Replaces the view with the glow. */
	bool unused_script_flag; /* Built-in script function 898 (hs_bloom_set_unused_flag) sets it. The bloom pass never reads it and clears it only on reset. */
	byte unknown1b;
	real composite_alpha; /* Scales the glow of the mask in the view's alpha, as strength scales that of the colors. Defaults to 1. */
	real blur_alpha_boost; /* Each blur pass multiplies mean alpha by 1 + blur_alpha_boost. Defaults to 0.4. */
};

#endif
