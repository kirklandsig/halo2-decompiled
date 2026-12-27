/* Declares the startup callback that reserves game state memory for the local players' controls
   (g_player_control_globals in globals.h). */

#ifndef PLAYER_CONTROL_ALLOCATION_H
#define PLAYER_CONTROL_ALLOCATION_H

/* Reserves the control state in the game state's memory and marks it unused until
   player_control_reset_users sets it up for a map. */
void player_control_allocate_globals(void);

#endif
