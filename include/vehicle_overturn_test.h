/* Players can try to flip an overturned vehicle upright instead of entering it. */

#ifndef VEHICLE_OVERTURN_TEST_H
#define VEHICLE_OVERTURN_TEST_H

/* True when the up axis falls below the minimum angle above horizontal in the player control settings. */
__declspec(noinline) bool __fastcall vehicle_is_overturned(long object_index);

#endif
