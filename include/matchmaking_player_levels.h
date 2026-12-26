/* The party host collects levels and ratings for the selected hopper and checks that every machine has its
   maps. */

#ifndef MATCHMAKING_PLAYER_LEVELS_H
#define MATCHMAKING_PLAYER_LEVELS_H

class c_session_state_matchmaking;

/* Waits for non-guests to report a level and rating for this hopper, then computes the level range and average.
   A roster change, missing maps or no rated players ends matchmaking. */
void __fastcall matchmaking_update_player_levels(c_session_state_matchmaking *state);

#endif
