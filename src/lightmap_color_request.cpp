// @flags /O2 /arch:SSE /Ob1 /Gr
/* LIGHTMAP_COLOR_REQUEST.CPP: the request for one cluster's geometry block of the
   current structure bsp. Retail calls it out of line from the script
   function hs_lightmap_request_vertex_colors, so it sits in its own /Ob1 file apart from
   resource_requests.cpp (which needs its own inlining). */

#include "base_definitions.h"
#include "globals.h"
#include "geometry_cache.h"

bool geometry_block_touch_or_request(s_geometry_block_info *block);

/* the structure bsp's clusters (a local view, as in resource_requests.cpp) */
struct s_lightmap_color_block_view
{
	byte unknown00[0xc];
	s_geometry_block_info block;
	byte unknown_end[0x38 - 0xc - sizeof(s_geometry_block_info)];
};

struct s_lightmap_color_block_list_view
{
	byte unknown00[0x40];
	long cluster_count;
	s_lightmap_color_block_view *clusters;
};

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Asks for one block of lightmap vertex colors if the given structure is the current one.
// @retail 0x16e5a0
void lightmap_request_vertex_colors(short bsp_index, long cluster_index)
{
	if (bsp_index == g_scenario_loaded_structure)
	{
		s_lightmap_color_block_list_view *bsp = (s_lightmap_color_block_list_view *)g_level_baked_lighting->bsp;

		if (cluster_index != NONE && PIN(cluster_index, 0, bsp->cluster_count - 1) == cluster_index)
		{
			geometry_block_touch_or_request(&bsp->clusters[cluster_index].block);
		}
	}
}
