/* Drawing one particle of a particle model: a small mesh with a turn, scale and color of its own. */

#ifndef PARTICLE_MESH_H
#define PARTICLE_MESH_H

#include "base_definitions.h"

struct s_particle_datum;
struct s_particle_model_definition;
struct s_particle_input_cache;
union point3f;
union vector3f;
struct color4f;

/* What particle_on_model_draw gets for each particle of a location */
struct s_draw_mesh_context
{
	s_particle_model_definition const *definition;
	long color_input;  /* the vertex input for the color, or NONE */
};

/* particle_location_visit_particles supplies the world velocity as direction. */
void __stdcall particle_on_model_draw(
	s_particle_datum const *particle, s_particle_input_cache *inputs, point3f const *position,
	vector3f const *direction, real scale, color4f const *color, s_draw_mesh_context const *context);

#endif
