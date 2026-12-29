/* Setting up the machines and players of a game from its options when a map starts. */

#ifndef GAME_PLAYERS_SETUP_H
#define GAME_PLAYERS_SETUP_H

/* Sets the machine list, creates every active player slot (including players who left) and loads hint
   progress from local profiles. A map restart keeps the players and skips setup.
   If the simulation is initialized and is not loading a saved state, this function rebuilds the list
   that the simulation watcher uses to track players in the network session. */
void __fastcall game_add_players_from_options(void);

#endif
