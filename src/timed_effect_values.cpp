// @flags /O2 /arch:SSE /Gr
/* TIMED_EFFECT_VALUES.CPP: starts a timed effect value moving toward a new value
   (an outside function lane A's script functions need) */

#include "base_definitions.h"
#include "globals.h"
#include "timed_effect.h"

real timed_effect_get_value(long index);

/* moves timed value index from its current value to value over duration
   seconds */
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
