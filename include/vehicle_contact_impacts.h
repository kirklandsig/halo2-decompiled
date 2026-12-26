/* Each slipping wheel has its own impact effect. Contacts with the same materials can share a sound. */

#ifndef VEHICLE_CONTACT_IMPACTS_H
#define VEHICLE_CONTACT_IMPACTS_H

#include "base_definitions.h"

struct s_impact_data;
union vector3f;

/* Reuses or creates an impact for the friction point in contact->type. Returns its index or NONE
   if there is no room. Only individual effects take the slip direction, speed above the sliding
   threshold and brake state here. The ground force update combines motion for shared sounds. */
long __fastcall vehicle_update_contact_impact(
	long const *object_index, s_impact_data const *contact, vector3f const *slip_direction,
	real excess_slip_speed, bool braking_or_locked);

#endif
