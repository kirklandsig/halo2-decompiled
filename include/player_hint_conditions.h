/* The conditions of the 32 control hints: when each may be shown to a local player, and when the player
   has done what it asks for. */

#ifndef PLAYER_HINT_CONDITIONS_H
#define PLAYER_HINT_CONDITIONS_H

/* Tests whether the hint applies to the local player's unit. */
bool __fastcall player_hint_can_start(long local_index, long type);

/* Tests the player's action or recent events against the hint goal. A successful kill test clears its
   timer. A successful test for hint 0, 1 or 31 clears only that hint's pending script request. */
bool __fastcall player_hint_has_met_goal(long local_index, long type);

#endif
