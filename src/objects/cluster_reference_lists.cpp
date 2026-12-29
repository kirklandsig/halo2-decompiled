// @flags /O2 /Gr
/* Cluster partitions list the items in each cluster and the clusters each item touches. A cluster is a region of
   the level. Searches and the visibility query use the lists to visit only the items in the clusters they reach.
   The links from a cluster to its items are in data_references, those from an item to its clusters in
   cluster_references.
   Objects and lights have separate partitions. */

#include "cluster_marks_storage.h"
#include "cluster_reference_lists.h"
#include "reference_lists.h"
#include "record_pool.h"
#include "game_state_memory.h"
#include "string_format.h"

enum
{
	k_cluster_partition_label_size = 256,
	k_cluster_partition_maximum_references = 0x800
};

// Removes an item from every cluster on its list and frees the links in both directions.
// If a cluster lists the item but the item does not list that cluster, the cluster keeps its link, as in the original.
// @retail 0x1cae40
void cluster_partition_remove(s_cluster_partition *partition, long data_index, long *first_cluster_reference)
{
	long reference_index = *first_cluster_reference;

	while (reference_index != NONE)
	{
		s_data_reference *reference = (s_data_reference *)cluster_partition_datum(
			partition->cluster_references, reference_index);
		short cluster_index = reference->cluster_index;
		long next_reference_index = reference->next_reference_index;
		long *link;
		s_record_pool *data_references;

		// Free the link from the item to the cluster, then look for the link from the cluster to the item.
		record_pool_release(partition->cluster_references, reference_index);
		link = &partition->cluster_first_data_references[cluster_index];
		data_references = partition->data_references;
		while (*link != NONE)
		{
			s_data_reference *data_reference = (s_data_reference *)cluster_partition_datum(data_references, *link);

			if (data_reference->data_index == data_index)
			{
				long next_data_reference_index = data_reference->next_reference_index;

				record_pool_release(data_references, *link);
				*link = next_data_reference_index;
				break;
			}
			link = &data_reference->next_reference_index;
		}
		reference_index = next_reference_index;
	}
	*first_cluster_reference = NONE;
}

// Updates the item's payload in each cluster on its list, starting at reference_index.
// Copies payload_size bytes to the first link for data_index in each cluster that has one.
// A starting reference_index of NONE does nothing.
// @retail 0x1cadf0
void cluster_partition_update_payload(s_cluster_partition *partition, long reference_index, long data_index,
	long payload_size, void const *payload)
{
	while (reference_index != NONE)
	{
		s_data_reference *reference = (s_data_reference *)cluster_partition_datum(
			partition->cluster_references, reference_index);
		reference_list_update_payload(partition->data_references,
			&partition->cluster_first_data_references[reference->cluster_index], data_index, payload_size, payload);
		reference_index = reference->next_reference_index;
	}
}

// Creates and returns a pool of links for one direction of the partition.
// The label format gives each direction its own pool name for the game state allocator.
PRIVATE __forceinline s_record_pool *cluster_reference_pool_create(long payload_size, long maximum_count, char *label,
	char const *label_format, char const *partition_name)
{
	return reference_list_create_pool(string_format_bounded(label, k_cluster_partition_label_size, label_format, partition_name),
		payload_size, maximum_count);
}

// Reserves list heads for 512 clusters and a pool of 2048 links for each direction.
// Only links from clusters to items have room for payload_size bytes of extra data.
// Before use, objects_system_begin_map for objects and lights_reset for lights set the cluster list heads
// to NONE and make both pools valid.
// @retail 0x1cabc0
void cluster_partition_initialize(s_cluster_partition *partition, char const *name, long payload_size)
{
	/* The addresses are taken to match the original's code. */
	(void)&partition;
	(void)&name;
	(void)&payload_size;
	char label[k_cluster_partition_label_size];
	partition->cluster_first_data_references = (long *)game_state_reserve_block(
		NULL, NULL, k_maximum_clusters * (long)sizeof(long));
	partition->data_references = cluster_reference_pool_create(payload_size, k_cluster_partition_maximum_references,
		label, "cluster %s", name);
	partition->cluster_references = cluster_reference_pool_create(0, k_cluster_partition_maximum_references,
		label, "%s cluster", name);
}
