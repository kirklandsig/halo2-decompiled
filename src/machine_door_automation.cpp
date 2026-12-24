// @flags /O2 /Ob1 /Gr
/* Scripts control a door's automatic responses through two flags that disable them.
   If the machine is asleep, either setter wakes it and its parents for updates. */

#include "base_definitions.h"
#include "globals.h"
#include "machine_door_automation.h"

struct s_machine_flags_view
{
	byte unknown000[0x1cc];
	dword flags;
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
void object_wake_with_parents(long object_index);

// Clearing bit 0 lets nearby units trigger the door. The door checks for them every fourth tick on the host.
// @retail 0x107590
void machine_door_set_automatic_opening(long device_index, bool flag)
{
	s_machine_flags_view *device = (s_machine_flags_view *)object_try_get(device_index, 0x80);
	if (device)
	{
		if (!flag)
			device->flags |= 1;
		else
			device->flags &= ~1;
		object_wake_with_parents(device_index);
	}
}

// Clearing bit 1 lets a fully open door close after the delay in its definition.
// @retail 0x1075e0
void machine_door_set_automatic_closing(long device_index, bool flag)
{
	s_machine_flags_view *device = (s_machine_flags_view *)object_try_get(device_index, 0x80);
	if (device)
	{
		if (!flag)
			device->flags |= 2;
		else
			device->flags &= ~2;
		object_wake_with_parents(device_index);
	}
}