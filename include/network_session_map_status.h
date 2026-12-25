/* The session interface reports how far this machine has loaded the selected map. */

#ifndef NETWORK_SESSION_MAP_STATUS_H
#define NETWORK_SESSION_MAP_STATUS_H

/* Status 4 means the game is already running on this map. Otherwise the status is 1 after three failed
   copy attempts, 2 for a queued or ongoing copy and 3 for an open map. A missing map stays at 0 on the
   tick that requests it. */
void __fastcall network_session_interface_update_map_status(void);

#endif
