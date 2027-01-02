/* The marker over a player's head, which reports an activity such as firing or a hit for a moment, and the name of
   the player that somebody aims at, which fades in and out. */

#ifndef PLAYER_MARKER_ACTIVITY_H
#define PLAYER_MARKER_ACTIVITY_H

#include "base_definitions.h"

/* Counts down the player's death marker by one tick on every machine. Distributed clients
   receive activity changes from the host. Other machines count down the activity.
   When it expires, the queued activity takes over for half a second. */
void __fastcall player_marker_update(long player_index);

/* Fades in the target player's name in about a quarter second.
   Switching targets fades out the old name at the same rate before the new one appears.
   Looking away fades it out in about a second. */
void __fastcall player_name_update_target_fade(long player_index);

/* Shows an activity on a player's marker for half a second or queues it behind the current one, except on
   distributed clients. A third distinct activity brings the queued one forward unless the current one is a hit, and
   is queued itself. activity is an e_marker_activity (player_hud_markers.h). k_no_marker_activity clears the
   current activity and the queue. */
void __fastcall player_marker_set_activity(long player_index, char activity);

#endif
