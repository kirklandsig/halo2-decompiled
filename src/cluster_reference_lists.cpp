// @flags /O2 /Gr
/* Objects and lights have separate partitions. Each links items to clusters in both directions. */

#include "cluster_marks_storage.h"
#include "cluster_reference_lists.h"
#include "ai_assault_and_references.h"
#include "record_pool.h"
#include "game_state_memory.h"
#include "string_format_and_virtual_memory.h"

enum
{
	k_cluster_partition_label_size = 256,
	k_cluster_partition_maximum_references = 0x800
};

// Insertion stores a long. The reverse walk reads only its low short.
struct s_cluster_reference
{
	short identifier;
	byte unknown02[2];
	short cluster_index;
	byte unknown06[2];
	long next_reference_index;
};

// Walk the item's cluster links. Free each one and remove its counterpart if present.
// Insertion can run out of space in either pool independently.
// @retail 0x1cae40
void cluster_partition_remove(s_cluster_partition *partition, long data_index, long *first_cluster_reference)
{
	long reference_index = *first_cluster_reference;

	while (reference_index != NONE)
	{
		s_cluster_reference *reference = (s_cluster_reference *)cluster_partition_datum(
			partition->cluster_references, reference_index);
		short cluster_index = reference->cluster_index;
		long next_reference_index = reference->next_reference_index;
		long *link;
		s_record_pool *data_references;

		// The item link can be freed before searching the cluster list for its counterpart.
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

// Follow the item's list to update the payload held by each cluster.
// @retail 0x1cadf0
void cluster_partition_update_payload(s_cluster_partition *partition, long reference_index, long data_index,
	long payload_size, void const *payload)
{
	while (reference_index != NONE)
	{
		s_cluster_reference *reference = (s_cluster_reference *)cluster_partition_datum(
			partition->cluster_references, reference_index);
		reference_list_update_payload(partition->data_references,
			&partition->cluster_first_data_references[reference->cluster_index], data_index, payload_size, payload);
		reference_index = reference->next_reference_index;
	}
}

// Give each direction its own pool name for the game state allocator.
PRIVATE __forceinline s_record_pool *cluster_reference_pool_create(long payload_size, long maximum_count, char *label,
	char const *label_format, char const *partition_name)
{
	return reference_list_create_pool(string_format_bounded(label, k_cluster_partition_label_size, label_format, partition_name),
		payload_size, maximum_count);
}

// Reserves the heads of the lists of 512 clusters, and a pool of 2048 links for each direction.
// @retail 0x1cabc0
void cluster_partition_initialize(s_cluster_partition *partition, char const *name, long payload_size)
{
	/* The addresses are taken to match the original's code. */
	(void)&partition;
	(void)&name;
	(void)&payload_size;
	char label[k_cluster_partition_label_size];
	partition->cluster_first_data_references = (long *)game_state_reserve_block(
		NULL, NULL, k_structure_cluster_limit * (long)sizeof(long));
	partition->data_references = cluster_reference_pool_create(payload_size, k_cluster_partition_maximum_references,
		label, "cluster %s", name);
	partition->cluster_references = cluster_reference_pool_create(0, k_cluster_partition_maximum_references,
		label, "%s cluster", name);
}
