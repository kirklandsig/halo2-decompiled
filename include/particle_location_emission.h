/* How far a particle location fades from view and how much it emits during one update. */

#ifndef PARTICLE_LOCATION_EMISSION_H
#define PARTICLE_LOCATION_EMISSION_H

#include "base_definitions.h"

struct s_particle_location_datum;
struct s_particle_system_datum;
struct transform4x3f;

/* Move the location and advance its emitters by time_step seconds, adding missing emitters
   until the pool fills. Store the greatest fade across local views in the input cache's values
   array. First person locations always get full visibility. */
void __fastcall particle_location_update_emitters(
	s_particle_location_datum *location, bool for_first_person, real time_step,
	s_particle_system_datum *particle_system, real *input_values, transform4x3f const *source_transform);

#endif
