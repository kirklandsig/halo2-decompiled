// @flags /O2 /Gr
// Reports a unit's grenade throw progress for the motion sensor and command scripts.
#include "globals.h"
#include "unit_record.h"
#include "unit_request_ticks.h"
#include "unit_grenade_state.h"

// Returns the unit's e_grenade_throw_state (unit_request_ticks.h) for the motion sensor and command scripts:
// idle, waiting to create the grenade, in hand, or released. Failed grenade creation counts as release.
// An animated throw stays released until the animation ends or the throw is interrupted.
// An immediate throw can stay released indefinitely.
// @retail 0xe70e0
long unit_action_get_grenade_state(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	return UNIT_ACTIONS_GET(unit)->grenade_state;
}
