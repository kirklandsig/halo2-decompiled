/* Players can try to flip an overturned vehicle upright instead of entering it. */

#ifndef VEHICLE_OVERTURN_TEST_H
#define VEHICLE_OVERTURN_TEST_H

/* Tests whether a vehicle is tilted far enough to flip. */
__declspec(noinline) bool __fastcall vehicle_is_overturned(long object_index);

#endif
