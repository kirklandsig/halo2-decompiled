/* The options of a game: their default values, and putting them into effect when a map begins. */

#ifndef GAME_OPTIONS_DEFAULTS_H
#define GAME_OPTIONS_DEFAULTS_H

struct s_game_options;

/* Copies the options into the running game (g_current_game) and seeds the shared random sequence.
   Validates or resets the variant (the multiplayer rules) in multiplayer
   and in any other game with a nonzero engine index.
   Cancels the revert and finish countdowns. Resets the active ragdoll count.
   Clears the scripted focus that keeps extra regions of the map active. */
void __fastcall game_options_apply(s_game_options const *options);

/* Fills in the options with the defaults: a local campaign on Normal, no map or campaign selected, a fresh
   random game ID and a fixed seed.
   The tick rate is half the display refresh rate, or 30 ticks per second if the rate is unavailable. */
void __fastcall game_options_set_defaults(s_game_options *options);

#endif
