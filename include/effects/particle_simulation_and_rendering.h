/* Particle systems at work: how they advance, what their properties depend on, how a caller adds a particle and how a
   view queues them for drawing. Effects, breakable surfaces and other particles start the systems in
   g_particle_system_pool. Each update calls particle_systems_advance_roots. The renderer calls
   particle_systems_queue_for_view separately for the world and the first person weapon.
   A view can make several calls for each. The main menu queues particles through effects. */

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

/* What particle_location_visit_particles calls for each particle. The position and velocity are in world space. */
typedef void (__stdcall *t_particle_draw_callback)(
	s_particle_datum *particle, s_particle_input_cache *inputs, point3f const *position, vector3f const *velocity,
	real scale, color4f const *color, void *context);

/* Returns whether the system uses the sky's scale for its emitters and particles.
   A child can inherit this setting from its parent. */
long __fastcall particle_system_is_in_sky(s_particle_system_datum *particle_system);

/* Advance each root, a system that is attached to no particle, and its children by dt seconds. Delete finished
   systems. */
void __stdcall particle_systems_advance_roots(real dt);

/* For each set bit n in mask, store particle input n in values[n]. Other entries stay unchanged.
   Use only bits in k_particle_inputs_all. The caller supplies room for k_particle_input_count values.
   Supply a system when requesting either effect scale. Other inputs give zero if their source is missing. */
void __stdcall particle_evaluate_inputs(
	dword mask, s_particle_system_datum *system, s_particle_location_datum *location,
	s_particle_datum const *particle, real *values);

/* Visit every linked particle, including any awaiting removal. Pass its world position and velocity,
   the emitter's color and alpha, and the emitter's scale adjusted for the sky. */
void __fastcall particle_location_visit_particles(
	s_particle_input_cache *cache, s_particle_system_datum *system, s_particle_location_datum *location,
	t_particle_draw_callback callback, void *context);

/* Emits one particle at position, moving in the direction of velocity. The particle belongs to the system's
   first location, which is created if needed. The first emitter sets the speed unless
   the supplied velocity is nearly zero. Skip the particle if any position
   component exceeds 100000 world units in magnitude, any velocity component exceeds 100 units
   per second in magnitude, or a required pool is full. */
void __stdcall particle_system_emit_particle(
	s_particle_system_datum *system, point3f const *position, vector3f const *velocity);

/* Queues this system and its children for drawing. Only first person locations can queue a draw when
   first_person_locations is true, world locations otherwise. Zoom can select the same locations in both passes.
   A transparent draw covers the location that queued it. A material draw covers every location of the system,
   including those of the other pass.
   Independently, camera_relative transforms the sort position from camera space and bypasses culling. force_visible
   skips cluster and frustum tests but keeps distance fading outside the sky for locations in world space. */
void __stdcall particle_system_queue_tree(
	long system_index, bool first_person_locations, bool camera_relative, bool force_visible);

/* Queues the roots that the current view can see, with their children. first_person_pass is true for the pass
   that normally is the only one to draw the effects on the viewer's weapon. While the viewer zooms, draws_when_zoomed
   in the definition selects both passes or neither for those effects. */
void __stdcall particle_systems_queue_for_view(bool first_person_pass);

/* Returns the definition's recycles_particles flag. When set, an emitter accrues new particles
   only while its list is empty. */
long __fastcall particle_definition_accrues_only_when_empty(s_effect_particle_system_definition *definition);

#endif
