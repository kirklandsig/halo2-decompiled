/* Local players start with a common gamepad layout and can invert pitch separately for flight. */

#ifndef INPUT_GAMEPAD_PREFERENCES_H
#define INPUT_GAMEPAD_PREFERENCES_H

#include "base_definitions.h"

struct s_gamepad_preferences;

/* The default speeds match sensitivity 3. The left stick moves the player and the right stick aims. Each
   entry in button_map selects the physical button for one action. */
void __fastcall input_preferences_set_defaults(s_gamepad_preferences *preferences);

/* input_gamepad_state_initialize enables this movie check. */
void __fastcall input_on_gamepad_change(dword device_changes);

/* Flight inversion applies to vehicles of type 3 or 5 only when the seat allows steering (seat flag bit
   2). */
bool __fastcall input_is_using_flight_controls(long local_player_index);

#endif
