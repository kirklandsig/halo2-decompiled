// Object placement changes can move the rigid bodies in the object's physics component.
#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "physlib_object_transform.h"
#include "physlib_component_reposition.h"

// @flags /O2 /Gr

// Moves the rigid bodies to the object's current placement, rebuilding them if constrained to the world.
// Machines require force. Point tracking lets animation control the body and always blocks the move.
// Locked rotation also blocks the move when position_omitted is true. object_set_placement passes
// position_omitted as false for any position it was given, even one that it rejected.
// The repeated test for blocked matches the original code.
// The casts to bool and byte keep the tests of the flags one byte wide, as in the original code.
// @retail 0x1c4a80
void physlib_object_sync_body_placement(long object_index, bool position_omitted, bool force)
{
	long component_index = physlib_object_get(object_index)->physlib_component_index;
	if (component_index != NONE)
	{
		// The lookup in physlib_component_get is written out here to preserve the original code.
		s_physlib_component *component =
			&((s_physlib_component *)g_physlib_components->data)[component_index & k_record_pool_index_mask];
		if (!(bool)component->is_rotation_locked || !(byte)position_omitted)
		{
			bool blocked = (bool)component->is_point_tracked;
			if (!blocked && !(bool)component->is_machine || (byte)force && !blocked)
				physlib_component_reposition_bodies(component_index, component);
		}
	}
}
