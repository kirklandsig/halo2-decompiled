/* Visibility and collision tests use a new stamp for each walk through the level.
   A matching stamp tells the walk that it has already visited a geometry instance. */

#ifndef INSTANCE_MARKS_STORAGE_H
#define INSTANCE_MARKS_STORAGE_H

#include "cluster_marks_storage.h"

/* g_cluster_marks_storage holds both sets of marks. The visibility query sets is_instance_walk_active
   around visibility_gather_clusters_and_instances. The current stamp and each instance's
   last stamp follow the flag in the same block to match the original's code. */

#endif
