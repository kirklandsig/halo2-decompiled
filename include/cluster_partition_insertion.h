/* Adding an object to a cluster partition. */

#ifndef CLUSTER_PARTITION_INSERTION_H
#define CLUSTER_PARTITION_INSERTION_H

#include "base_definitions.h"

struct s_cluster_partition;
union point3f;
struct s_partition_location;

/* Use the cluster mask if supplied. */
void __fastcall cluster_partition_add(
	dword const *bits, s_cluster_partition *partition, long data_index, long *first_cluster_reference,
	point3f const *point, real radius, s_partition_location const *location, long payload_size,
	void const *payload, bool *overflow);

#endif
