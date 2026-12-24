// @flags /O2 /arch:SSE /Ob1 /Gr
/* DEVICE_POSITION_SNAP.CPP: the device power setter of the script functions.
   Retail calls it out of line from its three callers (device_apply_network_values, unit_apply_melee_damage and
   the script function hs_device_snap_position), so it sits in its own /Ob1 file apart
   from devices.cpp. */

#include "base_definitions.h"
#include "globals.h"

/* the devices (a local view of the object data, as in devices.cpp) */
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

// Puts a device and its group at a position at once (the fields named power) and wakes it.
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
