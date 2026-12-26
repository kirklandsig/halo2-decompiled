/* Network streams retire old sequence numbers from a circular buffer. */

#ifndef SEQUENCE_WINDOW_AND_FALLOFF_H
#define SEQUENCE_WINDOW_AND_FALLOFF_H

#include "base_definitions.h"

struct s_sequence_window;

/* Retires entries through sequence, inclusive. If the advance exceeds the number of entries, only the
   lower bound moves. The buffer keeps its head and count. */
void __fastcall sequence_window_advance_to(s_sequence_window *window, long sequence);

// Weigh the angle in radians and the range independently.
real __fastcall aim_assist_get_falloff(real angle, real maximum_angle, real distance, real maximum_distance);

#endif
