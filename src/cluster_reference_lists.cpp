// @flags /O2 /Gr
/* Cluster partitions, which tell what is where in a level: for each cluster a list of the things in it, and
   for each thing a list of the clusters it touches. Objects and lights each have their own. */

#include "base_definitions.h"
#include "data_array.h"
#include "real_math_types.h"
#include <string.h>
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

#define k_maximum_cluster_count 512

/* a thing's link to one cluster */
struct s_cluster_reference
{
	short identifier;
	byte unknown02[2];
	short cluster_index;
	byte unknown06[2];
	long next_reference_index;
};

/* a cluster's link to one thing */
struct s_data_reference
{
	short identifier;
	byte unknown02[2];
	long data_index;
	long next_reference_index;
};

struct s_cluster_partition
{
	long *cluster_first_data_references;
	s_record_pool *data_references;
	s_record_pool *cluster_references;
};

inline byte *cluster_partition_datum(s_record_pool *data, long index)
{
	return data->data + (index & 0xffff) * data->size;
}

// Takes a thing out of every cluster it touches and releases the links in both directions.
// @retail 0x1cae40
void cluster_partition_remove(s_cluster_partition *partition, long data_index, long *first_cluster_reference)
{
	long reference_index = *first_cluster_reference;

	while (reference_index != NONE)
	{
		s_cluster_reference *reference = (s_cluster_reference *)cluster_partition_datum(partition->cluster_references, reference_index);
		short cluster_index = reference->cluster_index;
		long next_reference_index = reference->next_reference_index;
		long *link;
		s_record_pool *data_references;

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

struct s_partition_location
{
	byte unknown00[4];
	short cluster_index;
};

/* in src/cluster_partition_insertion.cpp */
void cluster_partition_add(dword const *cluster_mask, s_cluster_partition *partition, long data_index,
	long *first_cluster_reference, point3f const *point, real radius, s_partition_location const *location,
	long payload_size, void const *payload, bool *overflow);

// Copies a thing's new payload to its link in each cluster that it touches. reference_index is the first link
// of the thing's own list.
// @retail 0x1cadf0
void cluster_partition_update_payload(s_cluster_partition *partition, long reference_index, long data_index, long payload_size, void const *payload)
{
	while (reference_index != NONE)
	{
		s_cluster_reference *reference = (s_cluster_reference *)cluster_partition_datum(partition->cluster_references, reference_index);
		reference_list_update_payload(partition->data_references, &partition->cluster_first_data_references[reference->cluster_index], data_index, payload_size, payload);
		reference_index = reference->next_reference_index;
	}
}

/* creates a pool of links; its name is made in label, which has room for 256 characters */
PRIVATE __forceinline s_record_pool *cluster_reference_pool_create(long payload_size, long maximum_count, char *label, char const *label_format, char const *partition_name)
{
	return reference_list_create_pool(string_format_bounded(label, k_cluster_partition_label_size, label_format, partition_name), payload_size, maximum_count);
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
	partition->cluster_first_data_references = (long *)game_state_reserve_block(NULL, NULL, k_maximum_cluster_count * (long)sizeof(long));
	partition->data_references = cluster_reference_pool_create(payload_size, k_cluster_partition_maximum_references, label, "cluster %s", name);
	partition->cluster_references = cluster_reference_pool_create(0, k_cluster_partition_maximum_references, label, "%s cluster", name);
}
