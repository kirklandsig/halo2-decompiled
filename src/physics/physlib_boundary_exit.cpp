// @flags /O2 /Gr /arch:SSE
// What happens to an object whose body reaches one of the volumes around the physics world.
// For a player's time outside the level, see players_late_update in player_lifecycle.cpp.
// A component links the object to its physics bodies.
#include "physlib_components.h"
#include "boundary_overlap_listener.h"
#include "simulation_objects.h"
#include "object_deletion.h"

struct s_physlib_boundary_overlap_event
{
	long source_volume; // Address of the volume that sent the event.
	s_physlib_overlap_body *body;
};

// Marks a rigid body's component as outside the world and requests deletion of its object.
// A distributed client skips the deletion request if the object has a simulation entity.
// The component still gets the mark.
// Other kinds of overlap are ignored, as are events without a physics entity (c_physlib_entity_view) and bodies whose
// component index is NONE.
// physlib_boundary_on_overlap_end clears the mark when the body leaves the boundary volume.
// @retail 0x2789f0
void c_physlib_overlap_listener::physlib_boundary_on_overlap(s_physlib_boundary_overlap_event *event)
{
	if (event->body->type == _physlib_collidable_kind_rigid_body)
	{
		c_physlib_entity_view *overlapping_entity = event->body->entity;
		if (overlapping_entity)
		{
			long component_index = physlib_entity_property_get(overlapping_entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
			if (component_index != NONE)
			{
				s_physlib_component *component = physlib_component_get(component_index);
				component->remaining_flags |= k_physlib_component_outside_world_flag;
				long owner_object_index = component->object_index;
				if (!simulation_object_is_client_copy(owner_object_index))
				{
					object_request_deletion(owner_object_index);
				}
			}
		}
	}
}
