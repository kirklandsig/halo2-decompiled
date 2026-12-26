/* Linking an object or light to the clusters named by a mask or touched by its bounding sphere. */

#ifndef CLUSTER_PARTITION_INSERTION_H
#define CLUSTER_PARTITION_INSERTION_H

#include "base_definitions.h"

struct s_cluster_partition;
union point3f;
struct s_partition_location;

/* A mask selects the clusters directly. Without one, starts at the location's cluster and follows
   portals for positive radii. A starting cluster of NONE then gives no links.
   *overflow says whether more than 256 clusters were found. The two link pools can run out
   independently without setting it. Prepends links to *first_cluster_reference and copies
   payload_size bytes to each new cluster link if payload is supplied. */
void __fastcall cluster_partition_add(
	dword const *cluster_mask, s_cluster_partition *partition, long data_index, long *first_cluster_reference,
	point3f const *point, real radius, s_partition_location const *location, long payload_size,
	void const *payload, bool *overflow);

#endif
