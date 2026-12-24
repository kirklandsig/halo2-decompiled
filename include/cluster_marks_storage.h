/* Marks that keep a walk over the level's clusters or geometry instances from visiting one of them twice. */

#ifndef CLUSTER_MARKS_STORAGE_H
#define CLUSTER_MARKS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* For each kind of walk: a flag that is set while one runs, the stamp of the current walk, which goes up by
   one for each, and the stamp of the last walk that visited each cluster or instance. A cluster or instance
   whose stamp is the current one has been visited. Both kinds are in one struct to match the original's
   code. */
struct s_cluster_marks_storage
{
	byte unknown_0;
	bool is_cluster_walk_active;
	byte unknown_2[0x2];
	long current_cluster_stamp;
	long cluster_visit_stamps[0x200];

	/* the same for geometry instances */
	bool is_instance_walk_active;
	byte unknown_809[0x3];
	long current_instance_stamp;
	long instance_visit_stamps[0x400];
};

extern s_cluster_marks_storage g_cluster_marks_storage;
typedef char assert_cluster_marks_offset_1[(offsetof(s_cluster_marks_storage, is_cluster_walk_active) == 0x1) ? 1 : -1];
typedef char assert_cluster_marks_offset_4[(offsetof(s_cluster_marks_storage, current_cluster_stamp) == 0x4) ? 1 : -1];
typedef char assert_cluster_marks_offset_8[(offsetof(s_cluster_marks_storage, cluster_visit_stamps) == 0x8) ? 1 : -1];
typedef char assert_cluster_marks_offset_808[(offsetof(s_cluster_marks_storage, is_instance_walk_active) == 0x808) ? 1 : -1];
typedef char assert_cluster_marks_offset_80c[(offsetof(s_cluster_marks_storage, current_instance_stamp) == 0x80c) ? 1 : -1];
typedef char assert_cluster_marks_offset_810[(offsetof(s_cluster_marks_storage, instance_visit_stamps) == 0x810) ? 1 : -1];

typedef char assert_cluster_marks_size[(sizeof(s_cluster_marks_storage) == 0x1810) ? 1 : -1];

#endif
