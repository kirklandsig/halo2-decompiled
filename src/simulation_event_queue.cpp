// @flags /O2 /Ob1 /Gr
/* The queue of the events that a distributed network game sends to its other machines, and the control of
   players: how a player's action is stored and how the controls of players and actors reach the views of
   the other machines. */

#include "base_definitions.h"
#include "data_array.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include "simulation_view_records.h"
#include "network_message_types.h"
#include <string.h>

/* A player of the world (s_simulation_world_player). control_mode is 0 for a local player, but 1 on a
   client of a distributed game; 3 for a remote player of a synchronous game; and in a distributed game 4
   for a remote player on the host and 5 on a client. */
struct s_simulation_controller
{
	long player_index;
	long game_player_index;
	long control_mode;
	t_player_key key;
	s_machine_address machine;
	byte field_1e[2];
	c_simulation_world_state *world;
	bool has_left_game;
	bool is_confirmed;
	byte field_26[2];
	long state_time;
	s_player_action action;
};

void player_action_initialize(s_player_action *action);

static inline bool controller_world_is_authority(c_simulation_world_state *world)
{
	return world->state != 3 && world->state != 5;
}

// The call is kept out of line to match the original's code.
#pragma inline_depth(0)
static __forceinline void simulation_controller_clear_action(s_player_action *action)
{
 player_action_initialize(action);
}
#pragma inline_depth(8)

// Sets up the world's record of a player. field_00 is the player's slot, field_04 the full index of the
// player and field_08 the control mode. A client counts its players as confirmed from the start.
// @retail 0x84750
void simulation_controller_initialize(s_simulation_controller *controller, c_simulation_world_state *world,
	long field_00, long field_04, long field_08, const t_player_key *key, const s_machine_address *machine)
{
	controller->player_index = field_00;
	controller->game_player_index = field_04;
	controller->control_mode = field_08;
	memcpy(controller->key, *key, sizeof(controller->key));
	controller->machine = *machine;
	controller->has_left_game = false;
	controller->world = world;
	controller->is_confirmed = !controller_world_is_authority(world);
	controller->state_time = NONE;
	simulation_controller_clear_action(&controller->action);
}

/* The event queue, with the event channel of each view. */
struct s_replication_sender_view
{
	byte unknown00[0xc];
	c_replication_event_channel *senders[15];
};

/* Frees a block. What it asks the allocator about the block first is not used, and is there to match the
   original's code. */
static __forceinline void release_block(void *block)
{
	long info;
	if (!g_network_heap.allocator->allocator->get_info(block, &info))
		info = NONE;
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
			c_replication_event_channel *sender = ((s_replication_sender_view *)owner)->senders[i];
			if (sender)
			{
				node->active_mask |= 1 << sender->player;
				sender->pending++;
				sent = true;
			}
		}
		i++;
	} while (i < 15);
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
		long info;
		if (!g_network_heap.allocator->allocator->get_info(node, &info))
			info = NONE;
		s_allocator_globals *globals = g_network_heap.allocator;
		globals->allocator->release(node, NONE);
		globals->count--;
	}
}

/* The actors of the world (s_simulation_world_actor): state is the index of the actor and handle its unit. */
struct s_simulation_actor_slot_view
{
	long state;
	long handle;
	byte unknown08[0x88];
};
struct s_simulation_actor_slots_view
{
	byte unknown00[0x8fc];
	s_simulation_actor_slot_view entries[16];
};

// Gets the unit of a control index: 0 to 15 for the players, 16 to 31 for the actors; or -1.
// @retail 0x699a0
long simulation_world_get_controlled_unit(void *table, long index)
{
	long handle = NONE;
	if (index < 16)
	{
		byte *record = datum_get_absolute_inlined(g_player_records, index);
		if (record)
			handle = *(long *)(record + 0x2c);
	}
	else if (index < 32)
	{
		long slot = index - 16;
		if (((s_simulation_actor_slots_view *)table)->entries[slot].state != NONE)
			handle = ((s_simulation_actor_slots_view *)table)->entries[slot].handle;
	}
	return handle;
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
		replication_node_free(node, 1);
}

/* Frees a block. What it asks the allocator about the block first is not used, and is there to match the
   original's code. */
static __forceinline void free_block(void *block)
{
	long info;
	g_network_heap.allocator->allocator->get_info(block, &info);
	allocator_globals_release(g_network_heap.allocator, block);
}

// Frees the data of an event and, with bit 0 of flags, the event itself.
// @retail 0x89eb0
s_replication_event_node *replication_node_free(s_replication_event_node *node, long flags)
{
	if (node->data)
		free_block(node->data);
	if (flags & 1)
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
		for (long i = 0; i < 2; i++)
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
bool world_next_view(c_simulation_world_state *world, s_view_iterator *iterator, c_simulation_view **out);

/* The event dispatcher, with the world, the queue, the definitions and the entities it works with. */
struct s_event_distribution
{
	byte unknown00[8];
	c_simulation_world_state *world;
	s_replication_event_queue *owner;
	s_simulation_event_definitions *definitions;
	s_simulation_event_entity_table *entities;
};

// Queues an event about up to two entities for the established views of the machines in the mask. If its
// type says so (v4), the entities are not deleted on the other machines while the event is in the queue.
// @retail 0x8b4d0
void simulation_event_send_to_machines(s_event_distribution *distribution, long type, long entity_count,
	const long *entities, dword machine_mask, long size, const void *data, long timeout)
{
	dword mask = 0;
	s_view_iterator iterator = { (dword)NONE, 0 };
	c_simulation_view *view;
	while (world_next_view(distribution->world, &iterator, &view))
	{
		if (view->established() && view->machine_index >= 0 && view->machine_index < 16 &&
			(machine_mask & (1 << view->machine_index)))
			mask |= 1 << view->world_index;
	}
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
				data_copied = replication_node_set_data(node, size, data);
			if (data_copied)
			{
				if (definition->v4())
				{
					for (long i = 0; i < entity_count; i++)
					{
						if (entities[i] != NONE)
						{
							s_simulation_event_entity *datum = &distribution->entities->data[entities[i] & 0x3ff];
							datum->counter++;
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

struct s_object_relevance_result
{
 real first;
 real second;
 long object_index;
 long identifier;
};

/* A control (0x34 bytes): what the player or the actor of a unit does, in the form in which it is sent.
   active has the triggers of both weapons that are held or charging. relevance is the aim target. */
struct s_weapon_activity_result
{
 byte unknown00[0x18];
 bool active[2][2];
 bool update_relevance;
 byte unknown1d[3];
 s_object_relevance_result relevance;
 bool consumed[2];
};
void simulation_control_from_actor_state(const byte *input, s_weapon_activity_result *output, long object_index);
void simulation_control_from_player_action(s_weapon_activity_result *output, const byte *input, long object_index);

// Hands the controls of the actors in the mask to the views of all clients of a distributed game. input has
// a control state of 0x7c bytes for each actor. In a view, the actors come after the 16 players.
// @retail 0x69b50
void simulation_world_distribute_actor_controls(c_simulation_world_state *world, dword mask, const byte *input)
{
 long i = 0;
 const byte *cursor = input;
 s_simulation_world_actor *actor = world->actors;
 for (; i < 16; i++, cursor += 0x7c, actor++)
 {
  if (actor->actor_index != NONE && (mask & (1 << i)))
  {
   s_weapon_activity_result action;
   simulation_control_from_actor_state(cursor, &action, actor->unit_index);
   long index = actor->actor_index + 16;
   s_view_iterator iterator = { 0x10, 0 };
   c_simulation_view *view;
   while (world_next_view(world, &iterator, &view))
   {
    byte *destination = (byte *)view->data + 0x5098;
    if (destination)
    {
     memcpy(destination + 0x18 + index * 0x34, &action, 0x34);
     *(dword *)(destination + 0x10) |= 1 << index;
    }
   }
  }
 }
}

/* Hands the controls of the players in the mask to the views of the clients of a distributed game, except
   to the player's own machine. input has an action of 0x5c bytes for each player. A player without a unit
   is left out. */
// @retail 0x69a00
void simulation_world_distribute_player_controls(c_simulation_world_state *world, dword mask, const byte *input)
{
 for (long i = 0; i < 16; i++)
 {
  s_simulation_world_player *player = &world->players[i];
  if (player->player_index != NONE && (mask & (1 << i)))
  {
   byte *datum = g_player_records->data + (player->datum_index & 0xffff) * 0x21c;
   s_weapon_activity_result action;
   simulation_control_from_player_action(&action, input + i * 0x5c, *(long *)(datum + 0x2c));
   if (*(long *)(datum + 0x2c) != NONE)
   {
    long index = player->player_index;
    s_machine_address address = *(s_machine_address *)world->players[i].machine;
    s_view_iterator iterator = { 0x10, 0 };
    c_simulation_view *view;
    while (world_next_view(world, &iterator, &view))
    {
     s_machine_address other = view->address;
     if (memcmp(&other, &address, sizeof(address)))
     {
      byte *destination = (byte *)view->data + 0x5098;
      if (destination)
      {
       memcpy(destination + 0x18 + index * 0x34, &action, 0x34);
       *(dword *)(destination + 0x10) |= 1 << index;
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
bool simulation_player_get_motion(long player_index, s_player_object_motion *result);
void bitstream_begin_reading(s_bitstream *stream);

// Stores a new action of a player. A client of a distributed game (control modes 1 and 2) also sends it to
// the authority, in mode 1 with the motion of the player's unit. Elsewhere the action is written and read
// back, so that it is rounded in the same way as one that was sent.
// @retail 0x847d0
void simulation_controller_set_action(s_simulation_controller *controller, s_player_action *input)
{
 if (controller->control_mode != 1 && controller->control_mode != 2)
 {
  byte buffer[0x5c];
  s_bitstream stream;
  stream.data = buffer;
  stream.size_in_bytes = sizeof(buffer);
  stream.byte_alignment = 1;
  stream.mode = 1;
  memset(buffer, 0, sizeof(buffer));
  stream.bit_position = 0;
  stream.checkpoint_count = 0;
  stream.error = false;
  stream.discarded_bit_count = 0;
  stream.rollback_count = 0;
  player_action_encode(&stream, input);
  long size = (stream.bit_position + 7) / 8;
  stream.size_in_bytes = size;
  long remainder = stream.size_in_bytes % stream.byte_alignment;
  if (remainder) stream.size_in_bytes += stream.byte_alignment - remainder;
  stream.mode = 2;
  bitstream_begin_reading(&stream);
  player_action_decode(&stream, &controller->action);
  controller->state_time = g_game_time_globals->game_time;
 }
 else
 {
  c_control_replicator *destination = 0;
  c_simulation_view *view = 0;
  s_view_iterator iterator = { 0xa, 0 };
  world_next_view(controller->world, &iterator, &view);
  if (view) destination = (c_control_replicator *)((byte *)view->data + 0x5098);
  controller->state_time = g_game_time_globals->game_time;
  controller->action = *input;
  s_weapon_activity_result action;
  simulation_control_from_player_action(&action, (const byte *)&controller->action,
   *(long *)(g_player_records->data + (controller->game_player_index & 0xffff) * 0x21c + 0x2c));
  s_player_object_motion motion;
  bool valid = simulation_player_get_motion(controller->game_player_index, &motion);
  if (destination)
  {
   long index = controller->player_index;
   memcpy(&destination->controls[index], &action, sizeof(action));
   destination->active_mask |= 1 << index;
   if (controller->control_mode == 1 && valid)
    destination->set_data720(index, (const s_dword40 *)&motion);
  }
 }
}

c_simulation_view *simulation_world_get_authority_view(c_simulation_world_state *world);
c_simulation_view *simulation_world_find_view_by_address(c_simulation_world_state *world, const s_machine_address *address);
void simulation_control_to_player_action(const s_weapon_activity_result *input, s_player_action *action);
bool player_action_input_has_valid_values(const s_player_action *action);
