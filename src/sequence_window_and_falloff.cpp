// @flags /O2 /Ob1 /arch:SSE /Gr
/* SEQUENCE_WINDOW_AND_FALLOFF.CPP: the out-of-line sequence window advance, and a
   two-term falloff */

#include "base_definitions.h"

/* a window over a range of sequence numbers (network_streams.cpp, which
   inlines the other window operations) */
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

// Moves the start of a sequence window forward to a number and drops the entries before it.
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

/* 1 up to half of maximum, falling linearly to 0 at maximum */
static inline real falloff(real value, real maximum)
{
	real minimum = maximum * 0.5f;

	if (value >= maximum)
		return 0.0f;
	if (minimum >= value)
		return 1.0f;
	return (maximum - value) / (maximum - minimum);
}

// Multiplies two weights that are 1 up to half of their maximum and fall evenly to 0 at the maximum.
// @retail 0x1a4870
inline real aim_assist_get_falloff(real distance, real maximum_distance, real angle, real maximum_angle)
{
	real distance_scale = falloff(distance, maximum_distance);

	return falloff(angle, maximum_angle) * distance_scale;
}
