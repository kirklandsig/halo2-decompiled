/* Sampling all occupied local user slots and submitting their actions to the simulation. */

#ifndef PLAYER_CONTROL_ACTION_SUBMISSION_H
#define PLAYER_CONTROL_ACTION_SUBMISSION_H

#include "base_definitions.h"

/* Samples even while halted. Submits the actions and user mask only for a running world.
   frame_seconds is real time and elapsed_seconds follows game speed. */
void __stdcall player_control_submit_local_actions(real frame_seconds, real elapsed_seconds);

#endif
