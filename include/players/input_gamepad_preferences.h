/* Default controls, inverted pitch in flight and the effect of a gamepad change on movie playback. */

#ifndef INPUT_GAMEPAD_PREFERENCES_H
#define INPUT_GAMEPAD_PREFERENCES_H

#include "base_definitions.h"

struct s_gamepad_preferences;

/* Sets the default buttons, movement on the left stick and aim on the right. Full stick travel gives
   120 degrees per second horizontally and 60 vertically. Both pitch inversion options start off. */
void __fastcall input_preferences_set_defaults(s_gamepad_preferences *preferences);

/* Records the first gamepad insertion and ends eligible movies on a gamepad change.
   device_changes has a bit for each port: removals in bits 0 through 3, insertions in bits 12 through 15.
   It ignores changes until gamepad preferences are initialized. Either the latest grace
   timer reset or the first insertion must be at least two seconds ago. Movies allowed
   during map copying and those that ignore gamepad changes keep playing. */
void __fastcall input_on_gamepad_change(dword device_changes);

/* True when the controller's player can steer a hover or flight vehicle from the current seat.
   NONE gives false. */
bool __fastcall input_is_using_flight_controls(long controller_index);

#endif
