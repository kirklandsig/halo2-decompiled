/* Updates the contact records called impacts for a vehicle's wheels and other friction points.
   Each point has its own impact for effects. Points with the same material pair can share one for sounds. */

#ifndef VEHICLE_CONTACT_IMPACTS_H
#define VEHICLE_CONTACT_IMPACTS_H

#include "base_definitions.h"

struct s_impact_data;
union vector3f;

/* Reuses or creates an impact for contact->friction_point_index, or a sound for the material pair
   when contact->is_shared_sound is set. Returns its index or NONE if there is no room.
   Only individual impacts take the slip direction, speed above the normal sliding threshold
   in world units per second and brake state here. Shared sounds follow the vehicle's motion. */
long __fastcall vehicle_update_contact_impact(
	long const *object_index, s_impact_data const *contact, vector3f const *slip_direction,
	real excess_slip_speed, bool braking_or_locked);

#endif
