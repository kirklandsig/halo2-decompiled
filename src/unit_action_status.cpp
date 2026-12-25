// @flags /O2 /Gr
/* Tests whether a unit has an action under way, such as entering a vehicle. unit_request_dispatch.cpp
   dispatches requests to the action handlers and unit_request_ticks.cpp updates active actions. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_action_status.h"

/* the start of a unit's action state: one bit for each action type that is active */
struct s_unit_actions
{
	long unknown00;
	dword active[2];
};

/* the part of an object header (12 bytes) read here */
struct s_unit_action_object_header
{
	byte unknown00[8];
	void *object;
};

/* the part of a unit read here: the size of its action state and its offset from the start of the unit */
struct s_unit_actions_view
{
	byte unknown000[0x344];
	short actions_size;
	short actions_offset;
};

/* The action type is an index into g_unit_request_definition_table, 0 to 59. The unit must exist. */
// @retail 0xe6fe0
bool unit_action_active(long unit_index, long action_type)
{
	s_unit_actions_view *unit = (s_unit_actions_view *)((s_unit_action_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	s_unit_actions *actions = (s_unit_actions *)((byte *)unit + unit->actions_offset);

	return (actions->active[action_type >> 5] & (1 << (action_type & 31))) != 0;
}
