// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object's overlaps brought up to
// date with its new bounds: the broad phase finds the pairs that begin and
// end, which are put in order and passed on, and the object's array of
// overlapping objects loses the entries that were cleared.
#include "placed_shape_312800.h"

// drops the null entries from an array of pointers, the others kept in order
// @retail 0x3158d0
static void havok_volume_compact_overlaps(s_havok_volume_pointer_array *array)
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

// passes on the pairs that begin and end
inline void __cdecl havok_volume_dispatch_pair_changes(c_havok_overlap_dispatcher *dispatcher, s_havok_stack_pair_array const &added, s_havok_stack_pair_array const &removed, c_havok_pair_filter_interface *listener)
{
	dispatcher->havok_broadphase_dispatch_pair_changes(added.data, added.size, removed.data, removed.size, listener);
}

// Updates the broad phase bounds, dispatches sorted pair changes and clears gaps in the overlap list.
// @retail 0x315a10
void c_havok_overlap_volume::havok_volume_update_overlaps(s_havok_query_volume_bounds const *bounds)
{
	if (owning_simulation)
	{
		s_havok_stack_pair_array added(((s_havok_volume_overlap_world *)owning_simulation)->pair_capacity);
		s_havok_stack_pair_array removed(((s_havok_volume_overlap_world *)owning_simulation)->pair_capacity);
		s_havok_volume_broadphase_entry *handle = (s_havok_volume_collidable *)&body.shape;
		((s_havok_volume_overlap_world *)owning_simulation)->pair_finder->update_bounds((void **)&handle, bounds, 1, &added, &removed);
		if (added.size != 0 || removed.size != 0)
		{
			havok_broadphase_prepare_pair_list(added.data, added.size);
			havok_broadphase_prepare_pair_list(removed.data, removed.size);
			s_havok_volume_overlap_world *world = (s_havok_volume_overlap_world *)owning_simulation;
			havok_volume_dispatch_pair_changes(world->dispatcher, added, removed, world->pair_listener);
			havok_volume_compact_overlaps(&overlap_listeners);
		}
	}
}
