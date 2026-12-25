// @flags /O2 /Ob1 /Gr
/* Scripts control a door's automatic responses through two flags that disable them.
   If the machine is asleep, either setter wakes it and its parents for updates. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "machine_door_automation.h"
#include "object_queries.h"
#include "simulation_entity_create.h"

struct s_machine_flags_view
{
	byte unknown000[0x1cc];
	dword flags;
};

// Clearing bit 0 lets nearby units trigger the door. The door checks for them every fourth tick on the host.
// @retail 0x107590
void machine_door_set_automatic_opening(long device_index, bool flag)
{
	s_machine_flags_view *device = (s_machine_flags_view *)object_try_get(device_index, k_object_machine_flag);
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
	s_machine_flags_view *device = (s_machine_flags_view *)object_try_get(device_index, k_object_machine_flag);
	if (device)
	{
		if (!flag)
			device->flags |= 2;
		else
			device->flags &= ~2;
		object_wake_with_parents(device_index);
	}
}