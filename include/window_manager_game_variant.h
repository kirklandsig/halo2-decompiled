/* The matchmaking hopper chosen in the menus, as the window manager remembers it. */

#ifndef WINDOW_MANAGER_GAME_VARIANT_H
#define WINDOW_MANAGER_GAME_VARIANT_H

/* Returns the chosen hopper's index, or NONE if the selection is unset or cleared. */
long __fastcall window_manager_get_game_variant_index();

#endif
