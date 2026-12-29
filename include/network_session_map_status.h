/* Track this machine's progress loading the selected map and refresh local player levels and ratings.
   Use the party's map and playlist for a regular game and the match's from matchmaking through
   post-match. That playlist selects the displayed level. The party's playlist always selects
   the level and rating used for matchmaking. */

#ifndef NETWORK_SESSION_MAP_STATUS_H
#define NETWORK_SESSION_MAP_STATUS_H

/* Update this machine's map load status and refresh the local players' levels and ratings.
   The status covers the selected map alone. Progress runs from 0 to 100 and includes its dependencies.
   A missing map stays at none on the tick that requests it. Three failed copies give failed status.
   A running game on this map counts as complete. Without a live session, clear the status, progress
   and display playlist. */
void __fastcall network_session_interface_update_map_status(void);

#endif
