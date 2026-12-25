/* Advancing a unit's active requests by one tick. */

#ifndef UNIT_REQUEST_TICKS_H
#define UNIT_REQUEST_TICKS_H

/* Updates each active action and clears those whose update handler returns false. Returns whether any goes
   on. Actions without an update handler stay active here and do not count. */
bool __stdcall unit_action_advance_active_requests(long unit_index);

#endif
