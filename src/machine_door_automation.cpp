// @flags /O2 /Ob1 /Gr
/* MACHINE_DOOR_AUTOMATION.CPP: device flag setters of the script functions */

#include "base_definitions.h"
#include "globals.h"
#include "machine_door_automation.h"

/* the devices (a local view of the object data) */
struct s_machine_flags_view
{
	byte unknown000[0x1cc];
	dword flags;
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
void object_wake_with_parents(long object_index);

// Sets whether a door opens by itself when someone comes near.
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

// Sets whether an open door closes by itself after its time.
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