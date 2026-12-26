/* Puts a device at a position at once: for scripts, for values from the network, and for machines that a
   melee hit opens. */

#ifndef DEVICE_POSITION_SNAP_H
#define DEVICE_POSITION_SNAP_H

#include "base_definitions.h"

/* Snaps the position group to a value clamped to [0, 1]. Even without a group, the device wakes and gets
   flag 0x80 so its next update can run without a change in position. */
void __fastcall device_snap_position(long device_index, real target_position);

#endif
