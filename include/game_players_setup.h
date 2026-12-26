/* Setting up the machines and players of a game from its options when a map starts. */

#ifndef GAME_PLAYERS_SETUP_H
#define GAME_PLAYERS_SETUP_H

/* Sets the machine list, creates every active player slot (including players who left) and loads hint profiles.
   A map restart keeps the players and skips setup. */
void __fastcall game_add_from_options(void);

#endif
