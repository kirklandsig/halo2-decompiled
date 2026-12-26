/* What happens when a particle dies: its death effect starts and its emitter counts one particle fewer.
   Nothing here deals with BSP shapes, although the name of the file mentions them. */

#ifndef PARTICLE_DEATH_AND_BSP_SHAPES_H
#define PARTICLE_DEATH_AND_BSP_SHAPES_H

struct s_particle_system_datum;
struct s_particle_datum;
struct s_particle_emitter_datum;

/* Handles the particle's death, clears its next link and lowers the emitter's count.
   If the particle has a death effect, the function tries to play the sound or effect.
   When a child and its parent share a tag interface, the parent's tag supplies the group and
   index after the child's tag passes the check. A material response needs an impact and cannot
   play here. The caller unlinks and releases the particle. */
void __fastcall particle_on_death(
	s_particle_system_datum *system, s_particle_datum *particle, s_particle_emitter_datum *emitter);

#endif
