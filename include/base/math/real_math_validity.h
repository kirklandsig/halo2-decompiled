/* Checks that vectors and player controls have sound values, for example when they come from the network.
   Also limits the length of a vector. */

#ifndef REAL_MATH_VALIDITY_H
#define REAL_MATH_VALIDITY_H

#include "base_definitions.h"

union vector3f;
struct s_player_input_state;

bool __fastcall vector3f_is_finite(vector3f const *vector);

/* Shortens a longer vector to maximum and returns true. Otherwise leaves it alone and returns false. */
bool __stdcall vector3f_limit_length(vector3f *vector, real maximum);

/* Tells whether the start of s_simulation_control_packet through zoom_level is valid. Returns false for null input.
   Yaw spans 0 to one turn and pitch a quarter turn either way, in radians.
   Movement must be in [-1, 1] on each axis and only the low four button bits may be set.
   Zoom and weapon slots must be NONE or 0 to 3. The hands cannot select the same occupied slot.
   The two-bit zoom field in a network message can supply only NONE or 0 to 2. */
bool __fastcall player_input_state_is_valid(s_player_input_state const *state);

#endif
