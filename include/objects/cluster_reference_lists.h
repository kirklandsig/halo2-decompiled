/* Each partition links objects or lights to clusters. Each item also lists the clusters it touches. */

#ifndef CLUSTER_REFERENCE_LISTS_H
#define CLUSTER_REFERENCE_LISTS_H

#include "data_array.h"
#include "layout_checks.h"
#include "object_lifecycle.h"

/* One link in a list. Each cluster lists its items, and each item lists the clusters it touches.
   In a cluster's list, data_index holds the item index and an optional payload follows this record.
   In an item's list, data_index holds the cluster index. */
struct s_data_reference
{
	short identifier;
	byte unknown02[2];
	union
	{
		long data_index;
		short cluster_index; /* Insertion writes a long. The item's list reads its low short. */
	};
	long next_reference_index; /* NONE ends either list */
};
CHECK_SIZE(s_data_reference, 0xc);
CHECK_OFFSET(s_data_reference, data_index, 4);
CHECK_OFFSET(s_data_reference, cluster_index, 4);
CHECK_OFFSET(s_data_reference, next_reference_index, 8);

/* Returns a link by its pool slot without checking the identifier. */
inline byte *cluster_partition_datum(s_record_pool *pool, long index)
{
	return pool->data + (index & k_record_pool_index_mask) * pool->size;
}

/* Frees each link in the item's list and its counterpart in the cluster if present.
   Resets the item's list head to NONE. */
void __fastcall cluster_partition_remove(
	s_cluster_partition *partition, long data_index, long *first_cluster_reference);

/* Follows the item's list from reference_index, or does nothing for NONE. In each listed cluster,
   copies payload_size bytes to the first link for data_index if present. */
void __fastcall cluster_partition_update_payload(
	s_cluster_partition *partition, long reference_index, long data_index, long payload_size,
	void const *payload);

/* Reserves the heads of the lists of 512 clusters, and a pool of 2048 links for each direction. */
void __fastcall cluster_partition_initialize(
	s_cluster_partition *partition, char const *name, long payload_size);

#endif
