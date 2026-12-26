/* Default controls, inverted pitch in flight and the effect of a gamepad change on movie playback. */

#ifndef INPUT_GAMEPAD_PREFERENCES_H
#define INPUT_GAMEPAD_PREFERENCES_H

#include "base_definitions.h"

struct s_gamepad_preferences;

/* Sets the default buttons and sensitivity, movement on the left stick and aim on the right.
   Both pitch inversion options start off. */
void __fastcall input_preferences_set_defaults(s_gamepad_preferences *preferences);

/* Once input is ready, records the first insertion. A change can end a movie two seconds after startup
   or the first insertion. Movies that allow map copying or ignore gamepad changes keep playing. */
void __fastcall input_on_gamepad_change(dword device_changes);

/* True for a controller assigned to a player in a steering seat on a flying vehicle. NONE gives false. */
bool __fastcall input_is_using_flight_controls(long local_player_index);

#endif
