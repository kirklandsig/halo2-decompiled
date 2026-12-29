/* Screen effects use the dimensions of each selected bitmap or render target to scale texture coordinates. */

#ifndef TEXTURE_STAGE_DIMENSIONS_H
#define TEXTURE_STAGE_DIMENSIONS_H

#include "texture_stage_storage.h"

/* The renderer records the bitmap's full width and height in pixels even when the cache supplies
   a smaller level. For a render target it records the target's dimensions. */
struct s_texture_stage_dimensions
{
	long width[k_texture_stage_count];
	long height[k_texture_stage_count];
};

extern s_texture_stage_dimensions g_texture_stage_dimensions;

#endif
