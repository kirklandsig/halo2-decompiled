/* The particle systems that effects, breakable surfaces and other particles start
   (g_particle_system_pool): how they are created, updated, queued for drawing and deleted. */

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

/* Returns whether the system was last seen as part of the sky, where emitters and particles have the sky's
   scale. */
long __fastcall particle_system_is_in_sky(s_particle_system_datum *particle_system);

/* Updates all systems, starting from those that belong to no particle, and deletes the ones that have
   finished. */
void __stdcall particle_systems_advance_roots(real dt);

/* Works out the particle inputs whose bits are set in the mask, bit n for input n, and stores each at its
   index. */
void __stdcall particle_evaluate_inputs(
	dword mask, s_particle_system_datum *system, s_particle_location_datum *location, s_particle_datum const *particle,
	real *values);

typedef void (__stdcall *t_particle_draw_callback)(
	s_particle_datum *particle, s_particle_input_cache *inputs, point3f const *position, vector3f const *velocity,
	real scale, color4f const *color, void *context);

/* Calls the callback for each particle at a location, with its position and velocity in the world, its scale and its
   color. */
void __fastcall particle_location_visit_particles(
	s_particle_input_cache *cache, s_particle_system_datum *system, s_particle_location_datum *location,
	t_particle_draw_callback callback, void *context);

/* Emits at the given point from the first location, creating it if needed. */
void __stdcall particle_system_emit_particle(
	s_particle_system_datum *system, point3f const *position, vector3f const *velocity);

/* Queues a system and its children for the first person pass when view_pass is true, or the world pass
   otherwise. */
void __stdcall particle_system_queue_tree(
	long system_index, bool view_pass, bool camera_relative, bool force_visible);

/* Selects the viewer's first person weapon systems for view_pass and other systems for the world pass. */
void __stdcall particle_systems_queue_for_view(bool view_pass);

/* Tells whether an emitter makes no new particles while earlier ones are still alive. */
long __fastcall particle_definition_emits_only_when_empty(s_effect_particle_system_definition *definition);

#endif
