/* The campaign carries the current players and machines into the next level. */

#ifndef GAME_OPTIONS_PLAYERS_H
#define GAME_OPTIONS_PLAYERS_H

struct s_game_options;

/* Copies the running game's machines and players into the next level's options.
   Rebuilds the roster in player pool order, including players who left, and clears all loadouts.
   The caller then uses players_save_loadouts to copy both loadouts by roster slot
   and update the one for the current level by player ID. */
void __fastcall game_options_store_players(s_game_options *options);

#endif
