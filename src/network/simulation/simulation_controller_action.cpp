// @flags /O2 /Ob1 /arch:SSE /Gr
/* Gets the action that the simulation applies for a player on a tick of a network game. */

#include "simulation_control.h"
#include "base_definitions.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include "simulation_view_records.h"
#include "network_message_types.h"
#include "simulation_controller_action.h"
#include "simulation_world_and_updates.h"
#include "simulation_control_to_action.h"
#include "player_lifecycle.h"

// Writes the player's cached action to output and returns true if the action is valid and recent enough.
// Otherwise it leaves output untouched. A send-only controller never supplies an action.
// The two remote modes of a distributed game first take new controls into the cache. In such a game the machines
// exchange entities, events and controls instead of running the same ticks. The host takes remote controls from the
// player's machine. A client takes them from the host.
// In the other modes the action is already in the cache. simulation_controller_set_action stores it for a local
// player, and simulation_world_store_remote_actions for a remote player of a synchronous game.
// A new packet replaces the cached action before the checks. If it fails them, the old action is gone.
// A stored action expires after g_network_configuration.control_expiry_time seconds.
// @retail 0x84990
bool __stdcall simulation_controller_get_action(s_simulation_controller *controller, s_player_action *output)
{
	bool result = false;
	if (controller->control_mode >= _control_remote_on_host && controller->control_mode <= _control_remote_on_client)
	{
		c_simulation_world_state *world = controller->world;
		c_simulation_view *view;
		if (controller_world_is_authority(world))
			view = simulation_world_find_view_by_address(world, &controller->machine);
		else
			view = simulation_world_get_authority_view(world);
		if (view)
		{
			c_control_replicator *source = &VIEW_STORAGE(view)->control_channel;
			if (source)
			{
				long control_index = controller->player_index;
				s_simulation_control_packet packet;
				if (source->take_received_control(control_index, &packet))
				{
					s_player_action action;
					simulation_control_to_player_action(&packet, &action);
					controller->action = action;
					controller->state_time = g_game_time_globals->game_time;
				}
			}
		}
	}

	// A cached action expires even if the view no longer exists.
	if (controller->control_mode != _control_send_only && controller->state_time != NONE &&
		(g_game_time_globals->game_time - controller->state_time) * g_game_time_globals->seconds_per_tick <
			g_network_configuration.control_expiry_time &&
		player_action_input_has_valid_values(&controller->action))
	{
		*output = controller->action;
		result = true;
	}
	return result;
}
