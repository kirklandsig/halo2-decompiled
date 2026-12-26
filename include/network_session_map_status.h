/* The lobby tracks the local map copy and refreshes each signed-in player's rating for the playlist. */

#ifndef NETWORK_SESSION_MAP_STATUS_H
#define NETWORK_SESSION_MAP_STATUS_H

/* Publish the copy status and progress percentage. A missing map stays at none on the tick that
   requests it. Three failed attempts end the wait. A running game on the selected map counts
   as complete. Without a live session, clear the status, progress and playlist selection. */
void __fastcall network_session_interface_update_map_status(void);

#endif
