/* Visibility queries use these links to find objects without collision in each cluster. */

#ifndef PARTITION_NONCOLLIDING_STORAGE_H
#define PARTITION_NONCOLLIDING_STORAGE_H

#include "layout_checks.h"
#include "object_lifecycle.h"

/* The object system keeps this partition for the current structure. */
typedef s_cluster_partition s_partition_noncolliding_storage;

CHECK_OFFSET(s_partition_noncolliding_storage, cluster_first_data_references, 0x0);
CHECK_OFFSET(s_partition_noncolliding_storage, data_references, 0x4);
CHECK_OFFSET(s_partition_noncolliding_storage, cluster_references, 0x8);
CHECK_SIZE(s_partition_noncolliding_storage, 0xc);

extern s_partition_noncolliding_storage g_partition_noncolliding_storage;

#endif
