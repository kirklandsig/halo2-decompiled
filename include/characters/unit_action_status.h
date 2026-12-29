/* Checks whether a unit has a particular action in progress. A unit can have several actions
   under way at once, including a reload in either hand. */

#ifndef UNIT_ACTION_STATUS_H
#define UNIT_ACTION_STATUS_H

/* Tells whether the unit has the given action in progress. The unit must exist. action_type is
   an e_unit_request_type from unit_request_dispatch.h, in the range 0 through 59. */
bool __fastcall unit_action_active(long unit_index, long action_type);

#endif
