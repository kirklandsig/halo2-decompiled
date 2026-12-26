// @flags /O2 /Gr
#include "globals.h"
#include "unit_record.h"
#include "unit_request_ticks.h"
#include "unit_grenade_state.h"

// Tells the motion sensor and command scripts how far a unit's grenade throw has progressed.
// Failed grenade creation counts as release. An animated throw stays released until the animation ends
// or the throw is interrupted. An immediate throw can stay released indefinitely.
// @retail 0xe70e0
long unit_action_get_grenade_state(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	return UNIT_ACTIONS_GET(unit)->grenade_state_code;
}
