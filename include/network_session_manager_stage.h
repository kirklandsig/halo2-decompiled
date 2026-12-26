/* The menus use a single progress indicator for matchmaking and the start of a match. */

#ifndef NETWORK_SESSION_MANAGER_STAGE_H
#define NETWORK_SESSION_MANAGER_STAGE_H

/* Return an e_matchmaking_step during matchmaking, _matchmaking_step_starting during match startup and
   _matchmaking_step_none outside those states. */
long __fastcall network_session_manager_matchmaking_stage(void);

#endif
