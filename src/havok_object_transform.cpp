// Object placement changes can move the rigid bodies in the object's physics component.
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_object_transform.h"
#include "havok_component_reposition.h"

// @flags /O2 /Gr

struct s_havok_transform_flags
{
	long field_0;
	union
	{
		dword field_4;
		struct
		{
			dword field_400 : 1;
			dword is_rotation_locked : 1;
			dword field_402 : 5;
			dword is_machine : 1;
			dword is_point_tracked : 1;
			dword field_409 : 23;
		};
	};
	byte field_8[sizeof(s_havok_component) - 8];
};

// The caller sets position_omitted only when no position is supplied. A rejected move leaves it false.
// Moving a component constrained to the world rebuilds its bodies.
// Machines require force. Even a forced update skips point-tracked bodies and rotation-only changes on components
// with locked rotation. The repeated test for blocked matches the original code.
// @retail 0x1c4a80
void havok_object_sync_body_placement(long object_index, bool position_omitted, bool force)
{
	long component_index = havok_object_get(object_index)->havok_component_index;
	if (component_index != NONE)
	{
		s_havok_transform_flags *component =
			&((s_havok_transform_flags *)g_havok_components->data)[component_index & k_record_pool_index_mask];
		if (!(bool)component->is_rotation_locked || !(byte)position_omitted)
		{
			bool blocked = (bool)component->is_point_tracked;
			if (!blocked && !(bool)component->is_machine || (byte)force && !blocked)
				havok_component_reposition_bodies(component_index, (s_havok_component *)component);
		}
	}
}
