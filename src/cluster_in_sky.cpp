// @flags /O2 /Gr
/* Tells whether a cluster is the one that belongs to the sky of the current view. */

#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"

// The sky index selects a cluster in the currently loaded structure.
static __forceinline bool cluster_selection_matches(long cluster_index, long sky_index)
{
	if (sky_index != NONE && g_scenario_loaded_structure != NONE)
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;
		if (bsp->sky_cluster_count > 0 && bsp->sky_clusters[sky_index] == cluster_index)
			return true;
	}
	return false;
}

/* Kept out of line to match the original's code. */
__declspec(noinline) bool cluster_is_in_current_sky(long cluster_index);

// Tells whether the cluster belongs to the current view's sky. The sky must have a render model.
// @retail 0x3eb20
bool cluster_is_in_current_sky(long cluster_index)
{
	bool result = false;
	if (cluster_index != NONE && g_render_view_storage.view_context.sky_has_render_model)
	{
		if (cluster_selection_matches(cluster_index, g_render_view_storage.view_context.sky_index))
			result = true;
	}
	return result;
}
