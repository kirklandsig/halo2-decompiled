/* The effects, impact responses and sounds that a single particle starts when it is born, hits something
   or dies. */

#ifndef PARTICLE_EFFECTS_H
#define PARTICLE_EFFECTS_H

#include "base_definitions.h"

struct s_particle_velocity_view;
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
