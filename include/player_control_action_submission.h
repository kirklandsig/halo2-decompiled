/* Collects the actions of the local players once a frame and hands them to the running simulation. */

#ifndef PLAYER_CONTROL_ACTION_SUBMISSION_H
#define PLAYER_CONTROL_ACTION_SUBMISSION_H

#include "base_definitions.h"

/* Each mask bit marks a user with an action. */
void __stdcall player_control_submit_local_actions(real frame_seconds, real elapsed_seconds);

#endif
