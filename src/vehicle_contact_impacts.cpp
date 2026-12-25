// @flags /O2 /Gr /arch:SSE
/* Keeps the impact, with its sound and effect, that a vehicle makes where one of its friction points touches
   something. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "havok_components.h"
#include "impacts.h"
#include "havok_component_impact_list.h"
#include "vehicle_contact_impacts.h"
#include "game_state_module_callbacks.h"
#include "havok_component_impacts.h"

// Returns an existing or new impact index, or NONE if there is no room. data->type is the point index.
// Shared sounds match by material pair across points. The caller updates their motion.
// Otherwise vector gives slip direction, scale gives excess slip speed and flag marks braking or locking.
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
		// Unless the sound is shared, release a reference to earlier impacts for this point.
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
