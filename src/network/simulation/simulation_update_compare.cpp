// @flags /O2 /Ob1 /Gr
/* Compares player actions in two tick updates at the precision used to send them.
   In a synchronous game the host sends tick updates to the clients. The network message table registers
   message_synchronous_update_compare as the comparison for these updates. It calls this test. */

#include "base_definitions.h"
#include "network_message_types.h"
#include "simulation_view_records.h"
#include "simulation_event_dispatch_and_controls.h"

// Returns true if two updates have actions for the same players and each compared value differs by less than one
// step of its encoding. player_action_copy_if_close compares facing angles, movement, trigger pressures and
// targeting scores. It ignores the buttons and the other fields.
// With matching masks, each close action in the destination takes the compared values from the source. The first
// mismatch stops further comparisons and leaves earlier copies in place.
// @retail 0x88060
bool simulation_update_actions_are_close(void *source, void *destination)
{
	s_simulation_tick_controls *source_tick = (s_simulation_tick_controls *)source;
	s_simulation_tick_controls *destination_tick = (s_simulation_tick_controls *)destination;
	bool result = true;
	if (source_tick->player_mask == destination_tick->player_mask)
	{
		for (long i = 0; i < k_player_control_count; i++)
		{
			if (source_tick->player_mask & (1 << i))
				result = result && player_action_copy_if_close(&source_tick->actions[i], &destination_tick->actions[i]);
		}
	}
	else
	{
		result = false;
	}
	return result;
}
