// @flags /O2 /Gr
/* Tells whether a cluster is the one that belongs to the sky of the current view. */

#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"

/* the structure as read here: for each sky of the scenario, the cluster that belongs to it */
struct s_sky_clusters_view
{
	byte unknown00[0xac];
	long cluster_count;
	short *clusters;
};

static __forceinline bool cluster_selection_matches(long cluster_index, long index)
{
    if (index != NONE && g_scenario_loaded_structure != NONE)
    {
        s_sky_clusters_view *bsp = (s_sky_clusters_view *)g_loaded_level_section;
        if (bsp->cluster_count > 0 && bsp->clusters[index] == cluster_index)
            return true;
    }
    return false;
}

/* Kept out of line to match the original's code. */
__declspec(noinline) bool cluster_is_in_current_sky(long cluster_index);

// Tells whether the cluster holds the things in the sky of the current view. A view of kind 0 has no sky.
// @retail 0x3eb20
bool cluster_is_in_current_sky(long cluster_index)
{
    bool result = false;
    if (cluster_index != NONE && g_render_view_storage.view_context.kind)
    {
        if (cluster_selection_matches(cluster_index, g_render_view_storage.view_context.sky_index))
            result = true;
    }
    return result;
}
