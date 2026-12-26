/* A unit can have several actions in progress, including a reload in either hand. */

#ifndef UNIT_ACTION_STATUS_H
#define UNIT_ACTION_STATUS_H

/* Test the action's active bit. The unit must exist. action_type is an e_unit_request_type
   from unit_request_dispatch.h, in the range 0 through 59. */
bool __fastcall unit_action_active(long unit_index, long action_type);

#endif
