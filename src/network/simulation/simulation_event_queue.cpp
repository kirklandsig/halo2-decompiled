// @flags /O2 /Ob1 /Gr
/* The event queue tracks which machines still need each event in a distributed game,
   where the host sends changes to the clients. The queue starts at simulation_event_send_to_machines.
   The rest of the file is about players and controls. simulation_controller_initialize sets up the record of a player
   who joins the world, and simulation_world_get_controlled_unit finds the unit of a control slot.
   simulation_controller_set_action stores a player's action for the tick, and the two simulation_world_distribute
   functions send the controls of players and actors (characters run by the AI) from the host to the clients.
   A view tracks what one other machine receives. */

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
	k_free_event_node = 1
};

CHECK_OFFSET(c_replication_view_storage, control_channel, 0x5098);
CHECK_OFFSET(s_replication_event_queue, senders, 0xc);
CHECK_OFFSET(s_replication_event_queue, count, 0x48);

// Resets an action to its defaults. The call is kept out of line to match the original's code.
#pragma inline_depth(0)
static __forceinline void simulation_controller_clear_action(s_player_action *action)
{
	player_action_initialize(action);
}
#pragma inline_depth(8)

// Sets up the controller of a player who joins the world, with no action yet. The controller is not a gamepad.
// It is the world's record of the player and of the player's last action. control_mode says where the
// player's actions come from. A client counts its players as confirmed from the start. On the host the player
// starts unconfirmed, and simulation_world_confirm_players confirms the player later. Every client view counted
// by simulation_world_get_shared_players must then know the player. The watcher, which tracks session
// membership, must still keep the same key for that slot. The player must still be in the game and must not
// be invalidated.
// @retail 0x84750
void simulation_controller_initialize(s_simulation_controller *controller, c_simulation_world_state *world,
	long player_slot, long player_datum_index, long control_mode, const t_player_key *key, const s_machine_address *machine)
{
	controller->player_index = player_slot;
	controller->datum_index = player_datum_index;
	controller->control_mode = control_mode;
	memcpy(controller->key, *key, sizeof(controller->key));
	controller->machine = *machine;
	controller->is_invalidated = false;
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

// Starts an event on its way: gives it to the channels of the views in the mask. If none of these views has
// a channel, the event is taken out of the queue and freed.
// @retail 0x89f20
void replication_node_start(s_replication_event_node *node, s_replication_event_queue *queue, dword view_mask)
{
	bool has_recipient = false;
	node->has_started = 1;
	node->time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	long i = 0;
	do
	{
		if (view_mask & (1 << i))
		{
			c_replication_event_channel *sender = queue->senders[i];
			if (sender)
			{
				node->active_mask |= 1 << sender->view_index;
				sender->pending++;
				has_recipient = true;
			}
		}
		i++;
	} while (i < k_event_channel_count);
	if (!has_recipient)
	{
		queue->dispatcher->release_entity_holds(node);
		s_replication_event_node **link = &queue->head;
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
		queue->count--;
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

// Gets the unit of a control slot, 0 to 15 for the players and 16 to 31 for the actors, or NONE.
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
		if (((c_simulation_world_state *)world)->actors[slot].actor_slot_index != NONE)
			unit_index = ((c_simulation_world_state *)world)->actors[slot].unit_index;
	}
	return unit_index;
}

// Takes an event out of the queue and frees it. The caller releases any entity holds first.
// A hold adds one to an entity's deletion_hold_count. The game delays sending the entity's
// deletion until that count reaches zero.
// @retail 0x89e70
void replication_node_remove(s_replication_event_queue *queue, s_replication_event_node *node)
{
	s_replication_event_node **link = &queue->head;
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
	queue->count--;
	if (node != 0)
		replication_node_free(node, k_free_event_node);
}

// Frees a block, like release_block. What it asks the allocator about the block first is not used, and is there to
// match the original's code. This copy also ignores the query's return value.
static __forceinline void free_block(void *block)
{
	long allocation_info;
	g_network_heap.allocator->allocator->get_info(block, &allocation_info);
	allocator_globals_release(g_network_heap.allocator, block);
}

// Frees the data of an event and, with k_free_event_node in flags, the event itself. Returns the address it was
// given, even if there is no event there any more.
// @retail 0x89eb0
s_replication_event_node *replication_node_free(s_replication_event_node *node, long flags)
{
	if (node->data)
		free_block(node->data);
	if (flags & k_free_event_node)
		free_block(node);
	return node;
}

/* Adds an empty event at the end of the queue. Returns null if there is no memory.
   Here and in simulation_event_send_to_machines, indexing from first_entity_handle
   reaches second_entity_handle at index 1. */
// @retail 0x89df0
s_replication_event_node *replication_node_new(s_replication_event_queue *queue)
{
	s_replication_event_node *node = (s_replication_event_node *)network_heap_allocate_inline(sizeof(s_replication_event_node));
	if (node)
	{
		node->has_started = 0;
		node->definition_index = NONE;
		node->timeout = NONE;
		for (long i = 0; i < k_event_entity_limit; i++)
			(&node->first_entity_handle)[i] = NONE;
		node->data = 0;
		node->size = 0;
		node->active_mask = 0;
		node->in_flight_mask = 0;
		s_replication_event_node **link = &queue->head;
		while (*link)
			link = &(*link)->next;
		*link = node;
		node->next = 0;
		queue->count++;
		return node;
	}
	return 0;
}

/* Returns true if it stores a copy of the data in the event. Returns false if allocation fails. */
// @retail 0x8b0a0
bool replication_node_set_data(s_replication_event_node *node, long size, const void *source)
{
	void *block = network_heap_allocate_inline(size);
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

// Queues an event about up to two entities for the established views of the machines in the mask. If its
// type permits delivery during deletion, the queue delays sending deletions for locally owned entities.
// @retail 0x8b4d0
void simulation_event_send_to_machines(s_event_distribution *distribution, long type, long entity_count,
	const long *entities, dword machine_mask, long size, const void *payload, long timeout)
{
	dword view_mask = 0;
	// All view types qualify here. The machine mask selects recipients below.
	s_view_iterator iterator = { (dword)NONE, 0 };
	c_simulation_view *view;
	while (world_next_view(distribution->world, &iterator, &view))
	{
		if (view->established() && view->machine_index >= 0 && view->machine_index < k_machine_mask_bits &&
			(machine_mask & (1 << view->machine_index)))
			view_mask |= 1 << view->world_index;
	}

	// Allocate one shared event for the selected views.
	if (view_mask)
	{
		s_replication_event_node *node = replication_node_new(distribution->queue);
		if (node)
		{
			c_simulation_event_definition *definition = distribution->definitions->definitions[type];
			node->definition_index = type;
			node->timeout = timeout;
			if (entity_count > 0 && entities[0] != NONE)
				node->first_entity_handle = entities[0];
			// The two adjacent handles form the handles array in s_simulation_event_header.
			for (long i = 1; i < entity_count; i++)
			{
				if (entities[i] != NONE)
					(&node->first_entity_handle)[i] = entities[i];
			}
			bool data_copied = true;
			if (size > 0)
				data_copied = replication_node_set_data(node, size, payload);
			if (data_copied)
			{
				if (definition->allows_pending_deletion())
				{
					for (long i = 0; i < entity_count; i++)
					{
						if (entities[i] != NONE)
						{
							s_simulation_entity *entity = &distribution->entity_store->entries[entities[i] & k_entity_index_mask];
							entity->deletion_hold_count++;
						}
					}
				}
				replication_node_start(node, distribution->queue, view_mask);
			}
			else
			{
				replication_node_remove(distribution->queue, node);
			}
		}
	}
}

// Queues controls for the actors in the mask in every client's view, after the player slots.
// Preparing controls clears the dry-fire flags it reports. A barrel with firing effects sets them when it rejects a
// shot.
// Both distribution loops use byte addresses for unaligned packet copies to match the original's code.
// destination points to VIEW_STORAGE(view)->control_channel. Each loop copies the packet into
// controls[index] and sets the corresponding bit in pending_control_mask.
// @retail 0x69b50
void simulation_world_distribute_actor_controls(c_simulation_world_state *world, dword mask, const byte *input)
{
	long i = 0;
	const byte *cursor = input;
	s_simulation_world_actor *actor = world->actors;
	for (; i < k_actor_control_count; i++, cursor += (long)sizeof(s_unit_control_input), actor++)
	{
		if (actor->actor_slot_index != NONE && (mask & (1 << i)))
		{
			s_simulation_control_packet packet;
			simulation_control_from_actor_state(cursor, &packet, actor->unit_index);
			long index = actor->actor_slot_index + k_player_control_count;
			s_view_iterator iterator = { k_distributed_client_view_mask, 0 };
			c_simulation_view *view;
			while (world_next_view(world, &iterator, &view))
			{
				byte *destination = (byte *)view->data + (long)offsetof(c_replication_view_storage, control_channel);
				if (destination)
				{
					memcpy(destination + (long)offsetof(c_control_replicator, controls) + index * (long)sizeof(packet),
						&packet, sizeof(packet));
					((c_control_replicator *)destination)->pending_control_mask |= 1 << index;
				}
			}
		}
	}
}

// Queues controls for the players in the mask in each client's view except the player's own.
// Prepares controls for players without units but does not queue them.
// Preparing controls clears the dry-fire flags it reports.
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
				// This is s_simulation_controller::machine, without the two padding bytes.
				// Reading it through the byte array preserves the original address calculation.
				s_machine_address address = *(s_machine_address *)world->players[i].machine;
				s_view_iterator iterator = { k_distributed_client_view_mask, 0 };
				c_simulation_view *view;
				while (world_next_view(world, &iterator, &view))
				{
					s_machine_address other = view->address;
					if (memcmp(&other, &address, sizeof(address)))
					{
						byte *destination = (byte *)view->data + (long)offsetof(c_replication_view_storage, control_channel);
						if (destination)
						{
							memcpy(destination + (long)offsetof(c_control_replicator, controls) + index * (long)sizeof(packet),
								&packet, sizeof(packet));
							((c_control_replicator *)destination)->pending_control_mask |= 1 << index;
						}
					}
				}
			}
		}
	}
}

// Stores a player's action for this tick and prepares controls for the host in the two sending modes.
// _control_local_client and _control_send_only keep the full action. They queue controls only if there is
// a view of the host. Preparing controls clears reported dry-fire flags even without that view.
// Only _control_local_client also queues motion, if available. Other modes encode and decode the action
// to give it the precision of a received one.
// @retail 0x847d0
void simulation_controller_set_action(s_simulation_controller *controller, s_player_action *input)
{
	if (controller->control_mode != _control_local_client && controller->control_mode != _control_send_only)
	{
		// The local action loses the same precision as a transmitted one.
		byte buffer[sizeof(s_player_action)];
		s_bitstream stream;
		stream.data = buffer;
		stream.size_in_bytes = sizeof(buffer);
		stream.byte_alignment = 1;
		stream.mode = _bitstream_mode_writing;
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
		stream.mode = _bitstream_mode_written;
		bitstream_begin_reading(&stream);
		player_action_decode(&stream, &controller->action);
		controller->state_time = g_game_time_globals->game_time;
	}
	else
	{
		// The controller keeps the full action even without a host view.
		c_control_replicator *destination = 0;
		c_simulation_view *view = 0;
		s_view_iterator iterator = { k_authority_view_mask, 0 };
		world_next_view(controller->world, &iterator, &view);
		if (view)
			destination = &VIEW_STORAGE(view)->control_channel;
		controller->state_time = g_game_time_globals->game_time;
		controller->action = *input;
		s_simulation_control_packet packet;
		simulation_control_from_player_action(&packet, (const byte *)&controller->action,
			PLAYER_DATUM_AT(controller->datum_index)->unit_index);
		s_player_object_motion motion;
		bool valid = simulation_player_get_motion(controller->datum_index, &motion);
		// Only a local client sends motion alongside the controls.
		if (destination)
		{
			long index = controller->player_index;
			memcpy(&destination->controls[index], &packet, sizeof(packet));
			destination->pending_control_mask |= 1 << index;
			if (controller->control_mode == _control_local_client && valid)
				destination->set_pending_motion(index, &motion);
		}
	}
}
