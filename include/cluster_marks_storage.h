#ifndef CLUSTER_MARKS_STORAGE_H
#define CLUSTER_MARKS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* the marks of the cluster flood (structure_flood_from_sphere): a flag set while a flood runs,
   the current stamp, and each cluster's last stamp. Retail keeps them in one
   block, so LTCG sees the flag's stores as reaching the flood's reads.
   The instance marks of the visibility pass (instance_marks_storage.h) follow
   them in the same block (0x4e7410 to 0x4e8c20): a store to a cluster's mark
   may then reach the instance stamp above it, which is why collision_gather_shapes_in_sphere loads that
   stamp afresh ahead of each cluster's instance walk */
struct s_cluster_marks_storage
{
	byte unknown_0;
	bool is_cluster_walk_active;
	byte unknown_2[0x2];
	long current_cluster_stamp;
	long cluster_visit_stamps[0x200];

	/* the instance marks */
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
