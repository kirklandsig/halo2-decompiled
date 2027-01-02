/* Scripts, network updates and melee hits can move a device straight to a new position. */

#ifndef DEVICE_POSITION_SNAP_H
#define DEVICE_POSITION_SNAP_H

#include "base_definitions.h"

/* Snaps the whole position group to a value clamped to [0, 1]. Devices that use the same group
   for power also take the new power level immediately. Ignores a device_index of NONE.
   Only the named device gets the forced update flag, even without a position group.
   If asleep, it wakes with its parents. */
void __fastcall device_snap_position(long device_index, real target_position);

#endif
