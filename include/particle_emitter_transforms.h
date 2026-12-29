/* Moving the emitters of a particle location along with the effect they belong to. */

#ifndef PARTICLE_EMITTER_TRANSFORMS_H
#define PARTICLE_EMITTER_TRANSFORMS_H

struct s_particle_location_datum;
struct s_particle_system_datum;
struct transform4x3f;

/* Move existing emitters in definition order using the effect marker's transform, matrix.
   Apply their offsets and angles but ignore the scale. A null matrix leaves them in place.
   The location records for_first_person even then. It marks a first person weapon or arms
   marker. This step spawns no particles. */
void __fastcall particle_location_move_emitters(
	s_particle_location_datum *particle_location, s_particle_system_datum *particle_system,
	transform4x3f const *matrix, bool for_first_person);

#endif
