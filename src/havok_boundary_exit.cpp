// @flags /O2 /Gr /arch:SSE
// What happens to an object whose body reaches one of the volumes around the physics world.
// Havok is a third-party physics library.
#include "havok_components.h"
#include "boundary_overlap_listener.h"

struct s_havok_boundary_collidable
{
	byte field_0[0x18];
	// 1 when the owner is an entity
	long owner_kind;
	long field_1c;
	hkEntity *entity;
};

struct s_havok_boundary_overlap_event
{
	long field_0;
	s_havok_boundary_collidable *collidable;
};

bool simulation_object_is_client_copy(long object_index);
void __stdcall object_request_deletion(long object_index);

// Marks the body's component as outside the world and asks for its object to be deleted. A client's copy of
// an object that the host controls is only marked. The entity's property 0x2001 holds the component's index.
// @retail 0x2789f0
void c_havok_overlap_listener::havok_boundary_on_overlap(s_havok_boundary_overlap_event *event)
{
	if (event->collidable->owner_kind == 1)
	{
		hkEntity *overlapping_entity = event->collidable->entity;
		if (overlapping_entity)
		{
			long component_index = havok_entity_property_get(overlapping_entity, 0x2001);
			if (component_index != NONE)
			{
				s_havok_component *component = havok_component_get(component_index);
				component->outside_world_flags |= 1;
				long owner_object_index = component->object_index;
				if (!simulation_object_is_client_copy(owner_object_index))
					object_request_deletion(owner_object_index);
			}
		}
	}
}
