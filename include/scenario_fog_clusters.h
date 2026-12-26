/* Fog sampling starts in the point's cluster and follows nearby portals in the loaded structure BSP. */

#ifndef SCENARIO_FOG_CLUSTERS_H
#define SCENARIO_FOG_CLUSTERS_H

#include "base_definitions.h"

union point3f;

enum { k_fog_cluster_limit = 512 };

/* Where the fog of a cluster comes from */
enum e_fog_source
{
	_fog_source_too_far = 0,
	_fog_source_none = 1,
	_fog_source_entry = 2,  /* a fog entry of the scenario */
	_fog_source_sky = 3,
};

/* A cluster near the viewer and the fog it brings. source_index is the number of the fog entry or of the sky. If ramps
   change the fog entry, ramped_entry_index is the place of the changed copy, otherwise NONE. */
struct s_fog_cluster_distance
{
	long cluster_index;
	real distance;
	long source_kind;  /* e_fog_source */
	long source_index;
	real source_weight;
	long ramped_entry_index;
};

long __fastcall scenario_fog_clusters_find(
	long cluster_index, point3f const *point, s_fog_cluster_distance *clusters);

#endif
