/* What happens when a particle dies, and the building of the physics shapes of a collision BSP in the
   memory that its tag keeps for them. */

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

/* For a BSP with surfaces, the 0x70-byte storage holds the collection at 0, wrapper at 0x40, tree at 0x50 and tree code address at 0x68. */
void __fastcall collision_bsp_construct_shapes(long shape_storage, void *block);

#endif
