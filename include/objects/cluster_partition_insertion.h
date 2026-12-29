/* Linking an object or light to the clusters named by a mask or touched by its bounding sphere. */

#ifndef CLUSTER_PARTITION_INSERTION_H
#define CLUSTER_PARTITION_INSERTION_H

#include "base_definitions.h"

struct s_cluster_partition;
union point3f;
struct s_location;

/* Links the item data_index to up to 256 clusters, with a link in each direction. A mask selects the clusters directly.
   Without one, starts at the location's cluster and follows portals for positive radii. A starting cluster of NONE
   then gives no links.
   *overflow says whether more than 256 clusters were found. The two link pools can run out
   independently without setting it. The links from the item to its clusters go to the head of the list at
   *first_cluster_reference. Each link from a cluster to the item gets a copy of the payload_size bytes at payload,
   if payload is supplied. */
void __fastcall cluster_partition_add(
	dword const *cluster_mask, s_cluster_partition *partition, long data_index, long *first_cluster_reference,
	point3f const *point, real radius, s_location const *location, long payload_size,
	void const *payload, bool *overflow);

#endif
