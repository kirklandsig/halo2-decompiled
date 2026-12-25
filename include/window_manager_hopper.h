/* The matchmaking hopper chosen in the menus, as the window manager remembers it. */

#ifndef WINDOW_MANAGER_HOPPER_H
#define WINDOW_MANAGER_HOPPER_H

/* Returns the chosen hopper's index, or NONE if the selection is unset or cleared. */
long __fastcall window_manager_get_hopper_index();

#endif
