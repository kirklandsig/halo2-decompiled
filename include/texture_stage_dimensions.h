/* The width and height in pixels of the bitmap on each of the four texture stages (src/render_device.cpp). */

#ifndef TEXTURE_STAGE_DIMENSIONS_H
#define TEXTURE_STAGE_DIMENSIONS_H

struct s_texture_stage_dimensions
{
	long width[4];
	long height[4];
};

extern s_texture_stage_dimensions g_texture_stage_dimensions;

#endif
