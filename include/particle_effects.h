/* The effects, impact responses and sounds that a single particle starts when it is born, hits something
   or dies. */

#ifndef PARTICLE_EFFECTS_H
#define PARTICLE_EFFECTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_particle_datum;

/* Where a particle hits something or starts */
struct s_particle_impact
{
	point3f position;
	vector3f direction;  /* of travel, unit length */
	vector3f normal;  /* of the surface, or up */
	short material_index;  /* of the surface, or NONE */
};
CHECK_SIZE(s_particle_impact, 0x28);

/* Plays a sound at the particle's position with a scale from its speed. The sound does not move and always
   faces the same way. */
void __fastcall particle_play_sound(s_particle_datum const *particle, volatile long tag_index);

/* Starts an effect at the supplied impact or, without one, at the particle. Its speed sets both scales. */
void __fastcall particle_spawn_effect(
	s_particle_datum const *particle, s_particle_impact const *impact, long tag_index);

/* Plays the response of the surface's material to a hit by a particle, or nothing without an impact. */
void __fastcall particle_play_material_effects(
	s_particle_datum const *particle, s_particle_impact const *impact, long definition_index,
	long tag_index);

/* Starts whatever tag a particle has for an event: an effect, a material response or a sound, by the tag's
   group. Other groups and a tag index of NONE do nothing. */
void __fastcall particle_trigger_effect(
	s_particle_datum const *particle, long definition_index, dword group, long tag_index,
	s_particle_impact const *impact);

#endif
