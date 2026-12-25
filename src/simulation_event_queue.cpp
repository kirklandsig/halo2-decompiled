// @flags /O2 /Ob1 /Gr
/* The event queue tracks which machines still need each event in a distributed game. The controller
   stores player actions and the host distributes player and actor controls to clients. */

#include "simulation_control.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "data_array.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include "simulation_view_records.h"
#include "network_message_types.h"
#include <string.h>
#include "simulation_event_queue.h"
#include "player_lifecycle.h"
#include "simulation_world_and_updates.h"
#include "simulation_control_from_actor.h"
#include "simulation_control_packets.h"
#include "bitstream_reading_and_writing.h"
#include "simulation_controller_action.h"
#include "simulation_entity_identifier.h"
#include "unit_control_input.h"
#include <limits.h>

enum
{
	k_free_event_node = 1,
	k_machine_mask_bits = 16,
	_stream_writing = 1,
	_stream_written = 2
};

CHECK_OFFSET(c_replication_view_storage, updates, 0x5098);
CHECK_OFFSET(s_replication_event_queue, senders, 0xc);
CHECK_OFFSET(s_replication_event_queue, count, 0x48);

// The call is kept out of line to match the original's code.
#pragma inline_depth(0)
static __forceinline void simulation_controller_clear_action(s_player_action *action)
{
	player_action_initialize(action);
}
#pragma inline_depth(8)

// A client counts its players as confirmed from the start.
// @retail 0x84750
void simulation_controller_initialize(s_simulation_controller *controller, c_simulation_world_state *world,
	long player_index, long game_player_index, long control_mode, const t_player_key *key, const s_machine_address *machine)
{
	controller->player_index = player_index;
	controller->game_player_index = game_player_index;
	controller->control_mode = control_mode;
	memcpy(controller->key, *key, sizeof(controller->key));
	controller->machine = *machine;
	controller->has_left_game = false;
	controller->world = world;
	controller->is_confirmed = !controller_world_is_authority(world);
	controller->state_time = NONE;
	simulation_controller_clear_action(&controller->action);
}

/* Frees a block. What it asks the allocator about the block first is not used, and is there to match the
   original's code. */
static __forceinline void release_block(void *block)
{
	long allocation_info;
	if (!g_network_heap.allocator->allocator->get_info(block, &allocation_info))
		allocation_info = NONE;
	allocator_globals_release(g_network_heap.allocator, block);
}

// Gives an event to the channels of the views in the mask. If none of these views has a channel, the event
// is taken out of the queue and freed.
// @retail 0x89f20
void replication_node_start(s_replication_event_node *node, s_replication_event_queue *owner, dword mask)
{
	bool sent = false;
	node->has_started = 1;
	node->time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	long i = 0;
	do
	{
		if (mask & (1 << i))
		{
			c_replication_event_channel *sender = owner->senders[i];
			if (sender)
			{
				node->active_mask |= 1 << sender->view_index;
				sender->pending++;
				sent = true;
			}
		}
		i++;
	} while (i < k_event_channel_count);
	if (!sent)
	{
		owner->manager->v3(node);
		s_replication_event_node **link = &owner->head;
		if (*link)
		{
			do
			{
				s_replication_event_node *current = *link;
				if (current == node)
				{
					*link = node->next;
					break;
				}
				link = &current->next;
			} while (*link);
		}
		owner->count--;
		if (node->data)
			release_block(node->data);
		long allocation_info;
		if (!g_network_heap.allocator->allocator->get_info(node, &allocation_info))
			allocation_info = NONE;
		s_allocator_globals *globals = g_network_heap.allocator;
		globals->allocator->release(node, NONE);
		globals->count--;
	}
}

// Gets the unit of a control index: 0 to 15 for the players, 16 to 31 for the actors; or -1.
// @retail 0x699a0
long simulation_world_get_controlled_unit(void *world, long index)
{
	long unit_index = NONE;
	if (index < k_player_control_count)
	{
		s_player_datum *player = (s_player_datum *)datum_get_absolute_inlined(g_player_records, index);
		if (player)
			unit_index = player->unit_index;
	}
	else if (index < k_control_count)
	{
		long slot = index - k_player_control_count;
		if (((c_simulation_world_state *)world)->actors[slot].actor_index != NONE)
			unit_index = ((c_simulation_world_state *)world)->actors[slot].unit_index;
	}
	return unit_index;
}

// Takes an event out of the queue and frees it.
// @retail 0x89e70
void replication_node_remove(s_replication_event_queue *owner, s_replication_event_node *node)
{
	s_replication_event_node **link = &owner->head;
	if (*link != 0)
	{
		do
		{
			s_replication_event_node *current = *link;
			if (current == node)
			{
				*link = node->next;
				break;
			}
			link = &current->next;
		}
		while (*link != 0);
	}
	owner->count--;
	if (node != 0)
		replication_node_free(node, k_free_event_node);
}

/* Frees a block. What it asks the allocator about the block first is not used, and is there to match the
   original's code. */
static __forceinline void free_block(void *block)
{
	long allocation_info;
	g_network_heap.allocator->allocator->get_info(block, &allocation_info);
	allocator_globals_release(g_network_heap.allocator, block);
}

// Frees the data of an event and, with bit 0 of flags, the event itself.
// @retail 0x89eb0
s_replication_event_node *replication_node_free(s_replication_event_node *node, long flags)
{
	if (node->data)
		free_block(node->data);
	if (flags & k_free_event_node)
		free_block(node);
	return node;
}

/* Adds an empty event at the end of the queue. Returns null if there is no memory. */
// @retail 0x89df0
s_replication_event_node *replication_node_new(s_replication_event_queue *owner)
{
	s_replication_event_node *node = (s_replication_event_node *)handle_allocate(sizeof(s_replication_event_node));
	if (node)
	{
		node->has_started = 0;
		node->definition_index = NONE;
		node->timeout = NONE;
		for (long i = 0; i < k_event_entity_limit; i++)
			(&node->first_entity_index)[i] = NONE;
		node->data = 0;
		node->size = 0;
		node->active_mask = 0;
		node->done_mask = 0;
		s_replication_event_node **link = &owner->head;
		while (*link)
			link = &(*link)->next;
		*link = node;
		node->next = 0;
		owner->count++;
		return node;
	}
	return 0;
}

/* Gives an event a copy of its data. False if there is no memory. */
// @retail 0x8b0a0
bool replication_node_set_data(s_replication_event_node *node, long size, const void *source)
{
	void *block = handle_allocate(size);
	bool result = false;
	if (block)
	{
		node->size = size;
		node->data = block;
		memcpy(block, source, size);
		result = true;
	}
	return result;
}

/* A walk over the views of the world. mask has a bit for each type of view to visit. */
struct s_view_iterator
{
	dword mask;
	long index;
};

/* The event dispatcher, with the world, the queue, the definitions and the entities it works with. */
struct s_event_distribution
{
	byte unknown00[8];
	c_simulation_world_state *world;
	s_replication_event_queue *owner;
	s_simulation_event_definitions *definitions;
	c_simulation_entity_database *entities;
};

// Queues an event about up to two entities for the established views of the machines in the mask. If its
// type says so (v4), the entities are not deleted on the other machines while the event is in the queue.
// @retail 0x8b4d0
void simulation_event_send_to_machines(s_event_distribution *distribution, long type, long entity_count,
	const long *entities, dword machine_mask, long size, const void *payload, long timeout)
{
	dword mask = 0;
	s_view_iterator iterator = { (dword)NONE, 0 };
	c_simulation_view *view;
	while (world_next_view(distribution->world, &iterator, &view))
	{
		if (view->established() && view->machine_index >= 0 && view->machine_index < k_machine_mask_bits &&
			(machine_mask & (1 << view->machine_index)))
			mask |= 1 << view->world_index;
	}

	// Allocate one shared event for all established views.
	if (mask)
	{
		s_replication_event_node *node = replication_node_new(distribution->owner);
		if (node)
		{
			c_simulation_event_definition *definition = distribution->definitions->handlers[type];
			node->definition_index = type;
			node->timeout = timeout;
			if (entity_count > 0 && entities[0] != NONE)
				node->first_entity_index = entities[0];
			for (long i = 1; i < entity_count; i++)
			{
				if (entities[i] != NONE)
					(&node->first_entity_index)[i] = entities[i];
			}
			bool data_copied = true;
			if (size > 0)
				data_copied = replication_node_set_data(node, size, payload);
			if (data_copied)
			{
				if (definition->v4())
				{
					for (long i = 0; i < entity_count; i++)
					{
						if (entities[i] != NONE)
						{
							s_simulation_entity *entity = &distribution->entities->entries[entities[i] & k_entity_index_mask];
							entity->pending_event_count++;
						}
					}
				}
				replication_node_start(node, distribution->owner, mask);
			}
			else
			{
				replication_node_remove(distribution->owner, node);
			}
		}
	}
}

// The first control slots belong to players. Actors follow them in each client's view.
// Keep the destination byte-based in both loops so the compiler copies the packet unaligned.
// @retail 0x69b50
void simulation_world_distribute_actor_controls(c_simulation_world_state *world, dword mask, const byte *input)
{
	long i = 0;
	const byte *cursor = input;
	s_simulation_world_actor *actor = world->actors;
	for (; i < k_actor_control_count; i++, cursor += (long)sizeof(s_unit_control_input), actor++)
	{
		if (actor->actor_index != NONE && (mask & (1 << i)))
		{
			s_simulation_control_packet packet;
			simulation_control_from_actor_state(cursor, &packet, actor->unit_index);
			long index = actor->actor_index + k_player_control_count;
			s_view_iterator iterator = { k_distributed_client_view_mask, 0 };
			c_simulation_view *view;
			while (world_next_view(world, &iterator, &view))
			{
				byte *destination = (byte *)view->data + (long)offsetof(c_replication_view_storage, updates);
				if (destination)
				{
					memcpy(destination + (long)offsetof(c_control_replicator, controls) + index * (long)sizeof(packet),
						&packet, sizeof(packet));
					((c_control_replicator *)destination)->active_mask |= 1 << index;
				}
			}
		}
	}
}

// Skip players without units and omit the echo to the player's own machine.
// @retail 0x69a00
void simulation_world_distribute_player_controls(c_simulation_world_state *world, dword mask, const byte *input)
{
	for (long i = 0; i < k_player_control_count; i++)
	{
		s_simulation_world_player *player = &world->players[i];
		if (player->player_index != NONE && (mask & (1 << i)))
		{
			s_player_datum *datum = PLAYER_DATUM_AT(player->datum_index);
			s_simulation_control_packet packet;
			simulation_control_from_player_action(&packet, input + i * (long)sizeof(s_player_action), datum->unit_index);
			if (datum->unit_index != NONE)
			{
				long index = player->player_index;
				s_machine_address address = *(s_machine_address *)world->players[i].machine;
				s_view_iterator iterator = { k_distributed_client_view_mask, 0 };
				c_simulation_view *view;
				while (world_next_view(world, &iterator, &view))
				{
					s_machine_address other = view->address;
					if (memcmp(&other, &address, sizeof(address)))
					{
						byte *destination = (byte *)view->data + (long)offsetof(c_replication_view_storage, updates);
						if (destination)
						{
							memcpy(destination + (long)offsetof(c_control_replicator, controls) + index * (long)sizeof(packet),
								&packet, sizeof(packet));
							((c_control_replicator *)destination)->active_mask |= 1 << index;
						}
					}
				}
			}
		}
	}
}

struct s_player_object_motion
{
	long object_index;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear;
	vector3f angular;
};

// Modes 1 and 2 store the original action and queue its controls if an authority view exists.
// Mode 1 also queues the unit's motion when available. Other modes encode and decode the action
// locally so it has the same precision as an action received over the network.
// @retail 0x847d0
void simulation_controller_set_action(s_simulation_controller *controller, s_player_action *input)
{
	if (controller->control_mode != _control_local_client && controller->control_mode != _control_send_only)
	{
		byte buffer[sizeof(s_player_action)];
		s_bitstream stream;
		stream.data = buffer;
		stream.size_in_bytes = sizeof(buffer);
		stream.byte_alignment = 1;
		stream.mode = _stream_writing;
		memset(buffer, 0, sizeof(buffer));
		stream.bit_position = 0;
		stream.checkpoint_count = 0;
		stream.error = false;
		stream.discarded_bit_count = 0;
		stream.rollback_count = 0;
		player_action_encode(&stream, input);
		long size = (stream.bit_position + (CHAR_BIT - 1)) / CHAR_BIT;
		stream.size_in_bytes = size;
		long remainder = stream.size_in_bytes % stream.byte_alignment;
		if (remainder)
			stream.size_in_bytes += stream.byte_alignment - remainder;
		stream.mode = _stream_written;
		bitstream_begin_reading(&stream);
		player_action_decode(&stream, &controller->action);
		controller->state_time = g_game_time_globals->game_time;
	}
	else
	{
		c_control_replicator *destination = 0;
		c_simulation_view *view = 0;
		s_view_iterator iterator = { k_authority_view_mask, 0 };
		world_next_view(controller->world, &iterator, &view);
		if (view)
			destination = &((c_replication_view_storage *)view->data)->updates;
		controller->state_time = g_game_time_globals->game_time;
		controller->action = *input;
		s_simulation_control_packet packet;
		simulation_control_from_player_action(&packet, (const byte *)&controller->action,
			PLAYER_DATUM_AT(controller->game_player_index)->unit_index);
		s_player_object_motion motion;
		bool valid = simulation_player_get_motion(controller->game_player_index, &motion);
		if (destination)
		{
			long index = controller->player_index;
			memcpy(&destination->controls[index], &packet, sizeof(packet));
			destination->active_mask |= 1 << index;
			if (controller->control_mode == _control_local_client && valid)
				destination->set_pending_motion(index, (const s_dword40 *)&motion);
		}
	}
}
