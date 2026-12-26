/* Moving the emitters of a particle location along with the effect they belong to. */

#ifndef PARTICLE_EMITTER_TRANSFORMS_H
#define PARTICLE_EMITTER_TRANSFORMS_H

struct s_particle_location_datum;
struct s_particle_system_datum;
struct transform4x3f;

/* Move existing emitters in definition order, applying their offsets and angles without the scale
   of matrix. A null matrix leaves them in place. Record for_first_person even then. This step
   spawns no particles. */
void __fastcall particle_location_move_emitters(
	s_particle_location_datum *particle_location, s_particle_system_datum *particle_system,
	transform4x3f const *matrix, bool for_first_person);

#endif
