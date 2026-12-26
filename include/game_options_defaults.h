/* The options of a game: their default values, and putting them into effect when a map begins. */

#ifndef GAME_OPTIONS_DEFAULTS_H
#define GAME_OPTIONS_DEFAULTS_H

struct s_game_options;

/* Copies the options and seeds the shared random sequence. Validates or resets the variant in multiplayer
   and in any other game with a nonzero engine index.
   Cancels the revert and finish countdowns. Clears the focus and resets the ragdoll count. */
void __fastcall game_options_apply(s_game_options const *options);

/* Starts with a local campaign on Normal, no map or campaign selected, a fresh random ID and a fixed seed.
   The tick rate is half the display refresh rate, or 30 ticks per second if the rate is unavailable. */
void __fastcall game_options_set_defaults(s_game_options *options);

#endif
