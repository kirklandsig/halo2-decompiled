/* Effects, breakable surfaces and other particles start systems in g_particle_system_pool.
   Each update advances the active systems and their children. Each view queues them for drawing. */

#ifndef PARTICLE_SIMULATION_AND_RENDERING_H
#define PARTICLE_SIMULATION_AND_RENDERING_H

#include "base_definitions.h"

struct s_particle_system_datum;
struct s_particle_location_datum;
struct s_particle_datum;
struct s_particle_input_cache;
struct s_effect_particle_system_definition;
struct color4f;
union point3f;
union vector3f;

typedef void (__stdcall *t_particle_draw_callback)(
	s_particle_datum *particle, s_particle_input_cache *inputs, point3f const *position, vector3f const *velocity,
	real scale, color4f const *color, void *context);

/* Returns whether the system was last seen as part of the sky, where emitters and particles have the sky's
   scale. */
long __fastcall particle_system_is_in_sky(s_particle_system_datum *particle_system);

/* Advance each root and its children by dt seconds. Delete finished systems. */
void __stdcall particle_systems_advance_roots(real dt);

/* For each set bit n in mask, store particle input n in values[n]. Other entries stay unchanged.
   Use only bits in k_particle_inputs_all. The caller supplies room for k_particle_input_count values. */
void __stdcall particle_evaluate_inputs(
	dword mask, s_particle_system_datum *system, s_particle_location_datum *location,
	s_particle_datum const *particle, real *values);

/* Visit every linked particle, including any awaiting removal. Pass its world position and velocity,
   the emitter's color and alpha, and the emitter's scale adjusted for the sky. */
void __fastcall particle_location_visit_particles(
	s_particle_input_cache *cache, s_particle_system_datum *system, s_particle_location_datum *location,
	t_particle_draw_callback callback, void *context);

/* Emit from the first location, creating it if needed. The first emitter sets the speed unless
   the supplied velocity is nearly zero. Skip the particle if any position
   component exceeds 100000 world units in magnitude, any velocity component exceeds 100 units
   per second in magnitude, or a required pool is full. */
void __stdcall particle_system_emit_particle(
	s_particle_system_datum *system, point3f const *position, vector3f const *velocity);

/* Queue this system and its children. view_pass selects first person locations when true and world
   locations otherwise. Independently, camera_relative transforms the sort position from camera space
   and bypasses culling. force_visible skips cluster and frustum tests but keeps distance fading
   outside the sky for locations in world space. */
void __stdcall particle_system_queue_tree(
	long system_index, bool view_pass, bool camera_relative, bool force_visible);

/* Normally only the first person pass draws the viewer's weapon effects. When zoomed,
   draws_when_zoomed selects both passes or neither for those effects. */
void __stdcall particle_systems_queue_for_view(bool view_pass);

/* Returns the definition's recycles_particles flag. When set, an emitter accrues new particles
   only while its list is empty. */
long __fastcall particle_definition_accrues_only_when_empty(s_effect_particle_system_definition *definition);

#endif
