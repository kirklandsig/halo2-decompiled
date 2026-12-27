// @flags /O2 /Ob1 /arch:SSE /Gr
// Starts a walk over the clusters (regions of the map joined by portals) of an object's root so
// object_is_seen_by_player can test visibility. object_cluster_walk_advance continues the walk from the
// saved link.

#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"
#include <xmmintrin.h>
#include "object_cluster_walk.h"
#include "cluster_reference_lists.h"

// Starts a walk over the clusters of an object's topmost parent and returns the first cluster, or NONE. Only
// the topmost parent is entered in the clusters, in one of two partitions: objects that collide and the
// others.
// @retail 0xb8a80
short object_cluster_walk_begin(long object_index, s_object_link_iterator *iterator)
{
	long root_index = NONE;
	while (object_index != NONE)
	{
		root_index = object_index;
		object_index = OBJECT_DATUM_AT(object_index)->parent_index;
	}
	s_object_common_datum *object = OBJECT_DATUM_AT(root_index);
	iterator->owner = TEST_FIELD_BIT((object->object_flags >> _object_is_collidable_bit) & 1)
		? &g_partition_colliding_storage
		: &g_partition_noncolliding_storage;
	iterator->index = object->cluster_partition_index;

	// Return the first cluster now and prefetch the next link.
	short result;
	s_record_pool *pool = iterator->owner->cluster_references;
	if (iterator->index != NONE)
	{
		s_data_reference *reference = (s_data_reference *)(pool->data +
			(iterator->index & k_record_pool_index_mask) * pool->size);
		long next = reference->next_reference_index;
		if (next != NONE)
			_mm_prefetch((char *)(pool->data + (next & k_record_pool_index_mask) * pool->size), _MM_HINT_T0);
		iterator->index = next;
		result = reference->cluster_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}
