// @flags /O2 /Ob1 /arch:SSE /Gr

#include "base_definitions.h"
#include "effect_beam_render.h"
#include "effect_beam_shader.h"

/* The end of one entry of g_effect_beam_queue and the start of the next, seen from the entry's offset
   0x18: volume is the progress value of the beam. */
struct s_effect_beam_progress_view
{
	dword unknown00;
	real progress;
	byte unknown08[0x18];
};

/* effect_beam_render.cpp stores up to 64 beams for the current view. */
struct s_effect_beam_render_entry;

/* The callback that gives shaders their inputs from a queued effect beam; render_world_view installs it.
   track is the beam's index in the queue. For the input name 0x3000577 it returns the beam's progress, for
   others 0. */
// @retail 0x156b30
real __stdcall effect_beam_on_shader_input(long beam_index, long type)
{
	real result = 0.0f;

	if (type == 0x3000577)
		result = ((s_effect_beam_progress_view *)((byte *)g_effect_beam_queue + 0x18))[beam_index].progress;
	return result;
}
