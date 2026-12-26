/* Linking an object or light to the clusters named by a mask or touched by its bounding sphere. */

#ifndef CLUSTER_PARTITION_INSERTION_H
#define CLUSTER_PARTITION_INSERTION_H

#include "base_definitions.h"

struct s_cluster_partition;
union point3f;
struct s_partition_location;

/* Without a mask, starts at the location's cluster and follows portals for positive radii.
   A starting cluster of NONE gives no links. Only the first 256 clusters are used. Overflow
   reports truncation even when the two link pools have space. Each cluster gets payload_size bytes
   if payload is supplied. The item list grows from first_cluster_reference. */
void __fastcall cluster_partition_add(
	dword const *cluster_mask, s_cluster_partition *partition, long data_index, long *first_cluster_reference,
	point3f const *point, real radius, s_partition_location const *location, long payload_size,
	void const *payload, bool *overflow);

#endif
