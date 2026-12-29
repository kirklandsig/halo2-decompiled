/* The lobby reads the session manager's current state to decide which actions are available. */

#ifndef NETWORK_SESSION_MANAGER_STATE_H
#define NETWORK_SESSION_MANAGER_STATE_H

#include "base_definitions.h"

/* Return the current e_session_manager_state, or _session_manager_state_none before initialization. */
dword __fastcall network_session_manager_current_state(void);

#endif
