/* The death effect of a particle and its removal from the emitter. */

#ifndef PARTICLE_DEATH_AND_BSP_SHAPES_H
#define PARTICLE_DEATH_AND_BSP_SHAPES_H

struct s_particle_system_datum;
struct s_particle_velocity_view;
struct s_particle_emitter_count;

/* Starts the particle's death effect if its tag has one, clears its link to the next particle and lowers
   the emitter's count. The caller unlinks and releases the particle. */
void __fastcall particle_on_death(
	s_particle_system_datum *system, s_particle_velocity_view *particle,
	s_particle_emitter_count *emitter);

#endif
