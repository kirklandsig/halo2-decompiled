/* The options of a game: their default values, and putting them into effect when a map begins. */

#ifndef GAME_OPTIONS_DEFAULTS_H
#define GAME_OPTIONS_DEFAULTS_H

struct s_game_options;

/* Copies the options, seeds the random numbers shared by all machines and resets flags and counters. */
void __fastcall game_options_apply(s_game_options const *options);

/* Fills in the options of a campaign game at difficulty 1, without a network session and with no campaign
   or map chosen yet. */
void __fastcall game_options_set_defaults(s_game_options *options);

#endif
