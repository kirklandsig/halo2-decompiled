/* The menus use a single progress indicator for matchmaking and the start of a match. */

#ifndef NETWORK_SESSION_MANAGER_STAGE_H
#define NETWORK_SESSION_MANAGER_STAGE_H

/* Stages 1 through 3 cover searching, gathering players and joining. */
long __fastcall network_session_manager_matchmaking_stage(void);

#endif
