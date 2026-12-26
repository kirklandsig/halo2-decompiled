/* What the marker over a player's head shows for a moment (an activity such as damage), and the name of the
   player that somebody looks at, which fades in and out. */

#ifndef PLAYER_MARKER_ACTIVITY_H
#define PLAYER_MARKER_ACTIVITY_H

#include "base_definitions.h"

/* All machines count down the death marker. Except on distributed clients, the next activity
   takes over for half a second when the current one expires. The host sends waypoint changes. */
void __fastcall player_marker_update(long player_index);

/* Fades the target name in or switches names in quarter-second steps. Looking away fades it out in a second. */
void __fastcall player_name_update_target_fade(long player_index);

/* Shows an activity on a player's marker for half a second or queues it behind the current one, except on
   distributed clients. A third distinct activity brings the queued one forward unless the current one is damage, and
   is queued itself. State zero clears both. */
void __fastcall player_marker_set_activity(long player_index, char state);

#endif
