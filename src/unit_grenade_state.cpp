// @flags /O2 /Gr
#include "globals.h"
#include "unit_record.h"
#include "unit_request_ticks.h"
#include "unit_grenade_state.h"

// The released state lasts until the animation ends, even if no grenade could be made.
// @retail 0xe70e0
long unit_action_get_grenade_state(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	return UNIT_ACTIONS_GET(unit)->grenade_state_code;
}
