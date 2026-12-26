/* The renderer uses two 64 by 64 targets to blur lens flare glows. The first also holds the motion
   sensor and crosshair captures. The second also holds the output of a material's second shader. */

#ifndef SURFACE_RESOURCE_PAIRS_H
#define SURFACE_RESOURCE_PAIRS_H

#include <xtl.h>

enum { k_small_render_target_count = 2 };

/* The renderer draws to the level-zero surface and samples the texture. */
struct s_surface_resource_pair
{
	D3DTexture *texture;
	D3DSurface *surface;
};

/* small_render_targets_create fills both slots. */
struct s_surface_resource_pairs
{
	s_surface_resource_pair pairs[k_small_render_target_count];
};

extern s_surface_resource_pairs g_surface_resource_pairs;

#endif
