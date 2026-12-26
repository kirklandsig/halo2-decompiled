// @flags /O2 /Ob1 /arch:SSE /Gr

#include "base_definitions.h"
#include "effect_beam_render.h"
#include "effect_beam_shader.h"
#include "string_handles.h"

// The callback that render_world_view installs to supply shader inputs for queued effect beams.
// The shader's system age is the progress of the effect event that queued the beam. Other inputs return zero.
// @retail 0x156b30
real __stdcall effect_beam_on_shader_input(long beam_index, long input_name)
{
	real result = 0.0f;

	if (input_name == _shader_input_system_age)
		result = g_effect_beam_queue[beam_index].progress;
	return result;
}
