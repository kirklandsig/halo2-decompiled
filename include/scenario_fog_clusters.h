/* Fog sampling starts in the point's cluster and follows nearby portals in the loaded structure BSP. */

#ifndef SCENARIO_FOG_CLUSTERS_H
#define SCENARIO_FOG_CLUSTERS_H

union point3f;
struct s_fog_cluster_distance;

long __fastcall scenario_fog_clusters_find(
	long cluster_index, point3f const *point, s_fog_cluster_distance *clusters);

#endif
