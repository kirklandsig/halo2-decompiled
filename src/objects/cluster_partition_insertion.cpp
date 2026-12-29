// @flags /O2 /Gr /arch:SSE
/* Links an object or light to the clusters it touches, up to 256. A cluster is a region of the level, joined to
   its neighbors by portals. The caller names the clusters in a mask, or a search with the item's bounding
   sphere finds them. The links form two kinds of list (s_data_reference in cluster_reference_lists.h): the item's
   list of its clusters and each cluster's list of its items. */

#include "object_queries.h"
#include "cluster_reference_lists.h"
#include "cluster_marks_storage.h"
#include "real_math_types.h"
#include <string.h>
#include "cluster_partition_insertion.h"
#include "structure_cluster_portals.h"
#include "record_pool.h"

enum
{
	k_maximum_clusters_per_item = 0x100
};

// Links an item, named by data_index, to its clusters in both directions. A supplied mask selects the clusters directly.
// Without a mask, the search starts at the location's cluster and follows portals touched by the sphere.
// A nonpositive radius selects only the starting cluster. A missing starting cluster gives no links.
// Only the first 256 clusters are used. overflow reports truncation, regardless of pool space.
// @retail 0x1cac60
void cluster_partition_add(dword const *cluster_mask, s_cluster_partition *partition, long data_index,
	long *first_cluster_reference, point3f const *point, real radius, s_location const *location,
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
	short total_clusters;
	short count;

	// The mask lookup returns the number written and reports the total separately.
	// The sphere walk returns the total, including clusters that did not fit.
	if (cluster_mask)
		count = structure_clusters_from_bit_vector(cluster_mask, &total_clusters, k_maximum_clusters_per_item, clusters);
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
		total_clusters = count;
		if (count > k_maximum_clusters_per_item)
			count = k_maximum_clusters_per_item;
	}
	*overflow = total_clusters > count;
	if (count > 0)
	{
		/* Each direction gets a separate allocation, so one link can succeed without the other.
		   Only the cluster's link to the item carries a copy of the optional payload. */
		short *current_cluster = clusters;
		long remaining = (word)count;
		do
		{
			short cluster = *current_cluster;
			s_record_pool *cluster_references = partition->cluster_references;
			long cluster_reference_index = record_pool_allocate(cluster_references);
			if (cluster_reference_index != NONE)
			{
				s_data_reference *reference = (s_data_reference *)cluster_partition_datum(
					cluster_references, cluster_reference_index);
				// The item's list reads this as cluster_index. The original stores it as a long through data_index.
				reference->data_index = cluster;
				reference->next_reference_index = *first_cluster_reference;
				*first_cluster_reference = cluster_reference_index;
			}
			long *first_data_reference = &partition->cluster_first_data_references[cluster];
			s_record_pool *data_references = partition->data_references;
			long data_reference_index = record_pool_allocate(data_references);
			if (data_reference_index != NONE)
			{
				s_data_reference *reference = (s_data_reference *)cluster_partition_datum(
					data_references, data_reference_index);
				reference->data_index = data_index;
				reference->next_reference_index = *first_data_reference;
				*first_data_reference = data_reference_index;
				if (payload)
					memcpy(reference + 1, payload, payload_size);
			}
			++current_cluster;
		}
		while (--remaining);
	}
}

