// @flags /O2 /Gr
#include "globals.h"
#include "unit_record.h"
#include "unit_request_ticks.h"
#include "unit_grenade_state.h"

// An animated throw stays released until the animation ends or the throw is interrupted.
// Failed creation also counts as released. An immediate throw skips the animation and can stay released indefinitely.
// @retail 0xe70e0
long unit_action_get_grenade_state(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	return UNIT_ACTIONS_GET(unit)->grenade_state_code;
}
