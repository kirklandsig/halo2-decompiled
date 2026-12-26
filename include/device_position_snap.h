/* Scripts, network updates and melee hits can move a device straight to a new position. */

#ifndef DEVICE_POSITION_SNAP_H
#define DEVICE_POSITION_SNAP_H

#include "base_definitions.h"

/* Ignores NONE. Snaps the whole position group to a value clamped to [0, 1].
   Only the named device gets the forced update flag. It gets the flag and wakes with its
   parents even without a position group. */
void __fastcall device_snap_position(long device_index, real target_position);

#endif
