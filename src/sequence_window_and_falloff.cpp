// @flags /O2 /Ob1 /arch:SSE /Gr
/* Network streams retire old sequence numbers from a circular buffer.
   Aim assist scores targets by their range and angle from the line of aim. */

#include "base_definitions.h"

/* The head slot holds sequence number oldest + 1. The window includes newest,
   so equal bounds mean the window is empty. */
struct s_sequence_window
{
	bool valid;
	byte unknown01[3];
	long capacity;
	long newest;
	long oldest;
	long size;
	long head;
	long count;
};

// Retires entries through sequence, inclusive. If the advance exceeds the number of entries,
// only the lower bound moves. The buffer keeps its head and count.
// @retail 0x1a4840
void sequence_window_advance_to(s_sequence_window *window, long sequence)
{
	long advance = sequence - window->oldest;

	if (advance > 0)
	{
		if (window->count >= advance)
		{
			window->head = (window->head + advance) % window->size;
			window->count -= advance;
		}
		window->oldest = sequence;
	}
}

/* The weight stays at 1 through half the limit, then falls linearly to 0 at the limit. */
static inline real falloff(real value, real maximum)
{
	real minimum = maximum * 0.5f;

	if (value >= maximum)
		return 0.0f;
	if (minimum >= value)
		return 1.0f;
	return (maximum - value) / (maximum - minimum);
}

// Returns the product of the angle and range weights for an aiming candidate.
// @retail 0x1a4870
inline real aim_assist_get_falloff(real angle, real maximum_angle, real distance, real maximum_distance)
{
	real angle_scale = falloff(angle, maximum_angle);

	return falloff(distance, maximum_distance) * angle_scale;
}
