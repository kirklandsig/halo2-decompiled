/* The party host collects levels and ratings for the selected hopper (matchmaking playlist) and checks that every
   machine has its maps. */

#ifndef MATCHMAKING_PLAYER_LEVELS_H
#define MATCHMAKING_PLAYER_LEVELS_H

class c_session_state_matchmaking;

/* Waits for non-guests to report a level and rating for this hopper, then computes their level range and
   integer average. Even while ratings are pending, every machine must report that it has all the maps.
   A failed map check, a roster change or no rated players ends matchmaking. */
void __fastcall matchmaking_update_player_levels(c_session_state_matchmaking *state);

#endif
