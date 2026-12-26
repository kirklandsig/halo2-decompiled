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

/* Works out the particle inputs whose bits are set in the mask, bit n for input n, and stores each at its
   index. */
void __stdcall particle_evaluate_inputs(
	dword mask, s_particle_system_datum *system, s_particle_location_datum *location,
	s_particle_datum const *particle, real *values);

/* Calls the callback for each particle at a location, with its position and velocity in the world, its scale and its
   color. */
void __fastcall particle_location_visit_particles(
	s_particle_input_cache *cache, s_particle_system_datum *system, s_particle_location_datum *location,
	t_particle_draw_callback callback, void *context);

/* Emit from the first location, creating it if needed. Skip the particle if any position
   component exceeds 100000 world units in magnitude, any velocity component exceeds 100 units
   per second in magnitude, or a required pool is full. */
void __stdcall particle_system_emit_particle(
	s_particle_system_datum *system, point3f const *position, vector3f const *velocity);

/* Queues a system and its children for the first person pass when view_pass is true, or the world pass
   otherwise. Camera-relative locations bypass culling. For other locations force_visible skips
   cluster and frustum tests but keeps distance fading outside the sky. */
void __stdcall particle_system_queue_tree(
	long system_index, bool view_pass, bool camera_relative, bool force_visible);

/* Normally only the first person pass draws the viewer's weapon effects. When zoomed,
   draws_when_zoomed selects both passes or neither for those effects. */
void __stdcall particle_systems_queue_for_view(bool view_pass);

/* Tells whether an emitter makes no new particles while earlier ones are still alive. */
long __fastcall particle_definition_emits_only_when_empty(s_effect_particle_system_definition *definition);

#endif
