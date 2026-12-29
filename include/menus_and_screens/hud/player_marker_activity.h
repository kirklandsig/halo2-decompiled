/* The marker over a player's head, which reports an activity such as firing or a hit for a moment, and the name of
   the player that somebody aims at, which fades in and out. */

#ifndef PLAYER_MARKER_ACTIVITY_H
#define PLAYER_MARKER_ACTIVITY_H

#include "base_definitions.h"

/* Counts down the activity and the death marker of the player by one tick. All machines count down the death
   marker. The queued activity takes over for half a second when the current one expires, except on distributed
   clients, which are machines that leave the rules of a network game to the host. The host sends them the changes. */
void __fastcall player_marker_update(long player_index);

/* Fades in the name of the player under the aim in a quarter of a second.
   Switching targets fades out the old name at the same rate before the new one appears.
   Looking away fades the name out in a second. */
void __fastcall player_name_update_target_fade(long player_index);

/* Shows an activity on a player's marker for half a second or queues it behind the current one, except on
   distributed clients. A third distinct activity brings the queued one forward unless the current one is a hit, and
   is queued itself. activity is an e_marker_activity (player_hud_markers.h). k_no_marker_activity clears the
   current activity and the queue. */
void __fastcall player_marker_set_activity(long player_index, char activity);

#endif
