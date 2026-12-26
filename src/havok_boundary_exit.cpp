// @flags /O2 /Gr /arch:SSE
// What happens to an object whose body reaches one of the volumes around the physics world.
// Havok is a third-party physics library.
#include "havok_components.h"
#include "boundary_overlap_listener.h"
#include "simulation_objects.h"
#include "object_deletion.h"

enum e_havok_collidable_owner_kind
{
	_havok_collidable_owner_kind_entity = 1
};

#define k_havok_component_outside_world_flag 1

struct s_havok_boundary_collidable
{
	byte field_0[0x18];
	long owner_kind;
	long field_1c;
	hkEntity *entity;
};

struct s_havok_boundary_overlap_event
{
	long field_0;
	s_havok_boundary_collidable *collidable;
};

// Marks the component as outside the world. On a distributed client, an object linked to a
// simulation entity is only marked. All other cases request deletion of the object.
// The boundary removal callback clears the mark when the body comes back inside.
// @retail 0x2789f0
void c_havok_overlap_listener::havok_boundary_on_overlap(s_havok_boundary_overlap_event *event)
{
	if (event->collidable->owner_kind == _havok_collidable_owner_kind_entity)
	{
		hkEntity *overlapping_entity = event->collidable->entity;
		if (overlapping_entity)
		{
			long component_index = havok_entity_property_get(overlapping_entity, HAVOK_PROPERTY_COMPONENT_INDEX);
			if (component_index != NONE)
			{
				s_havok_component *component = havok_component_get(component_index);
				component->outside_world_flags |= k_havok_component_outside_world_flag;
				long owner_object_index = component->object_index;
				if (!simulation_object_is_client_copy(owner_object_index))
				{
					object_request_deletion(owner_object_index);
				}
			}
		}
	}
}
