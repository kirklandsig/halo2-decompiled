/* The death effect of a particle and its removal from the emitter. */

#ifndef PARTICLE_DEATH_AND_BSP_SHAPES_H
#define PARTICLE_DEATH_AND_BSP_SHAPES_H

struct s_particle_system_datum;
struct s_particle_datum;
struct s_particle_emitter_datum;

/* Plays the death sound or effect if present. A material response needs an impact and cannot play here.
   Clears the particle's next link and lowers the emitter's count. The caller unlinks and releases it. */
void __fastcall particle_on_death(
	s_particle_system_datum *system, s_particle_datum *particle, s_particle_emitter_datum *emitter);

#endif
