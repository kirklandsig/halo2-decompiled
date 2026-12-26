// @flags /O2 /Gr
// Takes the bodies, joints and query volumes of an object's physics component out of the physics world.
#include "object_kinds.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "physics_model_blocks.h"
#include "havok_components.h"
#include "globals.h"

#define k_component_tracks_contacts_flag 1
#define k_contact_listener_offset 4
#define k_phantom_biped_carrier_flag 0x1000000
#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff

enum
{
	_motion_kind_keyframed = 6
};

enum
{
	_allocation_category_array = 0x12
};

class c_havok_world_constraint_removal_view
{
public:
	hkBool havok_world_remove_constraint(void *constraint);
};
class c_havok_body_activation_listeners
{
public:
	void havok_body_remove_activation_listener(void *listener);
};
class c_contact_query_world
{
public:
	void *add(void *volume);
	void remove(void *volume);
};
struct s_havok_overlap_object_header
{
	short identifier;
	byte field_2;
	byte object_kind;
	long field_4;
	byte *instance;
};

// Each overlap pairs another object's index with the material index of a phantom in this object's
// physics model. A phantom is a volume that can push objects inside it.
struct s_havok_phantom_overlap
{
	char volume_index;
	byte field_1[3];
	long object_index;
};
struct s_havok_component_impact_list
{
	byte field_0[2];
	short impact_count;
	long first_impact_index;
	byte field_8[0x40 - 8];
};
extern hkWorld *g_physics_simulation_world;
extern byte *g_havok_component_listener;
extern long g_havok_world_entity_count;
extern s_record_pool *g_impact_arrays;
/* The order of the next two declarations matches the original's code. */
void __fastcall impact_delete(long impact_index);
void havok_recover_pending_islands();
void __stdcall object_set_physics_at_rest(long object_index, bool disable);

// The object that an index stands for, null when the index is NONE or no longer valid.
PRIVATE __forceinline byte *havok_object_get_if_valid(long object_index)
{
	byte *object = NULL;
	if (object_index != NONE)
	{
		long slot_index = object_index & 0xffff;
		if (slot_index < g_object_headers->high_water_index)
		{
			s_havok_overlap_object_header *header =
				(s_havok_overlap_object_header *)(g_object_headers->data + slot_index * g_object_headers->size);
			if (header->identifier && header->identifier == object_index >> 16 && (1 << header->object_kind))
				object = header->instance;
		}
	}
	return object;
}

// Detaches listeners and removes the component from the world. Objects in its phantoms wake up.
// If the component tracks contacts, it also discards its contacts and impacts.
// @retail 0x1d1260
void havok_component_remove_from_world(s_havok_component *component)
{
	for (long constraint_index = 0; constraint_index < component->constraints.size; ++constraint_index)
		((c_havok_world_constraint_removal_view *)g_physics_simulation_world)->havok_world_remove_constraint(
			component->constraints.data[constraint_index].constraint);

	for (long body_index = 0; body_index < component->rigid_bodies.size; ++body_index)
	{
		hkRigidBody *body = component->rigid_bodies.data[body_index].rigid_body;
		((c_havok_body_activation_listeners *)body)->havok_body_remove_activation_listener(g_havok_component_listener);
		if ((component->flags & k_component_tracks_contacts_flag) && !body->m_fixed &&
			body->m_motion->kind_code() != _motion_kind_keyframed)
			((c_physics_body_island_view *)body)->entity_observer_detach(
				(c_havok_entity_observer *)(g_havok_component_listener ?
					g_havok_component_listener + k_contact_listener_offset : NULL));
		--g_havok_world_entity_count;
		g_physics_simulation_world->entity_world_remove((hkEntity *)body);
		havok_recover_pending_islands();
	}
	if (component->phantom_overlaps)
	{
		s_object_common_datum *owner_object = (s_object_common_datum *)
			((s_havok_overlap_object_header *)g_object_headers->data)[component->object_index & 0xffff].instance;
		byte *tag_data = (byte *)g_tag_instances[owner_object->definition_index & 0xffff].data;
		// Follow the object's model reference to the physics model that defines the phantoms.
		tag_data = (byte *)g_tag_instances[((s_object_definition *)tag_data)->model_tag_index & 0xffff].data;
		tag_data = (byte *)g_tag_instances[((s_model_tag_view *)tag_data)->physics_model_index & 0xffff].data;
		for (long overlap_index = component->phantom_overlaps->size - 1; overlap_index >= 0; --overlap_index)
		{
			s_havok_phantom_overlap *overlap = &((s_havok_phantom_overlap *)component->phantom_overlaps->data)[overlap_index];
			byte *phantoms = ((s_shape_block_table *)tag_data)->materials.address;
			short rule_index = *(short *)(phantoms + overlap->volume_index * 0xc + 8);
			byte *rule = *(byte **)(tag_data + 0x2c) + rule_index * 0x68;
			if (havok_object_get_if_valid(overlap->object_index))
			{
				object_set_physics_at_rest(overlap->object_index, false);
				if (*(dword *)rule & k_phantom_biped_carrier_flag)
				{
					s_havok_overlap_object_header *other_header =
						&((s_havok_overlap_object_header *)g_object_headers->data)[overlap->object_index & 0xffff];
					if ((1 << other_header->object_kind) & k_object_biped_flag)
					{
						s_biped_record *other_object = (s_biped_record *)other_header->instance;
						if (other_object->physics_mode == _biped_physics_walking &&
							other_object->carrier_object_index == component->object_index)
							other_object->carrier_object_index = NONE;
					}
				}
			}
		}
		component->phantom_overlaps->size = 0;
	}
	if (component->flags & k_component_tracks_contacts_flag)
	{
		// impact_delete fills the gap with the last impact and frees the list when it empties.
		while ((component->impact_list_index == NONE ? 0 :
			((s_havok_component_impact_list *)g_impact_arrays->data)[component->impact_list_index & 0xffff].impact_count) != 0)
			impact_delete(
				((s_havok_component_impact_list *)g_impact_arrays->data)[component->impact_list_index & 0xffff].first_impact_index);

		if (!(component->contacts.capacity_and_flags & k_havok_array_unowned_flag))
			g_havok_memory_allocator->release_block((long)component->contacts.data,
				(component->contacts.capacity_and_flags & k_havok_array_capacity_mask) *
					(long)sizeof(s_havok_component_contact),
				_allocation_category_array);
		component->contacts.data = NULL;
		component->contacts.size = 0;
		component->contacts.capacity_and_flags = k_havok_array_unowned_flag;
	}
	if (component->query_shape_volume)
		((c_contact_query_world *)g_physics_simulation_world)->remove(component->query_shape_volume);
	if (component->query_bounds_volume)
		((c_contact_query_world *)g_physics_simulation_world)->remove((void *)component->query_bounds_volume);
	component->is_in_world = false;
}
