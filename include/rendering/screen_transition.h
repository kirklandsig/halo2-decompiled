/* The animated picture of the campaign loading screen, which drives it with its loading bar.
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

/* What the renderer keeps between frames: whether the transition is running, when it started and where its
   progress comes from. screen_transition_start, declared in render_lights_shadows_sky.h, sets both flags.
   Drawing clears first_frame after one frame.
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
	long progress_address; /* Address of a real giving external progress, clamped to 0 through 1. Zero uses the duration. */
	long unknown08;
	s_transition_scalar start; /* Game time in seconds at the start. */
	/* Game time in seconds when smoothed progress first exceeds 0.15, zero until then. The turning layers of the
	   picture start to spin at this time. */
	s_transition_scalar threshold_time;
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
