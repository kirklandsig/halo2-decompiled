// @flags /O2 /Gr
/* Tells whether a cluster is the one that belongs to the sky of the current view. A cluster is a region of the level.
   The objects of a sky lie in a cluster of their own. */

#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"

// Tells whether the currently loaded structure has this cluster for the sky with this index.
static __forceinline bool cluster_is_in_sky(long cluster_index, long sky_index)
{
	if (sky_index != NONE && g_scenario_loaded_structure != NONE)
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;
		if (bsp->sky_cluster_count > 0 && bsp->sky_clusters[sky_index] == cluster_index)
			return true;
	}
	return false;
}

/* Returns true if the cluster belongs to the current view's sky and the sky has a render model.
   Kept out of line to match the original's code. */
__declspec(noinline) bool cluster_is_in_current_sky(long cluster_index);

// Tells whether the cluster belongs to the current view's sky. The sky must have a render model.
// @retail 0x3eb20
bool cluster_is_in_current_sky(long cluster_index)
{
	bool result = false;
	if (cluster_index != NONE && g_render_view_storage.view_context.sky_has_render_model)
	{
		if (cluster_is_in_sky(cluster_index, g_render_view_storage.view_context.sky_index))
			result = true;
	}
	return result;
}
