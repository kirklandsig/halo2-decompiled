// @flags /O2 /Gr /arch:SSE
// Keeps track of the impacts that the vehicle's ground force update uses for slip effects and sounds.
// An impact is the record of a contact between two materials that plays its effect and sound (impacts.h).
// Each friction point has its own effect. Points with the same pair of materials can share a sound.

#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "havok_components.h"
#include "impacts.h"
#include "havok_component_impact_list.h"
#include "vehicle_contact_impacts.h"
#include "game_state_module_callbacks.h"
#include "havok_component_impacts.h"

// Returns the index of an existing or new impact for a vehicle contact, or NONE if there is no room.
// Camera distance determines which impacts make room for a new one. This updates the individual point's
// slip effect. The ground force update handles motion for sounds shared by a material pair.
// @retail 0x2078f0
long vehicle_update_contact_impact(long const *object_index, s_impact_data const *contact,
	vector3f const *slip_direction, real excess_slip_speed, bool braking_or_locked)
{
	// Written this way to match the original's code.
	(void)&object_index;
	(void)&contact;
	(void)&slip_direction;
	(void)&excess_slip_speed;
	(void)&braking_or_locked;
	s_object_common_datum *object = OBJECT_DATUM_AT(*object_index);
	s_havok_component *component = havok_component_get(object->havok_component_index);
	long impact_index = havok_component_impact_find(component, contact, false);

	if (impact_index == NONE)
	{
		real camera_distance_squared = impact_distance_squared_to_nearest_player(&contact->position, _impact_quiet);
		// On the individual pass, release a reference even from shared sounds for this point,
		// whether or not the new impact fits.
		vehicle_release_contact_impacts(object_index, contact->friction_point_index, contact->is_shared_sound);
		if (!havok_component_impact_make_room(NONE, component, camera_distance_squared))
			goto done;
		impact_index = impact_new(contact, _impact_quiet);
		s_impact *impact = &((s_impact *)g_impacts->data)[impact_index & k_record_pool_index_mask];
		havok_component_impact_add(component, impact_index);
		impact->reference_count++;
	}
	if (impact_index != NONE && !contact->is_shared_sound)
	{
		s_impact *impact = &((s_impact *)g_impacts->data)[impact_index & k_record_pool_index_mask];
		impact_set_contact(impact, contact, slip_direction, excess_slip_speed, braking_or_locked);
	}
done:
	return impact_index;
}
