/* How far a particle location fades from view and how much it emits during one update. */

#ifndef PARTICLE_LOCATION_EMISSION_H
#define PARTICLE_LOCATION_EMISSION_H

#include "base_definitions.h"

struct s_particle_location_datum;
struct s_particle_system_datum;
struct transform4x3f;

/* Move the location and advance its emitters by time_step seconds, adding missing emitters until
   the pool fills. Pass the values member of an s_particle_input_cache as input_values. The emitters
   also use the rest of that cache. Store the greatest visibility across local views, adjusted for
   zoom. First person locations get full visibility, as does each view in a cutscene or in the sky. */
void __fastcall particle_location_update_emitters(
	s_particle_location_datum *location, bool for_first_person, real time_step,
	s_particle_system_datum *particle_system, real *input_values, transform4x3f const *source_transform);

#endif
