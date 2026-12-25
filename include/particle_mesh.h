/* Drawing one particle of a particle model: a small mesh with a turn, scale and color of its own. */

#ifndef PARTICLE_MESH_H
#define PARTICLE_MESH_H

#include "base_definitions.h"

struct s_draw_mesh_seed;
struct s_particle_input_cache;
union point3f;
union vector3f;
struct color4f;
struct s_draw_mesh_context;

/* particle_location_visit_particles supplies the world velocity as direction. */
void __stdcall particle_on_model_draw(
	s_draw_mesh_seed const *seed, s_particle_input_cache *values, point3f const *position,
	vector3f const *direction, real scale, color4f const *color, s_draw_mesh_context const *context);

#endif
