// @flags /O2 /Ob0 /Gr
/* Adds a creature to a swarm of the ai. The other functions here, a sort type for the renderer and two steps
   of the network startup, have nothing to do with swarms. They share the file because the original does not
   inline them. */

#include "base_definitions.h"
#include "globals.h"
#include "ai_object_iterators.h"
#include "network_configuration_records.h"
#include "network_message_types.h"

struct s_swarm_chain_view
{
	byte field_0[4];
	long actor_index;
	byte field_8[0xc];
	short creature_count;
	byte field_16[2];
	long first_creature_index;
	byte field_1c[0x18];
};

struct s_swarm_creature_links_view
{
	long field_0;
	long actor_index;
	long swarm_handle;
	long next_creature_index;
};

void creature_set_controlled(long object_index, bool enabled);

// Puts a creature that has no swarm yet at the front of a swarm's chain and gives it the swarm's actor.
// Returns false if the creature is in a swarm already or something else controls it.
// @retail 0x28e320
bool swarm_add_creature(long swarm_index, long object_index)
{
	bool is_added = false;
	byte *swarm_data = g_swarms->data;
	long swarm_offset = (swarm_index & 0xffff) * sizeof(s_swarm_chain_view);
	s_swarm_chain_view *swarm = (s_swarm_chain_view *)(swarm_data + swarm_offset);
	s_handler_object_view *object = handler_object_get(object_index);
	s_swarm_creature_links_view *links;
	if (!object->creature_controller_type && (links = (s_swarm_creature_links_view *)((byte *)object + object->ai_offset)) != NULL && links->swarm_handle == NONE)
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
inline long render_sort_type_from_flags(bool first, bool second)
{
	long result = 3;
	if (first)
		result = second ? 0 : 1;
	else if (second)
		result = 2;
	return result;
}

/* Fills the network configuration with its defaults, if its online file names a function for that. Bits 1 and
   3 of request_flags tell whether it worked. */
// @retail 0x662f0
void network_configuration_initialize()
{
	if (g_network_configuration_online_file.definition && g_network_configuration_online_file.definition->initialize_defaults)
	{
		bool success = g_network_configuration_online_file.definition->initialize_defaults(&g_network_configuration_online_file);

		if (success)
			g_network_configuration_online_file.request_flags |= (1 << 1);
		else
			g_network_configuration_online_file.request_flags &= ~(1 << 1);
		if (success)
			g_network_configuration_online_file.request_flags |= (1 << 3);
		else
			g_network_configuration_online_file.request_flags &= ~(1 << 3);
	}
}

struct s_game_results_message;
void __stdcall message_game_results_encode(s_bitstream *stream, long size, s_game_results_message *message);
bool __stdcall message_game_results_decode(s_bitstream *stream, long size, s_game_results_message *message);

/* Registers the message with the results of a game, which always has the same size. */
// @retail 0xb2cc0
void network_message_types_register_game_results(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_game_results, "game-results", 0x4fb8, message_game_results_encode, message_game_results_decode);
}
