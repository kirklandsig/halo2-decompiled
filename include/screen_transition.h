/* The campaign loading screen drives the transition with its loading bar.
   Without an external progress value, the renderer uses game time if the duration is positive. */

#ifndef SCREEN_TRANSITION_H
#define SCREEN_TRANSITION_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The transition and its smoothing filter keep times and progress as single precision values. */
union s_transition_scalar
{
	real value;
	long bits;
};

/* screen_transition_start sets both flags. Drawing clears first_frame after one frame.
   An external progress value of 1 leaves the transition running until reset. */
struct s_transition_state
{
	union
	{
		long flags;
		struct
		{
			bool first_frame;
			bool running; /* Set throughout the transition. */
			word unknown02;
		};
	};
	long progress_address; /* Zero uses the duration. The renderer clamps external progress to 0 through 1. */
	long unknown08;
	s_transition_scalar start; /* Game time in seconds at the start. */
	s_transition_scalar threshold_time; /* Game seconds at first progress above 0.15, zero until then. */
	s_transition_scalar duration; /* Seconds. screen_transition_start sets this to zero, giving no timed progress. */
};

/* Shared by the renderer and the menus that wait for the transition to finish. */
struct s_screen_transition
{
	s_transition_state state;
};
CHECK_SIZE(s_screen_transition, 0x18);

extern s_screen_transition g_screen_transition;

#endif
