// @flags /O2 /arch:SSE /Gr
// A physics component groups the rigid bodies of one object and records their contacts with other bodies.
// A contact can link to an impact that supplies sounds and effects.
#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "boundary_overlap_listener.h"
#include "physlib_shape_type_names.h"
#include "impacts.h"
#include "physlib_contact_creation.h"
#include "physlib_bsp_surface_shapes.h"
#include "game_state_module_callbacks.h"
#include "physlib_material_pair.h"
#include "game_physlib_world.h"
#include "physlib_component_impacts.h"
#include "physlib_component_impact_list.h"

struct s_physlib_material_body;
struct s_physlib_collision_body;

// The shape on the other side of the contact, with the fields of c_physlib_bsp_polygon_view in
// physlib_bsp_contact_listener.cpp. The surface index and flags are read only for a single collision surface
// (_physlib_shape_type_surface).
class c_physlib_impact_shape_view
{
public:
	virtual void physlib_impact_shape_destroy() = 0;
	virtual void physlib_impact_shape_get_name() = 0;
	virtual void physlib_impact_shape_set_name() = 0;
	virtual void physlib_impact_shape_get_descriptor() = 0;
	virtual void add_referenced_object() = 0;
	virtual long physlib_impact_get_shape_type() = 0;
	word size_and_flags;
	word reference_count;
	long user_value;
	float radius;
	long surface_index;
	long vertex_count;
	short material;
	char surface_flags;
};

// Writes the index of the entity's component and the index of its rigid body in that component.
PRIVATE __forceinline void physlib_entity_get_body_indices(c_physlib_entity_view *entity, long *component_index, long *rigid_body_index)
{
	*component_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	*rigid_body_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
}

// Records a contact in own_body's component and links it to an impact when possible.
// Returns the contact's index in the component, or NONE if no contact was added.
// The component must track contacts and have no boundary exit recorded. A biped (a character on foot or in
// flight) without room for another contact drops its least upward-facing one. The second body gets the
// reversed normal. The other body need not have a component.
// @retail 0x277b80
long __stdcall physlib_component_record_contact_and_impact(void *listener, bool is_second_body, real mass_scale,
	c_physlib_contact_manager_view *contact_manager, short contact_id, s_physlib_material_body *own_side,
	s_physlib_material_body *other_side, c_physlib_entity_view *own_body, c_physlib_entity_view *other_body,
	c_physlib_impact_shape_view **other_shape)
{
	long component_index;
	long rigid_body_index;
	long other_component_index;
	long other_rigid_body_index;
	physlib_entity_get_body_indices(own_body, &component_index, &rigid_body_index);
	physlib_entity_get_body_indices(other_body, &other_component_index, &other_rigid_body_index);
	s_physlib_component *component = physlib_component_get(component_index);
	long result = NONE;
	if (!TEST_FIELD_BIT(component->remaining_flags & k_physlib_component_outside_world_flag))
	{
		long added_index;
		s_physlib_component *other_component = other_component_index == NONE ? NULL : physlib_component_get(other_component_index);
		long other_object_index = other_component ? other_component->object_index : NONE;
		char other_surface_flags = 0;
		long other_surface_index = NONE;
		c_surface_material_index own_material(g_physlib_default_material_index);
		c_surface_material_index other_material(g_physlib_default_material_index);
		real friction = 1.0f;
		real restitution = 0.0f;
		physlib_combine_contact_materials(&friction, &restitution, &own_material.m_index, &other_material.m_index,
			own_side, other_side, component_index, other_component_index);
		if ((*other_shape)->physlib_impact_get_shape_type() == _physlib_shape_type_surface)
		{
			other_surface_index = (*other_shape)->surface_index;
			other_surface_flags = (*other_shape)->surface_flags;
		}

		// The material body starts with the collision record that carries the shape key.
		long other_shape_key = physlib_collision_body_shape_key_get((s_physlib_collision_body const *)other_side);
		added_index = NONE;
		if (TEST_FIELD_BIT(component->tracks_contacts))
			// The pointer argument unused_mass_scale_bits carries the bit pattern of mass_scale.
			added_index = physlib_component_contact_add(component, contact_id, *(void const **)&mass_scale,
				other_shape_key, other_surface_index, other_object_index, other_surface_flags,
				own_body, other_body, friction, restitution, own_material.m_index, other_material.m_index);
		result = added_index;
		if (result != NONE)
		{
			s_physlib_component_contact *contact = &component->contacts.data[result];
			physlib_component_update_contact(contact, contact_manager,
				true, is_second_body, component_index, physlib_entity_rigid_body_index_get(own_body));

			// The updated position and normal identify an impact on either component.
			s_impact_data impact_data;
			impact_data_set(&impact_data, true, component_index, rigid_body_index, own_material,
				other_component_index, other_rigid_body_index, other_material, &contact->position,
				&contact->normal, NONE, NULL);
			// A match here must pass the position test. A match on the other component skips
			// that test and prevents a new impact without linking this contact to the other impact.
			long linked_impact_index = physlib_component_impact_find(component, &impact_data, true);
			if (linked_impact_index == NONE)
			{
				if ((!other_component || physlib_component_impact_find(other_component,
					&impact_data, false) == NONE)
					&& impact_components_valid(impact_data.component_a, impact_data.component_b))
				{
					// A new impact starts quiet. Its squared distance to the nearest
					// local camera sets the threshold for displacing an existing impact.
					real camera_distance_squared =
						impact_distance_squared_to_nearest_player(&impact_data.position, (int)_impact_quiet);
					if (physlib_component_impact_make_room(impact_data.rigid_body_index_a, component, camera_distance_squared))
					{
						linked_impact_index = impact_new(&impact_data, (int)_impact_quiet);
						physlib_component_impact_add(component, linked_impact_index);
					}
				}
			}
			if (linked_impact_index != NONE)
			{
				// The pool lookup stays written out to match the original's code.
				s_impact *impact_record = (s_impact *)(g_impacts->data +
					(linked_impact_index & k_record_pool_index_mask) * (long)sizeof(s_impact));
				contact->impact_index = linked_impact_index;
				++impact_record->reference_count;
			}
		}
	}
	// The listener is not used. These two lines are written this way to match the original's code.
	void *const *listener_reference = &listener;
	void *unused_listener = *listener_reference;
	return result;
}
