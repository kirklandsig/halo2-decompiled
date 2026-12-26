// @flags /O2 /arch:SSE /Ob1 /Gr
/* Scripts, network updates and melee hits on machines can move a whole position group instantly. It is in a file of
   its own to match the original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "device_position_snap.h"
#include "simulation_entity_create.h"
#include "devices.h"

#define k_device_force_update_flag 0x80

struct s_device_position_view
{
	byte unknown000[0x12c];
	dword flags;
	byte unknown130[0x13c - 0x130];
	long position_group_index;
};

// Snaps the position group to a value clamped to [0, 1], including power on devices using it for power.
// Only the named device gets the forced update flag here. It gets the flag and wakes even if it
// has no position group.
// @retail 0x107370
void device_snap_position(long device_index, real target_position)
{
	if (device_index != NONE)
	{
		s_device_position_view *device = (s_device_position_view *)OBJECT_DATUM_AT(device_index);
		if (device->position_group_index != NONE)
			device_group_snap_value(device->position_group_index, target_position);
		device->flags |= k_device_force_update_flag;
		object_wake_with_parents(device_index);
	}
}
