/* The values with which scripts override the bloom of a cutscene (g_bloom_overrides), kept in the saved game
   state. -1 means that a value is not set. */

#ifndef BLOOM_OVERRIDES_H
#define BLOOM_OVERRIDES_H

#include "base_definitions.h"

struct s_bloom_overrides
{
	bool is_enabled;
	bool reset_requested;
	byte unknown02[2];
	real blur_pass_count;
	real brightness_threshold;
	real strength;
	real falloff;
	real blur_scale;
	bool source_blending_enabled;
	bool discards_destination;
	bool flag1a;
	byte unknown1b;
	real composite_alpha;
	real blur_offset;
};

#endif
