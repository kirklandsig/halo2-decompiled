// @flags /O2 /Gr /arch:SSE
// What happens to an object whose body reaches one of the volumes around the physics world.
// A component links the object to its physics bodies. Havok is a third-party physics library.
#include "havok_components.h"
#include "boundary_overlap_listener.h"
#include "simulation_objects.h"
#include "object_deletion.h"

struct s_havok_boundary_overlap_event
{
	long source_volume; // Address of the volume that sent the event.
	s_havok_overlap_body *body;
};

// Marks a rigid body's component as outside the world and requests deletion of its object. On a distributed
// client (a client in a networked game whose host runs the simulation), an object linked to a simulation
// entity, the record that the host keeps alike on all machines, is only marked.
// Other kinds of overlap are ignored, as are events without a physics entity (hkEntity) and bodies whose
// component index is NONE.
// havok_boundary_on_overlap_end clears the mark when the body leaves the boundary volume.
// @retail 0x2789f0
void c_havok_overlap_listener::havok_boundary_on_overlap(s_havok_boundary_overlap_event *event)
{
	if (event->body->type == _havok_collidable_kind_rigid_body)
	{
		hkEntity *overlapping_entity = event->body->entity;
		if (overlapping_entity)
		{
			long component_index = havok_entity_property_get(overlapping_entity, HAVOK_PROPERTY_COMPONENT_INDEX);
			if (component_index != NONE)
			{
				s_havok_component *component = havok_component_get(component_index);
				component->remaining_flags |= k_havok_component_outside_world_flag;
				long owner_object_index = component->object_index;
				if (!simulation_object_is_client_copy(owner_object_index))
				{
					object_request_deletion(owner_object_index);
				}
			}
		}
	}
}
