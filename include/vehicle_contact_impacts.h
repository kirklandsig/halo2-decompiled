/* Keeps the impact, with its sound and effect, that a vehicle makes where one of its friction points
   touches something. */

#ifndef VEHICLE_CONTACT_IMPACTS_H
#define VEHICLE_CONTACT_IMPACTS_H

#include "base_definitions.h"

struct s_impact_data;
union vector3f;

/* Returns an existing or new impact index, or NONE if there is no room. data->type is the point index. */
long __fastcall vehicle_update_contact_impact(
	long const *object_index, s_impact_data const *data, vector3f const *vector, real scale, bool flag);

#endif
