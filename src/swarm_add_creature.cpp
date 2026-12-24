#include "base_definitions.h"
#include "globals.h"
#include "ai_object_iterators.h"
#include "network_configuration_records.h"
#include "network_message_types.h"
// @flags /O2 /Ob0 /Gr

struct s_swarm_chain_view
{
	byte field_0[4];
	long field_4;
	byte field_8[0xc];
	short field_14;
	byte field_16[2];
	long field_18;
	byte field_1c[0x18];
};

struct s_swarm_creature_links_view
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

void creature_set_controlled(long arg_0, bool arg_1);

// Adds a live creature without a swarm to the front of the swarm's chain and gives it the swarm's actor.
// @retail 0x28e320
bool swarm_add_creature(long arg_0, long arg_1)
{
	bool local_2 = false;
	byte *local_4 = g_swarms->data;
	long local_5 = (arg_0 & 0xffff) * sizeof(s_swarm_chain_view);
	s_swarm_chain_view *local_0 = (s_swarm_chain_view *)(local_4 + local_5);
	s_handler_object_view *local_1 = handler_object_get(arg_1);
	s_swarm_creature_links_view *local_3;
	if (!local_1->flags134 && (local_3 = (s_swarm_creature_links_view *)((byte *)local_1 + local_1->ai_offset)) != NULL && local_3->field_8 == NONE)
	{
		local_3->field_c = local_0->field_18;
		local_0->field_18 = arg_1;
		local_3->field_8 = arg_0;
		local_3->field_4 = local_0->field_4;
		creature_set_controlled(arg_1, true);
		local_0->field_14++;
		local_2 = true;
	}
	return local_2;
}

/* a record's sort type from its definition's two flag bits; retail calls it out of
   line from both callers (0x413e1 in 0x41040, 0x415c9 in 0x41490) and both spill
   their delta vector around the call, so it is built here without inlining */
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

/* initializes the network configuration online file; retail calls it out of line
   from its sole caller 0x8d9f0, so it is built here without inlining */
// @retail 0x662f0
void network_configuration_initialize()
{
	if (g_network_configuration_online_file.definition && g_network_configuration_online_file.definition->initialize_defaults)
	{
		bool success = g_network_configuration_online_file.definition->initialize_defaults(&g_network_configuration_online_file);

		if (success)
			g_network_configuration_online_file.field_4 |= (1 << 1);
		else
			g_network_configuration_online_file.field_4 &= ~(1 << 1);
		if (success)
			g_network_configuration_online_file.field_4 |= (1 << 3);
		else
			g_network_configuration_online_file.field_4 &= ~(1 << 3);
	}
}

struct s_game_results_message;
void __stdcall message_game_results_encode(s_bitstream *stream, long size, s_game_results_message *message);
bool __stdcall message_game_results_decode(s_bitstream *stream, long size, s_game_results_message *message);

/* registers the game results message type; retail calls it out of line from its
   sole caller 0x8d9f0, so it is built here without inlining */
// @retail 0xb2cc0
void network_message_types_register_game_results(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_game_results, "game-results", 0x4fb8, message_game_results_encode, message_game_results_decode);
}
