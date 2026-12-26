/* Cutscene scripts can override the glow around bright areas of the screen. */

#ifndef BLOOM_OVERRIDES_H
#define BLOOM_OVERRIDES_H

#include "base_definitions.h"

/* The game state keeps these settings for the bloom pass. A real value of -1 keeps the incoming
   setting. The renderer clamps the other values except the pass count to [0, 1]. */
struct s_bloom_overrides
{
	bool is_enabled;
	bool reset_requested; /* The next cutscene bloom pass clears all overrides. */
	byte unknown02[2];
	real blur_pass_count; /* Negative counts other than -1 become zero. */
	real brightness_threshold;
	real strength;
	real falloff;
	real blur_scale;
	bool source_blending_enabled;
	bool discards_destination;
	bool unused_script_flag; /* Script 898 sets it. The bloom pass only clears it. */
	byte unknown1b;
	real composite_alpha;
	real blur_offset;
};

#endif
