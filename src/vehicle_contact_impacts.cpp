// @flags /O2 /Gr /arch:SSE
/* Keeps the impact, with its sound and effect, that a vehicle makes where one of its friction points touches
   something. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "havok_components.h"
#include "impacts.h"
#include "havok_component_impact_list.h"

struct s_impact;
extern s_record_pool *g_impacts;
void havok_component_impact_add(s_havok_component *component, long impact_index);

struct s_havok_impact_contact;
long havok_component_impact_find(s_havok_component *component, s_havok_impact_contact const *contact, bool check_position);
real impact_distance_squared_to_nearest_player(point3f const *point, long type);
bool havok_component_impact_make_room(long rigid_body_index, s_havok_component *component, real strength);
long impact_new(s_impact_data const *data, long type);
void impact_set_contact(s_impact *impact, s_impact_data const *data, vector3f const *vector, real unknown44, bool unknownf);
void vehicle_release_contact_impacts(long const *object_index, long type, bool preserve);

// Finds the impact of a friction point (its index is data->type) or makes a new one; returns its index, or
// -1 if there is no room. Before a new one is made, the point's earlier impacts each lose a reference,
// unless data asks for a shared sound. An impact without a shared sound gets the contact's place and
// motion: vector is the direction of the slip, scale its speed above the point's sliding speed, flag
// whether it brakes or is locked.
// @retail 0x2078f0
long vehicle_update_contact_impact(long const *object_index, s_impact_data const *data, vector3f const *vector, real scale, bool flag)
{
	// Written this way to match the original's code.
	(void)&object_index;
	(void)&data;
	(void)&vector;
	(void)&scale;
	(void)&flag;
	s_impact_object_view *object = ((s_impact_object_header *)g_object_headers->data)[*object_index & 0xffff].object;
	s_havok_component *component = havok_component_get(object->component_index);
	long index = havok_component_impact_find(component, (s_havok_impact_contact const *)data, false);
	if (index == NONE)
	{
		real strength = impact_distance_squared_to_nearest_player(&data->position, 1);
		vehicle_release_contact_impacts(object_index, data->type, data->is_shared_sound);
		if (!havok_component_impact_make_room(NONE, component, strength))
			goto done;
		index = impact_new(data, 1);
		s_component_impact_view *impact = &((s_component_impact_view *)g_impacts->data)[index & 0xffff];
		havok_component_impact_add(component, index);
		impact->count++;
	}
	if (index != NONE && !data->is_shared_sound)
	{
		s_component_impact_view *impact = &((s_component_impact_view *)g_impacts->data)[index & 0xffff];
		impact_set_contact((s_impact *)impact, data, vector, scale, flag);
	}
done:
	return index;
}
