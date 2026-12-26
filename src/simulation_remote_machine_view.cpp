// @flags /O2 /Ob1 /arch:SSE /Gr
// A view represents one remote machine. A synchronous game sends the joining client a saved
// game followed by ticks. A distributed game sends individual entities, events and controls.

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "game_state_memory.h"
#include "session_channel_observer.h"
#include "simulation_view_records.h"
#include "network_configuration_records.h"
#include "link_connection.h"
#include "simulation_remote_machine_view.h"
#include "replication_entity_channel.h"
#include "game_results_record_and_updates.h"
#include "replication_packet_client.h"
#include "replication_entity_table.h"
#include "simulation_world_and_updates.h"
#include "zlib_block_compress.h"
#include "texture_cache_allocation_retry.h"
#include "network_message_types.h"
#include "network_session_records.h"
#include "network_streams.h"
#include "layout_checks.h"

enum e_view_failure
{
	_view_failure_none = 0,
	_view_failure_out_of_sync = 2,
	_view_failure_stalled = 4,
	_view_failure_join_data = 5,
	_view_failure_restart = 6,
	_view_failure_invalid_state = 7,
	_view_failure_missing_player = 8,
	_view_failure_entity_allocation = 9,
	_view_failure_event_allocation = 10,
	_view_failure_results_gap = 11
};

enum
{
	_view_event_channel = 0,
	_view_entity_channel = 1,
	_view_control_channel = 2,
	k_view_handler_flags = 0x1a,
	k_view_handler_capacity = 4,
	k_simulation_owner_flag = 1 << _simulation_channel_owner,
	k_view_stall_timeout_ms = 2000
};

enum
{
	_join_chunk_begin,
	_join_chunk_game_state,
	_join_chunk_update,
	k_join_chunk_bytes = 1024,
	k_join_queue_bytes = 0x80000,
	k_join_buffer_size = 0x40000,
	k_join_compression_level = 9,
	k_join_cache_pumps = 30,
	k_encoded_update_capacity = 0xffff,
	k_game_state_payload_capacity = 0xfff8,
	_after_save_callback = 4
};
#define k_join_buffer_timeout_seconds 0.1f

// The join queue holds the starting tick, compressed game state and then any ticks since the save.
struct s_chunk_header
{
	short kind;
	short size;
	union
	{
		long starting_update_number;
		long offset;
		long sequence;
	};
};
CHECK_SIZE(s_chunk_header, 8);

struct s_game_state_chunk_message
{
	long offset;
	long size;
	byte bytes[k_game_state_payload_capacity];
};
CHECK_OFFSET(s_game_state_chunk_message, bytes, 8);

// Keep the tick aligned both when it comes from the queue and when it goes straight to the channel.
union u_view_tick_message
{
	__int64 alignment;
	byte bytes[sizeof(s_simulation_block_data)];
};

struct s_view_distribution_senders
{
	s_handle_peers handles;
	s_replication_event_queue events;
};
CHECK_OFFSET(s_view_distribution_senders, events, 0x2048);

// The packet client stores these fields together in view_state.
struct s_packet_view_state
{
	byte initialized;
	byte unknown01[3];
	long world_index;
};
CHECK_SIZE(s_packet_view_state, 8);

/* Takes one of the three senders of a view out of its packets and gives back the bits reserved for it. */
static __forceinline void view_clear_child(c_replication_packet_client *aggregate, long index)
{
	aggregate->total_reserved_bits -= ((long *)aggregate->channel_reserved_bits)[index];
	aggregate->children[index] = 0;
}

static __forceinline void view_clear_updates(c_control_replicator *updates)
{
	updates->initialized = false;
	updates->source = 0;
}

static inline bool controller_world_is_authority(c_simulation_world_state *world)
{
	return world->state != _world_synchronous_client && world->state != _world_distributed_client;
}

// Takes a view off its network channel and out of the replication tables, and resets its state.
// @retail 0x85880
void simulation_view_close_channel(c_simulation_view *view)
{
	if (view->state != _view_inactive)
		view->set_state(_view_inactive, NONE);
	((s_link_connection *)g_link_connections)[view->connection_index].callback = 0;
	view->connection_callback[offsetof(s_connection_callback, initialized)] = 0;
	if (view->type == _view_distributed_authority || view->type == _view_distributed_client)
	{
		s_view_distribution_senders *distribution = (s_view_distribution_senders *)view->world->distribution;
		view_clear_child(&((c_replication_view_storage *)view->data)->aggregate, _view_entity_channel);
		view_clear_child(&((c_replication_view_storage *)view->data)->aggregate, _view_event_channel);
		((c_replication_view_storage *)view->data)->aggregate.source = 0;
		long index = view->world_index;
		distribution->handles.tables[index]->release_all_entities();
		distribution->handles.tables[index] = 0;
		distribution->handles.table_mask &= ~(1 << index);

		// Reload the slot after releasing the entities, then detach the event sender.
		index = view->world_index;
		replication_event_channel_clear((s_sender *)distribution->events.senders[index]);
		distribution->events.sender_mask &= ~(1 << index);
		distribution->events.senders[index] = 0;
		view_clear_updates(&((c_replication_view_storage *)view->data)->updates);
		c_replication_event_channel *sender = &((c_replication_view_storage *)view->data)->sender;
		// Clear the embedded channel too, even when it was the registered sender.
		replication_event_channel_clear((s_sender *)sender);
		sender->is_initialized = 0;
		view->data->is_entity_channel_initialized = 0;
		((c_replication_view_storage *)view->data)->aggregate.view_state[offsetof(s_packet_view_state, initialized)] = 0;
	}
	s_network_observer_channel *channel = &view->observer->channels[view->channel_index];
	channel->owner_mask &= ~(long)k_simulation_owner_flag;
	view->observer = 0;
	view->local_sequence = NONE;
	view->connection_index = NONE;
	view->channel_index = NONE;
}

// The peer needs both the state and the ID to acknowledge a transition.
struct s_simulation_view_establishment
{
	long state;
	long id;
};

/* The same as network_clock_now, written out here to match the original's code. */
static inline long view_time_get(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

static inline long view_time_since(long time)
{
	return view_time_get() - time;
}

static inline void view_send_message(c_simulation_view *view, long message_type, long message_size, const void *message)
{
	if (view->channel_index != NONE)
		network_observer_send_message(view->observer, _simulation_channel_owner, view->channel_index, false,
			message_type, message_size, message);
}

// Results must wait if the view has no channel or its queue is backed up.
// @retail 0x859b0
bool c_simulation_view::channel_is_backed_up(void)
{
	bool result;
	if (channel_index != NONE)
		result = network_observer_channel_must_wait(observer, _simulation_channel_owner, channel_index,
			_network_message_type_game_results);
	else
		result = true;
	return result;
}

// Establishment assigns the ID. Each subsequent step must keep it and advance exactly one state.
// @retail 0x85a70
void c_simulation_view::set_state(long new_state, long id)
{
	bool valid;

	if (new_state < _view_established)
		valid = id == NONE;
	else if (new_state == _view_established)
		valid = id >= 0;
	else
		valid = id == state_id && new_state == state + 1;

	if (!valid)
	{
		fail(_view_failure_invalid_state);
	}
	else if (state != new_state || state_id != id)
	{
		s_simulation_view_establishment message;
		memset(&message, 0, sizeof(message));
		state_id = id;
		message.id = id;
		state = new_state;
		message.state = new_state;
		view_send_message(this, _network_message_type_view_establishment, sizeof(message), &message);
		update_established();
	}
}

// Keep the first failure until the view opens another channel.
// @retail 0x862c0
inline void c_simulation_view::fail(long reason)
{
	if (failure_reason == _view_failure_none)
	{
		set_state(_view_inactive, NONE);
		failure_reason = reason;
	}
}

// The ring starts at ring_capacity in the view. Its two cursors follow the storage address.
struct s_ring_buffer
{
	void write_wrapped(long count, long offset, const void *source);
	void read_wrapped(long offset, long count, void *destination);
	long write(long count, const void *source);

	long size;
	byte *data;
	long start;
	long used;
};

// Only the capacity and storage address are cleared, both as longs.
static __forceinline void ring_buffer_clear_storage(long *ring)
{
	ring[offsetof(s_ring_buffer, size) / sizeof(long)] = 0;
	ring[offsetof(s_ring_buffer, data) / sizeof(long)] = 0;
}

// Gives back the ring buffer in which join data waits to be sent.
// @retail 0x86590
inline void c_simulation_view::release_buffer(void)
{
	if (buffer)
	{
		ring_buffer_clear_storage(&ring_capacity);
		texture_cache_take_back_block((long)buffer);
		buffer = 0;
		buffer_size = 0;
	}
}

/* The texture cache calls this when it takes the memory of a view's ring buffer away. */
// @retail 0x86aa0
void __stdcall simulation_view_buffer_disposed(byte *buffer, c_simulation_view *view)
{
	if (view->type == _view_synchronous_client && view->buffer && view->buffer == buffer)
		view->release_buffer();
}

// Takes the view out of its world.
// @retail 0x85600
void c_simulation_view::detach(void)
{
	if (type == _view_synchronous_client && buffer)
		release_buffer();
	c_simulation_world_state *previous_world = world;
	long view_slot = world_index;
	previous_world->views[view_slot] = 0;
	previous_world->view_count--;
	world = 0;
	world_index = NONE;
}

// An unattached view remembers which machine it will connect to.
// @retail 0x85540
void c_simulation_view::initialize(long datum_index_, short type_, s_simulation_view_data *data_,
	const s_machine_address *address_, long machine_index_)
{
	datum_index = datum_index_;
	data = data_;
	type = type_;
	address = *address_;
	machine_index = machine_index_;
	world = 0;
	world_index = NONE;
	observer = 0;
	channel_index = NONE;
	failure_reason = _view_failure_none;
	state = _view_inactive;
	state_id = NONE;
	remote_state = _view_inactive;
	remote_id = NONE;
	connection_index = NONE;
	local_sequence = NONE;
	is_synchronized = false;
	if ((1 << type) & k_client_view_mask)
		player_mask = 0;
	if (type_ == _view_synchronous_client)
	{
		last_action_sequence = NONE;
		last_acknowledged_update = NONE;
		state_send_attempt_count = 0;
		buffer = 0;
		buffer_size = 0;
		queued_chunk_count = 0;
		is_stalling = false;
	}
	else if (type_ == _view_synchronous_authority)
	{
		next_action_sequence = 0;
	}
}

// Starts or stops the exchange of game results on a view: the host then sends them, a client receives them.
// @retail 0x86b40
void simulation_view_baseline_set_active(s_simulation_view_baseline *baseline, bool active)
{
	if (active)
	{
		if ((1 << baseline->view->type) & k_client_view_mask)
		{
			memset(&baseline->state, 0, sizeof(baseline->state));
			baseline->time = NONE;
			baseline->sequence = 0;
			baseline->active = true;
		}
		else
		{
			// Keep the sequence store through its own pointer across the snapshot clear.
			long *sequence = &baseline->sequence;
			memset(&baseline->state, 0, sizeof(baseline->state));
			*sequence = 0;
			g_game_results.is_receiving_from_host = true;
			baseline->is_receiving_results = true;
		}
	}
	else
	{
		if (baseline->active)
			baseline->active = false;
		if (baseline->is_receiving_results)
		{
			g_game_results.is_receiving_from_host = false;
			baseline->is_receiving_results = false;
		}
	}
}

/* The same as c_simulation_view::established. The pragma matches the original's code. */
#pragma optimize("g", off)
static __forceinline bool simulation_view_is_established(const c_simulation_view *view)
{
	bool result = false;
	long connection = view->connection_index;
	if (connection != NONE)
		result = *(const bool *)&view->is_established;
	return result;
}
#pragma optimize("", on)

// Both ends must agree on the ID. Notify the world separately about connection and synchronization.
// @retail 0x861c0
void c_simulation_view::update_established(void)
{
	bool now_established = false;
	bool synchronized = false;

	if (world && connection_index != NONE && state_id == remote_id)
	{
		now_established = state >= _view_established && remote_state >= _view_established;
		synchronized = state >= _view_synchronized && remote_state >= _view_synchronized;
	}
	if (now_established != simulation_view_is_established(this))
	{
		is_established = now_established;
		if (!now_established)
		{
			if ((1 << type) & k_client_view_mask)
			{
				player_mask = 0;
				if (type == _view_synchronous_client)
				{
					last_action_sequence = NONE;
					last_acknowledged_update = NONE;
					if (buffer)
						release_buffer();
				}
			}
			else if (type == _view_synchronous_authority)
			{
				next_action_sequence = 0;
			}
		}
		if (type == _view_distributed_authority || type == _view_distributed_client)
			simulation_view_baseline_set_active(&data->baseline, now_established);
		simulation_world_view_established(world, this, now_established);
	}
	if (is_synchronized != synchronized)
	{
		is_synchronized = synchronized;
		simulation_world_view_synchronized(world, this, synchronized);
	}
}

/* Sends the view's state again, unchanged. */
static __forceinline void view_send_establishment(c_simulation_view *view)
{
	s_simulation_view_establishment message;
	memset(&message, 0, sizeof(message));
	message.state = view->state;
	message.id = view->state_id;
	view_send_message(view, _network_message_type_view_establishment, sizeof(message), &message);
}

// The host leads the handshake. A client follows the host's state once they agree on an ID.
// @retail 0x85b20
bool c_simulation_view::handle_establishment(long new_state, long new_id)
{
	bool result = false;

	if (world && connection_index != NONE)
	{
		long previous_state = remote_state;
		long previous_id = remote_id;
		remote_state = new_state;
		remote_id = new_id;
		bool resend = false;

		if (failure_reason == _view_failure_none)
		{
			// As host, repeat our state until the client confirms it, then require each step in order.
			if ((1 << type) & k_client_view_mask)
			{
				if (state < _view_established)
				{
					if (new_state >= _view_established || new_id != NONE)
						resend = true;
				}
				else if (state == _view_established)
				{
					if (new_state != _view_established || new_id != state_id)
					{
						if (previous_state == _view_established && previous_id == state_id)
							fail(_view_failure_invalid_state);
						else if (new_state >= _view_handshake)
							resend = true;
						else
							set_state(_view_handshake, NONE);
					}
				}
				else if (new_state == _view_inactive)
				{
					fail(_view_failure_restart);
				}
				else if (new_id != state_id || new_state <= _view_established || new_state > state ||
					new_state != previous_state + 1)
				{
					fail(_view_failure_invalid_state);
				}
			}

			// As client, adopt the host ID once and follow only transitions for that ID.
			else if (new_state == _view_established && state_id == NONE)
			{
				set_state(new_state, new_id);
			}
			else if (new_state >= _view_established && state_id == new_id)
			{
				set_state(new_state, new_id);
			}
			else if (state >= _view_established)
			{
				fail(_view_failure_restart);
			}
			else if (previous_state == _view_inactive && new_state > _view_inactive)
			{
				resend = true;
			}

			if (resend)
				view_send_establishment(this);
		}
		update_established();
		result = true;
	}
	return result;
}

// Notes whether the client of this view holds up the game. One that does so for 2 seconds fails.
// @retail 0x86140
void c_simulation_view::set_stalling(bool stalling)
{
	if (stalling && !is_stalling)
		stall_start_time = view_time_get();
	is_stalling = stalling;
	if (stalling && view_time_since(stall_start_time) >= k_view_stall_timeout_ms)
		fail(_view_failure_stalled);
}

// Input and acknowledgements can repeat but cannot go backwards. Ignore valid input
// until the world is running. An acknowledgement cannot include a future tick.
// @retail 0x85f50
bool c_simulation_view::handle_player_update(bool is_out_of_sync, long action_sequence, long acknowledged_update,
	dword controller_mask, const s_simulation_player_state *states)
{
	bool result = false;

	if (is_out_of_sync)
	{
		fail(_view_failure_out_of_sync);
		result = true;
	}
	else if (action_sequence >= last_action_sequence && acknowledged_update >= last_acknowledged_update &&
		acknowledged_update < world->expected_tick_sequence)
	{
		if (world->connection_state == _world_connection_running)
		{
			last_acknowledged_update = acknowledged_update;
			last_action_sequence = action_sequence;
			simulation_world_store_remote_actions(world, (s_replication_machine_address *)&address, controller_mask, states);
		}
		result = true;
	}
	return result;
}

// When entity sending is enabled, checks for required creations still queued or awaiting
// acknowledgement. Each entity definition decides whether the join must wait for it.
// @retail 0x86ad0
bool c_simulation_view::has_pending_entity(void)
{
	bool result = false;

	if (data->can_send_entities)
	{
		c_simulation_entity_database *database = &world->distribution->replicated_entries;
		long handle = NONE;

		do
		{
			handle = replication_entity_next_uncreated(handle, (c_replication_entity_channel *)data->handles);
			if (handle == NONE)
				break;
			s_simulation_entity *entity = &database->entries[handle & k_entity_index_mask];
			if (database->handlers->handlers[entity->handler_index]->required_for_join(entity))
				result = true;
		} while (!result);
	}
	return result;
}

// A distributed join waits for required entities. A synchronous join waits for the queue to drain.
// @retail 0x85cb0
bool c_simulation_view::join_data_is_delivered(void)
{
	bool result = false;
	// Keep the shared branch target for both distributed types in the original compiler.
	if (type == _view_distributed_authority)
		goto check_entities;
	if (type == _view_distributed_client)
	{
check_entities:
		if (!has_pending_entity())
			result = true;
	}
	else if (!buffer || queued_chunk_count <= 0)
		result = true;
	return result;
}

// Each results sequence belongs to one establishment of the view.
struct s_simulation_results_update_message
{
	long id;
	long sequence;
	s_game_results_update update;
};

void game_results_take_snapshot(s_game_results_snapshot *record);

// Sends the game results that have changed since the last message and remembers what was sent. After the
// final results nothing more is sent.
// @retail 0x86c50
void simulation_view_baseline_send(s_simulation_view_baseline *baseline)
{
	s_game_results_snapshot record;
	game_results_take_snapshot(&record);
	if (memcmp(&record, &baseline->state, sizeof(record)) != 0 && !baseline->state.is_final)
	{
		s_simulation_results_update_message message;
		memset(&message, 0, sizeof(message));
		message.id = baseline->view->state_id;
		message.sequence = baseline->sequence;
		game_results_build_update(&baseline->state, &record, &message.update);
		view_send_message(baseline->view, _network_message_type_game_results, sizeof(message), &message);
		memcpy(&baseline->state, &record, sizeof(record));
		baseline->sequence++;
	}
	baseline->time = view_time_get();
}

// Checks for changed results on the host at startup, when results become final and after
// results_update_time milliseconds. If the channel has too little room, marks the message as waiting.
// @retail 0x86bc0
void simulation_view_baseline_update(s_simulation_view_baseline *baseline)
{
	if ((baseline->view->type == _view_distributed_authority || baseline->view->type == _view_distributed_client) &&
		simulation_view_is_established(baseline->view) && baseline->active && g_game_results.enabled)
	{
		if (baseline->time == NONE || !baseline->state.is_final && g_game_results.final ||
			network_clock_elapsed(baseline->time) > g_network_configuration.results_update_time)
		{
			c_simulation_view *view = baseline->view;
			if (!view->channel_is_backed_up())
			{
				simulation_view_baseline_send(baseline);
			}
			else if (view->channel_index != NONE)
			{
				network_observer_mark_message(view->observer, _simulation_channel_owner, view->channel_index,
					_network_message_type_game_results);
			}
		}
	}
}

// Fails a view that replicates entities when it ran out of memory or its game results have a gap, and
// otherwise sends the game results when it is time.
// @retail 0x859d0
void c_simulation_view::update_baseline(void)
{
	if (failure_reason == _view_failure_none)
	{
		if (type == _view_distributed_authority || type == _view_distributed_client)
		{
			if (data->has_entity_allocation_error)
				fail(_view_failure_entity_allocation);
			else if (data->has_event_allocation_error)
				fail(_view_failure_event_allocation);
			else if (data->baseline.is_stale)
				fail(_view_failure_results_gap);
		}
		if (failure_reason == _view_failure_none &&
			(type == _view_distributed_authority || type == _view_distributed_client))
			simulation_view_baseline_update(&data->baseline);
	}
}

// A client acknowledges its most recent host tick with each set of local actions.
struct s_simulation_player_update_message
{
	long action_sequence;
	long acknowledged_update;
	bool is_out_of_sync;
	byte unknown09[3];
	dword controller_mask;
	s_simulation_player_state states[MAXIMUM_PLAYERS_PER_MACHINE];
};

// Sends the input of this client's players to the host, with a running number and the last tick update that
// it has. controller_mask has a bit for each controller that is in use.
// @retail 0x85fc0
void c_simulation_view::send_player_update(dword controller_mask, const s_simulation_player_state *states)
{
	if (is_synchronized)
	{
		s_simulation_player_update_message message;
		memset(&message, 0, sizeof(message));
		message.action_sequence = next_action_sequence++;
		message.acknowledged_update = world->expected_tick_sequence - 1;
		bool is_out_of_sync = false;
		if (world->state == _world_synchronous_client || world->state == _world_distributed_client)
			is_out_of_sync = world->is_out_of_sync;
		message.is_out_of_sync = is_out_of_sync;
		message.controller_mask = controller_mask;
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
		{
			if (controller_mask & (1 << i))
				message.states[i] = states[i];
		}
		view_send_message(this, _network_message_type_synchronous_actions, sizeof(message), &message);
	}
}

// Only count slots with matching keys. Require every confirmed player once transfer starts,
// or after synchronization for a synchronous client.
// @retail 0x85d00
bool c_simulation_view::update_player_mask(dword player_mask, dword valid_mask, const t_player_key *keys)
{
	bool result = false;
	if (established())
	{
		dword mask = 0;
		for (long i = 0; i < k_player_control_count; i++)
		{
			if ((player_mask & (1 << i)) && (valid_mask & (1 << i)) && simulation_world_player_valid(i, world, &keys[i]))
				mask |= 1 << i;
		}
		bool synchronized = type == _view_synchronous_client ? state >= _view_synchronized : state >= _view_start_transfer;
		if (synchronized && (~mask & simulation_world_get_confirmed_players(world)))
			fail(_view_failure_missing_player);
		this->player_mask = mask;
		result = true;
	}
	return result;
}

// Start catching up at the first tick after the saved game. Discard older queued ticks.
// @retail 0x85dc0
bool c_simulation_view::join_data_begin(long starting_update_number)
{
	bool result = false;
	if (world->connection_state == _world_connection_joining)
	{
		if (!world_receiving_join_data(world))
		{
			if (world_buffer_allocate(world))
			{
				c_simulation_world_state *world = this->world;
				world->expected_tick_sequence = starting_update_number;
				if (world->state == _world_synchronous_client)
				{
					simulation_world_update_queue_clear(world);
					world->last_queued_update = starting_update_number - 1;
					world->first_queued_update = starting_update_number;
				}
				world->can_run_ticks = true;
				simulation_world_set_catching_up(this->world, true);
				result = true;
			}
			else
				fail(_view_failure_join_data);
		}
	}
	return result;
}

// A zero-length chunk marks the end and gives the total compressed size in offset.
// @retail 0x85ed0
bool c_simulation_view::join_data_receive(long offset, const void *compressed_bytes, long size)
{
	bool result = false;
	c_simulation_world_state *world = this->world;
	if (world_receiving_join_data(world))
	{
		if (size > 0)
			result = world_buffer_append(world, size, compressed_bytes, offset);
		else
			result = world_buffer_complete(world, offset);
		if (!result)
			fail(_view_failure_join_data);
	}
	return result;
}

void game_results_apply_update(s_game_results_snapshot *record, s_game_results_update *update);

/* Ignores older view ids successfully and rejects newer ones. While receiving results for this view,
   sequence zero always starts a new sequence. Any other unexpected number marks the results stale
   and causes the view to fail on its next baseline check. */
// @retail 0x85e70
bool c_simulation_view::baseline_update(long id, long sequence, const s_game_results_update *update)
{
	bool result = false;
	if (id == state_id)
	{
		s_simulation_view_baseline *baseline = &data->baseline;
		if (baseline->is_receiving_results)
		{
			if (sequence && sequence != baseline->sequence)
			{
				baseline->is_stale = true;
			}
			else
			{
				game_results_apply_update(&baseline->state, (s_game_results_update *)update);
				game_results_load_snapshot(&baseline->state);
				baseline->sequence = sequence + 1;
				result = true;
			}
		}
	}
	else if (id < state_id)
	{
		result = true;
	}
	return result;
}

void link_connection_callback_initialize(s_connection_callback *callback, c_connection_client *const *clients,
	void *context, void (__stdcall *function)(void *), long count, const dword *types, bool active);

/* Makes a sender one of the three that fill the view's packets, and reserves the bits that it needs. */
static __forceinline void view_add_child(c_replication_packet_client *aggregate, long index, c_view_replicator *child)
{
	aggregate->children[index] = child;
	long reserved_bits = child->v2();
	aggregate->total_reserved_bits += reserved_bits;
	((long *)aggregate->channel_reserved_bits)[index] = reserved_bits;
	// All three channels keep child_index immediately after their virtual table pointer.
	*(long *)((byte *)child + (long)offsetof(c_replication_event_channel, child_index)) = index;
}

// Attach a view to its connection. Distributed games also register three packet channels.
// @retail 0x85650
void simulation_view_open_channel(c_simulation_view *view, s_network_observer *observer,
	const XNADDR *address, long channel_index)
{
	// Remember which connection owns this view, including its current sequence.
	network_observer_attach_channel(observer, _simulation_channel_owner, address);
	long connection_index = observer->channels[channel_index].connection_index;
	s_link_connection *connection = &((s_link_connection *)g_link_connections)[connection_index];
	view->connection_index = connection_index;
	view->observer = observer;
	view->channel_index = channel_index;
	view->local_sequence = connection->local_sequence;
	view->failure_reason = _view_failure_none;

	// Share packet space and one set of observers among the three replication channels.
	if (view->type == _view_distributed_authority || view->type == _view_distributed_client)
	{
		s_view_distribution_senders *distribution = (s_view_distribution_senders *)view->world->distribution;
		c_replication_view_storage *storage = (c_replication_view_storage *)view->data;
		c_replication_packet_client *aggregate = &storage->aggregate;
		*(long *)&aggregate->view_state[offsetof(s_packet_view_state, world_index)] = view->world_index;
		aggregate->total_reserved_bits = 0;
		for (long i = 0; i < k_replication_packet_channel_count; i++)
		{
			aggregate->children[i] = 0;
			((long *)aggregate->channel_reserved_bits)[i] = 0;
		}
		aggregate->source = 0;
		aggregate->view_state[offsetof(s_packet_view_state, initialized)] = 1;
		((c_replication_view_storage *)view->data)->source.world = (s_replication_relevance_view *)view;
		((c_replication_view_storage *)view->data)->aggregate.source = &((c_replication_view_storage *)view->data)->source;

		// Register this view with the event queue so it can receive events.
		c_replication_event_channel *sender = &((c_replication_view_storage *)view->data)->sender;
		sender->view_index = view->world_index;
		sender->requests = 0;
		sender->request_count = 0;
		sender->is_initialized = 1;
		sender->has_allocation_error = 0;
		sender->pending = 0;
		sender->delivered_event_count = 0;
		sender->in_flight_event_count = 0;
		s_replication_event_queue *owner = &distribution->events;
		sender->owner = owner;
		view_add_child(&((c_replication_view_storage *)view->data)->aggregate, _view_event_channel,
			&((c_replication_view_storage *)view->data)->sender);
		long index = view->world_index;
		c_replication_event_channel *table_sender = &((c_replication_view_storage *)view->data)->sender;
		owner->sender_mask |= 1 << index;
		owner->senders[index] = table_sender;

		// Track which entities this machine has received and which units it controls.
		replication_entity_channel_initialize(&distribution->handles, view->world_index,
			&((c_replication_view_storage *)view->data)->handles);
		view_add_child(&((c_replication_view_storage *)view->data)->aggregate, _view_entity_channel,
			(c_view_replicator *)&((c_replication_view_storage *)view->data)->handles);
		replication_table_attach_sender(&distribution->handles, view->world_index,
			&((c_replication_view_storage *)view->data)->handles);
		((c_replication_view_storage *)view->data)->updates.reset(
			(c_control_relevance_source *)&((c_replication_view_storage *)view->data)->source);
		view_add_child(&((c_replication_view_storage *)view->data)->aggregate, _view_control_channel,
			&((c_replication_view_storage *)view->data)->updates);

		// Wait for establishment before exchanging game results.
		s_simulation_view_baseline *baseline = &view->data->baseline;
		baseline->view = view;
		baseline->is_receiving_results = false;
		baseline->active = false;
		baseline->is_stale = false;
	}

	// Only distributed games add a packet client. Both kinds need the close callback.
	dword types[k_view_handler_capacity];
	c_connection_client *clients[k_view_handler_capacity];
	long count = 0;
	if (view->type == _view_distributed_authority || view->type == _view_distributed_client)
	{
		types[0] = k_view_handler_flags;
		clients[0] = (c_connection_client *)&((c_replication_view_storage *)view->data)->aggregate;
		count = 1;
	}
	link_connection_callback_initialize((s_connection_callback *)view->connection_callback, clients, view,
		(void (__stdcall *)(void *))simulation_view_connection_closed, count, types,
		controller_world_is_authority(view->world));
	connection->callback = (s_connection_callback *)view->connection_callback;
	view->is_synchronized = false;
	view->set_state(view->state, view->state_id);
}

/* Adds bytes to a ring buffer and returns where they start, or NONE when they do not fit. */
static inline long view_buffer_write(s_ring_buffer *buffer, long count, const void *source)
{
	long result = NONE;
	if (buffer->used + count <= buffer->size)
	{
		result = (buffer->start + buffer->used) % buffer->size;
		if (count > 0)
			buffer->write_wrapped(count, result, source);
		buffer->used += count;
	}
	return result;
}

static inline void view_buffer_advance(c_simulation_view *view, long count)
{
	s_ring_buffer *buffer = (s_ring_buffer *)&view->ring_capacity;
	long next = buffer->start + count;
	next %= buffer->size;
	buffer->used -= count;
	buffer->start = next;
}

static inline void view_buffer_read(c_simulation_view *view, long count, void *destination)
{
	s_ring_buffer *buffer = (s_ring_buffer *)&view->ring_capacity;
	buffer->read_wrapped(buffer->start, count, destination);
	view_buffer_advance(view, count);
}

// Compress the saved game once. A final empty chunk tells the client the total compressed size.
// @retail 0x86800
bool simulation_view_queue_game_state(dword capacity, c_simulation_view *view, dword source_size, byte *destination)
{
	bool result;
	long remaining;
	long offset;
	{
		long compressed_size;
		result = zlib_block_compress(game_state_globals.base_address, source_size, destination, &compressed_size, capacity,
			k_join_compression_level);
		if (result)
		{
			offset = 0;
			remaining = compressed_size;
		}
	}
	while (result)
	{
		if (remaining > 0)
		{
			// Count a chunk only after its header and payload both fit.
			s_chunk_header header;
			memset(&header, 0, sizeof(header));
			header.kind = _join_chunk_game_state;
			header.size = (short)(remaining > k_join_chunk_bytes ? k_join_chunk_bytes : remaining);
			s_ring_buffer *buffer = (s_ring_buffer *)&view->ring_capacity;
			header.offset = offset;
			byte *chunk = destination + offset;
			if (view_buffer_write(buffer, sizeof(header), &header) == NONE ||
				view_buffer_write(buffer, header.size, chunk) == NONE)
				result = false;
			else
			{
				offset += header.size;
				remaining -= header.size;
				view->queued_chunk_count++;
			}
		}
		else
		{
			s_chunk_header header;
			memset(&header, 0, sizeof(header));
			header.kind = _join_chunk_game_state;
			header.size = 0;
			s_ring_buffer *buffer = (s_ring_buffer *)&view->ring_capacity;
			header.offset = offset;
			if (view_buffer_write(buffer, sizeof(header), &header) != NONE)
				view->queued_chunk_count++;
			else
				result = false;
			break;
		}
	}
	return result;
}

static __forceinline byte *view_allocate_buffer(long size, long owner, long release)
{
	return (byte *)texture_cache_borrow_with_timeout(size, owner, 0, release,
		k_join_cache_pumps, k_join_buffer_timeout_seconds);
}

/* Borrows 512 KiB for the join queue and 256 KiB for compression. The first header gives the next
   tick number before the compressed state. The separate expressions for setting up the ring and
   writing the header match the original's code. */
// @retail 0x862e0
bool simulation_view_start_sending_state(c_simulation_view *view)
{
	bool result = false;
	view->state_send_attempt_count++;
	byte *memory = view_allocate_buffer(k_join_queue_bytes, (long)view, (long)simulation_view_buffer_disposed);
	byte *scratch = view_allocate_buffer(k_join_buffer_size, 0, 0);
	if (memory)
	{
		if (scratch)
		{
			view->buffer = memory;
			view->buffer_size = k_join_queue_bytes;
			s_ring_buffer *buffer = (s_ring_buffer *)&view->ring_capacity;
			buffer->size = k_join_queue_bytes;
			buffer->data = memory;
			buffer->start = 0;
			buffer->used = 0;
			view->queued_chunk_count = 0;

			// Tell the client where to resume before queuing the saved game.
			s_chunk_header header;
			memset(&header, 0, sizeof(header));
			result = true;
			header.kind = _join_chunk_begin;
			header.size = 0;
			header.starting_update_number = view->world->expected_tick_sequence;
			if (view_buffer_write((s_ring_buffer *)&view->ring_capacity, sizeof(header), &header) != NONE)
				view->queued_chunk_count++;
			else
				result = false;

			// Run the after-save callback even if compression or queuing fails.
			if (result)
			{
				long size;
				simulation_world_prepare_join_data(view->world, &size);
				if (!simulation_view_queue_game_state(k_join_buffer_size, view, size, scratch))
					result = false;
				view->world->is_join_state_prepared = 0;
				g_game_state_module_callback_table[_after_save_callback](0);
			}
			if (!result)
				view->release_buffer();
		}
		else
			texture_cache_take_back_block((long)memory);
	}
	if (scratch)
		texture_cache_take_back_block((long)scratch);
	return result;
}

// Queue ticks behind the saved game so the client can catch up after loading it.
// @retail 0x869a0
bool simulation_view_queue_update(c_simulation_view *view, void *block)
{
	byte encoded[k_encoded_update_capacity];
	long encoded_size;
	bool result = false;
	if (simulation_update_write_to_buffer(sizeof(encoded), encoded, block, &encoded_size))
	{
		s_chunk_header header;
		memset(&header, 0, sizeof(header));
		header.kind = _join_chunk_update;
		header.size = (short)encoded_size;
		header.sequence = ((s_simulation_block_data *)block)->tick_sequence;
		s_ring_buffer *buffer = (s_ring_buffer *)&view->ring_capacity;
		if (view_buffer_write(buffer, sizeof(header), &header) != NONE &&
			buffer->write(encoded_size, encoded) != NONE)
		{
			view->queued_chunk_count++;
			result = true;
		}
	}
	return result;
}

// Wait until a full packet fits in the stream before removing the next chunk.
// @retail 0x865d0
void __stdcall simulation_view_send_queued_data(c_simulation_view *view)
{
	s_chunk_header header;
	byte payload[k_join_chunk_bytes];
	while (view->established() && view->queued_chunk_count != 0)
	{
		s_link_connection *connection = link_connection_get(view->connection_index);
		if (connection->state != _link_connection_state_established ||
			!(connection->flags & _link_connection_message_stream_flag))
			break;
		s_network_stream_header *stream = network_message_stream_get(connection->message_stream_index);
		long occupied = stream->window.next - stream->window.end;
		if ((k_stream_window_size - occupied) * k_stream_fragment_size < k_packet_payload_buffer_bytes)
			break;

		view_buffer_read(view, sizeof(header), &header);
		if (header.size > 0)
			view_buffer_read(view, header.size, payload);

		// Rebuild the message expected by the channel for this kind of chunk.
		switch (header.kind)
		{
		case _join_chunk_begin:
			{
				long message = header.starting_update_number;
				view_send_message(view, _network_message_type_synchronous_join, sizeof(message), &message);
			}
			break;
		case _join_chunk_game_state:
			{
				s_game_state_chunk_message message;
				memset(&message, 0, offsetof(s_game_state_chunk_message, bytes));
				message.offset = header.offset;
				message.size = header.size;
				if (message.size > 0)
					memcpy(message.bytes, payload, message.size);
				view_send_message(view, _network_message_type_synchronous_gamestate,
					message.size + (long)offsetof(s_game_state_chunk_message, bytes), &message);
			}
			break;
		case _join_chunk_update:
			{
				u_view_tick_message block;
				memset(&block, 0, sizeof(block));
				if (!simulation_update_read_from_buffer(&block, payload, header.size))
				{
					view->fail(_view_failure_join_data);
					return;
				}
				view_send_message(view, _network_message_type_synchronous_update, sizeof(block), &block);
			}
			break;
		default:
			__assume(0);
		}
		view->queued_chunk_count--;
	}
}

// Synchronized views get ticks directly. Earlier ticks need a join queue or they are dropped.
// @retail 0x860b0
void simulation_view_send_update(c_simulation_view *view, void *block)
{
	if (view->state == _view_synchronized)
	{
		u_view_tick_message message;
		memcpy(&message, block, sizeof(message));
		view_send_message(view, _network_message_type_synchronous_update, sizeof(message), &message);
	}
	else if (view->buffer)
	{
		if (simulation_view_queue_update(view, block))
			simulation_view_send_queued_data(view);
		else if (view->failure_reason == _view_failure_none)
		{
			view->set_state(_view_inactive, NONE);
			view->failure_reason = _view_failure_join_data;
		}
	}
}
