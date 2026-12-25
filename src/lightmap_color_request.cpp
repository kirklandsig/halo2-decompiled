// @flags /O2 /arch:SSE /Ob1 /Gr
/* Scripts use hs_lightmap_request_vertex_colors to request a cluster's baked vertex colors
   from the geometry cache. Each cluster in the loaded structure BSP has its own block. */

#include "base_definitions.h"
#include "globals.h"
#include "geometry_cache.h"
#include "lightmap_color_request.h"
#include "geometry_cache_blocks.h"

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

// Requests for other structures or invalid clusters have no effect. If the block is
// already loaded, the request marks it as recently used.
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
