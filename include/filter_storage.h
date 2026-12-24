/* The state of the screen transition (screen_transition_start and screen_transition_render in
   render_lights_shadows_sky.cpp). */

#ifndef FILTER_STORAGE_H
#define FILTER_STORAGE_H
#include "base_definitions.h"
union s_transition_scalar
{
	real value;
	long bits;
};
/* changed is set while a transition runs, active only until its first frame is drawn. index is 0 or the
   address of a progress value clamped to the range 0 to 1. In game seconds, start records the start time
   and elapsed records when progress first exceeds 0.15 (0 until then). With index zero, progress stays
   at zero unless output gives a positive duration in seconds. */
struct s_transition_state
{
	union
	{
		long flags;
		struct { bool active; bool changed; word unknown02; };
	};
	long index;
	long unknown08;
	s_transition_scalar start;
	s_transition_scalar elapsed;
	s_transition_scalar output;
};
struct s_filter_storage { s_transition_state state; };
extern s_filter_storage g_filter_storage;
typedef char assert_filter_size[(sizeof(s_filter_storage) == 0x18) ? 1 : -1];
#endif
