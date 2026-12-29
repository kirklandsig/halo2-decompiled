/* Placing a particle emitter relative to its source and choosing where new particles start.
   The source can be an effect marker or the particle that a child system follows. */

#ifndef PARTICLE_EMITTER_PLACEMENT_H
#define PARTICLE_EMITTER_PLACEMENT_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_particle_emitter_definition;
struct s_particle_emitter_datum;
struct s_particle_system_datum;
struct s_effect_particle_system_definition;

/* Returns the emitter's offset, in the space of its source. */
vector3f *__fastcall particle_emitter_local_translation(s_particle_emitter_definition *definition);

enum
{
	_emitter_yaw = 0,
	_emitter_pitch = 1
};

/* Returns the two angles that turn the emitter from its source: yaw, then pitch, in radians. */
real *__fastcall particle_emitter_get_angles(s_particle_emitter_definition *definition);

/* Tells whether the definition allows new particles to be spread along the way that the emitter moved. */
long __fastcall particle_definition_can_interpolate(s_effect_particle_system_definition const *definition);

/* Tells whether the system was asked to emit at the last update, even if that update produced no particles. The
   emitter's position at that update can then be used to spread new particles along its way. */
long __fastcall particle_system_has_previous_emission(s_particle_system_datum const *system);

/* Places the emitter by the transform of its source and the offset and angles of its definition. The scale
   of the transform is not used. Without a source the emitter stays where it is. */
void __fastcall particle_emitter_set_transform(
	s_particle_emitter_definition *definition, s_particle_emitter_datum *emitter, transform4x3f const *source);

#endif
