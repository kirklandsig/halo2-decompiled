/* Scenario ramps change the fog in nearby clusters over time. */

#ifndef FOG_RAMP_BLENDING_H
#define FOG_RAMP_BLENDING_H

#include "scenario_fog_clusters.h"

struct s_fog_entry;

/* Returns the number of copies written and sets ramped_entry_index on clusters with active ramps.
   Each ramp takes a fraction of the remaining base fog. Ramp values weight the linked fogs.
   Assumes at most two links per entry and room in output for every active cluster. */
long __fastcall fog_clusters_apply_ramps(long count, s_fog_cluster_distance *clusters, s_fog_entry *output);

#endif
