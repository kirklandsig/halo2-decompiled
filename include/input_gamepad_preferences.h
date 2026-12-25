/* Local players start with a common gamepad layout and can invert pitch separately for flight. */

#ifndef INPUT_GAMEPAD_PREFERENCES_H
#define INPUT_GAMEPAD_PREFERENCES_H

#include "base_definitions.h"

struct s_gamepad_preferences;

/* The left stick moves the player and the right stick aims. */
void __fastcall input_preferences_set_defaults(s_gamepad_preferences *preferences);

/* Ends the movie that plays when a gamepad comes or goes, but not within the first two seconds. */
void __fastcall input_on_gamepad_change(dword device_changes);

/* Tells whether a local player steers a vehicle that flies. */
bool __fastcall input_is_using_flight_controls(long local_player_index);

#endif
