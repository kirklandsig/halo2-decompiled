// @flags /O2 /Gr
// Runs the actions that a unit has under way, once a tick. unit_request_dispatch.cpp starts them
// and maps each request type (unit_request_dispatch.h) to its handlers in unit_actions.cpp.
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "unit_request_ticks.h"

// Updates the unit's active requests and returns whether any update returns true.
// Each handler can change which requests run next. A false return clears the bit without calling finished.
// Requests without an update keep their bit and do not count in the result.
// @retail 0xe6830
bool __stdcall unit_action_advance_active_requests(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	bool still_updating = false;
	for (long type = 0; type < k_unit_request_count; type++)
	{
		dword mask = 1UL << (type & k_unit_request_bit_mask);
		if (actions->active[type >> k_unit_request_word_shift] & mask)
		{
			t_unit_request_update_proc update = g_unit_request_definition_table[type]->update;
			if (update)
			{
				if (update(unit_index, type))
					still_updating = true;
				else
				{
					// A local holds the active word's byte offset to match the original's code.
					long byte_offset = (type >> k_unit_request_word_shift) * sizeof(dword);
					*(dword *)(byte_offset + (byte *)actions->active) &= ~mask;
				}
			}
		}
	}
	return still_updating;
}
