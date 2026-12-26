/* The menus use a single progress indicator for matchmaking and the start of a match. */

#ifndef NETWORK_SESSION_MANAGER_STAGE_H
#define NETWORK_SESSION_MANAGER_STAGE_H

/* Returns an e_matchmaking_step, or none outside matchmaking. */
long __fastcall network_session_manager_matchmaking_stage(void);

#endif
