/* The menus use a single progress indicator for matchmaking and the start of a match. */

#ifndef NETWORK_SESSION_MANAGER_STAGE_H
#define NETWORK_SESSION_MANAGER_STAGE_H

/* Return the current matchmaking step, _matchmaking_step_starting during match startup and
   _matchmaking_step_none outside those states. */
long __fastcall network_session_manager_matchmaking_stage(void);

#endif
