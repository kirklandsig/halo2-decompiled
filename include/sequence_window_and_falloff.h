/* Network streams retire old sequence numbers from a circular buffer. */

#ifndef SEQUENCE_WINDOW_AND_FALLOFF_H
#define SEQUENCE_WINDOW_AND_FALLOFF_H

#include "base_definitions.h"

struct s_sequence_window;

/* Retires entries through sequence, inclusive. If the advance exceeds the number of entries, only the
   lower bound moves. The buffer keeps its head and count. */
void __fastcall sequence_window_advance_to(s_sequence_window *window, long sequence);

/* The score is the product of the angle and range weights. The caller aim_assist_candidate_score passes
   the angle and its limit in radians as distance and maximum_distance, followed by the range and its
   limit. */
real __fastcall aim_assist_get_falloff(real distance, real maximum_distance, real angle, real maximum_angle);

#endif
