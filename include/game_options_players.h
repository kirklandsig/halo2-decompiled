/* The campaign carries the current players and machines into the next level. */

#ifndef GAME_OPTIONS_PLAYERS_H
#define GAME_OPTIONS_PLAYERS_H

struct s_game_options;

/* Copies the machines and rebuilds the roster in player pool order, including players who left.
   This clears all loadouts. players_save_loadouts then copies both loadouts by roster slot
   and updates the one for the current level by player ID. */
void __fastcall game_options_store_players(s_game_options *options);

#endif
