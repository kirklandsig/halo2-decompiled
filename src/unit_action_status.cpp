// @flags /O2 /Gr
#include "globals.h"
#include "bit_vector.h"
#include "unit_record.h"
#include "unit_request_ticks.h"
#include "unit_action_status.h"

// An action stays active until it finishes, is interrupted or declines another tick.
// @retail 0xe6fe0
bool unit_action_active(long unit_index, long action_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	return bit_vector_test(actions->active, action_type);
}
