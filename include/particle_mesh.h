/* Draw a single mesh from a particle model with the particle's rotation, scale and color. */

#ifndef PARTICLE_MESH_H
#define PARTICLE_MESH_H

#include "base_definitions.h"

struct s_particle_datum;
struct s_particle_model_definition;
struct s_particle_input_cache;
union point3f;
union vector3f;
struct color4f;

/* The model pass shares this definition and shader input across one location. */
struct s_draw_mesh_context
{
	s_particle_model_definition const *definition;
	long color_input;  /* the vertex input for the color, or NONE */
};

/* The particle's mesh seed selects a span. Draw it at position with the tag's turn and
   axis scales. Direction is the world velocity for models that follow the particle's motion. */
void __stdcall particle_on_model_draw(
	s_particle_datum const *particle, s_particle_input_cache *inputs, point3f const *position,
	vector3f const *direction, real scale, color4f const *color, s_draw_mesh_context const *context);

#endif
