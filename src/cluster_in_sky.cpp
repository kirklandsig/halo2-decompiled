// @flags /O2 /Gr
#include "view_context_storage.h"
/* CLUSTER_IN_SKY.CPP: whether a cluster is the one the current zone is in.
   Decompiled by lane R for the effects (0x178bc0, 0x1785c0, 0x179730). */

#include "base_definitions.h"
#include "globals.h"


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

__declspec(noinline) bool cluster_is_in_current_sky(long cluster_index);

// Tells whether the cluster is the one that holds the things in the sky of the current view.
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
