// @flags /O2 /arch:SSE /Gr
/* Starts the movement of one of the 32 timed effect values that scripts animate. The present value is read
   with timed_effect_get_value. */

#include "base_definitions.h"
#include "globals.h"
#include "timed_effect.h"
#include "timed_effect_values.h"
#include "render_filters_and_visibility.h"

/* Moves a timed value from where it is now to a new value over duration seconds. With a duration of 0 the
   start value is set as well, because timed_effect_get_value uses it when the times are equal.
   The reader clamps the result to the range 0 to 1. */
// @retail 0x204f0
void timed_effect_value_start(long index, real value, real duration)
{
	s_timed_effect_globals *globals = g_timed_effect_globals;

	if (globals && index >= 0 && index < 32)
	{
		globals->values[index][0] = duration == 0.0f ? value : timed_effect_get_value(index);
		globals->times[index][0] = (real)g_frame_parameters.time;
		globals->values[index][1] = value;
		globals->times[index][1] = (real)(duration + g_frame_parameters.time);
	}
}
