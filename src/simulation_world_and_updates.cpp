// @flags /O2 /Ob1 /arch:SSE /Gr
/* The simulation world (g_simulation_shared_game) keeps the machines of a game in step. It holds the views
   of remote machines, the players and actors and the queue of tick updates. Each view tracks one connection.
   This file manages the world's connection, lets machines join, changes the world's role when the host
   changes, and makes, applies and sends tick updates. It also rates each player's connection for the scoreboard.
   The watcher follows session membership. The authority (the host) sends ticks to synchronous clients
   and changes to individual entities to distributed clients.
   Start at simulation_update, which runs once a frame. For the ticks themselves the entry points are
   simulation_get_next_tick_update, simulation_apply_tick_update and simulation_distribute_tick_update. */

#include "object_kinds.h"
#include "network_message_types.h"
#include "bitstream_vectors.h"
#include "base_definitions.h"
#include "player_datum.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "game_state_memory.h"
#include "simulation_view_records.h"
#include "simulation_message_records.h"
#include "simulation_event_dispatch_and_controls.h"
#include "network_configuration_records.h"
#include "session_channel_observer.h"
#include "network_session_records.h"

#include "simulation_world_and_updates.h"
#include "record_pool.h"
#include "simulation_session_tracking.h"
#include "unit_object_type.h"
#include "camera_modes.h"
#include "texture_cache_bitmaps.h"
#include "main_requests.h"
#include "game_state_modules.h"
#include "zlib_block_decompress.h"
#include "zlib_block_compress.h"
#include "network_memory_dispose.h"
#include "simulation_remote_machine_view.h"
#include "game_loop.h"
#include "network_bandwidth_estimate.h"
#include "simulation_update_encoding.h"
#include "simulation_event_queue.h"
#include "player_lifecycle.h"
#include "game_results_record_and_updates.h"
#include "replication_entity_table.h"
#include "scenario_object_placement.h"
#include "breakable_surface_groups.h"
#include "game_engine_authority_transfer.h"
#include "main_map_transitions.h"
#include "main_map_resources.h"
#include "simulation_control_packets.h"
#include "simulation_controller_action.h"
#include "object_queries.h"
#include "simulation_player_updates.h"
#include "window_manager.h"
#include "port_differences.h"

#define k_all_view_types 0xffffffff
#define k_bits_per_kibibit_real 1024.0f
#define k_rate_to_tenths_real 10.0f

enum
{
	k_bits_per_kibibit = 1024,
	k_rate_to_tenths = 10,
	k_unlimited_ticks = 0x7fffffff,
	k_stall_update_distance = 0x81  // the host waits once a client is 128 ticks behind
};

// How far simulation_world_advance_view_join has got with a client.
enum
{
	_join_pending = 0,
	_join_complete = 1,
	_join_send_failed = 3
};

// The measurements in s_player_connection_statistics::values.
enum
{
	_quality_delay = 0,
	_quality_packet_rate = 1,
	_quality_received_rate = 2,
	_quality_loss = 3
};

// The quality display reads session->member_count through a pointer to membership_version
// to match the original's code. These are the three consecutive fields of c_network_game_session.
struct s_connection_quality_members
{
	long membership_version;
	long leader_index;
	long member_count;
};

real g_simulation_connection_rate_scale = 0.1f;

// The barriers in this file keep the order of the original's code.
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Writes the connection rating and returns true if the scoreboard should show it.
// The worst of the four measurements sets the rating from 1 to quality_level_count.
// Only an online session with a current member list and more than one machine shows it.
// @retail 0x68a90
bool simulation_connection_get_quality(s_player_connection_statistics *entry, long *quality)
{
	bool result = false;
	long minimum = g_network_configuration.quality_level_count;
	// Display quality only for a live membership with another machine.
	if (g_simulation_initialized)
	{
		c_network_game_session *session = g_simulation_session_tracker->session;
		if (session && session->network_type == _network_session_type_online)
		{
			s_connection_quality_members *members = 0;
			if (session->state && session->membership_version != NONE)
				members = (s_connection_quality_members *)&session->membership_version;
			if (members && members->member_count > 1)
				result = true;
		}
	}
	// A measurement can improve as its value rises or falls. Score each in its own range.
	real rate_scale = g_simulation_connection_rate_scale;
	for (dword i = 0; i < NUMBEROF(entry->values); i++)
	{
		real measurement;
		switch (i)
		{
		case _quality_delay:
			measurement = (real)entry->values[_quality_delay];
			break;
		case _quality_packet_rate:
			measurement = (real)entry->values[_quality_packet_rate] * rate_scale;
			break;
		case _quality_received_rate:
			measurement = (real)entry->values[_quality_received_rate] * rate_scale * k_bits_per_kibibit_real;
			break;
		case _quality_loss:
			measurement = (real)entry->values[_quality_loss];
			break;
		default:
			__assume(0);
		}
		long best = g_network_configuration.quality_ranges[i][0];
		long worst = g_network_configuration.quality_ranges[i][1];
		// The barrier preserves the second read of the lower-quality endpoint.
		real fraction;
		if (best > worst)
		{
			if (measurement >= (real)best)
				fraction = 1.0f;
			else if (measurement <= (real)worst)
				fraction = 0.0f;
			else
			{
				_ReadWriteBarrier();
				worst = g_network_configuration.quality_ranges[i][1];
				fraction = (measurement - (real)worst) / (real)(best - worst);
			}
		}
		else
		{
			if (measurement <= (real)best)
				fraction = 1.0f;
			else if (measurement >= (real)worst)
				fraction = 0.0f;
			else
			{
				_ReadWriteBarrier();
				worst = g_network_configuration.quality_ranges[i][1];
				fraction = ((real)worst - measurement) / (real)(worst - best);
			}
		}
		// Round to a display level and keep the weakest measurement.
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

#define SIMULATION_WORLD ((c_simulation_world_state *)g_simulation_shared_game)

// Gets the stage of joining for the joining screen, or _connection_stage_none without a simulation.
// @retail 0x687e0
long simulation_get_connection_stage(void)
{
	long result = _connection_stage_none;
	if (g_simulation_initialized)
		result = simulation_watcher_get_connection_stage(g_simulation_session_tracker);
	return result;
}

void simulation_controller_initialize(s_simulation_controller *controller, c_simulation_world_state *world,
	long player_slot, long player_datum_index, long control_mode,
		const t_player_key *key, const s_machine_address *machine);

// Returns true if it writes the channel's delay, assigned packet rate, received rate and packet loss.
// The units are those of s_player_connection_statistics. Without a view or a measurement it returns
// false and leaves all four outputs untouched.
// @retail 0x68800
bool simulation_view_get_connection_statistics(c_simulation_view *view,
	long *delay, long *rate, long *received_rate, long *loss_percent)
{
	s_network_observer *observer = g_simulation_session_tracker->channel_monitor;
	bool result = false;
	long measured_delay;
	real assigned_rate;
	long measured_received;
	long measured_loss;
	if (view && observer)
	{
		long view_channel = view->channel_index;
		if (network_observer_channel_get_quality(view_channel, observer,
			&measured_delay, &assigned_rate, &measured_received, &measured_loss))
		{
			*delay = measured_delay;
			real scaled = assigned_rate * k_rate_to_tenths_real;
			long rounded_rate;
			__asm
			{
				fld scaled
			}
			__asm
			{
				fistp rounded_rate
			}
			*rate = rounded_rate;
			*received_rate = measured_received * k_rate_to_tenths / k_bits_per_kibibit;
			scaled = (real)measured_loss;
			long rounded_loss;
			__asm
			{
				fld scaled
			}
			__asm
			{
				fistp rounded_loss
			}
			*loss_percent = rounded_loss;
			result = true;
		}
	}
	return result;
}

// Sets up the player's record in the world and selects where the player's actions come from.
// Resets a local player's camera if players control the cameras. A distributed client forwards its own
// controls and gets remote controls from the host.
// Both calls stay out of line here, as in the original's code.
#pragma inline_depth(0)
// @retail 0x694c0
void simulation_world_add_player(c_simulation_world_state *world, long player_index)
{
	long index = player_index & k_player_slot_mask;
	s_player_datum *player = &((s_player_datum *)g_player_records->data)[index];
	short local_index = player->user_index;
	bool local = local_index != NONE;
	long control_mode;
	switch (g_current_game->simulation_mode)
	{
	case _simulation_local:
		control_mode = _control_local;
		break;
	case _simulation_synchronous_client:
	case _simulation_synchronous_authority:
		control_mode = local ? _control_local : _control_remote_synchronous;
		break;
	case _simulation_distributed_client:
		control_mode = local ? _control_local_client : _control_remote_on_client;
		break;
	case _simulation_distributed_authority:
		control_mode = local ? _control_local : _control_remote_on_host;
		break;
	default:
		__assume(0);
	}
	if (local)
		camera_reset_player_view(local_index);
	// The controller uses the same player slot with a typed action and world pointer.
	simulation_controller_initialize((s_simulation_controller *)&world->players[index], world,
		index, player_index, control_mode, &player->key, &player->machine_address);
}
#pragma inline_depth()

// Assigns a unit to an actor slot and returns the slot index. A specified slot may already be occupied.
// An index of -1 selects the first free slot and returns -1 if all 16 are taken.
// @retail 0x6a690
long simulation_world_add_actor(long actor_slot_index, c_simulation_world_state *world, long unit_index)
{
	if (actor_slot_index == NONE)
	{
		long i = 0;
		do
		{
			if (world->actors[i].actor_index == NONE)
			{
				actor_slot_index = i;
				break;
			}
			i++;
		} while (i < k_actor_control_count);
	}
	if (actor_slot_index != NONE)
	{
		s_simulation_world_actor *actor = &world->actors[actor_slot_index];
		actor->world = (long)world;
		actor->actor_index = actor_slot_index;
		actor->unit_index = unit_index;
		actor->time = NONE;
		unit_control_state_set_defaults((s_unit_control_input *)actor->state);
	}
	return actor_slot_index;
}

// Leaves the world unused, with empty player and actor slots, until simulation_world_initialize sets it up.
// @retail 0x814f0
c_simulation_world_state::c_simulation_world_state()
{
	c_simulation_world_state *world = this;
	s_simulation_world_player *player = world->players;
	for (long i = 0; i < k_player_control_count; i++, player++)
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
	for (long j = 0; j < k_actor_control_count; j++, actor++)
	{
		actor->actor_index = NONE;
		actor->unit_index = NONE;
		actor->world = 0;
		actor->unknown0c[0] = 0;
	}
	world->state = _world_unused;
}

// Returns true if it stores the next view whose type is in the iterator's mask in out.
// It advances past that view. If none remain, it returns false and leaves out untouched.
// @retail 0x69470
bool world_next_view(c_simulation_world_state *world, s_view_iterator *iterator, c_simulation_view **out)
{
	bool result = false;

	while (iterator->index >= 0)
	{
		if (iterator->index >= (long)NUMBEROF(world->views))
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

// Tells whether this machine is the authority of the world. An unused world also returns true.
// @retail 0x67e10
bool simulation_world_has_authority(c_simulation_world_state *world)
{
	return world->state != _world_synchronous_client && world->state != _world_distributed_client;
}

// Returns true if the normal tick loop may run. The game must have an active level section (BSP),
// the connection must be running and the simulation must be initialized and not halted.
// A synchronous client can still run catch-up ticks while joining.
// @retail 0x68250
bool simulation_is_running(void)
{
	bool result = false;
	if (g_simulation_initialized)
	{
		if (g_current_game && g_current_game->is_running && g_current_game->active_bsp_index != NONE &&
			!g_simulation_halted && SIMULATION_WORLD->connection_state == _world_connection_running)
			result = true;
		else
			result = false;
	}
	return result;
}

// Returns true if an active world is waiting for its connection to reach the running state.
// An unused world or a halted simulation waits for nothing.
// @retail 0x68290
bool simulation_is_waiting_to_run(void)
{
	bool result = false;
	if (g_simulation_initialized && !g_simulation_halted)
	{
		c_simulation_world_state *world = SIMULATION_WORLD;
		if (world->state)
			result = world->connection_state != _world_connection_running;
	}
	return result;
}

// Stores the control state of an actor and its time, if this machine is the authority.
// The slot belongs to the unit in the simulation. Its AI actor has a separate index.
// @retail 0x690d0
void simulation_world_set_actor_control(c_simulation_world_state *world, long actor_slot_index, const dword *state)
{
	if (world->state != _world_synchronous_client && world->state != _world_distributed_client)
	{
		s_simulation_world_actor *actor = &world->actors[actor_slot_index];
		if (actor->actor_index != NONE)
		{
			actor->time = g_game_time_globals->game_time;
			memcpy(actor->state, state, sizeof(actor->state));
		}
	}
}

// Frees the player slot and removes its bit from the player mask of each established client view.
// @retail 0x69580
void simulation_world_remove_player(c_simulation_world_state *world, long player_index)
{
	long absolute_index = player_index & k_player_slot_mask;
	s_simulation_world_player *player = &world->players[absolute_index];
	player->world = 0;
	player->player_index = NONE;
	player->datum_index = NONE;
	player->control_mode = NONE;

	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = k_client_view_mask;
	iterator.index = 0;
	while (world_next_view(world, &iterator, &view))
	{
		if (view->connection_index != NONE && view->is_established)
			view->player_mask &= ~(1 << absolute_index);
	}
}

// Clears confirmation for every occupied player slot.
// @retail 0x69610
void simulation_world_unconfirm_players(c_simulation_world_state *world)
{
	for (short i = 0; i < k_player_control_count; i++)
	{
		s_simulation_world_player *player = &world->players[i];
		if (player->player_index != NONE && player->is_confirmed)
			player->is_confirmed = 0;
	}
}

// Returns true if the slot is occupied and the player is marked as confirmed.
// On the authority simulation_world_confirm_players checks the watcher and the client views.
// A distributed view counts once transfer starts. A synchronous view counts once the host
// marks it synchronized. Clients count players as confirmed from the start.
// @retail 0x696d0
bool simulation_world_player_is_confirmed(c_simulation_world_state *world, long player_index)
{
	bool result = false;
	s_simulation_world_player *player = &world->players[player_index & k_player_slot_mask];
	if (player->player_index != NONE)
		result = player->is_confirmed;
	return result;
}

// Returns a mask with one bit for each occupied player slot that is marked as confirmed.
// @retail 0x696f0
dword simulation_world_get_confirmed_players(c_simulation_world_state *world)
{
	dword mask = 0;
	for (long i = 0; i < k_player_control_count; i++)
	{
		s_simulation_world_player *player = &world->players[i];
		if (player->player_index != NONE && player->is_confirmed)
			mask |= 1 << i;
	}
	return mask;
}

// Returns a mask of the occupied player slots, without the players that some client does not know yet.
// A distributed view counts as soon as transfer starts. A synchronous view counts when the host marks it synchronized.
// @retail 0x6a480
dword simulation_world_get_shared_players(c_simulation_world_state *world)
{
	dword mask = 0;
	for (long i = 0; i < k_player_control_count; i++)
	{
		if (world->players[i].player_index != NONE)
			mask |= 1 << i;
	}

	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = k_client_view_mask;
	iterator.index = 0;
	while (world_next_view(world, &iterator, &view))
	{
		bool use_player_mask = view->type == _view_synchronous_client ?
			view->state >= _view_synchronized : view->state >= _view_start_transfer;
		if (use_player_mask)
			mask &= view->player_mask;
	}
	return mask;
}

// Empties the player slots.
// @retail 0x6a600
void c_simulation_world_state::clear_players(void)
{
	for (long i = 0; i < k_player_control_count; i++)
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

// Empties the actor slots.
// @retail 0x6a6f0
void c_simulation_world_state::clear_actors(void)
{
	for (long i = 0; i < k_actor_control_count; i++)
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

// Readies the game state for a joining machine, runs the before-save callbacks and gets its size.
// The caller must clear is_join_state_prepared again and run the after-save callback to restore physics.
// @retail 0x6a860
void simulation_world_prepare_join_data(c_simulation_world_state *world, long *size)
{
	for (short i = 0; i < k_before_save_callback_count; i++)
		g_game_state_module_callback_table[i](0);
	world->is_join_state_prepared = 1;
	*size = k_game_state_size;
}

// Returns true if it appends the chunk of join data to the active transfer.
// The chunk must be nonempty, start at the next expected offset and fit in the buffer
// of k_join_buffer_size bytes.
// @retail 0x6a990
bool world_buffer_append(c_simulation_world_state *world, long size, const void *data, long offset)
{
	bool result = false;
	if (world_receiving_join_data(world) && world->buffer_size == offset)
	{
		byte *buffer = world->buffer;
		if (buffer && offset >= 0 && size > 0 && offset + size <= k_join_buffer_size)
		{
			memcpy(buffer + offset, data, size);
			world->buffer_size += size;
			result = true;
		}
	}
	return result;
}

#include "texture_cache_allocation_retry.h"

// Returns true if it borrows a buffer from the texture cache for the compressed join data.
// It starts the received byte count at zero. If no buffer is available, it returns false.
// @retail 0x6a8a0
bool world_buffer_allocate(c_simulation_world_state *world)
{
	bool result = false;
	byte *buffer;
	buffer = (byte *)texture_cache_borrow_with_timeout(k_join_buffer_size, 0,
		0, 0, k_join_cache_pumps, k_join_buffer_timeout_seconds);
	world->buffer = buffer;
	if (buffer != NULL)
	{
		world->buffer_size = 0;
		result = true;
	}
	return result;
}

// Frees the block of a queued update.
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

// Returns true if it adds a copy of the tick update to the end of the queue.
// If allocation fails, it asks the allocator to release regions of memory that contain
// no live allocations and tries once more.
// If the retry fails, it returns false and leaves the queue unchanged.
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
		world->last_queued_update = data->tick_sequence;
		result = true;
	}
	return result;
}

// Copies the oldest queued update into data, removes it from the queue and frees its block.
// The caller must ensure the queue contains an update.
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
	iterator.mask = k_authority_view_mask;
	iterator.index = 0;
	world_next_view(world, &iterator, &view);
	return view;
}

// Finds the client view of the machine with the given index, or null.
// @retail 0x6ace0
c_simulation_view *simulation_world_find_view_by_machine(c_simulation_world_state *world, long machine_index)
{
	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = k_client_view_mask;
	iterator.index = 0;
	c_simulation_view *result = 0;
	while (world_next_view(world, &iterator, &view))
	{
		if (view->machine_index == machine_index)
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
	iterator.mask = k_client_view_mask;
	iterator.index = 0;
	while (world_next_view(world, &iterator, &view))
	{
		s_machine_address view_address = view->address;
		if (!memcmp(&view_address, address, sizeof(s_machine_address)))
			return view;
	}
	return 0;
}

// Finds the view with the given link connection, or null. The observer channel has a separate index.
// @retail 0x6adc0
c_simulation_view *simulation_world_find_view_by_connection(c_simulation_world_state *world, long connection_index)
{
	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = NONE;
	iterator.index = 0;
	c_simulation_view *result = 0;
	while (world_next_view(world, &iterator, &view))
	{
		if (view->connection_index == connection_index)
		{
			result = view;
			break;
		}
	}
	return result;
}

// Returns true if the game counts this machine as connected. An active world counts its own machine
// as connected even while joining. Other machines need a synchronized client view.
// Without a simulation every machine is ready.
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

// Confirms players that the watcher and all participating client views recognize.
// The watcher must have the same key in the slot. The player must still be in the game and must
// not be invalidated. simulation_world_get_shared_players counts distributed views from the start
// of transfer and synchronous views once the host marks them synchronized.
// @retail 0x6a2e0
void simulation_world_confirm_players(c_simulation_world_state *world)
{
	dword shared_player_mask = simulation_world_get_shared_players(world);
	for (long i = 0; i < k_player_control_count; i++)
	{
		s_simulation_world_player *player = &world->players[i];
		if (player->player_index != NONE && !player->is_confirmed)
		{
			t_player_key key;
			memcpy(key, player->key, sizeof(key));
			if (world->owner->players.player_mask & (1 << i))
			{
				s_simulation_owner_player *owner_player = &world->owner->players.players[i];
				if (!memcmp(key, owner_player->key, sizeof(key)) && !owner_player->has_left_game &&
					(shared_player_mask & (1 << i)) && !player->is_invalidated)
					player->is_confirmed = true;
			}
		}
	}
}

// Returns the network time in milliseconds, which the timers of the world use.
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
		long next_sequence = world->expected_tick_sequence;
		if (world->state == _world_synchronous_client)
		{
			simulation_world_update_queue_clear(world);
			world->last_queued_update = next_sequence - 1;
			world->first_queued_update = next_sequence;
		}
		world->can_run_ticks = true;
	}
	switch (world->connection_state)
	{
	case _world_connection_joining:
		world->connection_state = _world_connection_running;
		break;
	case _world_connection_running:
		world->recovery_start_time = world_time_get();
		world->connection_state = _world_connection_running;
		break;
	default:
		world->connection_state = _world_connection_running;
		break;
	}
}

struct s_replication_world_player;

// Finds a player by machine address and user slot, or returns null. The replication code uses only
// the two indices at the start of the world player record.
// @retail 0x6a3b0
s_replication_world_player *__stdcall simulation_world_find_player_by_user(void *world_address,
	s_machine_address *address, long user_index)
{
	s_replication_world_player *result = 0;
	c_simulation_world_state *world = (c_simulation_world_state *)world_address;
	s_machine_address machines[k_machine_mask_bits];
	s_players_globals *machine_table = (s_players_globals *)g_local_player_assignments;
	dword machine_mask = machine_table->machine_valid_mask;
	memcpy(machines, machine_table->machine_addresses, sizeof(machines));

	long machine_index = NONE;
	for (long i = 0; i < k_machine_mask_bits; i++)
	{
		if ((machine_mask & (1 << i)) && !memcmp(address, &machines[i], sizeof(s_machine_address)))
		{
			machine_index = i;
			break;
		}
	}
	if (machine_index != NONE)
	{
		for (long j = 0; j < k_player_control_count; j++)
		{
			if (world->players[j].player_index != NONE)
			{
				s_player_datum *datum =
					(s_player_datum *)g_player_records->data + (world->players[j].datum_index & k_player_slot_mask);
				if (datum->machine_index == machine_index && datum->machine_user_index == user_index)
				{
					result = (s_replication_world_player *)&world->players[j];
					break;
				}
			}
		}
	}
	return result;
}

// Stores the current game time and the actions sent for each selected user slot on a remote machine.
// Only remote players in a synchronous game use this path.
// @retail 0x6a7f0
void simulation_world_store_remote_actions(c_simulation_world_state *world, s_machine_address *address,
	dword user_mask, const s_simulation_player_state *states)
{
	for (long i = 0; i < (long)NUMBEROF(g_local_player_assignments->entries); i++, states++)
	{
		if (user_mask & (1 << i))
		{
			s_simulation_world_player *player =
				(s_simulation_world_player *)simulation_world_find_player_by_user(world, address, i);
			if (player && player->control_mode == _control_remote_synchronous)
			{
				player->action = *states;
				player->state_time = g_game_time_globals->game_time;
			}
		}
	}
}

// Tells whether the simulation has given up on this game (see simulation_halt).
// @retail 0x682c0
bool simulation_is_halted()
{
	return g_simulation_initialized && g_simulation_halted;
}

/* The s_simulation_machine_list of a tick, with a signed machine mask as in the watcher. */
struct s_simulation_watcher_state
{
	long machine_mask;
	dword machine_addresses[NUMBEROF(g_simulation_session_tracker->machine_addresses)];
};
CHECK_SIZE(s_simulation_watcher_state, sizeof(s_simulation_machine_list));

// Copies a pending change to the machine mask and addresses, marks players on missing machines as
// having left and clears the change flag. With no change pending, it sets *has_machine_changes
// to false and leaves *state untouched.
// @retail 0x68350
void simulation_take_machine_change(bool *has_machine_changes, s_simulation_watcher_state *state)
{
	s_simulation_world_owner *watcher = g_simulation_session_tracker;
	*has_machine_changes = false;
	if (watcher->has_machine_changes)
	{
		state->machine_mask = watcher->machine_mask;
		memcpy(state->machine_addresses, watcher->machine_addresses, sizeof(state->machine_addresses));
		simulation_watcher_update_machines(watcher);
		*has_machine_changes = true;
		watcher->has_machine_changes = false;
	}
}

// Gives the join buffer back. A buffer_size of -1 means that no join data is being received.
// @retail 0x6aae0
void world_buffer_dispose(c_simulation_world_state *world)
{
	texture_cache_take_back_block((long)world->buffer);
	world->buffer = 0;
	world->buffer_size = NONE;
}

// Returns true if it unpacks all size bytes of join data into a full game state.
// Without an active buffer containing exactly size bytes, it returns false and leaves the buffer alone.
// Once it tries to load the state, it gives the buffer back. If the load fails, it requests a map unload
// and returns false. The reference to size is there to match the original's code.
// @retail 0x6aa20
bool world_buffer_complete(c_simulation_world_state *world, long size)
{
	long const *size_reference = &size;
	bool result = false;
	if (world_receiving_join_data(world) && world->buffer_size == *size_reference && world->buffer)
	{
		long decompressed_size;
		byte *destination = g_game_state_globals.base_address;
		game_state_modules_call_before_load(0);
		// The host sends this size, and more than the game state would be written past its end.
		if (PORT_AND_FIRST(zlib_block_get_unpacked_size(world->buffer, *size_reference) == k_game_state_size)
			zlib_block_decompress(world->buffer, *size_reference, destination, &decompressed_size) &&
			decompressed_size == k_game_state_size)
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

/* Changes the world's connection state. Any destination other than _world_connection_running
   stops ticks, including catch-up ticks during a join. An interrupted join also releases
   its buffer and counts as a failure. */
static __forceinline void world_change_connection_state(c_simulation_world_state *world, long connection_state)
{
	if (connection_state != _world_connection_running)
	{
		world->is_catching_up = false;
		if (world->can_run_ticks)
		{
			world->can_run_ticks = false;
			if (world->state == _world_synchronous_client)
				simulation_world_update_queue_clear(world);
		}
	}
	switch (world->connection_state)
	{
	case _world_connection_joining:
		if (connection_state != _world_connection_running)
		{
			if (world_receiving_join_data(world))
				world_buffer_dispose(world);
			world->failed_join_count++;
		}
		break;
	case _world_connection_running:
		world->recovery_start_time = world_time_get();
		break;
	}
	world->connection_state = connection_state;
}

// Changes the world's connection state. Calls world_change_connection_state here to match
// the places where the original's code has a call.
// @retail 0x6b160
void world_set_connection_state(c_simulation_world_state *world, long connection_state)
{
	world_change_connection_state(world, connection_state);
}

// Puts the world in the joining state, starts the timeout and records which machines to wait for.
// @retail 0x6b1f0
void world_enter_joining(c_simulation_world_state *world, long machine_mask)
{
	world_change_connection_state(world, _world_connection_joining);
	world->connection_state_time = world_time_get();
	world->joining_machine_mask = machine_mask;
}

/* Tells whether the world is connected or on the way there. Joining, running and both stages of suspension count. */
static inline bool world_connection_state_is_active(long connection_state)
{
	return connection_state >= _world_connection_running &&
		connection_state <= _world_connection_suspended || connection_state == _world_connection_joining;
}

// Suspends the world of a host that has begun to leave the session. A running world gets one update in the suspending
// state first, which restarts the joins of its clients.
// @retail 0x6b310
void simulation_world_suspend_authority(c_simulation_world_state *world)
{
	long connection_state = world->connection_state;
	if (connection_state == _world_connection_running)
		world_set_connection_state(world, _world_connection_suspending);
	else if (world_connection_state_is_active(connection_state) && connection_state != _world_connection_suspended)
		world_set_connection_state(world, _world_connection_suspended);
}

// Suspends the world of a client that has begun to leave the session.
// @retail 0x6b350
void simulation_world_suspend_client(c_simulation_world_state *world)
{
	long connection_state = world->connection_state;
	if (world_connection_state_is_active(connection_state) && connection_state != _world_connection_suspended)
		world_set_connection_state(world, _world_connection_suspended);
}

// Begins to wait for the machines of the game; a local world starts to run at once.
// @retail 0x69c50
void simulation_world_authority_start_joining(c_simulation_world_state *world)
{
	if (world->state == _world_local)
	{
		world_enter_joining(world, 0);
		simulation_world_start_running(world);
	}
	else
	{
		world_enter_joining(world, world->owner->machine_mask);
	}
}

/* Returns the client's view of the authority, or null if there is none.
   This inline copy of simulation_world_get_authority_view matches the places where the original's code
   has no call. */
static inline c_simulation_view *world_get_authority_view(c_simulation_world_state *world)
{
	s_view_iterator iterator;
	c_simulation_view *view = 0;
	iterator.mask = k_authority_view_mask;
	iterator.index = 0;
	world_next_view(world, &iterator, &view);
	return view;
}

// Returns the milliseconds since a network time.
static inline long world_time_since(long time)
{
	return world_time_get() - time;
}

// Set at the start of a map so the first connection to the authority skips the restart.
// Establishing that view or losing host status clears the flag.
byte g_simulation_awaiting_first_authority;
// Set when the authority was joined anew, so that the next update restarts the game.
byte g_simulation_restart_requested;

/* Destroy a view's channels and packet client when the world releases them.
   The four destructors have empty bodies. They are defined here to match the original's code. */
inline c_control_replicator::~c_control_replicator()
{
}
inline c_replication_event_channel::~c_replication_event_channel()
{
}
inline c_replication_entity_channel::~c_replication_entity_channel()
{
}
inline c_replication_packet_client::~c_replication_packet_client()
{
}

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
				if (view->channel_index != NONE)
					simulation_view_close_channel(view);
				if (view->world)
					view->detach();
				view->type = _view_unused;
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

// Tells the authority which players this client has, when they changed or when asked to in any case.
// @retail 0x6a560
void simulation_world_send_player_acknowledge(c_simulation_world_state *world, bool force)
{
	c_simulation_view *view = world_get_authority_view(world);
	if (view && view->established())
	{
		dword machine_addresses[NUMBEROF(world->owner->machine_addresses)];
		s_player_acknowledge_message message;
		long machine_mask;
		if (simulation_watcher_get_players(world->owner, &machine_mask, &message.player_mask, &message.valid_mask,
			machine_addresses, message.keys, force) && view->channel_index != NONE)
			network_observer_send_message(view->observer, _simulation_channel_owner, view->channel_index,
				false, _network_message_type_player_acknowledge, sizeof(message), &message);
	}
}

// Sends the client's player list when its view of the authority becomes established.
// Establishing the view again, or for the first time after losing authority, requests a game restart.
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

// Frees all views and disconnects a world that is joining, running, suspending or suspended.
// @retail 0x6b040
void simulation_world_disconnect(c_simulation_world_state *world)
{
	simulation_world_dispose_views(world);
	long connection_state = world->connection_state;
	if (world_connection_state_is_active(connection_state) && connection_state != _world_connection_disconnected)
	{
		world_set_connection_state(world, _world_connection_disconnected);
		world->connection_state_time = world_time_get();
	}
}

// Starts running when the authority view synchronizes. Disconnects if the view is missing or is still
// unsynchronized when simulation_join_time expires.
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

// Lets a joining client start to run when its view of the authority becomes synchronized.
// @retail 0x6b110
void simulation_world_view_synchronized(c_simulation_world_state *world, c_simulation_view *view, bool synchronized)
{
	if (synchronized && view == world_get_authority_view(world) && world->connection_state == _world_connection_joining)
		simulation_world_client_update_joining(world);
}

// Begins to join once there is a connected view of the authority that has not failed.
// @retail 0x69eb0
void simulation_world_client_start_joining(c_simulation_world_state *world)
{
	c_simulation_view *view = world_get_authority_view(world);
	if (view && view->connection_index != NONE && view->failure_reason == _view_failure_none)
	{
		view->set_state(_view_handshake, NONE);
		world_enter_joining(world, 0);
	}
}

// Gives up for good after too many failed joins or too long a time without running.
// @retail 0x69f90
void simulation_world_client_check_give_up(c_simulation_world_state *world)
{
	long elapsed = world_time_since(world->recovery_start_time);
	if ((world->failed_join_count >= g_network_configuration.maximum_failed_join_count ||
		elapsed >= g_network_configuration.client_recovery_time) && world->connection_state != _world_connection_gave_up)
	{
		simulation_world_disconnect(world);
		world_set_connection_state(world, _world_connection_gave_up);
	}
}

// Disconnects a client whose view of the authority is missing or no longer established. A client that is still
// joining keeps an unestablished view.
// @retail 0x69fe0
void simulation_world_client_check_connection(c_simulation_world_state *world)
{
	c_simulation_view *view = world_get_authority_view(world);
	if (view && (view->established() || world->connection_state == _world_connection_joining))
		return;
	simulation_world_disconnect(world);
}

long g_simulation_halt_time;

// Gets how many ticks the authority may run before the slowest synchronized client is more than 128 updates
// behind, and marks that client as stalling when there are none left. A prolonged stall fails the view.
// @retail 0x69790
long simulation_world_ticks_until_stall(c_simulation_world_state *world)
{
	long result = k_unlimited_ticks;
	c_simulation_view *slowest = 0;
	c_simulation_view *stalled = 0;
	long oldest_acknowledged = k_unlimited_ticks;
	s_view_iterator iterator;

	{
		c_simulation_view *view;
		iterator.mask = k_synchronous_client_view_mask;
		iterator.index = 0;
		while (world_next_view(world, &iterator, &view))
		{
			if (view->is_synchronized && view->last_acknowledged_update < oldest_acknowledged)
			{
				slowest = view;
				oldest_acknowledged = view->last_acknowledged_update;
			}
		}
	}
	if (slowest)
	{
		long remaining = oldest_acknowledged - world->expected_tick_sequence + k_stall_update_distance;
		if (remaining <= 0)
		{
			result = 0;
			stalled = slowest;
		}
		else
		{
			result = remaining;
		}
	}
	{
		c_simulation_view *view;
		iterator.mask = k_synchronous_client_view_mask;
		iterator.index = 0;
		while (world_next_view(world, &iterator, &view))
			view->set_stalling(view == stalled);
	}
	return result;
}

// Gets how many ticks the world may run now, k_unlimited_ticks for no limit, and whether they come from the update
// queue.
// @retail 0x69300
inline long simulation_world_get_available_ticks(c_simulation_world_state *world, bool *buffered)
{
	long result = 0;
	*buffered = false;
	if (world->can_run_ticks)
	{
		result = k_unlimited_ticks;
		switch (world->state)
		{
		case _world_local:
			break;
		case _world_synchronous_authority:
			result = simulation_world_ticks_until_stall(world);
			break;
		case _world_synchronous_client:
			result = world->last_queued_update - world->first_queued_update + 1;
			*buffered = true;
			break;
		case _world_distributed_authority:
			break;
		case _world_distributed_client:
			break;
		default:
			__assume(0);
		}
	}
	return result;
}

// Turns catching up on or off for a synchronous client. Enabling it runs all available ticks immediately.
// @retail 0x69350
void simulation_world_set_catching_up(c_simulation_world_state *world, bool catch_up)
{
	world->is_catching_up = catch_up;
	if (catch_up)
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
long simulation_get_available_ticks(bool *ticks_from_queue)
{
	*ticks_from_queue = false;
	_ReadWriteBarrier();
	long result = k_unlimited_ticks;
	if (g_simulation_initialized && SIMULATION_WORLD->state)
		result = simulation_world_get_available_ticks(SIMULATION_WORLD, ticks_from_queue);
	return result;
}
#pragma function(_ReadWriteBarrier)

// Disconnects the world and stops it from trying again.
static inline void world_give_up(c_simulation_world_state *world)
{
	if (world->connection_state != _world_connection_gave_up)
	{
		simulation_world_disconnect(world);
		world_set_connection_state(world, _world_connection_gave_up);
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
		world_give_up(SIMULATION_WORLD);
	}
}

// Takes the handshake of a client view one step on, or starts it again if it is out of step.
// @retail 0x6a2a0
void simulation_world_advance_view_handshake(c_simulation_world_state *world, c_simulation_view *view)
{
	if (view->state != _view_established)
	{
		if (view->state == _view_handshake && view->remote_state == _view_handshake)
			view->set_state(_view_established, world->next_state_id++);
		else if (view->state != _view_handshake)
			view->set_state(_view_handshake, NONE);
	}
}

// Returns true if the world and its watcher both have the supplied player key in this slot
// and the watcher has not marked the player as having left.
// @retail 0x69640
bool simulation_world_player_valid(long player_index, c_simulation_world_state *world, const t_player_key *key)
{
	long index = player_index & k_player_slot_mask;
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

/* Checks a change of view state and announces it to the other machine. This inline copy of
   c_simulation_view::set_state can restart an established view with any nonnegative ID. Later steps must advance one
   at a time with the same ID. Each handshake has its own ID so late messages cannot advance a newer join. */
static inline void view_set_state(c_simulation_view *view, long new_state, long id)
{
	bool valid;

	if (new_state < _view_established)
		valid = id == NONE;
	else if (new_state == _view_established)
		valid = id >= 0;
	else
		valid = id == view->state_id && new_state == view->state + 1;

	if (!valid)
	{
		if (view->failure_reason == _view_failure_none)
		{
			view->set_state(_view_inactive, NONE);
			view->failure_reason = _view_failure_invalid_state;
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
			network_observer_send_message(view->observer, _simulation_channel_owner, view->channel_index,
				false, _network_message_type_view_establishment, sizeof(message), &message);
		view->update_established();
	}
}

// Restarts joins for views that have advanced past _view_established and have not failed.
// Each returns to _view_established with its current handshake ID.
// @retail 0x69dd0
void simulation_world_restart_view_joins(c_simulation_world_state *world)
{
	s_view_iterator iterator;
	c_simulation_view *view;
	iterator.mask = NONE;
	iterator.index = 0;
	while (world_next_view(world, &iterator, &view))
	{
		if (view->failure_reason == _view_failure_none && view->state > _view_established)
			view_set_state(view, _view_established, view->state_id);
	}
}

// Returns true if the synchronous client's queue accepts this tick from the host.
// Any update during join data reception marks the client out of sync. Otherwise old updates are ignored,
// and a gap or a new update outside running or catch-up marks it out of sync. Catch-up runs queued ticks
// immediately. Allocation failure requests a halt.
// @retail 0x698e0
bool simulation_world_queue_block(c_simulation_world_state *world, const s_simulation_block_data *data)
{
	bool result = false;
	long expected = world->last_queued_update + 1;

	if (world_receiving_join_data(world))
		goto invalid;
	if (expected > data->tick_sequence)
		goto done;
	if (data->tick_sequence != expected)
		goto invalid;
	if (world->connection_state == _world_connection_running || world->is_catching_up)
		goto valid;

invalid:
	world->is_out_of_sync = true;
	goto done;

valid:
	if (simulation_world_update_queue_push(world, data))
	{
		bool catch_up = world->is_catching_up;
		while (catch_up && g_current_game && g_current_game->is_running &&
			!(g_simulation_initialized && g_simulation_halted) && !world->is_out_of_sync)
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
// Also resets local players' cameras if players control the cameras.
// @retail 0x6a770
void __stdcall simulation_world_rebuild_players(void *world_address)
{
	c_simulation_world_state *world = (c_simulation_world_state *)world_address;
	world->clear_players();
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	byte *player;
	while ((player = data_iterator_next_inlined(&iterator)) != 0)
	{
		if (!(((s_player_datum *)player)->flags & k_player_has_left_flag))
			simulation_world_add_player(world, iterator.datum_index);
	}
}

// Creates a view of the machine at the given address and puts it in the first free remote view slot.
// The unused argument preserves the original calling convention.
// @retail 0x68580 standard
void __stdcall simulation_world_create_view(short type, const s_machine_address *address, long machine_index, long unused)
{
	(void)&unused;
	c_replication_view_storage *storage;
	c_simulation_view *view;
	long index = simulation_view_allocate((void **)&view, &storage);
	if (index != NONE)
	{
		view->initialize(index, type, (s_simulation_view_data *)storage, address, machine_index);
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
		} while (slot < (long)NUMBEROF(world->views));
		view->world = world;
		view->world_index = slot;
	}
}

// Updates a player's connection statistics and returns true if they change.
// The authority uses a remote player's own view. For a local player it sorts each measurement
// across the views that supplied readings. It drops the configured fraction at each end and
// averages the rest. A player with no readings gets zeros. Clients clear the entry.
// Without an initialized simulation the entry stays unchanged.
// @retail 0x688c0
bool simulation_update_player_connection_statistics(long player_index, s_player_connection_statistics *entry)
{
	bool changed = false;
	if (g_simulation_initialized)
	{
		// The signed byte stride keeps the player lookup in the original order.
		s_player_datum *player = (s_player_datum *)((byte *)g_player_records->data +
			(player_index & k_player_slot_mask) * (long)sizeof(s_player_datum));
		s_player_connection_statistics previous = *entry;
		memset(entry, 0, sizeof(*entry));
		if (!(player->flags & k_player_has_left_flag))
		{
			const s_machine_address *address =
				&((s_players_globals *)g_local_player_assignments)->machine_addresses[player->machine_index];
			long machine = simulation_watcher_find_machine(g_simulation_session_tracker, address);
			if (machine != NONE)
			{
				c_simulation_world_state *world = SIMULATION_WORLD;
				if (world->state != _world_synchronous_client && world->state != _world_distributed_client)
				{
					// Local players share the trimmed measurements of the remote views.
					if (machine == world->local_member_index)
					{
						long count = 0;
						long delay[k_machine_mask_bits], rate[k_machine_mask_bits];
						long received[k_machine_mask_bits], loss[k_machine_mask_bits];
						s_view_iterator iterator = { k_all_view_types, 0 };
						c_simulation_view *view;
						while (world_next_view(SIMULATION_WORLD, &iterator, &view))
						{
							if (simulation_view_get_connection_statistics(view, &delay[count],
								&rate[count], &received[count], &loss[count]))
								count++;
						}
						if (count > 0)
						{
							entry->values[_quality_delay] = (word)samples_trimmed_mean(delay, count);
							entry->values[_quality_packet_rate] = (word)samples_trimmed_mean(rate, count);
							entry->values[_quality_received_rate] = (word)samples_trimmed_mean(received, count);
							entry->values[_quality_loss] = (word)samples_trimmed_mean(loss, count);
						}
					}
					else
					{
						c_simulation_view *view = simulation_world_find_view_by_machine(world, machine);
						long delay, rate, received, loss;
						if (simulation_view_get_connection_statistics(view, &delay, &rate, &received, &loss))
						{
							entry->values[_quality_delay] = (word)delay;
							entry->values[_quality_packet_rate] = (word)rate;
							entry->values[_quality_received_rate] = (word)received;
							entry->values[_quality_loss] = (word)loss;
						}
					}
				}
			}
		}
		changed = memcmp(&previous, entry, sizeof(previous)) != 0;
	}
	return changed;
}

// Fails the view and detaches it from its channel when its connection closes.
// @retail 0x68550
void __stdcall simulation_view_connection_closed(c_simulation_view *view)
{
	if (!view->failure_reason)
	{
		view->set_state(_view_inactive, NONE);
		view->failure_reason = _view_failure_connection_closed;
	}
	simulation_view_close_channel(view);
}

// Encodes a tick update into the buffer and always returns true, even if the buffer is too small.
// It reports the number of bytes needed in size.
// The array that nothing uses is there to match the original's code.
// @retail 0x685f0
bool simulation_update_write_to_buffer(long capacity, byte *destination, void *block, long *size)
{
	bool result = true;
	s_bitstream stream;
	byte scratch[sizeof(s_simulation_block_data)];
	stream.data = destination;
	stream.size_in_bytes = capacity;
	memset(destination, 0, capacity);
	stream.bit_position = 0;
	stream.checkpoint_count = 0;
	stream.error = false;
	stream.discarded_bit_count = 0;
	stream.rollback_count = 0;
	stream.byte_alignment = 1;
	stream.mode = _bitstream_mode_writing;
	simulation_update_encode(&stream, block);
	*size = (stream.bit_position + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
	return result;
}

// Clears the tick block and returns true if it decodes a valid update from the buffer.
// An invalid update or a stream that starts with the debug marker 'debg' (0x64656267) returns false.
// @retail 0x68670
bool simulation_update_read_from_buffer(void *block, byte *source, long size)
{
	s_bitstream stream;
	stream.data = source;
	stream.size_in_bytes = size;
	bool result = false;
	memset(block, 0, sizeof(s_simulation_block_data));
	stream.byte_alignment = 1;
	stream.mode = _bitstream_mode_reading;
	stream.bit_position = 0;
	stream.checkpoint_count = 0;
	stream.error = false;
	if (bitstream_read_number(&stream, k_stream_dword_bits) == k_debug_marker)
		stream.error = true;
	else
	{
		stream.bit_position = 0;
		stream.error = false;
	}
	if (simulation_update_decode(&stream, block))
		result = true;
	return result;
}

// Gives local players' actions to their simulation controllers or sends them to the authority.
// A synchronous client must already have a view of the authority. It sends actions only once
// the view is synchronized. Each bit of mask selects the action at the same local user slot.
// @retail 0x69040
void simulation_world_submit_local_actions(c_simulation_world_state *world, s_player_action *actions, dword mask)
{
	if (world->state != _world_synchronous_client)
	{
		for (long i = 0; i < (long)NUMBEROF(g_local_player_assignments->entries); i++, actions++)
		{
			if (mask & (1 << i))
			{
				s_simulation_controller *controller =
					(s_simulation_controller *)simulation_world_find_player_by_user(world,
					&world->local_address, i);
				if (controller)
					simulation_controller_set_action(controller, actions);
			}
		}
	}
	else
	{
		c_simulation_view *view = 0;
		s_view_iterator iterator = { k_authority_view_mask, 0 };
		world_next_view(world, &iterator, &view);
		view->send_player_update(mask, (const s_simulation_player_state *)actions);
	}
}

/* Tells whether a client view of this type sends its machine a saved game through a join buffer. Distributed clients
   receive entities instead. */
static __forceinline bool view_needs_join_buffer(short type)
{
	bool result;
	switch (type)
	{
	case _view_synchronous_client:
		result = true;
		break;
	case _view_distributed_client:
		result = false;
		break;
	default:
		__assume(0);
	}
	return result;
}

/* Tells whether the view's machine knows every confirmed player. It may know others too. */
static __forceinline bool view_has_world_players(c_simulation_world_state *world, c_simulation_view *view)
{
	dword current = view->player_mask;
	dword players = simulation_world_get_confirmed_players(world);
	return (current & players) == players;
}

/* Lets the entity channel send. Until then it reports no entities to send.
   The view reads channel->can_send as view->data->can_send_entities. */
static __forceinline void entity_channel_enable_sending(c_replication_entity_channel *channel)
{
	channel->can_send = true;
}

// Advances a client's join and returns _join_pending, _join_complete or _join_send_failed.
// A distributed client starts receiving entities. A synchronous client gets a saved game
// unless game time is still zero, when it skips the transfer.
// The join is complete once no required entities or queued chunks remain and the client knows
// every confirmed player. A failed attempt to queue the game state at the retry limit fails the view.
// @retail 0x6a040
long simulation_world_advance_view_join(c_simulation_world_state *world, c_simulation_view *view)
{
	long result = _join_pending;
	// Distributed clients need the player list before replication starts.
	long state = view->state;
	if (state < _view_start_transfer)
	{
		bool ready = view_needs_join_buffer(view->type);
		if (!ready)
			ready = view_has_world_players(world, view);
		if (ready)
		{
			long id = view->state_id;
			view->set_state(_view_start_transfer, id);
		}
	}

	// Enable entity replication by setting view->data->can_send_entities,
	// or prepare the saved game for a synchronous client.
	state = view->state;
	if (state == _view_start_transfer)
	{
		if (!view_needs_join_buffer(view->type))
		{
			entity_channel_enable_sending(&VIEW_STORAGE(view)->entity_channel);
			long id = view->state_id;
			view->set_state(_view_wait_for_delivery, id);
		}
		else
		{
			bool ready = false;
			if (g_game_time_globals->game_time == 0)
				ready = true;
			else
			{
				// Bound simultaneous transfers and leave time between retries.
				bool available = true;
				long count = 0;
				s_view_iterator iterator = { k_synchronous_client_view_mask, 0 };
				c_simulation_view *other;
				while (world_next_view(world, &iterator, &other))
					if (other->buffer)
						count++;
				if (count >= g_network_configuration.maximum_join_buffer_count)
					available = false;
				long time = world->last_send_failure_time;
				if ((time == NONE || network_clock_elapsed(time) >= g_network_configuration.state_send_retry_time) &&
					available)
				{
					if (simulation_view_start_sending_state(view))
						ready = true;
					else
					{
						long attempts = view->state_send_attempt_count;
						world->last_send_failure_time = network_clock_now();
						if (attempts >= g_network_configuration.state_send_attempt_count)
							result = _join_send_failed;
					}
				}
			}
			if (ready)
				view->set_state(_view_wait_for_delivery, view->state_id);
		}
	}

	// Check the player list again in case it changed during delivery.
	if (view->state == _view_wait_for_delivery)
	{
		bool complete = view->join_data_is_delivered();
		if (complete)
			complete = view_has_world_players(world, view);
		if (!complete)
			result = _join_pending;
		else
			result = _join_complete;
	}

	// Only a running world can release the buffer and finish synchronization.
	if (result == _join_complete)
	{
		if (view->state == _view_wait_for_delivery && world->connection_state == _world_connection_running)
		{
			if (!view_needs_join_buffer(view->type))
				view->has_pending_entity();
			else if (view->buffer)
				view->release_buffer();
			view->set_state(_view_synchronized, view->state_id);
		}
	}
	else if (result == _join_send_failed && view->failure_reason == _view_failure_none)
	{
		// Tell the client to reset its handshake before recording the failure.
		if (view->state != _view_inactive || view->state_id != NONE)
		{
			s_simulation_view_establishment message;
			memset(&message, 0, sizeof(message));
			view->state = _view_inactive;
			view->state_id = NONE;
			message.state = _view_inactive;
			message.id = NONE;
			if (view->channel_index != NONE)
				network_observer_send_message(view->observer, _simulation_channel_owner, view->channel_index,
					false, _network_message_type_view_establishment, sizeof(message), &message);
			view->update_established();
		}
		view->failure_reason = _view_failure_send_limit;
	}
	return result;
}

// Advances the handshake or join of each late arrival while the game runs.
// Skips views that have failed or reached _view_synchronized.
// @retail 0x69d50
void simulation_world_authority_update_late_joins(c_simulation_world_state *world)
{
	if (world->state != _world_local)
	{
		s_view_iterator iterator = { k_client_view_mask, 0 };
		c_simulation_view *view;
		while (world_next_view(world, &iterator, &view))
		{
			if (!view->failure_reason && !view->is_synchronized && view->state != _view_synchronized)
			{
				if (view->established())
					simulation_world_advance_view_join(world, view);
				else
					simulation_world_advance_view_handshake(world, view);
			}
		}
	}
}

// Starts the game once the other machines have joined, or when simulation_join_time expires. It waits only for
// machines that were there at the start and have not left. A send failure at the retry limit counts as complete on
// this pass. A missing or previously failed view does not.
// @retail 0x69c80
void simulation_world_authority_update_joining(c_simulation_world_state *world)
{
	dword machines = world->owner->machine_mask;
	dword remote_machine_mask = 0;
	dword completed = 0;
	long elapsed = world_time_since(world->connection_state_time);
	for (long i = 0; i < k_machine_mask_bits; i++)
	{
		dword bit = 1 << i;
		if ((machines & bit) && i != world->local_member_index)
		{
			c_simulation_view *view = simulation_world_find_view_by_machine(world, i);
			remote_machine_mask |= bit;
			if (view && !view->failure_reason)
			{
				if (view->established())
				{
					if ((world->joining_machine_mask & bit) && simulation_world_advance_view_join(world, view))
						completed |= bit;
				}
				else
					simulation_world_advance_view_handshake(world, view);
			}
		}
	}
	if (!(remote_machine_mask & (world->joining_machine_mask & ~completed)) ||
		elapsed >= g_network_configuration.simulation_join_time)
		simulation_world_start_running(world);
}

// Passes the tick update to each synchronous client view. A joining view queues it behind the saved game
// or drops it if there is no join buffer. The host sends ticks directly as soon as it sets the view to
// synchronized, even before the client confirms.
// @retail 0x69880
void simulation_world_send_update_to_views(c_simulation_world_state *world, void *block)
{
	// The address of the argument is taken to match the original's code. Nothing reads it.
	void *const *block_reference = &block;
	s_view_iterator iterator = { k_synchronous_client_view_mask, 0 };
	c_simulation_view *view;
	while (world_next_view(world, &iterator, &view))
		simulation_view_send_update(view, block);
}

// Moves the connection of the world one step on. The authority advances joins and confirms players. Clients check the
// connection and acknowledge players. Both then update every view: a distributed view sends changed game results if
// this machine is the host, and fails if it ran out of memory or its results have a gap.
// @retail 0x68f30
void simulation_world_update(c_simulation_world_state *world)
{
	if (world->state != _world_synchronous_client && world->state != _world_distributed_client)
	{
		long state = world->connection_state;
		if (!(state >= _world_connection_running && state <= _world_connection_suspended) &&
			state != _world_connection_joining && state != _world_connection_gave_up)
			simulation_world_authority_start_joining(world);
		if (world->connection_state == _world_connection_joining)
			simulation_world_authority_update_joining(world);
		if (world->connection_state == _world_connection_running)
			simulation_world_authority_update_late_joins(world);
		if (world->connection_state == _world_connection_suspending)
			simulation_world_restart_view_joins(world);
		simulation_world_confirm_players(world);
	}
	else
	{
		long state = world->connection_state;
		if (!(state >= _world_connection_running && state <= _world_connection_suspended) &&
			state != _world_connection_joining && state != _world_connection_gave_up)
			simulation_world_client_start_joining(world);
		if (world->connection_state == _world_connection_joining)
			simulation_world_client_update_joining(world);
		if (world->connection_state != _world_connection_running && world->connection_state != _world_connection_gave_up)
			simulation_world_client_check_give_up(world);
		state = world->connection_state;
		if ((state >= _world_connection_running &&
			state <= _world_connection_suspended) || state == _world_connection_joining)
			simulation_world_client_check_connection(world);
		simulation_world_send_player_acknowledge(world, false);
	}
	s_view_iterator iterator = { k_all_view_types, 0 };
	c_simulation_view *view;
	while (world_next_view(world, &iterator, &view))
		view->update_baseline();
}

// Distributes the update according to the host's simulation mode and advances the expected tick
// sequence on every machine. A synchronous host sends the update through simulation_update_encode,
// which leaves the running flag and actor controls local. A distributed host queues player and
// actor controls in its client views. Clients send nothing here.
// @retail 0x684e0
void simulation_distribute_tick_update(byte *block)
{
	s_simulation_block_data const *input = (s_simulation_block_data const *)block;
	long state = SIMULATION_WORLD->state;
	if (state != _world_synchronous_client && state != _world_distributed_client)
	{
		c_simulation_world_state *world = SIMULATION_WORLD;
		if (state == _world_synchronous_authority)
			simulation_world_send_update_to_views(SIMULATION_WORLD, block);
		else if (state == _world_distributed_authority)
		{
			simulation_world_distribute_player_controls(SIMULATION_WORLD,
				input->player_mask, (byte const *)input->actions);
			simulation_world_distribute_actor_controls(world, input->actor_mask, (byte const *)input->actor_states);
		}
	}
	SIMULATION_WORLD->expected_tick_sequence = input->tick_sequence + 1;
}

// Disconnects the world, releases its views and clears the player and actor slots. Distributed games
// also reset the entity table and detach the event and entity records before the world becomes unused.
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
				if (view->channel_index != NONE)
					simulation_view_close_channel(view);
				if (view->world)
					view->detach();
				view->type = _view_unused;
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
	if (world->state == _world_distributed_authority || world->state == _world_distributed_client)
	{
		// Break both links to the event queue before clearing the entity database.
		s_event_distribution *messages = &world->distribution->events;
		messages->owner->manager = 0;
		messages->world = 0;
		messages->owner = 0;
		messages->definitions = 0;
		messages->initialized = false;
		c_simulation_entity_database *entities = &world->distribution->replicated_entries;
		entities->reset_entries();
		entities->slot_table->owner = 0;
		entities->initialized = false;
		entities->world = 0;
		entities->distribution = 0;
		entities->handlers = 0;
	}
	world->owner = 0;
	world->distribution = 0;
	world->state = _world_unused;
}

extern long g_simulation_definition_registry;
void simulation_world_initialize(s_simulation_world_owner *owner, void *definitions,
	s_simulation_distribution *distribution, c_simulation_world_state *world);

// Rebuilds the world as a client's when this machine loses host status and always returns true.
// It keeps the watcher, distribution and local address.
// The switch is written this way to match the original's code.
// @retail 0x6ae20
bool simulation_world_become_client(c_simulation_world_state *world)
{
	switch (world->state)
	{
	case _world_synchronous_authority:
	case _world_distributed_authority:
	{
		long mode = world->state == _world_synchronous_authority ? _simulation_synchronous_client : _simulation_distributed_client;
		s_simulation_world_owner *owner = world->owner;
		s_simulation_distribution *distribution = world->distribution;
		long local_member = world->local_member_index;
		s_machine_address address = world->local_address;
		byte was_view_creation_enabled = world->view_creation_enabled;
		simulation_world_dispose(world);
		if (g_game_results.enabled)
			g_game_results.enabled = false;
		g_current_game->simulation_mode = mode;
		g_simulation_awaiting_first_authority = false;
		simulation_world_initialize(owner, (void *)g_simulation_definition_registry, distribution, world);
		world->local_address = address;
		world->has_local_address = true;
		world->local_member_index = local_member;
		simulation_world_rebuild_players(world);
		if (was_view_creation_enabled)
			world->view_creation_enabled = true;
	}
		break;
	default:
		__assume(0);
	}
	return true;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Returns true if this client takes over as host.
// A synchronous client returns false while it is receiving join data. Otherwise it rebuilds the world
// as the authority. A distributed client takes over its existing entities and creates any missing
// objects from the map.
// @retail 0x6aee0
bool simulation_world_become_authority(c_simulation_world_state *world)
{
	bool result = false;
	switch (world->state)
	{
	case _world_synchronous_client:
		if (!world_receiving_join_data(world))
	{
		// The local machine keeps its address, slot and permission to open views across the restart.
		s_simulation_world_owner *owner = world->owner;
		s_simulation_distribution *distribution = world->distribution;
		long local_member = world->local_member_index;
		s_machine_address address = world->local_address;
		byte was_view_creation_enabled = world->view_creation_enabled;
		simulation_world_dispose(world);
		g_current_game->simulation_mode = _simulation_synchronous_authority;
		_ReadWriteBarrier();
		simulation_world_initialize(owner, (void *)g_simulation_definition_registry, distribution, world);
		world->local_address = address;
		world->has_local_address = true;
		world->local_member_index = local_member;
		simulation_world_rebuild_players(world);
		if (was_view_creation_enabled)
			world->view_creation_enabled = true;
		g_simulation_restart_requested = false;
		world_enter_joining(world, 0);
		simulation_world_start_running(world);
		result = true;
	}
		break;
	case _world_distributed_client:
	{
		// The new host takes over the existing world in place.
		simulation_world_disconnect(world);
		world->state = _world_distributed_authority;
		g_current_game->simulation_mode = _simulation_distributed_authority;
		// The distribution reserves the table's storage as an array of bytes.
		// replicated_entries.slot_table points here too. Taking the address directly
		// avoids loading that pointer, as in the original's code.
		replication_table_take_ownership((s_replication_entity_table *)world->distribution->entities);
		simulation_world_rebuild_players(world);
		// The host restores missing objects and regroups breakable surfaces.
		object_placement_spawn_map_objects(true);
		object_placement_spawn_missing_bsp_objects();
		breakable_surface_release_groups();
		breakable_surface_build_groups();
		// The new host resumes tracking results for players and teams.
		void *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
		if (engine)
			game_engine_on_authority_change(engine);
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
	default:
		__assume(0);
	}
	return result;
}
#pragma function(_ReadWriteBarrier)

byte g_simulation_restarting;
void simulation_world_reset_replication(c_simulation_world_state *world);

// Empties the replicated state of the world and starts the current game again.
// @retail 0x687b0
void simulation_restart_game(void)
{
	c_simulation_world_state *world = SIMULATION_WORLD;
	g_simulation_restarting = true;
	simulation_world_reset_replication(world);
	main_restart_current_map();
	g_simulation_restart_requested = false;
	g_simulation_restarting = false;
}

// Updates the watcher and then the world, once a frame. Requests to halt or restart the simulation come first. A
// failed watcher update or an out-of-sync client halts the simulation. When the finish countdown ends, a machine that
// decides outcomes in an offline game requests the main menu.
// @retail 0x680f0
void simulation_update(void)
{
	if (!g_simulation_initialized || g_simulation_halted || !g_current_game || !g_current_game->is_running)
		goto done;
	if (g_simulation_halt_requested)
	{
		simulation_halt();
		if (g_simulation_halted)
			goto done;
	}
	if (g_simulation_restart_requested)
	{
		simulation_restart_game();
		if (g_simulation_halted)
			goto done;
	}
	if (!simulation_watcher_update(g_simulation_session_tracker))
		simulation_halt();
	if (g_simulation_halted)
		goto done;
	simulation_world_update(SIMULATION_WORLD);
	if (g_simulation_halted)
		goto done;
	{
		long state = SIMULATION_WORLD->state;
		c_simulation_world_state *world = SIMULATION_WORLD;
		if ((state == _world_synchronous_client || state == _world_distributed_client) && world->is_out_of_sync)
		{
			simulation_halt();
			if (g_simulation_halted)
				goto done;
		}
	}
	{
		bool (*query_decides_own_outcomes)(void) = game_decides_own_outcomes;
		bool (*query_finish_countdown_done)(void) = game_finish_countdown_done;
		bool (*query_uses_network)(void) = game_mode_uses_network;
		if (query_decides_own_outcomes() && query_finish_countdown_done() && !query_uses_network())
			main_menu_request(_menu_open_reason_match_over);
	}
done:
	return;
}

// Clears a flag. It takes a reference to match the original's code.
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
		long mode = g_current_game->simulation_mode;
		s_simulation_distribution *distribution = 0;
		if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
			distribution = (s_simulation_distribution *)g_simulation_distribution;
		simulation_world_initialize(g_simulation_session_tracker, (void *)g_simulation_definition_registry,
			distribution, SIMULATION_WORLD);
		s_simulation_world_owner *watcher = g_simulation_session_tracker;
		watcher->world = SIMULATION_WORLD;
		watcher->session = 0;
		watcher->channel_monitor = 0;
		simulation_watcher_reset(watcher);
		simulation_watcher_initialize_machines(g_simulation_session_tracker);
		game_results_start();
		g_simulation_awaiting_first_authority = true;
	}
}

CHECK_OFFSET(s_simulation_world_player, control_mode, 8);

// The validator reads an s_player_object_motion as its own record.
struct s_player_motion_state;
__declspec(noinline) bool motion_state_is_valid(const s_player_motion_state *state);

// Collects available player actions and actor control states for a tick update. On the
// authority of a distributed game it also applies the motion that the machines of remote players sent for
// them.
// @retail 0x69110
void __stdcall simulation_world_collect_controls(c_simulation_world_state *world, s_simulation_tick_controls *controls_out)
{
	controls_out->player_mask = 0;
	controls_out->actor_mask = 0;
	s_simulation_world_player *player = world->players;
	for (long i = 0; i < k_player_control_count; i++, player++)
	{
		if (player->player_index != NONE &&
			simulation_controller_get_action((s_simulation_controller *)player, &controls_out->actions[i]))
			controls_out->player_mask |= 1 << i;
	}

	// The host consumes each remote motion once, even when validation fails.
	// The world address and machine bytes are the world pointer and machine address
	// of the same slot in s_simulation_controller.
	// Advancing from control_mode preserves the original loads.
	const long *control_mode_cursor = &world->players[0].control_mode;
	for (long j = 0; j < k_player_control_count; j++,
		control_mode_cursor = (const long *)((const byte *)control_mode_cursor + sizeof(s_simulation_world_player)))
	{
		s_simulation_controller *player =
			(s_simulation_controller *)((byte *)control_mode_cursor - (long)offsetof(s_simulation_controller, control_mode));
		if (player->player_index != NONE && *control_mode_cursor == _control_remote_on_host)
		{
			c_simulation_view *view = simulation_world_find_view_by_address(player->world, &player->machine);
			if (view)
			{
				c_control_replicator *source = &VIEW_STORAGE(view)->control_channel;
				if (source)
				{
					dword bit = 1 << player->player_index;
					if (source->received_motion_mask & bit)
					{
						s_player_object_motion motion;
						memcpy(&motion, &source->motion_states[player->player_index], sizeof(motion));
						source->received_motion_mask &= ~bit;
						if (motion_state_is_valid((const s_player_motion_state *)&motion))
							simulation_player_apply_motion(player->datum_index, &motion);
					}
				}
			}
		}
	}

	// Actors can reuse their last controls until the cache expires.
	long k = 0;
	s_simulation_world_actor *actor = world->actors;
	for (; k < k_actor_control_count; k++, actor++)
	{
		if (actor->actor_index != NONE &&
			simulation_world_actor_get_control(actor, &controls_out->actor_indices[k],
				(s_unit_control_input *)controls_out->actor_states[k]))
			controls_out->actor_mask |= 1 << k;
	}
}

// Fills the next tick update from the game or takes it from a synchronous client's queue.
// The caller must clear the block first. A synchronous client must have a tick in the queue.
// @retail 0x69260
void simulation_world_fill_tick_update(c_simulation_world_state *world, s_simulation_block_data *block)
{
	// The two machine arguments point to block->has_machine_changes and block->machine_list.
	// The watcher reads the latter with a signed machine mask.
	// The byte pointer preserves the argument order to match the original's code.
	byte *update = (byte *)block;
	if (world->state != _world_synchronous_client)
	{
		block->tick_sequence = world->expected_tick_sequence;
		block->game_time = g_game_time_globals->game_time;
		bool *has_machine_changes = (bool *)(update + (long)offsetof(s_simulation_block_data, has_machine_changes));
		s_simulation_watcher_state *state =
			(s_simulation_watcher_state *)(update + (long)offsetof(s_simulation_block_data, machine_list));
		block->random_seed = g_random_seeds->deterministic_seed;
		simulation_take_machine_change(has_machine_changes, state);
		simulation_watcher_collect_player_updates(g_simulation_session_tracker,
			&block->player_update_count, block->player_updates);
		bool active = simulation_is_running();
		block->running = active;
		if (active)
		{
			simulation_world_collect_controls(world, block);
			if (world->state != _world_synchronous_client &&
				world->state != _world_distributed_client && world->save_sync_pending)
			{
				block->run_save_callbacks = true;
				world->save_sync_pending = false;
			}
		}
	}
	else
		simulation_world_update_queue_pop(world, block);
}

// Clears the block and fills it with the next tick update from the game or a synchronous client's queue.
// A synchronous client must have a tick in the queue before this call.
// A client checks the sequence number, game time and random seed against its own. A mismatch marks it out of sync.
// The repeated client test matches the original's code.
// @retail 0x682e0
void simulation_get_next_tick_update(s_simulation_block_data *block)
{
	memset(block, 0, sizeof(*block));
	simulation_world_fill_tick_update(SIMULATION_WORLD, block);
	c_simulation_world_state *world = SIMULATION_WORLD;
	if ((world->state == _world_synchronous_client || world->state == _world_distributed_client) &&
		!((world->state == _world_synchronous_client || world->state == _world_distributed_client) &&
			world->is_out_of_sync))
	{
		if (block->tick_sequence != world->expected_tick_sequence || block->game_time != g_game_time_globals->game_time ||
			block->random_seed != g_random_seeds->deterministic_seed)
			world->is_out_of_sync = true;
	}
}

// Applies a tick update to the game: actor controls, machine changes and player updates, in that order. A failed
// player update requests a halt and skips the remaining players. Clients still run the save callbacks if requested.
// The functions called here stay calls, as in the original's code.
#pragma inline_depth(0)
// @retail 0x683a0
void __stdcall simulation_apply_tick_update(byte *block)
{
	s_simulation_block_data *input = (s_simulation_block_data *)block;
	// Controls for units that have disappeared go unused.
	for (long i = 0; i < k_actor_control_count; i++)
	{
		if (input->actor_mask & (1 << i))
		{
			if (object_try_get(input->actor_indices[i], k_object_unit_mask))
				unit_apply_control_state(input->actor_indices[i], input->actor_states[i]);
		}
	}
	// Joining players use this tick's list of machines.
	if (input->has_machine_changes)
		players_set_machines(input->machine_list.mask, input->machine_list.machines);
	for (long j = 0; j < input->player_update_count; j++)
	{
		s_simulation_player_update *update = &input->player_updates[j];
		bool result;
		switch (update->type)
		{
		case _player_change_leave:
			result = simulation_player_leave_if_present((const s_simulation_player_identity *)update);
			break;
		case _player_change_swap:
			result = simulation_player_swap_slots(update);
			break;
		case _player_change_remove:
			result = simulation_player_remove_if_left((const s_simulation_player_identity *)update);
			break;
		case _player_change_add:
			result = simulation_player_add_or_rejoin(update);
			break;
		case _player_change_configuration:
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
	// Clients mirror the host's work before and after a save.
	if (input->run_save_callbacks &&
		(SIMULATION_WORLD->state == _world_synchronous_client || SIMULATION_WORLD->state == _world_distributed_client))
	{
		for (short k = 0; k < k_before_save_callback_count; k++)
			g_game_state_module_callback_table[k](0);
		g_game_state_module_callback_table[_after_save_callback](0);
	}
}
#pragma inline_depth(255)

// Applies pending machine and player changes while the normal tick loop is stopped. The authority
// distributes the update to clients in a synchronous game.
// @retail 0x681e0
void simulation_flush_watcher_changes(void)
{
	s_simulation_block_data block;
	if (g_simulation_initialized && g_current_game && g_current_game->is_running && !g_simulation_halted &&
		simulation_watcher_changed(g_simulation_session_tracker))
	{
		simulation_get_next_tick_update(&block);
		simulation_apply_tick_update((byte *)&block);
		simulation_distribute_tick_update((byte *)&block);
	}
}
