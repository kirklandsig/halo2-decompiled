/* The links between the clusters of the structure and the objects in them that can be collided with.
   Collision and visibility queries walk them; src/object_lifecycle.cpp owns them. */

#ifndef PARTITION_COLLIDING_STORAGE_H
#define PARTITION_COLLIDING_STORAGE_H

#include "layout_checks.h"
#include "object_lifecycle.h"

typedef s_cluster_partition s_partition_colliding_storage;

extern s_partition_colliding_storage g_partition_colliding_storage;
CHECK_OFFSET(s_partition_colliding_storage, cluster_first_data_references, 0x0);
CHECK_OFFSET(s_partition_colliding_storage, data_references, 0x4);
CHECK_OFFSET(s_partition_colliding_storage, cluster_references, 0x8);

CHECK_SIZE(s_partition_colliding_storage, 0xc);

#endif
