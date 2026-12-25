/* The party host collects levels and ratings for the selected hopper and checks that every machine has its
   maps. */

#ifndef MATCHMAKING_PLAYER_LEVELS_H
#define MATCHMAKING_PLAYER_LEVELS_H

class c_session_state_matchmaking;

/* A missing level or rating delays the search. A change to the roster or a failed map check ends it. The
   host also stops matchmaking if no player has a level once all the ratings are in. */
void __fastcall matchmaking_update_player_levels(c_session_state_matchmaking *state);

#endif
