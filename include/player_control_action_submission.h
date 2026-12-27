/* Sampling all occupied local user slots and submitting their actions to the simulation. */

#ifndef PLAYER_CONTROL_ACTION_SUBMISSION_H
#define PLAYER_CONTROL_ACTION_SUBMISSION_H

#include "base_definitions.h"

/* Builds one action for each occupied local user slot and submits them to the simulation world.
   Builds the actions before checking for a halt, and skips submission if halted or the world is unused.
   Each bit of the submitted mask selects the action at the same local user slot.
   frame_seconds is real time and elapsed_seconds follows game speed. */
void __stdcall player_control_submit_local_actions(real frame_seconds, real elapsed_seconds);

#endif
