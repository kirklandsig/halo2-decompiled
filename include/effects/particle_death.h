/* A dying particle leaves its emitter and may start a sound or effect. */

#ifndef PARTICLE_DEATH_H
#define PARTICLE_DEATH_H

struct s_particle_system_datum;
struct s_particle_datum;
struct s_particle_emitter_datum;

/* Tries to play the particle's death effect or sound, clears its next link and lowers the emitter's
   count. A material response needs an impact and cannot play here. The caller unlinks and releases
   the particle.
   Sprite tags share one interface object and model tags share another. If a child particle system
   and its parent use the same kind of tag, the first lookup checks the child's death effect.
   The second lookup points the shared interface at the parent's tag, which supplies the group
   and index to play. */
void __fastcall particle_on_death(
	s_particle_system_datum *system, s_particle_datum *particle, s_particle_emitter_datum *emitter);

#endif
