// @flags /O2 /Ob1 /arch:SSE /Gr

#include "base_definitions.h"
#include "effect_beam_render.h"
#include "effect_beam_shader.h"
#include "string_handles.h"

/* The callback that gives shaders their inputs from a queued effect beam; render_world_view installs it.
   Only the beam's progress has a name. */
// @retail 0x156b30
real __stdcall effect_beam_on_shader_input(long beam_index, long name)
{
	real result = 0.0f;

	if (name == _shader_input_system_age)
		result = g_effect_beam_queue[beam_index].progress;
	return result;
}
