// @flags /O2 /GL- /GX
// When a query volume changes bounds, the broad phase reports which overlaps begin and end.
// The broad phase compares bounding boxes before the game tests the shapes themselves.
// The volume closes gaps in its listener list once the callbacks finish.
#include "placed_query_shape.h"

// Removes empty slots from the listener list without changing registration order.
// This keeps the newest listener first when the volume reports an overlap.
// @retail 0x3158d0
static void physlib_volume_compact_overlap_listeners(s_physlib_volume_pointer_array *array)
{
	for (int k = array->size - 1; k >= 0; k--)
	{
		if (array->data[k] == 0)
		{
			array->size--;
			for (int j = k; j < array->size; j++)
			{
				array->data[j] = array->data[j + 1];
			}
		}
	}
}

// Sends both lists to the dispatcher. Only added pairs go through the filter.
inline void __cdecl physlib_volume_dispatch_pair_changes(c_physlib_overlap_dispatcher *dispatcher,
	s_physlib_stack_pair_array const &added, s_physlib_stack_pair_array const &removed,
	c_physlib_pair_filter_interface *pair_filter)
{
	dispatcher->physlib_broadphase_dispatch_pair_changes(added.data, added.size, removed.data, removed.size,
		pair_filter);
}

// Updates the volume's bounds in the broad phase and reports overlaps that begin or end.
// Only volumes in a world have a broad phase entry to update. The dispatcher needs both lists
// sorted by the IDs of the two objects in each pair, so it can skip pairs that appear in both.
// @retail 0x315a10
void c_physlib_overlap_volume::physlib_volume_update_overlaps(s_physlib_query_volume_bounds const *bounds)
{
	if (world)
	{
		s_physlib_stack_pair_array added(((s_physlib_volume_overlap_world *)world)->pair_capacity);
		s_physlib_stack_pair_array removed(((s_physlib_volume_overlap_world *)world)->pair_capacity);
		// This form stands to match the original's code.
		// The collision record (collidable) starts at body.shape. Conversion to its second base skips the body
		// and reaches c_physlib_world_object::handle.
		s_physlib_volume_broadphase_entry *handle = (s_physlib_volume_collidable *)&body.shape;
		((s_physlib_volume_overlap_world *)world)->pair_finder->update_bounds((void **)&handle, bounds, 1, &added, &removed);
		if (added.size != 0 || removed.size != 0)
		{
			physlib_broadphase_prepare_pair_list(added.data, added.size);
			physlib_broadphase_prepare_pair_list(removed.data, removed.size);
			s_physlib_volume_overlap_world *volume_world = (s_physlib_volume_overlap_world *)world;
			physlib_volume_dispatch_pair_changes(volume_world->dispatcher, added, removed, volume_world->collision_filter);
			physlib_volume_compact_overlap_listeners(&overlap_listeners);
		}
	}
}
