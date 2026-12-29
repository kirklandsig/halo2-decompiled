/* Marks that keep a walk over the level's clusters or geometry instances from visiting one of them twice. */

#ifndef CLUSTER_MARKS_STORAGE_H
#define CLUSTER_MARKS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "structure_geometry.h"
#include "globals.h"

/* Cluster walks and geometry instance walks have separate flags and stamps. The walk or its caller increments
   the current stamp and sets the flag before the search, then clears the flag afterward. Each array entry holds the
   stamp of
   the last walk to visit that cluster or instance. A match with the current stamp means it has already been
   visited. Both kinds are in one struct to match the original's code. */
struct s_cluster_marks_storage
{
	byte unknown_0;
	bool is_cluster_walk_active;
	byte unknown_2[0x2];
	long current_cluster_stamp;
	long cluster_visit_stamps[k_maximum_clusters];

	/* the same for geometry instances. The visibility query sets the flag around
	   visibility_gather_clusters_and_instances. */
	bool is_instance_walk_active;
	byte unknown_809[0x3];
	long current_instance_stamp;
	long instance_visit_stamps[k_structure_instance_limit];
};

CHECK_OFFSET(s_cluster_marks_storage, is_cluster_walk_active, 0x1);
CHECK_OFFSET(s_cluster_marks_storage, current_cluster_stamp, 0x4);
CHECK_OFFSET(s_cluster_marks_storage, cluster_visit_stamps, 0x8);
CHECK_OFFSET(s_cluster_marks_storage, is_instance_walk_active, 0x808);
CHECK_OFFSET(s_cluster_marks_storage, current_instance_stamp, 0x80c);
CHECK_OFFSET(s_cluster_marks_storage, instance_visit_stamps, 0x810);

CHECK_SIZE(s_cluster_marks_storage, 0x1810);

extern s_cluster_marks_storage g_cluster_marks_storage;

#endif
