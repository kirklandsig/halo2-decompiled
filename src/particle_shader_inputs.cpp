// Answers what a shader asks about the particle system that is being drawn.

#include "base_definitions.h"
#include "effects.h"
#include "string_handles.h"
#include "particle_shader_inputs.h"

// @flags /O2 /arch:SSE /Gr /GL-

/* Returns the input a shader asks for by its string id: the system's normalized age or one of its two random
   numbers, and 0 for any other. g_particle_sprite_shader_context and g_particle_model_shader_context hold it
   as a callback. */
// @retail 0x173c30
real __stdcall particle_system_get_shader_input(s_particle_system_datum const *particle_system, long key)
{
	real result = 0.0f;

	switch (key)
	{
	case _shader_input_system_age:
		result = particle_system->normalized_age;
		break;
	case _shader_input_system_random_0:
		result = particle_system->random[0];
		break;
	case _shader_input_system_random_1:
		result = particle_system->random[1];
		break;
	}
	return result;
}
