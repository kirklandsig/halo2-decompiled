// @flags /O2 /Ob1 /arch:SSE /Gr

#include "base_definitions.h"
#include "effect_beam_render.h"
#include "effect_beam_shader.h"
#include "string_handles.h"

// Gives a beam's shader the value of one of its inputs. For the system age this is the elapsed fraction of
// the effect event that queued the beam. Other inputs get zero.
// render_world_view installs this callback for queued effect beams.
// @retail 0x156b30
real __stdcall effect_beam_on_shader_input(long beam_index, long input_name)
{
	real result = 0.0f;

	if (input_name == _shader_input_system_age)
		result = g_effect_beam_queue[beam_index].progress;
	return result;
}
