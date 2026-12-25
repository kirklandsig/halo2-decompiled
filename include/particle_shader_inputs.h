/* Answers what a shader asks about the particle system that is being drawn. */

#ifndef PARTICLE_SHADER_INPUTS_H
#define PARTICLE_SHADER_INPUTS_H

#include "base_definitions.h"

struct s_particle_system_datum;

/* Returns the input a shader asks for by its string id: the system's age (0 to 1) or one of its two random
   numbers, and 0 for any other. g_particle_sprite_shader_context and g_particle_model_shader_context
   hold it as a callback. */
real __stdcall particle_system_get_shader_input(s_particle_system_datum const *particle_system, long key);

#endif
