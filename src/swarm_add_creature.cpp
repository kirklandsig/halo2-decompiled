// @flags /O2 /Ob0 /Gr
/* Adds a creature to the chain controlled by a swarm's actor. This file also contains the renderer's
   material sort rule and two network startup routines. Inlining is disabled to match the original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "swarm.h"
#include "network_configuration_records.h"
#include "pending_messages.h"
#include "network_message_types.h"
#include "creature_object_type.h"
#include "simulation_message_codecs.h"

// Puts a creature that has no swarm yet at the front of a swarm's chain and gives it the swarm's actor.
// Its AI data must exist and its swarm_handle must still be NONE.
// @retail 0x28e320
bool swarm_add_creature(long swarm_index, long object_index)
{
	bool is_added = false;
	byte *swarm_data = g_swarms->data;
	long swarm_offset = (swarm_index & 0xffff) * sizeof(s_swarm);
	s_swarm *swarm = (s_swarm *)(swarm_data + swarm_offset);
	s_handler_object_view *object = handler_object_get(object_index);
	s_object_ai_data *links;
	if (!object->controller_type &&
		(links = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL &&
		links->swarm_handle == NONE)
	{
		links->next_creature_index = swarm->first_creature_index;
		swarm->first_creature_index = object_index;
		links->swarm_handle = swarm_index;
		links->actor_index = swarm->actor_index;
		creature_set_controlled(object_index, true);
		swarm->creature_count++;
		is_added = true;
	}
	return is_added;
}

/* Returns the sort type of an item in the transparent queue (render_queue.cpp) from the lowest two flags of
   its material: 0 with both, 1 with the first only, 2 with the second only, 3 with neither. */
// @retail 0x40e10
inline long render_sort_type_from_flags(bool is_compound, bool material_bit_1)
{
	long result = 3;
	if (is_compound)
		result = material_bit_1 ? 0 : 1;
	else if (material_bit_1)
		result = 2;
	return result;
}

/* Fills the network configuration with its defaults, if its online file supplies a callback for that,
   and marks the file as holding available default contents accordingly. */
// @retail 0x662f0
void network_configuration_initialize()
{
	if (g_network_configuration_online_file.definition && g_network_configuration_online_file.definition->set_defaults)
	{
		bool success = g_network_configuration_online_file.definition->set_defaults(&g_network_configuration_online_file);

		if (success)
			g_network_configuration_online_file.flags |= _pending_request_has_data_flag;
		else
			g_network_configuration_online_file.flags &= ~_pending_request_has_data_flag;
		if (success)
			g_network_configuration_online_file.flags |= _pending_request_has_defaults_flag;
		else
			g_network_configuration_online_file.flags &= ~_pending_request_has_defaults_flag;
	}
}

/* Registers the game results message. Its size in memory is fixed, but its encoded size varies. */
// @retail 0xb2cc0
void network_message_types_register_game_results(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_game_results, "game-results",
		k_game_results_message_size, message_game_results_encode, message_game_results_decode);
}
