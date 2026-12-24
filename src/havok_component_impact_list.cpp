// @flags /O2 /Gr
/* Fills the description from which an impact is made, adds an impact to the list of its physics component,
   and lets go of the impacts of a vehicle's friction point. The impacts themselves are in src/impacts.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "havok_components.h"
#include "impacts.h"
#include "havok_component_impact_list.h"

/* the impacts of one component, a record of g_impact_arrays */
struct s_havok_component_impacts
{
	short salt;
	short count;
	long impact_indices[15];
};

extern s_record_pool *g_impact_arrays;

// The caller sets is_shared_sound afterwards if it wants it. unknown08 and unknown14 are the places of the
// two rigid bodies in their components. type is a vehicle's friction point, else NONE. Without a shape both
// parts of its key are NONE.
// @retail 0x2055f0
inline void impact_data_set(
	s_impact_data *data,
	bool unknown00,
	long component_a,
	long unknown08,
	c_surface_material_index material_a,
	long component_b,
	long unknown14,
	c_surface_material_index material_b,
	point3f const *position,
	vector3f const *normal,
	long type,
	s_physics_model_shape_key const *shape)
{
	data->unknown00 = unknown00;
	data->component_a = component_a;
	data->rigid_body_index_a = unknown08;
	data->material_a = material_a;
	data->component_b = component_b;
	data->rigid_body_index_b = unknown14;
	data->material_b = material_b;
	data->position = *position;
	data->normal = *normal;
	data->type = type;
	data->is_shared_sound = false;
	if (!shape)
	{
		data->shape.type = NONE;
		data->shape.index = NONE;
	}
	else
	{
		data->shape = *shape;
	}
}

// Adds an impact to the component's list, which is made with the first one. Nothing here checks for room in
// the list: havok_component_impact_make_room must have been called before.
// @retail 0x205680
void havok_component_impact_add(
	s_havok_component *component,
	long impact_index)
{
	s_havok_component_impacts *impacts;

	if (component->impact_list_index == NONE)
	{
		long impacts_index = record_pool_allocate(g_impact_arrays);

		((s_havok_component_impacts *)g_impact_arrays->data)[impacts_index & 0xffff].count = 0;
		component->impact_list_index = impacts_index;
	}
	impacts = &((s_havok_component_impacts *)g_impact_arrays->data)[component->impact_list_index & 0xffff];
	impacts->impact_indices[impacts->count] = impact_index;
	impacts->count++;
}

struct s_impact;
extern s_record_pool *g_impacts;
void impact_release(long impact_index, s_impact *impact);

struct s_havok_impact_contact;
long havok_component_impact_find(s_havok_component *component, s_havok_impact_contact const *contact, bool check_position);
real impact_distance_squared_to_nearest_player(point3f const *point, long type);
bool havok_component_impact_make_room(long rigid_body_index, s_havok_component *component, real strength);
long impact_new(s_impact_data const *data, long type);
void impact_set_contact(s_impact *impact, s_impact_data const *data, vector3f const *vector, real unknown44, bool unknownf);
void vehicle_release_contact_impacts(long const *object_index, long type, bool preserve);

long vehicle_update_contact_impact(long const *object_index, s_impact_data const *data, vector3f const *vector, real scale, bool flag);

// Takes one reference from each impact in use of a vehicle's friction point (type is its index). With
// preserve set it does nothing. The first two lines match the original's code.
// @retail 0x2079f0
void vehicle_release_contact_impacts(long const *object_index, long type, bool preserve)
{
	(void)&type;
	(void)&preserve;
	s_impact_object_view *object = ((s_impact_object_header *)g_object_headers->data)[*object_index & 0xffff].object;
	s_havok_component *component = havok_component_get(object->component_index);
	if (!preserve)
	{
		for (long i = 0; ; i++)
		{
			long index = component->impact_list_index;
			long count = havok_impact_list_count(index);
			if (i >= count)
				break;
			long impact_index = ((s_havok_component_impacts *)g_impact_arrays->data)[index & 0xffff].impact_indices[i];
			s_component_impact_view *impact = &((s_component_impact_view *)g_impacts->data)[impact_index & 0xffff];
			if (impact->count > 0 && impact->type == type)
				impact_release(impact_index, (s_impact *)impact);
		}
	}
}
