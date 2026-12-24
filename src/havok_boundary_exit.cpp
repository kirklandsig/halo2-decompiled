// @flags /O2 /Gr /arch:SSE
#include "havok_components.h"
#include "overlap_callback_2784c0.h"

struct s_havok_boundary_collidable
{
	byte field_0[0x18];
	long field_18;
	long field_1c;
	hkEntity *field_20;
};

struct s_havok_boundary_overlap_event
{
	long field_0;
	s_havok_boundary_collidable *field_4;
};

bool simulation_object_is_client_copy(long arg_0);
void __stdcall object_request_deletion(long arg_0);

// Flags the component as outside the world and requests object deletion unless it is a client copy.
// @retail 0x2789f0
void c_havok_overlap_listener::havok_boundary_on_overlap(s_havok_boundary_overlap_event *arg_0)
{
	if (arg_0->field_4->field_18 == 1)
	{
		hkEntity *local_0 = arg_0->field_4->field_20;
		if (local_0)
		{
			long local_1 = havok_entity_property_get(local_0, 0x2001);
			if (local_1 != NONE)
			{
				s_havok_component *local_2 = havok_component_get(local_1);
				local_2->flags12 |= 1;
				long local_3 = local_2->object_index;
				if (!simulation_object_is_client_copy(local_3))
					object_request_deletion(local_3);
			}
		}
	}
}
