/* Scenario ramps change the fog in nearby clusters over time. */

#ifndef FOG_RAMP_BLENDING_H
#define FOG_RAMP_BLENDING_H

#include "scenario_fog_clusters.h"

struct s_fog_entry;

/* Blends each cluster's scenario fog with its active ramps into output, writing one copy per cluster
   with a positive ramp total and returning the number written. Sets ramped_entry_index only on those
   clusters. Each ramp takes a fraction of the remaining base fog. Ramp values weight the linked fogs.
   Flags, sheet tag and gamma settings stay unchanged. Assumes at most two links per entry and room in
   output for every copy. */
long __fastcall fog_clusters_apply_ramps(long count, s_fog_cluster_distance *clusters, s_fog_entry *output);

#endif
