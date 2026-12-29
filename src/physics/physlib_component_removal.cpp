// @flags /O2 /Gr
// Takes the bodies, joints and query volumes of an object's physics component out of the physics world.
// Query volumes detect overlaps. Removal also ends tracked contacts and phantom overlaps.
#include "object_kinds.h"
#include "physlib_component_impact_list.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "object_datum.h"
#include "tag_links.h"
#include "physlib_components.h"
#include "physlib_world_object_dispatch.h"
#include "globals.h"
#include "physlib_constraint_manager.h"
#include "physlib_constraint_entities.h"
#include "physics_model_blocks.h"

extern c_physlib_game_world *g_physics_simulation_world;
extern byte *g_physlib_component_listener;
extern long g_physlib_world_entity_count;
/* The order of the next two declarations matches the original's code. */
void __fastcall impact_delete(long impact_index);
void physlib_recover_pending_islands();
void __stdcall object_set_physics_at_rest(long object_index, bool at_rest);

// Returns the object for this index, or NULL if the index is NONE or no longer valid.
// The high half must match the slot identifier, which changes when the slot is reused.
PRIVATE __forceinline s_object_common_datum *physlib_object_get_if_valid(long object_index)
{
	s_object_common_datum *object = NULL;
	if (object_index != NONE)
	{
		long slot_index = object_index & k_record_pool_index_mask;
		if (slot_index < g_object_headers->high_water_index)
		{
			s_object_header_datum *header =
				(s_object_header_datum *)(g_object_headers->data + slot_index * g_object_headers->size);
			if (header->identifier && header->identifier == object_index >> k_record_pool_salt_shift && (1 << header->type))
				object = header->object;
		}
	}
	return object;
}

// Takes the component's joints, bodies and query volumes out of the physics world and detaches the listeners
// from the bodies. A locked world defers removal of bodies and joints.
// After each body removal request, island recovery can give other objects fixed motion or request
// their deletion to free physics memory.
// A phantom is a volume that tracks the objects overlapping it and can push them. The objects in the
// component's phantoms wake up. Some phantoms carry bipeds. A walking biped in one of those that names this
// object as its carrier loses that link.
// If the component tracks contacts, it also discards its contacts and impacts.
// @retail 0x1d1260
void physlib_component_remove_from_world(s_physlib_component *component)
{
	for (long constraint_index = 0; constraint_index < component->constraints.size; ++constraint_index)
		((c_physlib_world_constraint_removal_view *)g_physics_simulation_world)->physlib_world_remove_constraint(
			component->constraints.data[constraint_index].constraint);

	for (long body_index = 0; body_index < component->rigid_bodies.size; ++body_index)
	{
		c_physlib_rigid_body_view *body = component->rigid_bodies.data[body_index].rigid_body;
		((c_physlib_body_activation_removal_view *)body)->physlib_body_remove_activation_listener(g_physlib_component_listener);
		if ((component->flags & k_physlib_component_tracks_contacts_flag) && !body->m_fixed &&
			body->m_motion->kind_code() != _physlib_motion_kind_keyframed)
			((c_physics_body_island_view *)body)->entity_observer_detach(
				(c_physlib_entity_observer *)(g_physlib_component_listener ?
					g_physlib_component_listener + k_contact_listener_offset : NULL));
		--g_physlib_world_entity_count;
		g_physics_simulation_world->entity_world_remove((c_physlib_entity_view *)body);
		physlib_recover_pending_islands();
	}
	if (component->phantom_overlaps)
	{
		s_object_common_datum *owner_object =
			((s_object_header_datum *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
		byte *current_tag_bytes = g_tag_instances[owner_object->definition_index & k_tag_index_mask].bytes;
		// The object's model links to the physics model that defines the phantoms.
		current_tag_bytes = g_tag_instances[((s_object_definition *)current_tag_bytes)->model_tag_index & k_tag_index_mask].bytes;
		current_tag_bytes = g_tag_instances[((s_model_tag_view *)current_tag_bytes)->physics_model_index & k_tag_index_mask].bytes;
		for (long overlap_index = component->phantom_overlaps->size - 1; overlap_index >= 0; --overlap_index)
		{
			s_physlib_component_phantom_overlap *overlap = &component->phantom_overlaps->data[overlap_index];
			s_physics_model_material *materials = ((s_physics_model_tag *)current_tag_bytes)->materials;
			short rule_index = materials[overlap->material_index].phantom_force_index;
			s_physlib_phantom_force_definition *rule = &((s_physics_model_tag *)current_tag_bytes)->phantom_forces[rule_index];
			if (physlib_object_get_if_valid(overlap->object_index))
			{
				object_set_physics_at_rest(overlap->object_index, false);
				if (rule->flags & k_phantom_rule_sets_biped_carrier_flag)
				{
					s_object_header_datum *other_header =
						&((s_object_header_datum *)g_object_headers->data)[overlap->object_index & k_record_pool_index_mask];
					if ((1 << other_header->type) & k_object_biped_flag)
					{
						s_biped_record *other_object = (s_biped_record *)other_header->object;
						if (other_object->physics_mode == _biped_physics_walking &&
							other_object->carrier_object_index == component->object_index)
							other_object->carrier_object_index = NONE;
					}
				}
			}
		}
		component->phantom_overlaps->size = 0;
	}
	if (component->flags & k_physlib_component_tracks_contacts_flag)
	{
		// impact_delete fills the gap with the last impact and frees the list when it empties.
		while ((component->impact_list_index == NONE ? 0 :
			((s_physlib_impact_list *)g_impact_arrays->data)[component->impact_list_index & k_record_pool_index_mask].count) != 0)
			impact_delete(
				((s_physlib_impact_list *)g_impact_arrays->data)[component->impact_list_index & k_record_pool_index_mask].impact_indices[0]);

		if (!(component->contacts.capacity_and_flags & k_physlib_array_unowned_flag))
			g_physlib_memory_allocator->release_block((long)component->contacts.data,
				(component->contacts.capacity_and_flags & k_physlib_array_capacity_mask) *
					(long)sizeof(s_physlib_component_contact),
				k_physlib_array_block_tag);
		component->contacts.data = NULL;
		component->contacts.size = 0;
		component->contacts.capacity_and_flags = k_physlib_array_unowned_flag;
	}
	if (component->query_shape_volume)
		((c_contact_query_world *)g_physics_simulation_world)->remove(component->query_shape_volume);
	if (component->query_bounds_volume_address)
		((c_contact_query_world *)g_physics_simulation_world)->remove((void *)component->query_bounds_volume_address);
	component->is_in_world = false;
}
