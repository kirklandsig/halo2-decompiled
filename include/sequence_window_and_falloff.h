/* Network streams retire old sequence numbers from a circular buffer.
   Aim assist scores targets by distance and angle from the line of aim. */

#ifndef SEQUENCE_WINDOW_AND_FALLOFF_H
#define SEQUENCE_WINDOW_AND_FALLOFF_H

#include "base_definitions.h"

struct s_sequence_window;

/* Retires entries through sequence, inclusive. An already retired sequence does nothing.
   Advancing by more than the entry count moves only the lower bound, leaving head and count intact. */
void __fastcall sequence_window_advance_to(s_sequence_window *window, long sequence);

/* Returns the product of two weights, one for angle in radians and one for distance in world units.
   Each stays at 1 through half its positive limit, falls linearly to 0 at the limit and stays 0 beyond it.
   A zero limit gives zero weight even at zero angle or distance. */
real __fastcall aim_assist_get_falloff(real angle, real maximum_angle, real distance, real maximum_distance);

#endif
