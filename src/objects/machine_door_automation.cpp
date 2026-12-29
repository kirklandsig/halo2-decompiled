// @flags /O2 /Ob1 /Gr
// Scripts switch automatic opening and closing on or off for each door.
// For the proximity test, see machine_tick in machine_object_type.cpp.
// If the door is asleep, either setter wakes it and its parents so the new settings take effect.

#include "machine_object_type.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "layout_checks.h"
#include "machine_door_automation.h"
#include "object_queries.h"
#include "simulation_entity_create.h"

struct s_machine_flags_view
{
	byte unknown000[0x1cc];
	dword flags;
};
CHECK_OFFSET(s_machine_flags_view, flags, 0x1cc);

// Sets whether nearby units can trigger the door to open.
// An automatic door checks for nearby units every fourth tick except on distributed clients.
// @retail 0x107590
void machine_door_set_automatic_opening(long device_index, bool enabled)
{
	s_machine_flags_view *machine = (s_machine_flags_view *)object_try_get(device_index, k_object_machine_flag);
	if (machine)
	{
		if (!enabled)
			machine->flags |= k_machine_not_automatic_flag;
		else
			machine->flags &= ~k_machine_not_automatic_flag;
		object_wake_with_parents(device_index);
	}
}

// Enables or disables automatic closing after the door opens fully.
// The door uses the delay in its definition. Distributed clients leave the close timer to the host.
// @retail 0x1075e0
void machine_door_set_automatic_closing(long device_index, bool enabled)
{
	s_machine_flags_view *machine = (s_machine_flags_view *)object_try_get(device_index, k_object_machine_flag);
	if (machine)
	{
		if (!enabled)
			machine->flags |= k_machine_never_closes_flag;
		else
			machine->flags &= ~k_machine_never_closes_flag;
		object_wake_with_parents(device_index);
	}
}
