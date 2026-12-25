/* Fog sampling starts in the point's cluster and follows nearby portals in the loaded structure BSP. */

#ifndef SCENARIO_FOG_CLUSTERS_H
#define SCENARIO_FOG_CLUSTERS_H

#include "base_definitions.h"

union point3f;

/* A cluster near the viewer and the fog it brings. source_kind is 0 for a fog too far away to count, 1 for no
   fog, 2 for a fog entry and 3 for a sky; source_index is the number of the entry or of the sky. If ramps
   change the fog entry, ramped_entry_index is the place of the changed copy, otherwise NONE. */
struct s_fog_cluster_distance
{
	long cluster_index;
	real distance;
	long source_kind;
	long source_index;
	real source_weight;
	long ramped_entry_index;
};

long __fastcall scenario_fog_clusters_find(
	long cluster_index, point3f const *point, s_fog_cluster_distance *clusters);

#endif
