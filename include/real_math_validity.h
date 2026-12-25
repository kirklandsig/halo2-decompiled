/* Checks that numbers, vectors, angles, motion states and player inputs have sound values, for example
   when they come from the network. vector3f_limit_length shortens a vector instead. */

#ifndef REAL_MATH_VALIDITY_H
#define REAL_MATH_VALIDITY_H

#include "base_definitions.h"

union vector3f;
struct s_player_input_state;

bool __fastcall vector3f_is_finite(vector3f const *vector);
bool __stdcall vector3f_limit_length(vector3f *vector, real maximum);

/* Checks the angles, each movement component from -1 to 1 and that only the low four flags are set. */
bool __fastcall player_input_state_is_valid(s_player_input_state const *state);

#endif
