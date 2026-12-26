/* Scripts, network updates and melee hits can move a device straight to a new position. */

#ifndef DEVICE_POSITION_SNAP_H
#define DEVICE_POSITION_SNAP_H

#include "base_definitions.h"

/* Ignores NONE. Snaps the position group to a value clamped to [0, 1]. Even without a group,
   wakes the device and its parents and forces a device update. */
void __fastcall device_snap_position(long device_index, real target_position);

#endif
