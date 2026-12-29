/* Tests whether a control hint can start and whether the local player has met its goal.
   A hint can require the player to meet its goal more than once before it is complete.
   The type is an e_player_hint from player_hint_state.h. Both tests return false if the
   local player has no unit. */

#ifndef PLAYER_HINT_CONDITIONS_H
#define PLAYER_HINT_CONDITIONS_H

/* Returns true if the hint can start for this player. Checks the definition, game mode
   and conditions for the hint. Preparing a new look, movement or zoom hint can reset
   the starting point for its goal. */
bool __fastcall player_hint_can_start(long local_index, long type);

/* Returns true if the player has met the hint's goal. Tests input and recent events even
   before the text appears. A look, movement or zoom hold goal can be met only while its
   hint is current. The first test of such a goal records its starting values and returns
   false. Each later zoom hold test counts one tick while zoomed in. A successful kill test
   clears its timer. Meeting a scripted goal clears only its own pending request. */
bool __fastcall player_hint_has_met_goal(long local_index, long type);

#endif
