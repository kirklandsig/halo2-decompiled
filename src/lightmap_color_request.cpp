// @flags /O2 /arch:SSE /Ob1 /Gr

#include "base_definitions.h"
#include "globals.h"
#include "lightmap_object_lookup.h"
#include "lightmap_color_request.h"
#include "geometry_cache_blocks.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Scripts can request a cluster's baked vertex colors ahead of time. The loaded BSP must have a lightmap.
// If the block is already linked in the geometry cache, the request marks it as recently used.
// @retail 0x16e5a0
void lightmap_request_vertex_colors(short bsp_index, long cluster_index)
{
	if (bsp_index == g_scenario_loaded_structure)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;

		if (cluster_index != NONE && PIN(cluster_index, 0, lightmap->resource_count - 1) == cluster_index)
		{
			geometry_block_touch_or_request(&lightmap->resources[cluster_index].block);
		}
	}
}
