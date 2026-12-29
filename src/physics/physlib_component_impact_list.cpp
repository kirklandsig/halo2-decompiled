// @flags /O2 /Gr
/* Fills the description from which an impact (a contact record for sounds and effects) is made, adds an
   impact to the list of its physics component, and releases the impacts of a vehicle's friction point
   (a ground contact such as a wheel). The impact records are in impacts.h. */

#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "data_array.h"
#include "physlib_components.h"
#include "impacts.h"
#include "physlib_component_impact_list.h"
#include "game_state_module_callbacks.h"
#include "record_pool.h"
#include "physlib_component_impacts.h"
#include "vehicle_contact_impacts.h"

// Fills the description of an impact with the two bodies, their materials and the contact position and normal.
// A vehicle supplies its friction point in friction_point_index. Only a joint supplies joint, a key with its
// type and index in the physics model. A null joint sets both parts of the key to NONE.
// @retail 0x2055f0
inline void impact_data_set(
	s_impact_data *impact_data,
	bool from_contact_creation,
	long component_a,
	long rigid_body_index_a,
	c_surface_material_index material_a,
	long component_b,
	long rigid_body_index_b,
	c_surface_material_index material_b,
	point3f const *position,
	vector3f const *normal,
	long friction_point_index,
	s_physics_model_element_key const *joint)
{
	impact_data->from_contact_creation = from_contact_creation;
	impact_data->component_a = component_a;
	impact_data->rigid_body_index_a = rigid_body_index_a;
	impact_data->material_a = material_a;
	impact_data->component_b = component_b;
	impact_data->rigid_body_index_b = rigid_body_index_b;
	impact_data->material_b = material_b;
	impact_data->position = *position;
	impact_data->normal = *normal;
	impact_data->friction_point_index = friction_point_index;
	impact_data->is_shared_sound = false;
	if (!joint)
	{
		impact_data->joint.type = NONE;
		impact_data->joint.index = NONE;
	}
	else
	{
		impact_data->joint = *joint;
	}
}

// Adds an impact to the component's list, which is made with the first one. Nothing here checks for room in
// the list: physlib_component_impact_make_room must have been called before.
// @retail 0x205680
void physlib_component_impact_add(
	s_physlib_component *component,
	long impact_index)
{
	s_physlib_impact_list *impact_list;

	if (component->impact_list_index == NONE)
	{
		long new_list_index = record_pool_allocate(g_impact_arrays);

		((s_physlib_impact_list *)g_impact_arrays->data)[new_list_index & k_record_pool_index_mask].count = 0;
		component->impact_list_index = new_list_index;
	}
	impact_list = &((s_physlib_impact_list *)g_impact_arrays->data)[component->impact_list_index & k_record_pool_index_mask];
	impact_list->impact_indices[impact_list->count] = impact_index;
	impact_list->count++;
}

// Drops one reference from every impact with a positive count for this friction point. When updating a sound
// shared by points with the same materials, the caller sets preserve and skips the whole scan. The first two
// lines match the original's code.
// @retail 0x2079f0
void vehicle_release_contact_impacts(long const *object_index, long friction_point_index, bool preserve)
{
	(void)&friction_point_index;
	(void)&preserve;
	s_object_common_datum *object = ((s_object_header_datum *)g_object_headers->data)[*object_index & k_record_pool_index_mask].object;
	s_physlib_component *component = physlib_component_get(object->physlib_component_index);
	if (!preserve)
	{
		for (long list_slot = 0; ; list_slot++)
		{
			long list_index = component->impact_list_index;
			long count = physlib_impact_list_count(list_index);
			if (list_slot >= count)
			{
				break;
			}
			long impact_index = ((s_physlib_impact_list *)g_impact_arrays->data)[list_index & k_record_pool_index_mask].impact_indices[list_slot];
			s_impact *impact = &((s_impact *)g_impacts->data)[impact_index & k_record_pool_index_mask];
			if (impact->reference_count > 0 && impact->friction_point_index == friction_point_index)
			{
				impact_release(impact_index, impact);
			}
		}
	}
}
