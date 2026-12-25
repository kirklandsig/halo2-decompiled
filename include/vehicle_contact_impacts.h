/* Keeps the impact, with its sound and effect, that a vehicle makes where one of its friction points
   touches something. */

#ifndef VEHICLE_CONTACT_IMPACTS_H
#define VEHICLE_CONTACT_IMPACTS_H

#include "base_definitions.h"

struct s_impact_data;
union vector3f;

// Returns the impact index or NONE if there is no room. contact->type selects the friction point.
long __fastcall vehicle_update_contact_impact(
	long const *object_index, s_impact_data const *contact, vector3f const *slip_direction,
	real excess_slip_speed, bool braking_or_locked);

#endif
