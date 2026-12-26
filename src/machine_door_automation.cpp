// @flags /O2 /Ob1 /Gr
// A script can change a sleeping door. Wake it and its parents so the new settings take effect.

#include "object_kinds.h"
#include "base_definitions.h"
#include "layout_checks.h"
#include "machine_door_automation.h"
#include "object_queries.h"
#include "simulation_entity_create.h"

#define k_machine_not_automatic_flag 1
#define k_machine_never_closes_flag 2

struct s_machine_flags_view
{
	byte unknown000[0x1cc];
	dword flags;
};
CHECK_OFFSET(s_machine_flags_view, flags, 0x1cc);

// An automatic door checks for nearby units every fourth tick on the host.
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

// An automatic door starts counting down to closing only when fully open.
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
