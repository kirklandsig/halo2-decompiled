/* Fog sampling finds the regions of the level whose fog can affect a point.
   The loaded section of the level (structure BSP) divides into regions called clusters.
   Openings called portals connect them. The search starts in the point's cluster and follows nearby portals. */

#ifndef SCENARIO_FOG_CLUSTERS_H
#define SCENARIO_FOG_CLUSTERS_H

#include "globals.h"

enum { k_fog_cluster_limit = k_maximum_clusters };

/* Where the fog of a cluster comes from. A clear cluster can also receive a blend weight. */
enum e_fog_source
{
	_fog_source_too_far = 0,
	_fog_source_none = 1,
	_fog_source_entry = 2,  /* a fog entry of the scenario */
	_fog_source_sky = 3,
};

/* One entry in the view's fog blend. The portal walk sets the cluster and distance and starts
   ramped_entry_index at NONE. A fog ramp changes one fog into another over time. It can assign
   a modified copy of the fog entry here. The blend step fills source_kind, source_index and source_weight. */
struct s_fog_cluster_distance
{
	long cluster_index;
	real distance; /* Distance from the point to the nearest portal into this cluster, zero in the starting cluster. */
	long source_kind;  /* e_fog_source */
	long source_index; /* Scenario fog entry or sky slot, otherwise NONE. */
	real source_weight; /* Falls from 1 to 0 over the blend distance. */
	long ramped_entry_index; /* Index of the modified copy, or NONE to use the original. */
};

/* Fills clusters in discovery order and returns the count, including the starting cluster.
   The search follows portals less than ten world units from point.
   The caller must supply room for k_fog_cluster_limit entries. */
long __fastcall scenario_fog_clusters_find(
	long cluster_index, point3f const *point, s_fog_cluster_distance *clusters);

#endif
