/* The two small textures that the glows of lens flares are drawn and blurred in, each with the surface
   through which it is drawn to (small_render_targets_create). */

#ifndef SURFACE_RESOURCE_PAIRS_H
#define SURFACE_RESOURCE_PAIRS_H
#include <xtl.h>

struct s_surface_resource_pair
{
    D3DTexture *texture;
    D3DSurface *surface;
};
struct s_surface_resource_pairs
{
    s_surface_resource_pair pairs[2];
};
extern s_surface_resource_pairs g_surface_resource_pairs;
#endif
