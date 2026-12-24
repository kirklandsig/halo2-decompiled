// @flags /O2 /Ob1 /arch:SSE /Gr
/* The simulation world (g_simulation_shared_game) keeps the machines of a game in step. It holds the views
   onto the other machines, the players and actors and the queue of tick updates. This file runs its
   connection, lets machines join, changes its role when the host changes, and makes, applies and sends the
   tick updates. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "game_state_memory.h"
#include "simulation_view_records.h"
#include "simulation_event_dispatch_and_controls.h"
#include "network_configuration_records.h"
#include "session_channel_observer.h"
#include "network_session_records.h"

/* The measured connection of a player: the delay, the packet rate in tenths, the received rate in tenths of
   1024 units, and the loss in percent. */
struct s_player_connection_statistics
{
	byte unknown00[8];
	word values[4];
};

struct s_connection_quality_members
{
	long current;
	long unknown04;
	long count;
};

real g_simulation_connection_rate_scale = 0.1f;

// The barriers in this file keep the order of the original's code.
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Rates connection statistics from 1 to quality_level_count, by the worst of the four measurements. Returns
// whether the rating is to be shown: only in a session of network type 2 with more than one member.
// @retail 0x68a90
bool simulation_connection_get_quality(s_player_connection_statistics *entry, long *quality)
{
	bool result = false;
	long minimum = g_network_configuration.quality_level_count;
	if (g_simulation_initialized)
	{
		c_network_game_session *session = ((s_simulation_world_owner *)g_simulation_session_tracker)->session;
		if (session && session->network_type == 2)
		{
			s_connection_quality_members *members = 0;
			if (session->state && session->membership_version != NONE)
				members = (s_connection_quality_members *)&session->membership_version;
			if (members && members->count > 1)
				result = true;
		}
	}
	real rate_scale = g_simulation_connection_rate_scale;
	for (dword i = 0; i < 4; i++)
	{
		real value;
		switch (i)
		{
		case 0: value = (real)entry->values[0]; break;
		case 1: value = (real)entry->values[1] * rate_scale; break;
		case 2: value = (real)entry->values[2] * rate_scale * 1024.0f; break;
		case 3: value = (real)entry->values[3]; break;
		default: __assume(0);
		}
		long best = g_network_configuration.quality_ranges[i][0];
		long worst = g_network_configuration.quality_ranges[i][1];
		real fraction;
		if (best > worst)
		{
			if (value >= (real)best) fraction = 1.0f;
			else if (value <= (real)worst) fraction = 0.0f;
			else { _ReadWriteBarrier(); worst = g_network_configuration.quality_ranges[i][1]; fraction = (value - (real)worst) / (real)(best - worst); }
		}
		else
		{
			if (value <= (real)best) fraction = 1.0f;
			else if (value >= (real)worst) fraction = 0.0f;
			else { _ReadWriteBarrier(); worst = g_network_configuration.quality_ranges[i][1]; fraction = ((real)worst - value) / (real)(worst - best); }
		}
		real scaled = (real)(g_network_configuration.quality_level_count - 1) * fraction;
		long rounded;
		__asm
		{
			fld scaled
			fistp rounded
		}
		long level = rounded + 1;
		if (minimum > level)
			minimum = level;
	}
	*quality = minimum;
	return result;
}
#pragma function(_ReadWriteBarrier)

/* The state of the world is its role: 1 for a local game, 2 for the authority and 3 for a client of a
   synchronous game, 4 for the authority and 5 for a client of a distributed game. The machines of a
   synchronous game run the same ticks from the same updates; those of a distributed game replicate entities.
   connection_state is 1 when the world has given up, 2 disconnected, 3 joining, 4 running, and 5 and 6 once
   this machine has begun to leave the session. */
#define SIMULATION_WORLD ((c_simulation_world_state *)g_simulation_shared_game)
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

long simulation_watcher_get_connection_stage(s_simulation_world_owner *watcher);

// Gets the stage of joining for the joining screen, or 0 without a simulation.
// @retail 0x687e0
long simulation_get_connection_stage(void)
{
	long result = 0;
	if (g_simulation_initialized)
		result = simulation_watcher_get_connection_stage((s_simulation_world_owner *)g_simulation_session_tracker);
	return result;
}

struct s_unit_control_input;
void unit_control_state_set_defaults(s_unit_control_input *state);

struct s_simulation_controller;
void simulation_controller_initialize(s_simulation_controller *controller, c_simulation_world_state *world,
	long field_00, long field_04, long field_08, const t_player_key *key, const s_machine_address *machine);
void camera_reset_player_view(long index);
bool network_observer_channel_get_quality(long index, s_network_observer *observer, long *delay, real *rate, long *received_rate, long *loss_percent);

// Gets the delay, packet rate, received rate and loss measured on the channel of the view, in the units of
// s_player_connection_statistics.
// @retail 0x68800
bool simulation_view_get_connection_statistics(c_simulation_view *view, long *delay, long *rate, long *received_rate, long *loss_percent)
{
	s_network_observer *observer = *(s_network_observer **)((byte *)g_simulation_session_tracker + 8);
	bool result = false;
	long measured_delay;
	real measured_rate;
	long measured_received;
	long measured_loss;
	if (view && observer)
	{
		long view_channel = view->channel_index;
		if (network_observer_channel_get_quality(view_channel, observer,
			&measured_delay, &measured_rate, &measured_received, &measured_loss))
		{
			*delay = measured_delay;
			real scaled = measured_rate * 10.0f;
			long rounded_rate;
			__asm { fld scaled }
			__asm { fistp rounded_rate }
			*rate = rounded_rate;
			*received_rate = measured_received * 10 / 1024;
			scaled = (real)measured_loss;
			long rounded_loss;
			__asm { fld scaled }
			__asm { fistp rounded_loss }
			*loss_percent = rounded_loss;
			result = true;
		}
	}
	return result;
}

struct s_world_player_input
{
	long unknown00;
	t_player_key key;
	byte unknown10[4];
	s_machine_address machine;
	byte unknown1a[0x28 - 0x1a];
	short local_index;
	byte unknown2a[0x21c - 0x2a];
};

// Both initializers stay calls here, as in the original's code.
#pragma inline_depth(0)
// Sets up the world record of a player. Its control mode tells where the player's actions come from: 0 for
// this machine, 1 for this machine as a distributed client, which sends them on, 3 for a remote player of a
// synchronous game, and 4 and 5 for a remote player on the authority and on a client of a distributed game.
// @retail 0x694c0
void simulation_world_add_player(c_simulation_world_state *world, long player_index)
{
	long index = player_index & 0xffff;
	s_world_player_input *player = &((s_world_player_input *)g_player_records->data)[index];
	short local_index = player->local_index;
	bool local = local_index != NONE;
	long kind;
	switch (g_current_game_options->mode)
	{
	case 1: kind = 0; break;
	case 2:
	case 3: kind = local ? 0 : 3; break;
	case 4: kind = local ? 1 : 5; break;
	case 5: kind = local ? 0 : 4; break;
	default: __assume(0);
	}
	if (local)
		camera_reset_player_view(local_index);
	simulation_controller_initialize((s_simulation_controller *)&world->players[index], world,
		index, player_index, kind, &player->key, &player->machine);
}
#pragma inline_depth()

// Gives a unit an actor slot of the world, the first free one if index is -1. Returns the slot, or -1 if all
// 16 are taken.
// @retail 0x6a690
long simulation_world_add_actor(long index, c_simulation_world_state *world, long value)
{
	if (index == NONE)
	{
		long i = 0;
		do
		{
			if (world->actors[i].actor_index == NONE)
			{
				index = i;
				break;
			}
			i++;
		} while (i < 16);
	}
	if (index != NONE)
	{
		s_simulation_world_actor *actor = &world->actors[index];
		actor->world = (long)world;
		actor->actor_index = index;
		actor->unit_index = value;
		actor->time = NONE;
		unit_control_state_set_defaults((s_unit_control_input *)actor->state);
	}
	return index;
}

// Leaves the world unused, with empty player and actor slots, until simulation_world_initialize sets it up.
// @retail 0x814f0
c_simulation_world_state::c_simulation_world_state()
{
	c_simulation_world_state *world = this;
	s_simulation_world_player *player = world->players;
	for (long i = 0; i < 16; i++, player++)
	{
		player->player_index = NONE;
		player->datum_index = NONE;
		player->control_mode = NONE;
		memset(player->key, 0, sizeof(player->key));
		player->world = 0;
		player->is_confirmed = false;
		player->is_invalidated = false;
	}
	s_simulation_world_actor *actor = world->actors;
	for (long j = 0; j < 16; j++, actor++)
	{
		actor->actor_index = NONE;
		actor->unit_index = NONE;
		actor->world = 0;
		actor->unknown0c[0] = 0;
	}
	world->state = 0;
}

/* An iteration over the views of the world whose type bit is set in mask. Types 1 and 3 are the views a
   client has of the authority (mask 0xa), types 2 and 4 the views the authority has of its clients (0x14); 1
   and 2 belong to a synchronous game, 3 and 4 to a distributed one. The mask -1 takes every view. */
struct s_view_iterator
{
	dword mask;
	long index;
};

// Gets the next view of the iteration; false when there is none left.
// @retail 0x69470
bool world_next_view(c_simulation_world_state *world, s_view_iterator *iterator, c_simulation_view **out)
{
	bool result = false;

	while (iterator->index >= 0)
	{
		if (iterator->index >= 15)
			break;
		c_simulation_view *view = world->views[iterator->index++];
		if (view && (iterator->mask & (1 << view->type)))
		{
			*out = view;
			result = true;
			break;
		}
	}
	return result;
}

// Tells whether this machine is the authority of the world and not a client.
// @retail 0x67e10
bool simulation_world_has_authority(c_simulation_world_state *world)
{
	return world->state != 3 && world->state != 5;
}

// Tells whether a game is in progress and its world is connected, so that ticks may run.
// @retail 0x68250
bool simulation_is_running(void)
{
	bool result = false;
	if (g_simulation_initialized)
	{
		if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->index != NONE && !g_simulation_halted && SIMULATION_WORLD->connection_state == 4)
			result = true;
		else
			result = false;
	}
	return result;
}

// Tells whether there is a world that has not been halted but is not running yet.
// @retail 0x68290
bool simulation_is_waiting_to_run(void)
{
	bool result = false;
	if (g_simulation_initialized && !g_simulation_halted)
	{
		c_simulation_world_state *world = SIMULATION_WORLD;
		if (world->state)
			result = world->connection_state != 4;
	}
	return result;
}

// Stores the control state of an actor and its time, if this machine is the authority.
// @retail 0x690d0
void simulation_world_set_actor_control(c_simulation_world_state *world, long actor_index, const dword *state)
{
	if (world->state != 3 && world->state != 5)
	{
		s_simulation_world_actor *actor = &world->actors[actor_index];
		if (actor->actor_index != NONE)
		{
			actor->time = g_game_time_globals->game_time;
			memcpy(actor->state, state, sizeof(actor->state));
		}
	}
}

// Empties the world record of a player and takes the player out of the masks of all client views.
// @retail 0x69580
void simulation_world_remove_player(c_simulation_world_state *world, long player_index)
{
	long absolute_index = player_index & 0xffff;
	s_simulation_world_player *player = &world->players[absolute_index];
	player->world = 0;
	player->player_index = NONE;
	player->datum_index = NONE;
	player->control_mode = NONE;

	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = 0x14;
	iterator.index = 0;
	while (world_next_view(world, &iterator, &view))
	{
		if (view->connection_index != NONE && view->is_established)
			view->player_mask &= ~(1 << absolute_index);
	}
}

// Marks every player as not confirmed by the clients any more.
// @retail 0x69610
void simulation_world_unconfirm_players(c_simulation_world_state *world)
{
	for (short i = 0; i < 16; i++)
	{
		s_simulation_world_player *player = &world->players[i];
		if (player->player_index != NONE && player->is_confirmed)
			player->is_confirmed = 0;
	}
}

// Tells whether the world has the player and all clients have confirmed it.
// @retail 0x696d0
bool simulation_world_player_is_confirmed(c_simulation_world_state *world, long player_index)
{
	bool result = false;
	s_simulation_world_player *player = &world->players[player_index & 0xffff];
	if (player->player_index != NONE)
		result = player->is_confirmed;
	return result;
}

// Gets the mask of the players that all clients have confirmed.
// @retail 0x696f0
dword simulation_world_get_confirmed_players(c_simulation_world_state *world)
{
	dword mask = 0;
	for (long i = 0; i < 16; i++)
	{
		s_simulation_world_player *player = &world->players[i];
		if (player->player_index != NONE && player->is_confirmed)
			mask |= 1 << i;
	}
	return mask;
}

// Gets the mask of the players of the world that every established client view carries. Here a view of type 2
// counts from state 5 on, and one of type 4 from state 3 on.
// @retail 0x6a480
dword simulation_world_get_shared_players(c_simulation_world_state *world)
{
	dword mask = 0;
	for (long i = 0; i < 16; i++)
	{
		if (world->players[i].player_index != NONE)
			mask |= 1 << i;
	}

	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = 0x14;
	iterator.index = 0;
	while (world_next_view(world, &iterator, &view))
	{
		bool established = view->type == 2 ? view->state >= 5 : view->state >= 3;
		if (established)
			mask &= view->player_mask;
	}
	return mask;
}

// Empties the world records of all players.
// @retail 0x6a600
void c_simulation_world_state::clear_players(void)
{
	for (long i = 0; i < 16; i++)
	{
		s_simulation_world_player *player = &players[i];
		if (player->player_index != NONE)
		{
			player->player_index = NONE;
			player->datum_index = NONE;
			player->control_mode = NONE;
			player->world = 0;
		}
	}
}

// Empties the actor slots of the world.
// @retail 0x6a6f0
void c_simulation_world_state::clear_actors(void)
{
	for (long i = 0; i < 16; i++)
	{
		s_simulation_world_actor *actor = &actors[i];
		if (actor->actor_index != NONE)
		{
			actor->actor_index = NONE;
			actor->unit_index = NONE;
			actor->world = 0;
		}
	}
}

// Readies the game state to be sent to a joining machine, with the callbacks that run before a save, and gets
// its size.
// @retail 0x6a860
void simulation_world_prepare_join_data(c_simulation_world_state *world, long *size)
{
	for (short i = 0; i < 4; i++)
		g_game_state_module_callback_table[i](0);
	world->is_join_state_prepared = 1;
	*size = 0x3fe000;
}

// Adds a chunk of join data to the buffer of 0x40000 bytes; false if it does not follow on the last chunk or
// does not fit.
// @retail 0x6a990
bool world_buffer_append(c_simulation_world_state *world, long size, const void *data, long offset)
{
	bool result = false;
	if (world_receiving_join_data(world) && world->buffer_size == offset)
	{
		byte *buffer = world->buffer;
		if (buffer && offset >= 0 && size > 0 && offset + size <= 0x40000)
		{
			memcpy(buffer + offset, data, size);
			world->buffer_size += size;
			result = true;
		}
	}
	return result;
}

/* borrows memory from the texture cache (texture_cache_bitmaps.cpp) */
long texture_cache_borrow_memory_with_timeout(long type, long size, long user_data, long update, long release);
void main_request_map_unload(void);
void game_state_modules_call_before_load(dword flags);
void game_state_modules_call_after_load(dword flags);

/* decompresses the join data into the game state */
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size);

#include "texture_cache_allocation_retry.h"

// Borrows memory from the texture cache for the packed join data; false if there is none.
// @retail 0x6a8a0
bool world_buffer_allocate(c_simulation_world_state *world)
{
	bool result = false;
	byte *buffer;
	buffer = (byte *)texture_cache_borrow_with_timeout(0x40000, 0, 0, 0, 30, 0.1f);
	world->buffer = buffer;
	if (buffer != NULL)
	{
		world->buffer_size = 0;
		result = true;
	}
	return result;
}

static __forceinline void simulation_update_block_release(s_allocator_globals *globals, s_simulation_block *block)
{
 globals->allocator->release(block, NONE);
 globals->count--;
}

// Frees all queued updates and resets the numbers of the queue. The information from get_info is not used.
// @retail 0x6ab10
void simulation_world_update_queue_clear(c_simulation_world_state *world)
{
	s_simulation_block *block = world->first_block;
	while (block)
	{
		s_simulation_block *next = block->next;
		long info;
		if (!g_network_heap.allocator->allocator->get_info(block, &info))
			info = NONE;
		simulation_update_block_release(g_network_heap.allocator, block);
		block = next;
	}
	world->first_block = 0;
	world->last_block = 0;
	world->block_count = 0;
	world->last_queued_update = NONE;
	world->first_queued_update = 0;
}

// Adds a copy of an update to the end of the queue; false if there is no memory for it. The size field of an
// update holds its number.
// @retail 0x6ab90
bool simulation_world_update_queue_push(c_simulation_world_state *world, const s_simulation_block_data *data)
{
	bool result = false;
	s_allocator_globals *globals = g_network_heap.allocator;
	s_simulation_block *block = (s_simulation_block *)globals->allocator->allocate(sizeof(s_simulation_block), 0, 0);
	if (!block)
	{
		globals->allocator->compact(0);
		block = (s_simulation_block *)globals->allocator->allocate(sizeof(s_simulation_block), 0, 0);
	}
	if (block)
		globals->count++;
	if (block)
	{
		if (!world->last_block)
			world->first_block = block;
		else
			world->last_block->next = block;
		block->next = 0;
		world->block_count++;
		world->last_block = block;
		block->data = *data;
		world->last_queued_update = data->size;
		result = true;
	}
	return result;
}

// Takes the oldest update out of the queue and frees its block.
// @retail 0x6ac30
void simulation_world_update_queue_pop(c_simulation_world_state *world, s_simulation_block_data *data)
{
	s_simulation_block *block = world->first_block;
	*data = block->data;
	world->first_block = block->next;
	if (world->last_block == block)
		world->last_block = 0;
	long info;
	g_network_heap.allocator->allocator->get_info(block, &info);
	s_allocator_globals *globals = g_network_heap.allocator;
	globals->allocator->release(block, NONE);
	globals->count--;
	world->block_count--;
	world->first_queued_update++;
}

// Gets the view that a client has of the authority, or null.
// @retail 0x6acb0
c_simulation_view *simulation_world_get_authority_view(c_simulation_world_state *world)
{
	s_view_iterator iterator;
	c_simulation_view *view = 0;
	iterator.mask = 0xa;
	iterator.index = 0;
	world_next_view(world, &iterator, &view);
	return view;
}

// Finds the client view of the machine with the given index, or null.
// @retail 0x6ace0
c_simulation_view *simulation_world_find_view_by_machine(c_simulation_world_state *world, long value)
{
	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = 0x14;
	iterator.index = 0;
	c_simulation_view *result = 0;
	while (world_next_view(world, &iterator, &view))
	{
		if (view->machine_index == value)
		{
			result = view;
			break;
		}
	}
	return result;
}

// Finds the client view of the machine with the given address, or null.
// @retail 0x6ad40
c_simulation_view *simulation_world_find_view_by_address(c_simulation_world_state *world, const s_machine_address *address)
{
	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = 0x14;
	iterator.index = 0;
	while (world_next_view(world, &iterator, &view))
	{
		s_machine_address view_address = view->address;
		if (!memcmp(&view_address, address, sizeof(s_machine_address)))
			return view;
	}
	return 0;
}

// Finds the view that uses the given channel, or null.
// @retail 0x6adc0
c_simulation_view *simulation_world_find_view_by_channel(c_simulation_world_state *world, long value)
{
	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = NONE;
	iterator.index = 0;
	c_simulation_view *result = 0;
	while (world_next_view(world, &iterator, &view))
	{
		if (view->connection_index == value)
		{
			result = view;
			break;
		}
	}
	return result;
}

// Tells whether the machine at an address is ready to play: this machine is, once the world is in use, and
// another one when its view is synchronized. Without a simulation every machine is ready.
// @retail 0x686e0
bool simulation_machine_is_ready(const s_machine_address *address)
{
	bool result = false;
	if (g_simulation_initialized)
	{
		c_simulation_world_state *world = SIMULATION_WORLD;
		if (world->state)
		{
			s_machine_address local_address = world->local_address;
			if (!memcmp(address, &local_address, sizeof(s_machine_address)))
			{
				result = true;
			}
			else
			{
				c_simulation_view *view = simulation_world_find_view_by_address(world, address);
				if (view)
					result = view->is_synchronized;
			}
		}
	}
	else
	{
		result = true;
	}
	return result;
}

// Confirms the players whose key matches the watcher's list, who are still in the game and whom the views of
// all established clients carry.
// @retail 0x6a2e0
void simulation_world_confirm_players(c_simulation_world_state *world)
{
	dword established = simulation_world_get_shared_players(world);
	for (long i = 0; i < 16; i++)
	{
		s_simulation_world_player *player = &world->players[i];
		if (player->player_index != NONE && !player->is_confirmed)
		{
			dword key[3];
			memcpy(key, player->key, sizeof(key));
			if (world->owner->players.player_mask & (1 << i))
			{
				s_simulation_owner_player *owner_player = &world->owner->players.players[i];
				if (!memcmp(key, owner_player->key, sizeof(key)) && !owner_player->has_left_game && (established & (1 << i)) && !player->is_invalidated)
					player->is_confirmed = true;
			}
		}
	}
}

static inline long world_time_get(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// Puts the world in its running state, so that ticks may run, and resets its count of failed joins. A
// synchronous client that was not running ticks starts with an empty queue at the update it expects next.
// @retail 0x6b2a0
void simulation_world_start_running(c_simulation_world_state *world)
{
	world->failed_join_count = 0;
	if (world->can_run_ticks)
	{
		world->is_catching_up = false;
	}
	else
	{
		long value = world->expected_tick_sequence;
		if (world->state == 3)
		{
			simulation_world_update_queue_clear(world);
			world->last_queued_update = value - 1;
			world->first_queued_update = value;
		}
		world->can_run_ticks = true;
	}
	switch (world->connection_state)
	{
	case 3:
		world->connection_state = 4;
		break;
	case 4:
		world->recovery_start_time = world_time_get();
		world->connection_state = 4;
		break;
	default:
		world->connection_state = 4;
		break;
	}
}

/* the machines of the game (g_local_player_assignments): a mask of those present and their addresses */
struct s_machine_table
{
	byte unknown00[0x2c];
	dword machine_mask;
	s_machine_address machines[16];
};

/* a player (g_player_records, 0x21c bytes): its machine and its controller there */
struct s_player_datum
{
	byte unknown00[0x1a];
	short machine_index;
	short controller_index;
	byte unknown1e[0x21c - 0x1e];
};

struct s_replication_world_player;
struct s_replication_machine_address;

// Finds the player of the world that sits at the given controller of the given machine, or null.
// @retail 0x6a3b0
s_replication_world_player *__stdcall simulation_world_find_player_by_controller(void *table, s_replication_machine_address *key, long index)
{
	s_replication_world_player *result = 0;
	c_simulation_world_state *world = (c_simulation_world_state *)table;
	s_machine_address machines[16];
	s_machine_table *machine_table = (s_machine_table *)g_local_player_assignments;
	dword machine_mask = machine_table->machine_mask;
	memcpy(machines, machine_table->machines, sizeof(machines));

	long machine_index = NONE;
	for (long i = 0; i < 16; i++)
	{
		if ((machine_mask & (1 << i)) && !memcmp(key, &machines[i], sizeof(s_machine_address)))
		{
			machine_index = i;
			break;
		}
	}
	if (machine_index != NONE)
	{
		for (long j = 0; j < 16; j++)
		{
			if (world->players[j].player_index != NONE)
			{
				s_player_datum *datum = (s_player_datum *)g_player_records->data + (world->players[j].datum_index & 0xffff);
				if (datum->machine_index == machine_index && datum->controller_index == index)
					{ result = (s_replication_world_player *)&world->players[j]; break; }
			}
		}
	}
	return result;
}

// Stores the actions a remote machine sent for the players at its controllers, with the game time.
// @retail 0x6a7f0
void simulation_world_store_remote_actions(c_simulation_world_state *world, s_replication_machine_address *key, dword controller_mask, const s_simulation_player_state *states)
{
	for (long i = 0; i < 4; i++, states++)
	{
		if (controller_mask & (1 << i))
		{
			s_simulation_world_player *player = (s_simulation_world_player *)simulation_world_find_player_by_controller(world, key, i);
			if (player && player->control_mode == 3)
			{
				player->state = *states;
				player->state_time = g_game_time_globals->game_time;
			}
		}
	}
}

// Tells whether the simulation has been halted.
// @retail 0x682c0
bool simulation_is_halted()
{
	return g_simulation_initialized && g_simulation_halted;
}

/* the simulation watcher (g_simulation_session_tracker) as simulation_take_machine_change sees it */
struct s_simulation_watcher
{
	byte unknown00[0x1c];
	long machine_mask;
	byte unknown20[4];
	dword machine_addresses[0x18];
	bool has_machine_changes;
};

struct s_simulation_watcher_state
{
	long machine_mask;
	dword machine_addresses[0x18];
};

void simulation_watcher_update_machines(s_simulation_world_owner *watcher);

// Gets the machine mask and addresses if they changed since the last call, and clears the change mark.
// @retail 0x68350
void simulation_take_machine_change(bool *valid, s_simulation_watcher_state *state)
{
	s_simulation_watcher *watcher = (s_simulation_watcher *)g_simulation_session_tracker;
	*valid = false;
	if (watcher->has_machine_changes)
	{
		state->machine_mask = watcher->machine_mask;
		memcpy(state->machine_addresses, watcher->machine_addresses, sizeof(state->machine_addresses));
		simulation_watcher_update_machines((s_simulation_world_owner *)watcher);
		*valid = true;
		watcher->has_machine_changes = false;
	}
}

/* gives memory back to the texture cache */
void texture_cache_take_back_block(long a);

// Gives the join buffer back. A buffer_size of -1 means that no join data is being received.
// @retail 0x6aae0
void world_buffer_dispose(c_simulation_world_state *world)
{
	texture_cache_take_back_block((long)world->buffer);
	world->buffer = 0;
	world->buffer_size = NONE;
}

// Unpacks the join data into the game state once all size bytes have arrived, and gives the buffer back. If
// it does not unpack to the full game state, it asks for the map to be unloaded and returns false. The
// reference to size is there to match the original's code.
// @retail 0x6aa20
bool world_buffer_complete(c_simulation_world_state *world, long size)
{
	long const *size_reference = &size;
	bool result = false;
	if (world_receiving_join_data(world) && world->buffer_size == *size_reference && world->buffer)
	{
		long decompressed_size;
		byte *destination = game_state_globals.base_address;
		game_state_modules_call_before_load(0);
		if (zlib_block_decompress(world->buffer, *size_reference, destination, &decompressed_size) && decompressed_size == 0x3fe000)
			result = true;
		else
			main_request_map_unload();
		game_state_modules_call_after_load(0);
		texture_cache_take_back_block((long)world->buffer);
		world->buffer = 0;
		world->buffer_size = NONE;
	}
	return result;
}

/* Moves the world to another connection state. A change to any state but 4 stops the ticks, and a synchronous
   client then drops its queue. To go from joining (3) to anything but running (4) counts as a failed join
   and drops the join data. */
static __forceinline void world_change_substate(c_simulation_world_state *world, long substate)
{
	if (substate != 4)
	{
		world->is_catching_up = false;
		if (world->can_run_ticks)
		{
			world->can_run_ticks = false;
			if (world->state == 3)
				simulation_world_update_queue_clear(world);
		}
	}
	switch (world->connection_state)
	{
	case 3:
		if (substate != 4)
		{
			if (world_receiving_join_data(world))
				world_buffer_dispose(world);
			world->failed_join_count++;
		}
		break;
	case 4:
		world->recovery_start_time = world_time_get();
		break;
	}
	world->connection_state = substate;
}

// @retail 0x6b160
void world_set_substate(c_simulation_world_state *world, long substate)
{
	world_change_substate(world, substate);
}

// Begins to join: notes the time and the mask of the machines to wait for.
// @retail 0x6b1f0
void world_enter_substate_3(c_simulation_world_state *world, long value)
{
	world_change_substate(world, 3);
	world->connection_state_time = world_time_get();
	world->joining_machine_mask = value;
}

/* whether the world is joining, running or being suspended */
static inline bool world_substate_active(long substate)
{
	return substate >= 4 && substate <= 6 || substate == 3;
}

// Suspends the world of an authority that has begun to leave the session: a running world goes to state 5, in
// which its views have to join again, and with the next call to state 6.
// @retail 0x6b310
void simulation_world_suspend_authority(c_simulation_world_state *world)
{
	long substate = world->connection_state;
	if (substate == 4)
		world_set_substate(world, 5);
	else if (world_substate_active(substate) && substate != 6)
		world_set_substate(world, 6);
}

// Suspends the world of a client that has begun to leave the session.
// @retail 0x6b350
void simulation_world_suspend_client(c_simulation_world_state *world)
{
	long substate = world->connection_state;
	if (world_substate_active(substate) && substate != 6)
		world_set_substate(world, 6);
}

// Begins to wait for the machines of the game; a local world starts to run at once.
// @retail 0x69c50
void simulation_world_authority_start_joining(c_simulation_world_state *world)
{
	if (world->state == 1)
	{
		world_enter_substate_3(world, 0);
		simulation_world_start_running(world);
	}
	else
	{
		world_enter_substate_3(world, world->owner->machine_mask);
	}
}

/* An inline copy of simulation_world_get_authority_view, for the places where the original's code has no
   call. */
static inline c_simulation_view *world_get_authority_view(c_simulation_world_state *world)
{
	s_view_iterator iterator;
	c_simulation_view *view = 0;
	iterator.mask = 0xa;
	iterator.index = 0;
	world_next_view(world, &iterator, &view);
	return view;
}

static inline long world_time_since(long time)
{
	return world_time_get() - time;
}

byte g_simulation_awaiting_first_authority;
byte g_simulation_restart_requested;

/* The destructors of the parts of a view's replication data are defined here to match the original's code. */
inline c_control_replicator::~c_control_replicator() {}
inline c_replication_event_channel::~c_replication_event_channel() {}
inline c_replication_entity_channel::~c_replication_entity_channel() {}
inline c_replication_packet_client::~c_replication_packet_client() {}

struct s_flagged;
extern s_flagged *g_simulation_views;
extern s_flagged *g_simulation_distributed_views;
void simulation_view_close_channel(c_simulation_view *view);

// Detaches and frees every view of the world.
// @retail 0x693a0
void __stdcall simulation_world_dispose_views(c_simulation_world_state *world)
{
 c_simulation_view *view;
 s_view_iterator iterator;
 iterator.mask = NONE;
 iterator.index = 0;
 while (world_next_view(world, &iterator, &view))
 {
  if (view)
  {
   if (view->type)
   {
    if (view->channel_index != NONE) simulation_view_close_channel(view);
    if (view->world) view->detach();
    view->type = 0;
   }
   c_replication_view_storage *storage = (c_replication_view_storage *)view->data;
   long index = view->datum_index;
   record_pool_release((s_record_pool *)g_simulation_views, index);
   if (storage)
   {
    storage->~c_replication_view_storage();
    record_pool_release((s_record_pool *)g_simulation_distributed_views, index);
   }
  }
 }
}

/* the message that tells the authority the players a client knows of (type 0x26): their mask, the mask of
   those still in the game, and their keys */
struct s_simulation_player_keys_message
{
	dword player_mask;
	dword in_game_mask;
	dword keys[16][3];
};

// Tells the authority which players this client has, when they changed or when asked to in any case.
// @retail 0x6a560
void simulation_world_send_player_acknowledge(c_simulation_world_state *world, bool force)
{
	c_simulation_view *view = world_get_authority_view(world);
	if (view && view->established())
	{
		dword state[0x18];
		s_simulation_player_keys_message message;
		long unknown1c;
		if (simulation_watcher_get_players(world->owner, &unknown1c, &message.player_mask, &message.in_game_mask, state, message.keys, force) && view->channel_index != NONE)
			network_observer_send_message(view->observer, 3, view->channel_index, false, 0x26, sizeof(message), &message);
	}
}

// Called when a view becomes established or stops being so. An established view of the authority is sent the
// players of this client. If it is not the first one since the map began, the authority was joined anew and
// the game restarts.
// @retail 0x6b090
void simulation_world_view_established(c_simulation_world_state *world, c_simulation_view *view, bool established)
{
	if (established && view == world_get_authority_view(world))
	{
		if (g_simulation_awaiting_first_authority)
		{
			g_simulation_awaiting_first_authority = false;
		}
		else
            g_simulation_restart_requested = true;
		simulation_world_send_player_acknowledge(world, true);
	}
}

// Frees all views and, if the world was joining or running, puts it in its disconnected state.
// @retail 0x6b040
void simulation_world_disconnect(c_simulation_world_state *world)
{
	simulation_world_dispose_views(world);
	long substate = world->connection_state;
	if (world_substate_active(substate) && substate != 2)
	{
		world_set_substate(world, 2);
		world->connection_state_time = world_time_get();
	}
}

// Starts to run once the view of the authority is synchronized; disconnects if there is no such view or if
// that takes longer than simulation_join_time.
// @retail 0x69f10
void simulation_world_client_update_joining(c_simulation_world_state *world)
{
	c_simulation_view *view = world_get_authority_view(world);
	if (view)
	{
		if (view->is_synchronized)
		{
			simulation_world_start_running(world);
			return;
		}
		if (world_time_since(world->connection_state_time) < g_network_configuration.simulation_join_time)
			return;
	}
	simulation_world_disconnect(world);
}

// Called when a view becomes synchronized or stops being so; a joining client may then start to run.
// @retail 0x6b110
void simulation_world_view_synchronized(c_simulation_world_state *world, c_simulation_view *view, bool synchronized)
{
	if (synchronized && view == world_get_authority_view(world) && world->connection_state == 3)
		simulation_world_client_update_joining(world);
}

// Begins to join once there is a connected view of the authority that has not failed.
// @retail 0x69eb0
void simulation_world_client_start_joining(c_simulation_world_state *world)
{
	c_simulation_view *view = world_get_authority_view(world);
	if (view && view->connection_index != NONE && view->failure_reason == 0)
	{
		view->set_state(1, NONE);
		world_enter_substate_3(world, 0);
	}
}

// Gives up for good after too many failed joins or too long a time without running.
// @retail 0x69f90
void simulation_world_client_check_give_up(c_simulation_world_state *world)
{
	long elapsed = world_time_since(world->recovery_start_time);
	if ((world->failed_join_count >= g_network_configuration.maximum_failed_join_count || elapsed >= g_network_configuration.client_recovery_time) && world->connection_state != 1)
	{
		simulation_world_disconnect(world);
		world_set_substate(world, 1);
	}
}

// Disconnects the world if its view of the authority is gone or no longer established.
// @retail 0x69fe0
void simulation_world_client_check_connection(c_simulation_world_state *world)
{
	c_simulation_view *view = world_get_authority_view(world);
	if (view && (view->established() || world->connection_state == 3))
		return;
	simulation_world_disconnect(world);
}

/* the game's main update */
void game_loop_tick(void);

long g_simulation_halt_time;

// Gets how many ticks the authority may run before the slowest synchronized client is more than 128 updates
// behind, and marks that client as stalling when there are none left.
// @retail 0x69790
long simulation_world_ticks_until_stall(c_simulation_world_state *world)
{
	long result = 0x7fffffff;
	c_simulation_view *best = 0;
	c_simulation_view *stalled = 0;
	long minimum = 0x7fffffff;
	s_view_iterator iterator;

	{
		c_simulation_view *view;
		iterator.mask = 4;
		iterator.index = 0;
		while (world_next_view(world, &iterator, &view))
		{
			if (view->is_synchronized && view->last_acknowledged_update < minimum)
			{
				best = view;
				minimum = view->last_acknowledged_update;
			}
		}
	}
	if (best)
	{
		long remaining = minimum - world->expected_tick_sequence + 0x81;
		if (remaining <= 0)
		{
			result = 0;
			stalled = best;
		}
		else
		{
			result = remaining;
		}
	}
	{
		c_simulation_view *view;
		iterator.mask = 4;
		iterator.index = 0;
		while (world_next_view(world, &iterator, &view))
			view->set_unknown88(view == stalled);
	}
	return result;
}

// Gets how many ticks the world may run now, 0x7fffffff for no limit, and whether they come from the update
// queue.
// @retail 0x69300
inline long simulation_world_get_available_ticks(c_simulation_world_state *world, bool *buffered)
{
	long result = 0;
	*buffered = false;
	if (world->can_run_ticks)
	{
		result = 0x7fffffff;
		switch (world->state)
		{
		case 1:
			break;
		case 2:
			result = simulation_world_ticks_until_stall(world);
			break;
		case 3:
			result = world->last_queued_update - world->first_queued_update + 1;
			*buffered = true;
			break;
		case 4:
			break;
		case 5:
			break;
		default:
			__assume(0);
		}
	}
	return result;
}

// Turns catching up on or off; when on, runs ticks until no queued update is left.
// @retail 0x69350
void simulation_world_set_catching_up(c_simulation_world_state *world, bool value)
{
	world->is_catching_up = value;
	if (value)
	{
		bool buffered;
		while (simulation_world_get_available_ticks(world, &buffered) > 0)
			game_loop_tick();
	}
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Gets how many ticks may run now, without a limit if there is no world, and whether they are queued.
// @retail 0x680c0
long simulation_get_available_ticks(bool *buffered)
{
	*buffered = false;
	_ReadWriteBarrier();
	long result = 0x7fffffff;
	if (g_simulation_initialized && SIMULATION_WORLD->state)
		result = simulation_world_get_available_ticks(SIMULATION_WORLD, buffered);
	return result;
}
#pragma function(_ReadWriteBarrier)

static inline void world_reset_to_substate_1(c_simulation_world_state *world)
{
	if (world->connection_state != 1)
	{
		simulation_world_disconnect(world);
		world_set_substate(world, 1);
	}
}

// Halts the simulation: notes the time, disconnects the world and stops it from trying again.
// @retail 0x68750
void simulation_halt(void)
{
	if (SIMULATION_WORLD->state && !g_simulation_halted)
	{
		g_simulation_halted = true;
		g_simulation_halt_time = world_time_get();
		world_reset_to_substate_1(SIMULATION_WORLD);
	}
}

// Takes the handshake of a client view one step on, or starts it again if it is out of step.
// @retail 0x6a2a0
void simulation_world_advance_view_handshake(c_simulation_world_state *world, c_simulation_view *view)
{
	if (view->state != 2)
	{
		if (view->state == 1 && view->remote_state == 1)
			view->set_state(2, world->next_state_id++);
		else if (view->state != 1)
			view->set_state(1, NONE);
	}
}

// Tells whether both the world and its watcher have a player with this index and key.
// @retail 0x69640
bool simulation_world_player_valid(long player_index, c_simulation_world_state *world, const t_player_key *key)
{
	long index = player_index & 0xffff;
	bool result = false;
	if (index >= 0 && index < NUMBEROF(world->players))
	{
		s_simulation_world_player *player = &world->players[index];
		if (player->player_index != NONE)
		{
			t_player_key player_key;
			memcpy(player_key, player->key, sizeof(player_key));
			if (!memcmp(key, player_key, sizeof(player_key)) && simulation_watcher_player_valid(index, world->owner, key))
				result = true;
		}
	}
	return result;
}

/* the establishment message (type 0x25; simulation_remote_machine_view.cpp) */
struct s_simulation_view_establishment
{
	long state;
	long id;
};

/* An inline copy of c_simulation_view::set_state, for simulation_world_restart_view_joins. States 0 and 1
   have no id, state 2 takes a new one, and each later state must follow the one before it with the same id.
   Any other change fails the view. */
static inline void view_set_state(c_simulation_view *view, long new_state, long id)
{
	bool valid;

	if (new_state < 2)
		valid = id == NONE;
	else if (new_state == 2)
		valid = id >= 0;
	else
		valid = id == view->state_id && new_state == view->state + 1;

	if (!valid)
	{
		if (view->failure_reason == 0)
		{
			view->set_state(0, NONE);
			view->failure_reason = 7;
		}
	}
	else if (view->state != new_state || view->state_id != id)
	{
		s_simulation_view_establishment message;
		memset(&message, 0, sizeof(message));
		view->state_id = id;
		message.id = id;
		view->state = new_state;
		message.state = new_state;
		if (view->channel_index != NONE)
			network_observer_send_message(view->observer, 3, view->channel_index, false, 0x25, sizeof(message), &message);
		view->update_established();
	}
}

// Puts all views past state 2 back to it with the id they have, so that they have to join again.
// @retail 0x69dd0
void simulation_world_restart_view_joins(c_simulation_world_state *world)
{
	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = NONE;
	iterator.index = 0;
	while (world_next_view(world, &iterator, &view))
	{
		if (view->failure_reason == 0 && view->state > 2)
			view_set_state(view, 2, view->state_id);
	}
}

// Queues an update that a synchronous client received. An old update is ignored. One that skips a number or
// comes while the join data is still arriving, or while the client neither runs nor catches up, means that
// the client is out of sync. While it catches up, the queued ticks run at once. Without memory for the update
// the simulation is halted.
// @retail 0x698e0
bool simulation_world_queue_block(c_simulation_world_state *world, const s_simulation_block_data *data)
{
	bool result = false;
	long expected = world->last_queued_update + 1;

	if (world_receiving_join_data(world))
		goto invalid;
	if (expected > data->size)
		goto done;
	if (data->size != expected)
		goto invalid;
	if (world->connection_state == 4 || world->is_catching_up)
		goto valid;

invalid:
	world->is_out_of_sync = true;
	goto done;

valid:
	if (simulation_world_update_queue_push(world, data))
	{
		bool flag25 = world->is_catching_up;
		while (flag25 && g_current_game_options && g_current_game_options->is_running && !(g_simulation_initialized && g_simulation_halted) && !world->is_out_of_sync)
		{
			bool buffered;
			if (simulation_world_get_available_ticks(world, &buffered) <= 0)
				break;
			game_loop_tick();
		}
		result = true;
	}
	else
	{
		g_simulation_halt_requested = true;
	}

done:
	return result;
}

// Empties the player records of the world and adds every player that has not left the game.
// @retail 0x6a770
void __stdcall simulation_world_rebuild_players(void *pointer)
{
	c_simulation_world_state *world = (c_simulation_world_state *)pointer;
	world->clear_players();
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	byte *player;
	while ((player = data_iterator_next_inlined(&iterator)) != 0)
	{
		if (!(player[2] & 2))
			simulation_world_add_player(world, iterator.datum_index);
	}
}

class c_replication_view_storage;
long simulation_view_allocate(void **allocated_view, c_replication_view_storage **out_storage);

// Creates a view of the machine with the given address and puts it in the first free of the 15 view slots.
// value is the index of the machine. The last argument is not used; the function keeps it to match the
// original's code.
// @retail 0x68580 standard
void __stdcall simulation_world_create_view(short type, const s_machine_address *address, long value, long unused)
{
	(void)&unused;
	c_replication_view_storage *storage;
	c_simulation_view *view;
	long index = simulation_view_allocate((void **)&view, &storage);
	if (index != NONE)
	{
		view->initialize(index, type, (s_simulation_view_data *)storage, address, value);
		c_simulation_world_state *world = SIMULATION_WORLD;
		long slot = 0;
		c_simulation_view **view_cursor = world->views;
		do
		{
			if (*view_cursor == 0)
			{
				world->views[slot] = view;
				world->view_count++;
				break;
			}
			slot++;
			view_cursor++;
		} while (slot < 15);
		view->world = world;
		view->world_index = slot;
	}
}

long simulation_watcher_find_machine(const s_simulation_world_owner *watcher, const s_machine_address *address);
long samples_trimmed_mean(const long *samples, long count);

// Measures the connection of a player again and returns whether it changed. Only the authority can measure: a
// player of another machine by the view of it, a player of its own by the trimmed mean of all views. What
// cannot be measured is 0.
// @retail 0x688c0
bool simulation_update_player_connection_statistics(long player_index, s_player_connection_statistics *entry)
{
	bool changed = false;
	if (g_simulation_initialized)
	{
		byte *player = (byte *)g_player_records->data + (player_index & 0xffff) * 0x21c;
		s_player_connection_statistics previous = *entry;
		memset(entry, 0, sizeof(*entry));
		if (!(player[2] & 2))
		{
			const s_machine_address *address = (const s_machine_address *)((byte *)g_local_player_assignments + 0x30 + *(short *)(player + 0x1a) * 6);
			long machine = simulation_watcher_find_machine((s_simulation_world_owner *)g_simulation_session_tracker, address);
			if (machine != NONE)
			{
				c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
				if (world->state != 3 && world->state != 5)
				{
				if (machine == *(long *)(world->local_member_index + 1))
				{
					long count = 0;
					long delay[16], rate[16], received[16], loss[16];
					s_view_iterator iterator = {0xffffffff, 0};
					c_simulation_view *view;
					while (world_next_view((c_simulation_world_state *)g_simulation_shared_game, &iterator, &view))
					{
						if (simulation_view_get_connection_statistics(view, &delay[count], &rate[count], &received[count], &loss[count]))
							count++;
					}
					if (count > 0)
					{
						entry->values[0] = (word)samples_trimmed_mean(delay, count);
						entry->values[1] = (word)samples_trimmed_mean(rate, count);
						entry->values[2] = (word)samples_trimmed_mean(received, count);
						entry->values[3] = (word)samples_trimmed_mean(loss, count);
					}
				}
				else
				{
					c_simulation_view *view = simulation_world_find_view_by_machine(world, machine);
					long delay, rate, received, loss;
					if (simulation_view_get_connection_statistics(view, &delay, &rate, &received, &loss))
					{
						entry->values[0] = (word)delay;
						entry->values[1] = (word)rate;
						entry->values[2] = (word)received;
						entry->values[3] = (word)loss;
					}
				}
				}
			}
		}
		changed = memcmp(&previous, entry, sizeof(previous)) != 0;
	}
	return changed;
}

void simulation_view_close_channel(c_simulation_view *view);

// Fails the view and detaches it from its channel when its connection closes.
// @retail 0x68550
void __stdcall simulation_view_connection_closed(c_simulation_view *view)
{
 if (!view->failure_reason)
 {
  view->set_state(0, NONE);
  view->failure_reason = 1;
 }
 simulation_view_close_channel(view);
}

#include "bitstream.h"
#include "network_message_types.h"
void simulation_update_encode(s_bitstream *stream, void *message);
bool simulation_update_decode(s_bitstream *stream, void *message);
void simulation_controller_set_action(s_simulation_controller *controller, s_player_action *input);

// Encodes a tick update into a buffer of capacity bytes and gets the size it takes there; always returns
// true. The array that nothing uses is there to match the original's code.
// @retail 0x685f0
bool simulation_update_write_to_buffer(long capacity, byte *destination, void *block, long *size)
{
 bool result = true;
 s_bitstream stream;
 byte scratch[0x4048];
 stream.data = destination;
 stream.size_in_bytes = capacity;
 memset(destination, 0, capacity);
 stream.bit_position = 0;
 stream.checkpoint_count = 0;
 stream.error = false;
 stream.discarded_bit_count = 0;
 stream.rollback_count = 0;
 stream.byte_alignment = 1;
 stream.mode = 1;
 simulation_update_encode(&stream, block);
 *size = (stream.bit_position + 7) / 8;
 return result;
}

// Decodes a tick update from a buffer; false if it is not valid. A stream that starts with the debug marker
// 'debg' (0x64656267) is refused.
// @retail 0x68670
bool simulation_update_read_from_buffer(void *block, byte *source, long size)
{
 s_bitstream stream;
 stream.data = source;
 stream.size_in_bytes = size;
 bool result = false;
 memset(block, 0, 0x4048);
 stream.byte_alignment = 1;
 stream.mode = 3;
 stream.bit_position = 0;
 stream.checkpoint_count = 0;
 stream.error = false;
 if (bitstream_read_number(&stream, 32) == 0x64656267)
  stream.error = true;
 else
 {
  stream.bit_position = 0;
  stream.error = false;
 }
 if (simulation_update_decode(&stream, block)) result = true;
 return result;
}

// Hands the actions of the players at this machine's controllers to the world, or on a synchronous client
// sends them to the authority. mask has a bit for each of the four controllers.
// @retail 0x69040
void simulation_world_submit_local_actions(c_simulation_world_state *world, s_player_action *actions, dword mask)
{
 if (world->state != 3)
 {
  for (long i = 0; i < 4; i++, actions++)
  {
   if (mask & (1 << i))
   {
    s_simulation_controller *controller = (s_simulation_controller *)simulation_world_find_player_by_controller(world,
     (s_replication_machine_address *)&world->local_address, i);
    if (controller) simulation_controller_set_action(controller, actions);
   }
  }
 }
 else
 {
  c_simulation_view *view = 0;
  s_view_iterator iterator = { 0xa, 0 };
  world_next_view(world, &iterator, &view);
  view->send_player_update(mask, (const s_simulation_player_state *)actions);
 }
}

bool simulation_view_start_sending_state(c_simulation_view *view);

/* whether a client view of this type is sent the game state from a buffer (2) or only entities (4) */
static __forceinline bool view_needs_join_buffer(short type)
{
 bool result;
 switch (type)
 {
 case 2: result = true; break;
 case 4: result = false; break;
 default: __assume(0);
 }
 return result;
}

/* whether the view already carries every confirmed player of the world */
static __forceinline bool view_has_world_players(c_simulation_world_state *world, c_simulation_view *view)
{
 dword current = view->player_mask;
 dword players = simulation_world_get_confirmed_players(world);
 return (current & players) == players;
}

/* lets the entity channel of a view send; before that it reports no entities to send */
static __forceinline void handle_table_enable(c_replication_entity_channel *table)
{
 table->can_send = true;
}

// Takes the join of a client view one step on. Returns 0 while it goes on, 1 when all has been delivered and
// 3 when it failed. At game time 0 the game state is not sent. Only maximum_join_buffer_count views are sent
// the state at a time, and after a failure it waits to try again.
// @retail 0x6a040
long simulation_world_advance_view_join(c_simulation_world_state *world, c_simulation_view *view)
{
 long result = 0;
 long state = view->state;
 if (state < 3)
 {
  bool ready = view_needs_join_buffer(view->type);
  if (!ready)
   ready = view_has_world_players(world, view);
  if (ready)
  {
   long id = view->state_id;
   view->set_state(3, id);
  }
 }
 state = view->state;
 if (state == 3)
 {
  if (!view_needs_join_buffer(view->type))
  {
   handle_table_enable(&((c_replication_view_storage *)view->data)->handles);
   long id = view->state_id;
   view->set_state(4, id);
  }
  else
  {
   bool ready = false;
   if (g_game_time_globals->game_time == 0)
    ready = true;
   else
   {
    bool available = true;
    long count = 0;
    s_view_iterator iterator = {4, 0};
    c_simulation_view *other;
    while (world_next_view(world, &iterator, &other))
     if (other->buffer) count++;
    if (count >= g_network_configuration.maximum_join_buffer_count) available = false;
    long time = *(long *)world->last_send_failure_time;
    if ((time == NONE || network_clock_elapsed(time) >= g_network_configuration.state_send_retry_time) && available)
    {
     if (simulation_view_start_sending_state(view))
      ready = true;
     else
     {
      long attempts = view->state_send_attempt_count;
      *(long *)world->last_send_failure_time = network_clock_now();
      if (attempts >= g_network_configuration.state_send_attempt_count) result = 3;
     }
    }
   }
   if (ready) view->set_state(4, view->state_id);
  }
 }
 if (view->state == 4)
 {
  bool complete = view->join_data_is_delivered();
  if (complete)
   complete = view_has_world_players(world, view);
  if (!complete)
   result = 0;
  else
   result = 1;
 }
 if (result == 1)
 {
  if (view->state == 4 && world->connection_state == 4)
  {
   if (!view_needs_join_buffer(view->type))
    view->has_pending_entity();
   else if (view->buffer)
    view->release_buffer();
   view->set_state(5, view->state_id);
  }
 }
 else if (result == 3 && view->failure_reason == 0)
 {
  if (view->state != 0 || view->state_id != NONE)
  {
   struct { long state; long id; } message;
   memset(&message, 0, sizeof(message));
   view->state = 0;
   view->state_id = NONE;
   message.state = 0;
   message.id = NONE;
   if (view->channel_index != NONE)
    network_observer_send_message(view->observer, 3, view->channel_index, false, 0x25, sizeof(message), &message);
   view->update_established();
  }
  view->failure_reason = 3;
 }
 return result;
}


// Takes the handshake or join of every client view that is not yet in the running game one step on.
// @retail 0x69d50
void simulation_world_authority_update_late_joins(c_simulation_world_state *world)
{
 if (world->state != 1)
 {
  s_view_iterator iterator = {0x14, 0};
  c_simulation_view *view;
  while (world_next_view(world, &iterator, &view))
  {
   if (!view->failure_reason && !view->is_synchronized && view->state != 5)
   {
    if (view->established()) simulation_world_advance_view_join(world, view);
    else simulation_world_advance_view_handshake(world, view);
   }
  }
 }
}

// Takes the joins of the machines waited for one step on, and starts to run when all have ended, well or
// not, or when simulation_join_time is over.
// @retail 0x69c80
void simulation_world_authority_update_joining(c_simulation_world_state *world)
{
 dword machines = world->owner->machine_mask;
 dword attempted = 0;
 dword completed = 0;
 long elapsed = world_time_since(world->connection_state_time);
 for (long i = 0; i < 16; i++)
 {
  dword bit = 1 << i;
  if ((machines & bit) && i != *(long *)((byte *)world + 0x14))
  {
   c_simulation_view *view = simulation_world_find_view_by_machine(world, i);
   attempted |= bit;
   if (view && !view->failure_reason)
   {
    if (view->established())
    {
     if ((world->joining_machine_mask & bit) && simulation_world_advance_view_join(world, view)) completed |= bit;
    }
    else simulation_world_advance_view_handshake(world, view);
   }
  }
 }
 if (!(attempted & (world->joining_machine_mask & ~completed)) || elapsed >= g_network_configuration.simulation_join_time)
  simulation_world_start_running(world);
}

void simulation_view_send_update(c_simulation_view *view, void *block);

// Sends a tick update to every synchronous client view.
// @retail 0x69880
void simulation_world_send_update_to_views(c_simulation_world_state *world, void *block)
{
 // Written this way to match the original's code.
 void *const *block_reference = &block;
 s_view_iterator iterator = {4, 0};
 c_simulation_view *view;
 while (world_next_view(world, &iterator, &view))
  simulation_view_send_update(view, block);
}

// Runs the step that fits the state of the world, as authority or client, and updates the view baselines.
// @retail 0x68f30
void simulation_world_update(c_simulation_world_state *world)
{
 if (world->state != 3 && world->state != 5)
 {
  long state = world->connection_state;
  if (!(state >= 4 && state <= 6) && state != 3 && state != 1)
   simulation_world_authority_start_joining(world);
  if (world->connection_state == 3) simulation_world_authority_update_joining(world);
  if (world->connection_state == 4) simulation_world_authority_update_late_joins(world);
  if (world->connection_state == 5) simulation_world_restart_view_joins(world);
  simulation_world_confirm_players(world);
 }
 else
 {
  long state = world->connection_state;
  if (!(state >= 4 && state <= 6) && state != 3 && state != 1)
   simulation_world_client_start_joining(world);
  if (world->connection_state == 3) simulation_world_client_update_joining(world);
  if (world->connection_state != 4 && world->connection_state != 1) simulation_world_client_check_give_up(world);
  state = world->connection_state;
  if ((state >= 4 && state <= 6) || state == 3) simulation_world_client_check_connection(world);
  simulation_world_send_player_acknowledge(world, false);
 }
 s_view_iterator iterator = {0xffffffff, 0};
 c_simulation_view *view;
 while (world_next_view(world, &iterator, &view)) view->update_baseline();
}


void simulation_world_distribute_player_controls(c_simulation_world_state *world, dword mask, const byte *input);
void simulation_world_distribute_actor_controls(c_simulation_world_state *world, dword mask, const byte *input);

// Passes a tick update on to the clients: the whole of it in a synchronous game, only the controls of the
// players and actors in a distributed one. Then the world expects the update with the next number. The layout
// of an update is at simulation_world_fill_tick_update.
// @retail 0x684e0
void simulation_distribute_tick_update(byte *block)
{
 long state = SIMULATION_WORLD->state;
 if (state != 3 && state != 5)
 {
  c_simulation_world_state *world = SIMULATION_WORLD;
  if (state == 2) simulation_world_send_update_to_views(SIMULATION_WORLD, block);
  else if (state == 4)
  {
   simulation_world_distribute_player_controls(SIMULATION_WORLD, *(dword *)(block + 8), block + 0xc);
   simulation_world_distribute_actor_controls(world, *(dword *)(block + 0x5cc), block + 0x610);
  }
 }
 SIMULATION_WORLD->expected_tick_sequence = *(long *)block + 1;
}

struct c_entry_table
{
 void reset_entries();
};

struct s_world_disposal_state
{
 void *vtable;
 bool initialized;
 byte unknown05[3];
 long world;
 byte *owner;
 void *definitions;
};

// Disconnects the world, frees its views, players, actors and entities, and marks it unused.
// @retail 0x68e20
void __stdcall simulation_world_dispose(c_simulation_world_state *world)
{
 simulation_world_disconnect(world);
 while (world->view_count > 0)
 {
  c_simulation_view *view = world->views[world->view_count - 1];
  if (view)
  {
   if (view->type)
   {
    if (view->channel_index != NONE) simulation_view_close_channel(view);
    if (view->world) view->detach();
    view->type = 0;
   }
   c_replication_view_storage *storage = (c_replication_view_storage *)view->data;
   long index = view->datum_index;
   record_pool_release((s_record_pool *)g_simulation_views, index);
   if (storage)
   {
    storage->~c_replication_view_storage();
    record_pool_release((s_record_pool *)g_simulation_distributed_views, index);
   }
  }
 }
 world->clear_players();
 world->clear_actors();
 if (world->state == 4 || world->state == 5)
 {
  s_world_disposal_state *messages = (s_world_disposal_state *)((byte *)world->distribution + 0xa0ac);
  *(long *)(messages->owner + 4) = 0;
  messages->world = 0;
  messages->owner = 0;
  messages->definitions = 0;
  messages->initialized = false;
  s_world_disposal_state *entities = (s_world_disposal_state *)((byte *)world->distribution + 0x2098);
  ((c_entry_table *)entities)->reset_entries();
  *(long *)entities->owner = 0;
  entities->initialized = false;
  entities->world = 0;
  entities->owner = 0;
  entities->definitions = 0;
 }
 world->owner = 0;
 world->distribution = 0;
 world->state = 0;
}

extern bool g_main_map_restart_in_progress;
extern long g_simulation_definition_registry;
void game_results_finish_incomplete(void);
void simulation_world_initialize(s_simulation_world_owner *owner, void *definitions,
 s_simulation_distribution *distribution, c_simulation_world_state *world);

// Turns the world of an authority into that of a client, because another machine hosts now: the world is set
// up again for the client mode, 2 or 4, and keeps its watcher, distribution and address. Always returns true.
// The only caller, simulation_watcher_update, never calls it for a local world or a client. The switch is
// written this way to match the original's code.
// @retail 0x6ae20
bool simulation_world_become_client(c_simulation_world_state *world)
{
 switch (world->state)
 {
 case 2:
 case 4:
 {
  long mode = world->state == 2 ? 2 : 4;
  s_simulation_world_owner *owner = world->owner;
  s_simulation_distribution *distribution = world->distribution;
  long local = *(long *)((byte *)world + 0x14);
  s_machine_address address = world->local_address;
  byte preserve = world->can_create_views;
  simulation_world_dispose(world);
  if (g_game_results.enabled) g_game_results.enabled = false;
  g_current_game_options->mode = mode;
  g_simulation_awaiting_first_authority = false;
  simulation_world_initialize(owner, (void *)g_simulation_definition_registry, distribution, world);
  world->local_address = address;
  world->has_local_address = true;
  *(long *)((byte *)world + 0x14) = local;
  simulation_world_rebuild_players(world);
  if (preserve) world->can_create_views = true;
 }
  break;
 default: __assume(0);
 }
 return true;
}

void replication_table_take_ownership(s_handle_peers *peers);
void object_placement_spawn_map_objects(bool skip_existing);
void object_placement_spawn_missing_bsp_objects(void);
void breakable_surface_release_groups(void);
void breakable_surface_build_groups(void);
void __stdcall game_engine_on_authority_change(void *engine);
void game_results_rearrange_players(void);
void game_results_mark_active_teams(void);

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Turns the world of a client into that of the authority, because this machine hosts now. A synchronous
// client cannot while it still receives its join data, and the result is false. A distributed client takes
// over the entities it has, and creates the map's objects that are missing.
// @retail 0x6aee0
bool simulation_world_become_authority(c_simulation_world_state *world)
{
 bool result = false;
 switch (world->state)
 {
 case 3:
  if (!world_receiving_join_data(world))
 {
  s_simulation_world_owner *owner = world->owner;
  s_simulation_distribution *distribution = world->distribution;
  long local = *(long *)((byte *)world + 0x14);
  s_machine_address address = world->local_address;
  byte preserve = world->can_create_views;
  simulation_world_dispose(world);
  *(byte *)&g_current_game_options->mode = 3;
  _ReadWriteBarrier();
  simulation_world_initialize(owner, (void *)g_simulation_definition_registry, distribution, world);
  world->local_address = address;
  world->has_local_address = true;
  *(long *)((byte *)world + 0x14) = local;
  simulation_world_rebuild_players(world);
  if (preserve) world->can_create_views = true;
  g_simulation_restart_requested = false;
  world_enter_substate_3(world, 0);
  simulation_world_start_running(world);
  result = true;
 }
  break;
 case 5:
 {
  simulation_world_disconnect(world);
  world->state = 4;
  g_current_game_options->mode = 5;
  replication_table_take_ownership((s_handle_peers *)world->distribution);
  simulation_world_rebuild_players(world);
  object_placement_spawn_map_objects(true);
  object_placement_spawn_missing_bsp_objects();
  breakable_surface_release_groups();
  breakable_surface_build_groups();
  void *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
  if (engine) game_engine_on_authority_change(engine);
  if (g_game_engine_table[g_multiplayer_match_state->engine_index])
  {
   g_game_results.enabled = true;
   g_game_results.locked = false;
   game_results_rearrange_players();
   game_results_mark_active_teams();
  }
  g_simulation_restart_requested = false;
  result = true;
 }
  break;
 default: __assume(0);
 }
 return result;
}
#pragma function(_ReadWriteBarrier)

byte g_simulation_restarting;
void simulation_world_reset_replication(c_simulation_world_state *world);
void main_restart_current_map(void);

// Empties the replicated state of the world and starts the current game again.
// @retail 0x687b0
void simulation_restart_game(void)
{
 c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
 g_simulation_restarting = true;
 simulation_world_reset_replication(world);
 main_restart_current_map();
 g_simulation_restart_requested = false;
 g_simulation_restarting = false;
}

bool simulation_watcher_update(s_simulation_world_owner *watcher);
bool game_decides_own_outcomes(void);
bool game_finish_countdown_done(void);
bool game_mode_uses_network(void);
void __stdcall main_menu_request(long value);

// Updates the simulation each frame: halts or restarts it if that was asked for, updates the watcher and the
// world, and halts a client that is out of sync. A game that does not use the network goes back to the main
// menu when the countdown to its end has run out.
// @retail 0x680f0
void simulation_update(void)
{
 if (!g_simulation_initialized || g_simulation_halted || !g_current_game_options || !g_current_game_options->is_running) goto done;
 if (g_simulation_halt_requested)
 {
  simulation_halt();
  if (g_simulation_halted) goto done;
 }
 if (g_simulation_restart_requested)
 {
  simulation_restart_game();
  if (g_simulation_halted) goto done;
 }
 if (!simulation_watcher_update((s_simulation_world_owner *)g_simulation_session_tracker)) simulation_halt();
 if (g_simulation_halted) goto done;
 simulation_world_update((c_simulation_world_state *)g_simulation_shared_game);
 if (g_simulation_halted) goto done;
 {
  long state = ((c_simulation_world_state *)g_simulation_shared_game)->state;
  c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
  if ((state == 3 || state == 5) && world->is_out_of_sync)
  {
   simulation_halt();
   if (g_simulation_halted) goto done;
  }
 }
 {
  bool (*query_mode)(void) = game_decides_own_outcomes;
  bool (*query_pending)(void) = game_finish_countdown_done;
  bool (*query_network)(void) = game_mode_uses_network;
  if (query_mode() && query_pending() && !query_network()) main_menu_request(6);
 }
done:
 return;
}

struct s_simulation_distribution_dispatchers;
extern s_simulation_distribution_dispatchers *g_simulation_distribution;
void simulation_watcher_reset(s_simulation_world_owner *watcher);
void simulation_watcher_initialize_machines(s_simulation_world_owner *watcher);
void game_results_start(void);

// The flags are cleared through a reference to match the original's code.
static __forceinline void flag_clear(byte &flag)
{
 flag = false;
}

// Sets up the world, the watcher and the game results for a new map. A restart of the map leaves them alone.
// @retail 0x67ee0
void simulation_begin_map(void)
{
 if (!g_main_map_restart_in_progress)
 {
  flag_clear(g_simulation_halt_requested);
  flag_clear(g_simulation_halted);
  long mode = g_current_game_options->mode;
  s_simulation_distribution *distribution = 0;
  if (mode >= 4 && mode <= 5)
   distribution = (s_simulation_distribution *)g_simulation_distribution;
  simulation_world_initialize((s_simulation_world_owner *)g_simulation_session_tracker, (void *)g_simulation_definition_registry,
   distribution, (c_simulation_world_state *)g_simulation_shared_game);
  s_simulation_world_owner *watcher = (s_simulation_world_owner *)g_simulation_session_tracker;
  watcher->world = (c_simulation_world_state *)g_simulation_shared_game;
  watcher->session = 0;
  *(long *)watcher->observer = 0;
  simulation_watcher_reset(watcher);
  simulation_watcher_initialize_machines((s_simulation_world_owner *)g_simulation_session_tracker);
  game_results_start();
  g_simulation_awaiting_first_authority = true;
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
struct s_z_transform_state;
__declspec(noinline) bool motion_state_is_valid(const s_z_transform_state *state);
void simulation_player_apply_motion(long player_index, s_player_object_motion *motion);
bool __stdcall simulation_controller_get_action(s_simulation_controller *controller, s_player_action *output);
bool __stdcall simulation_world_actor_get_control(s_simulation_world_actor *actor, long *index, s_unit_control_input *state);
c_simulation_view *simulation_world_find_view_by_address(c_simulation_world_state *world, const s_machine_address *address);

/* the first part of a tick update: the actions of the players and the control states of the actors, each with
   a mask of those that are set */
struct s_simulation_tick_controls
{
 dword unknown00[2];
 dword player_mask;
 s_player_action actions[16];
 dword actor_mask;
 long actor_indices[16];
 dword actor_states[16][0x1f];
};

// Collects the actions of all players and the control states of all actors for a tick update. On the
// authority of a distributed game it also applies the motion that the machines of remote players sent for
// them.
// @retail 0x69110
void __stdcall simulation_world_collect_controls(c_simulation_world_state *world, s_simulation_tick_controls *input)
{
 input->player_mask = 0;
 input->actor_mask = 0;
 s_simulation_world_player *player = world->players;
 for (long i = 0; i < 16; i++, player++)
 {
  if (player->player_index != NONE &&
   simulation_controller_get_action((s_simulation_controller *)player, &input->actions[i]))
   input->player_mask |= 1 << i;
 }
 const long *state_cursor = &world->players[0].control_mode;
 for (long j = 0; j < 16; j++, state_cursor = (const long *)((const byte *)state_cursor + sizeof(s_simulation_world_player)))
 {
  s_simulation_world_player *player = (s_simulation_world_player *)((byte *)state_cursor - 8);
  if (player->player_index != NONE && *state_cursor == 4)
  {
   c_simulation_view *view = simulation_world_find_view_by_address((c_simulation_world_state *)player->world,
    (const s_machine_address *)player->machine);
   if (view)
   {
    c_control_replicator *source = (c_control_replicator *)((byte *)view->data + 0x5098);
    if (source)
    {
     dword bit = 1 << player->player_index;
     if (source->received_motion_mask & bit)
     {
      s_player_object_motion motion;
      memcpy(&motion, &source->motion_states[player->player_index], sizeof(motion));
      source->received_motion_mask &= ~bit;
      if (motion_state_is_valid((const s_z_transform_state *)&motion))
       simulation_player_apply_motion(player->datum_index, &motion);
     }
    }
   }
  }
 }
 long k = 0;
 s_simulation_world_actor *actor = world->actors;
 for (; k < 16; k++, actor++)
 {
  if (actor->actor_index != NONE &&
   simulation_world_actor_get_control(actor, &input->actor_indices[k], (s_unit_control_input *)input->actor_states[k]))
   input->actor_mask |= 1 << k;
 }
}

void __stdcall simulation_watcher_collect_player_updates(s_simulation_world_owner *watcher, long *count, s_simulation_player_update *updates);

/* The layout of a tick update (0x4048 bytes):
     0x0000  its number
     0x0004  whether the simulation is running
     0x0008  the player and actor controls (s_simulation_tick_controls), filled in only while it is running
     0x0dd0  whether the machines changed, then their mask and addresses
     0x0e38  the number of player updates, then up to 64 of them (s_simulation_player_update)
     0x403c  whether the clients are to run the callbacks of a save
     0x4040  the game time
     0x4044  the random seed */
// Fills in the update of the next tick from the game, or on a synchronous client takes it from the queue.
// @retail 0x69260
void simulation_world_fill_tick_update(c_simulation_world_state *world, s_simulation_block_data *block)
{
	byte *data = (byte *)block;
	if (world->state != 3)
	{
		block->size = world->expected_tick_sequence;
		*(long *)(data + 0x4040) = g_game_time_globals->game_time;
		bool *valid = (bool *)(data + 0xdd0);
		s_simulation_watcher_state *state = (s_simulation_watcher_state *)(data + 0xdd4);
		*(dword *)(data + 0x4044) = g_random_seeds->deterministic_seed;
		simulation_take_machine_change(valid, state);
		simulation_watcher_collect_player_updates((s_simulation_world_owner *)g_simulation_session_tracker, (long *)(data + 0xe38), (s_simulation_player_update *)(data + 0xe3c));
		bool active = simulation_is_running();
		*(bool *)(data + 4) = active;
		if (active)
		{
			simulation_world_collect_controls(world, (s_simulation_tick_controls *)block);
			if (world->state != 3 && world->state != 5 && world->save_sync_pending)
			{
				*(bool *)(data + 0x403c) = true;
				world->save_sync_pending = false;
			}
		}
	}
	else
		simulation_world_update_queue_pop(world, block);
}

// Gets the update of the next tick. A client is out of sync when the number, game time or random seed of the
// update differ from its own.
// @retail 0x682e0
void simulation_get_next_tick_update(s_simulation_block_data *block)
{
	memset(block, 0, sizeof(*block));
	simulation_world_fill_tick_update(SIMULATION_WORLD, block);
	c_simulation_world_state *world = SIMULATION_WORLD;
	if ((world->state == 3 || world->state == 5) &&
		!((world->state == 3 || world->state == 5) && world->is_out_of_sync))
	{
		byte *data = (byte *)block;
		if (block->size != world->expected_tick_sequence || *(long *)(data + 0x4040) != g_game_time_globals->game_time ||
			*(dword *)(data + 0x4044) != g_random_seeds->deterministic_seed)
			world->is_out_of_sync = true;
	}
}

struct s_object;
struct s_simulation_player_identity;
s_object *object_try_get(long object_index, dword type_mask);
void unit_apply_control_state(long object_index, void *control);
void players_set_machines(dword valid_mask, const s_machine_address *addresses);
bool simulation_player_leave_if_present(const s_simulation_player_identity *identity);
bool simulation_player_swap_slots(const s_simulation_player_update *update);
bool simulation_player_remove_if_left(const s_simulation_player_identity *identity);
bool __stdcall simulation_player_add_or_rejoin(const s_simulation_player_update *update);
bool __stdcall simulation_player_set_configuration(const s_simulation_player_update *update);

// The functions called here stay calls, as in the original's code.
#pragma inline_depth(0)
// Applies a tick update to the game: the controls of the actors, the machines, and the players that leave,
// swap slots, are removed, join or change. A player update that cannot be applied halts the simulation.
// @retail 0x683a0
void __stdcall simulation_apply_tick_update(byte *block)
{
	s_simulation_tick_controls *input = (s_simulation_tick_controls *)block;
	for (long i = 0; i < 16; i++)
	{
		if (input->actor_mask & (1 << i))
		{
			if (object_try_get(input->actor_indices[i], 3))
				unit_apply_control_state(input->actor_indices[i], input->actor_states[i]);
		}
	}
	if (*(bool *)(block + 0xdd0))
		players_set_machines(*(dword *)(block + 0xdd4), (const s_machine_address *)(block + 0xdd8));
	for (long j = 0; j < *(long *)(block + 0xe38); j++)
	{
		s_simulation_player_update *update = (s_simulation_player_update *)(block + 0xe3c) + j;
		bool result;
		switch (update->type)
		{
		case 0:
			result = simulation_player_leave_if_present((const s_simulation_player_identity *)update);
			break;
		case 1:
			result = simulation_player_swap_slots(update);
			break;
		case 2:
			result = simulation_player_remove_if_left((const s_simulation_player_identity *)update);
			break;
		case 3:
			result = simulation_player_add_or_rejoin(update);
			break;
		case 4:
			result = simulation_player_set_configuration(update);
			break;
		default:
			result = false;
			break;
		}
		if (!result)
		{
			g_simulation_halt_requested = true;
			break;
		}
	}
	if (*(bool *)(block + 0x403c) &&
		(SIMULATION_WORLD->state == 3 || SIMULATION_WORLD->state == 5))
	{
		for (short k = 0; k < 4; k++)
			g_game_state_module_callback_table[k](0);
		g_game_state_module_callback_table[4](0);
	}
}
#pragma inline_depth(255)

bool simulation_watcher_changed(s_simulation_world_owner *watcher);

// Makes, applies and sends an update when the watcher has changes. It is for frames in which no ticks run.
// @retail 0x681e0
void simulation_flush_watcher_changes(void)
{
	s_simulation_block_data block;
	if (g_simulation_initialized && g_current_game_options && g_current_game_options->is_running && !g_simulation_halted &&
		simulation_watcher_changed((s_simulation_world_owner *)g_simulation_session_tracker))
	{
		simulation_get_next_tick_update(&block);
		simulation_apply_tick_update((byte *)&block);
		simulation_distribute_tick_update((byte *)&block);
	}
}
