// @flags /O2 /arch:SSE /Gr
// Scripts animate these values independently of the effects that read them.

#include "base_definitions.h"
#include "timed_effect.h"
#include "timed_effect_values.h"
#include "render_filters_and_visibility.h"

enum
{
	_timed_effect_value_start = 0,
	_timed_effect_value_end = 1
};

// Start from the current interpolated value. For an instant change set both ends
// to the target because the reader uses the start when the times coincide.
// @retail 0x204f0
void timed_effect_value_start(long index, real target, real duration)
{
	s_timed_effect_globals *globals = g_timed_effect_globals;

	if (globals && index >= 0 && index < k_timed_effect_value_count)
	{
		globals->values[index][_timed_effect_value_start] = duration == 0.0f ? target : timed_effect_get_value(index);
		globals->times[index][_timed_effect_value_start] = (real)g_frame_parameters.time;
		globals->values[index][_timed_effect_value_end] = target;
		globals->times[index][_timed_effect_value_end] = (real)(duration + g_frame_parameters.time);
	}
}
