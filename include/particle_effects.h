/* A particle can start an effect, a material response or a sound at birth, on impact or at death.
   The strength rises from zero at 0.5 world units per second to full at 1.5. */

#ifndef PARTICLE_EFFECTS_H
#define PARTICLE_EFFECTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_particle_datum;

/* The spawning or collision code supplies this point and frame for a single response. */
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

/* Play the material response in tag_index at the hit. The particle tag at definition_index
   selects the material variant. No response plays without an impact. */
void __fastcall particle_play_material_effects(
	s_particle_datum const *particle, s_particle_impact const *impact, long definition_index,
	long tag_index);

/* Dispatch the event tag by group. Only material responses need the particle's definition_index.
   Unknown groups and a tag_index of NONE do nothing. */
void __fastcall particle_trigger_effect(
	s_particle_datum const *particle, long definition_index, dword group, long tag_index,
	s_particle_impact const *impact);

#endif
