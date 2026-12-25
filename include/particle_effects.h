/* The effects, impact responses and sounds that a single particle starts when it is born, hits something
   or dies. */

#ifndef PARTICLE_EFFECTS_H
#define PARTICLE_EFFECTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_particle_velocity_view
{
	byte unknown00[4];
	long next_index;
	byte unknown08[0x1c - 8];
	point3f position;
	vector3f vector;
};
CHECK_SIZE(s_particle_velocity_view, 0x34);
CHECK_OFFSET(s_particle_velocity_view, next_index, 4);
CHECK_OFFSET(s_particle_velocity_view, position, 0x1c);
CHECK_OFFSET(s_particle_velocity_view, vector, 0x28);

struct s_particle_impact;

/* Plays a sound at the particle's position with a scale from its speed. The sound does not move and always
   faces the same way. */
void __fastcall particle_play_sound(s_particle_velocity_view const *particle, volatile long tag_index);

/* Starts an effect at the supplied impact or, without one, at the particle. Its speed sets both scales. */
void __fastcall particle_spawn_effect(
	s_particle_velocity_view const *particle, s_particle_impact const *impact, long tag_index);

/* Response 10 uses the supplied surface material and the particle's speed. The location lookup uses the
   particle's position even when the impact point differs. Without an impact no response plays. */
void __fastcall particle_play_material_effects(
	s_particle_velocity_view const *particle, s_particle_impact const *impact, long definition_index,
	long tag_index);

/* Starts whatever tag a particle has for an event: an effect, a material response or a sound, by the tag's
   group. Other groups and a tag index of NONE do nothing. */
void __fastcall particle_trigger_effect(
	s_particle_velocity_view const *particle, long definition_index, dword group, long tag_index,
	s_particle_impact const *impact);

#endif
