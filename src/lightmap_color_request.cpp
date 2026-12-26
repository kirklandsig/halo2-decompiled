// @flags /O2 /arch:SSE /Ob1 /Gr
/* Lets a script ask for the baked vertex colors of a cluster ahead of their use. */

#include "base_definitions.h"
#include "globals.h"
#include "lightmap_object_lookup.h"
#include "lightmap_color_request.h"
#include "geometry_cache_blocks.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Asks the geometry cache for the baked vertex colors of a cluster, or marks them as just used if they are loaded.
// Nothing happens for a part of the level that is not the loaded one, or an invalid cluster.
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
