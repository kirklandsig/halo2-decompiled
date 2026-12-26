// @flags /O2 /Gr /arch:SSE
/* Adds a thing, such as an object or a light, to a cluster partition (see src/cluster_reference_lists.cpp) by
   linking it with every cluster it touches. */

#include "base_definitions.h"
#include "data_array.h"
#include "real_math_types.h"
#include <string.h>
#include "cluster_partition_insertion.h"
#include "structure_cluster_portals.h"
#include "record_pool.h"

enum
{
	k_maximum_clusters_per_item = 0x100
};

/* A link of a cluster to a thing, or of a thing to a cluster (then data_index is the cluster). The payload
   follows the link of a cluster. */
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

struct s_partition_location
{
	byte unknown00[4];
	short cluster_index;
};

#include "cluster_marks_storage.h"

// Use the cluster mask if supplied. Otherwise follow portals touched by the sphere from the
// location's cluster, using only that cluster for a nonpositive radius. A missing start gives no links.
// Only the first 256 clusters are used. overflow reports truncation, regardless of pool space.
// @retail 0x1cac60
void cluster_partition_add(dword const *cluster_mask, s_cluster_partition *partition, long data_index,
	long *first_cluster_reference, point3f const *point, real radius, s_partition_location const *location,
	long payload_size, void const *payload, bool *overflow)
{
	/* The addresses are taken to match the original's code. */
	(void)&partition;
	(void)&data_index;
	(void)&first_cluster_reference;
	(void)&point;
	(void)&radius;
	(void)&location;
	(void)&payload_size;
	(void)&payload;
	(void)&overflow;
	short clusters[k_maximum_clusters_per_item];
	short total;
	short count;
	/* Gather the touched clusters from the mask, or flood outward from the location's cluster. */
	if (cluster_mask)
		count = structure_clusters_from_bit_vector(cluster_mask, &total, k_maximum_clusters_per_item, clusters);
	else
	{
		count = 0;
		short cluster = location->cluster_index;
		if (cluster != NONE)
		{
			if (radius > 0.0f)
			{
				++g_cluster_marks_storage.current_cluster_stamp;
				g_cluster_marks_storage.is_cluster_walk_active = true;
				count = structure_flood_from_sphere(cluster, point, radius, k_maximum_clusters_per_item, clusters);
				g_cluster_marks_storage.is_cluster_walk_active = false;
			}
			else
			{
				count = 1;
				clusters[0] = cluster;
			}
		}
		total = count;
		if (count > k_maximum_clusters_per_item)
			count = k_maximum_clusters_per_item;
	}
	*overflow = total > count;
	if (count > 0)
	{
		/* Each direction gets a separate allocation, so one link can succeed without the other.
		   Only the cluster's link to the item carries a copy of the optional payload. */
		short *current = clusters;
		long remaining = (word)count;
		do
		{
			short cluster = *current;
			s_record_pool *cluster_references = partition->cluster_references;
			long cluster_reference_index = record_pool_allocate(cluster_references);
			if (cluster_reference_index != NONE)
			{
				s_data_reference *reference = (s_data_reference *)cluster_partition_datum(cluster_references, cluster_reference_index);
				reference->data_index = cluster;
				reference->next_reference_index = *first_cluster_reference;
				*first_cluster_reference = cluster_reference_index;
			}
			long *link = &partition->cluster_first_data_references[cluster];
			s_record_pool *data_references = partition->data_references;
			long data_reference_index = record_pool_allocate(data_references);
			if (data_reference_index != NONE)
			{
				s_data_reference *reference = (s_data_reference *)cluster_partition_datum(data_references, data_reference_index);
				reference->data_index = data_index;
				reference->next_reference_index = *link;
				*link = data_reference_index;
				if (payload)
					memcpy(reference + 1, payload, payload_size);
			}
			++current;
		} while (--remaining);
	}
}

