/* Changes the fog of the clusters near a viewer by the scenario's ramps, so that a level can turn one fog
   into another over time. */

#ifndef FOG_RAMP_BLENDING_H
#define FOG_RAMP_BLENDING_H

#include "scenario_fog_clusters.h"

struct s_fog_entry;

/* Writes one copy per cluster with a positive ramp total and returns the number written. Ramp outputs
   weight the average of the linked fogs. */
long __fastcall fog_clusters_apply_ramps(long count, s_fog_cluster_distance *clusters, s_fog_entry *output);

#endif
