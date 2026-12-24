// @flags /O2 /arch:SSE /Ob1 /Gr
/* Puts a device at a position at once: for scripts, for values from the network, and for machines that a
   melee hit opens. It is in a file of its own to match the original's code. */

#include "base_definitions.h"
#include "globals.h"

/* a device (the object data, as in devices.cpp); power_group_index is the group of its position */
struct s_device_position_view
{
	byte unknown000[0x12c];
	dword flags;
	byte unknown130[0x13c - 0x130];
	long power_group_index;
};

struct s_device_position_header
{
	byte unknown00[8];
	s_device_position_view *device;
};

void object_wake_with_parents(long object_index);
void device_group_snap_value(long group_index, real value);

// Snaps the position group to a value clamped to [0, 1]. Even without a group, the device wakes and
// gets flag 0x80 so its next update can run without a change in position.
// @retail 0x107370
void device_snap_position(long device_index, real value)
{
	if (device_index != NONE)
	{
		s_device_position_view *device = ((s_device_position_header *)g_object_headers->data)[device_index & 0xffff].device;
		if (device->power_group_index != NONE)
			device_group_snap_value(device->power_group_index, value);
		device->flags |= 0x80;
		object_wake_with_parents(device_index);
	}
}
