// @flags /O2 /Ob1 /arch:SSE /Gr
// A view (c_simulation_view) handles one remote machine's connection, join, input and game results.
// The host keeps a client view of each client. A client keeps an authority view of the host.
// A synchronous host sends tick updates to its clients. The running flag stays local, so client ticks leave
// the game clock stopped. A late joiner gets a saved game and subsequent ticks.
// Distributed machines exchange entities, events and controls. Each end keeps a snapshot of the
// last results (the baseline) so the host can send just the changes.
// Start at simulation_view_open_channel for the connection, handle_establishment for the handshake and
// simulation_view_start_sending_state for the saved game. The results go out in
// c_simulation_view::check_failures_and_send_results, which runs on every view and sends something only on the host.
// The client receives them in c_simulation_view::apply_results_update.

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "game_state_memory.h"
#include "session_channel_observer.h"
#include "simulation_view_records.h"
#include "simulation_message_records.h"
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
#include "ring_buffer_record.h"
#include "game_state_modules.h"

enum
{
	// The view omits _connection_client_packets_flag. Establishment enables its client through is_established.
	k_view_handler_flags = _connection_client_unused_flag | _connection_client_retired_flag | _connection_client_can_close_flag,
	k_simulation_owner_flag = 1 << _simulation_channel_owner,
	k_view_stall_timeout_ms = 2000
};

// The kinds of chunks in the join queue, and the sizes of the buffers that a join needs.
enum
{
	_join_chunk_begin,  // the number of the first tick after the saved game
	_join_chunk_game_state,
	_join_chunk_update,
	k_join_chunk_bytes = 1024,
	k_join_queue_bytes = 0x80000,
	k_join_compression_level = 9,
	k_encoded_update_capacity = 0xffff,
	k_game_state_payload_capacity = 0xfff8
};

// Stands before the bytes of each chunk in the join queue. The queue holds the starting tick, the compressed
// game state and then any ticks since the save.
struct s_chunk_header
{
	short kind;
	short size;
	union
	{
		long starting_update_number;  // _join_chunk_begin
		long offset;  // _join_chunk_game_state: where the bytes go in the compressed save
		long sequence;  // _join_chunk_update: the tick's number. Nothing reads it from here.
	};
};
CHECK_SIZE(s_chunk_header, 8);

// Carries one chunk of the compressed saved game to the client. A size of zero ends the save and gives the total in
// offset.
struct s_game_state_chunk_message
{
	long offset;
	long size;
	byte bytes[k_game_state_payload_capacity];
};
CHECK_OFFSET(s_game_state_chunk_message, bytes, 8);

// One tick (s_simulation_block_data) as a message, taken from the join queue or sent directly.
// The union gives it 8-byte alignment to match the original's code.
union u_view_tick_message
{
	__int64 alignment;
	byte bytes[sizeof(s_simulation_block_data)];
};

/* The start of s_simulation_distribution: what the views of all machines share. */
struct s_view_distribution
{
	s_replication_entity_table entities;
	s_replication_event_queue event_queue;
};
CHECK_OFFSET(s_view_distribution, event_queue, 0x2048);

/* Takes a channel (e_packet_channel) out of the packets of a view and gives back the bits reserved for it. */
static __forceinline void view_clear_child(c_replication_packet_client *packet_client, long index)
{
	packet_client->total_reserved_bits -= packet_client->channel_reserved_bits[index];
	packet_client->children[index] = 0;
}

/* Stops the control channel, which exchanges the controls and motion of units (_packet_channel_controls). */
static __forceinline void view_clear_control_channel(c_control_replicator *control_channel)
{
	control_channel->initialized = false;
	control_channel->source = 0;
}

/* Tells whether this machine is the authority of the world, which it is unless it is a client. */
static inline bool controller_world_is_authority(c_simulation_world_state *world)
{
	return world->role != _world_synchronous_client && world->role != _world_distributed_client;
}

// Takes a view off its network channel and out of the replication tables, and resets its state.
// @retail 0x85880
void simulation_view_close_channel(c_simulation_view *view)
{
	if (view->state != _view_inactive)
		view->set_state(_view_inactive, NONE);
	// The open and close paths spell out link_connection_get to match the original's code.
	((s_link_connection *)g_link_connections)[view->connection_index].callback = 0;
	((s_connection_callback *)view->connection_callback)->initialized = 0;
	if (view->type == _view_distributed_authority || view->type == _view_distributed_client)
	{
		s_view_distribution *distribution = (s_view_distribution *)view->world->distribution;
		view_clear_child(&VIEW_STORAGE(view)->packet_client, _packet_channel_entities);
		view_clear_child(&VIEW_STORAGE(view)->packet_client, _packet_channel_events);
		VIEW_STORAGE(view)->packet_client.source = 0;
		long index = view->world_index;
		distribution->entities.channels[index]->release_all_entities();
		distribution->entities.channels[index] = 0;
		distribution->entities.channel_mask &= ~(1 << index);

		// Reload the slot after releasing the entities, then detach the event sender.
		index = view->world_index;
		replication_event_channel_clear(distribution->event_queue.senders[index]);
		distribution->event_queue.sender_mask &= ~(1 << index);
		distribution->event_queue.senders[index] = 0;
		view_clear_control_channel(&VIEW_STORAGE(view)->control_channel);
		c_replication_event_channel *sender = &VIEW_STORAGE(view)->event_channel;
		// Clear the embedded channel too, even when it was the registered sender.
		replication_event_channel_clear(sender);
		sender->is_initialized = 0;
		view->data->is_entity_channel_initialized = 0;
		VIEW_STORAGE(view)->packet_client.is_initialized = false;
	}
	s_network_observer_channel *channel = &view->observer->channels[view->channel_index];
	channel->owner_mask &= ~(long)k_simulation_owner_flag;
	view->observer = 0;
	view->local_sequence = NONE;
	view->connection_index = NONE;
	view->channel_index = NONE;
}

/* Returns the network time in milliseconds, which the timers of a view use. network_clock_now is written out here to
   match the original's code. */
static inline long view_time_get(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

/* Returns the milliseconds since a network time. */
static inline long view_time_since(long time)
{
	return view_time_get() - time;
}

/* Asks the observer to queue a message for the view's machine if the view has a channel. */
static inline void view_send_message(c_simulation_view *view, long message_type, long message_size, const void *message)
{
	if (view->channel_index != NONE)
		network_observer_send_message(view->observer, _simulation_channel_owner, view->channel_index, false,
			message_type, message_size, message);
}

// Tells whether game results have to wait because the view has no channel or the channel is backed up.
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

// Changes the state and ID of the view and announces them to the other machine. An invalid pair fails the view.
// The ID must be NONE before establishment and nonnegative at establishment.
// Above establishment the ID stays the same and the state advances by exactly one.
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

// Makes the view inactive and records the first failure until the view opens another channel.
// @retail 0x862c0
inline void c_simulation_view::fail(long reason)
{
	if (failure_reason == _view_failure_none)
	{
		set_state(_view_inactive, NONE);
		failure_reason = reason;
	}
}

/* Leaves the ring buffer without storage. */
static __forceinline void ring_buffer_clear_storage(s_ring_buffer *ring)
{
	ring->size = 0;
	ring->data = 0;
}

// Gives the memory of the join queue back to the texture cache if the view still holds it.
// @retail 0x86590
inline void c_simulation_view::release_buffer(void)
{
	if (buffer)
	{
		ring_buffer_clear_storage(&join_queue);
		texture_cache_take_back_block((long)buffer);
		buffer = 0;
		buffer_size = 0;
	}
}

/* The texture cache calls this to reclaim a borrowed block. A synchronous client view
   releases its join queue if it still uses that block. */
// @retail 0x86aa0
void __stdcall simulation_view_buffer_disposed(byte *buffer, c_simulation_view *view)
{
	if (view->type == _view_synchronous_client && view->buffer && view->buffer == buffer)
		view->release_buffer();
}

// Takes the view out of its world and releases the join queue of a synchronous client.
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

// Sets up a view of the remote machine before attaching it to a world or a channel.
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

// Starts or stops the exchange of distributed game results. The host sends them and the client receives them.
// Starting clears the snapshot and restarts the sequence at zero.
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
			// A pointer saved across the snapshot clear resets the sequence to match the original's code.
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

/* Tells whether the view has a connection and is established, as c_simulation_view::established does.
   The view stores the bool as a byte. Global optimization is off for this copy to match the original's code. */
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

// Tells the world when establishment or synchronization changes. Both ends must agree
// on the ID and reach the required state. Losing establishment clears the host's player
// mask and resets synchronous input tracking and join buffering.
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

// Takes the state and ID that the other machine reports and carries the handshake on. Returns true if the view has a
// world and a connection, even if the handshake fails. A failed view still records reports but skips the handshake.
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
			// The host leads the handshake. Before it establishes the view, it sends its state again to a client that
			// still reports an established view or an ID. At establishment it waits for the client to report the same
			// ID. Until then it sends its state again, or returns to the handshake if the client is inactive. A client
			// that confirmed the ID and then reports something else fails the view. After establishment the host
			// requires each step in order.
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
					fail(_view_failure_restarted);
				}
				else if (new_id != state_id || new_state <= _view_established || new_state > state ||
					new_state != previous_state + 1)
				{
					fail(_view_failure_invalid_state);
				}
			}

			// The client takes the host's ID at establishment and checks later steps against it.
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
				fail(_view_failure_restarted);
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

// Tracks client stalls. A stall still reported after two seconds fails the view.
// @retail 0x86140
void c_simulation_view::set_stalling(bool stalling)
{
	if (stalling && !is_stalling)
		stall_start_time = view_time_get();
	is_stalling = stalling;
	if (stalling && view_time_since(stall_start_time) >= k_view_stall_timeout_ms)
		fail(_view_failure_stalled);
}

// Takes an input message from a synchronous client. Returns true if the message is valid or reports that the client is
// out of sync, which fails the view.
// Neither sequence may go backward. The acknowledged tick must precede the next expected tick.
// Stores valid sequences and input only while the world is running.
// @retail 0x85f50
bool c_simulation_view::handle_player_update(bool is_out_of_sync, long action_sequence, long acknowledged_update,
	dword user_mask, const s_simulation_player_state *states)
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
			simulation_world_store_remote_actions(world, &address, user_mask, states);
		}
		result = true;
	}
	return result;
}

// Tells whether the join still waits for an entity that the other machine has not confirmed creating.
// Each entity definition decides whether the join must wait for it. Returns false while entity sending is off.
// @retail 0x86ad0
bool c_simulation_view::has_pending_entity(void)
{
	bool result = false;

	if (data->can_send_entities)
	{
		c_simulation_entity_database *database = &world->distribution->entity_store;
		long handle = NONE;

		do
		{
			handle = replication_entity_next_uncreated(handle, &VIEW_STORAGE(this)->entity_channel);
			if (handle == NONE)
				break;
			s_simulation_entity *entity = &database->entries[handle & k_entity_index_mask];
			if (database->definitions->definitions[entity->entity_type]->required_for_join(entity))
				result = true;
		} while (!result);
	}
	return result;
}

// Returns true when join data counts as delivered. Distributed joins wait for required
// creations and confirmations while entity sending is on. Synchronous joins need an empty or missing queue.
// @retail 0x85cb0
bool c_simulation_view::join_data_is_delivered(void)
{
	bool result = false;
	// Both distributed view types share this branch target to match the original's code.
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

// The game results message as the host fills it. s_game_results_message in simulation_message_codecs.cpp encodes the
// same bytes, and s_network_message_game_results in session_message_dispatch.cpp hands them to the client's view.
struct s_simulation_results_update_message
{
	long view_id;
	long sequence;  // counts the updates since the view was established
	s_game_results_update update;
};

void game_results_take_snapshot(s_game_results_snapshot *record);

// Sends changes since the last results message and saves a snapshot for the next comparison.
// Updates repeat any start time and include the end time with the final results, which end transmission.
// Restarts the timer even when nothing is sent.
// @retail 0x86c50
void simulation_view_baseline_send(s_simulation_view_baseline *baseline)
{
	s_game_results_snapshot record;
	game_results_take_snapshot(&record);
	if (memcmp(&record, &baseline->state, sizeof(record)) != 0 && !baseline->state.is_final)
	{
		s_simulation_results_update_message message;
		memset(&message, 0, sizeof(message));
		message.view_id = baseline->view->state_id;
		message.sequence = baseline->sequence;
		game_results_build_update(&baseline->state, &record, &message.update);
		view_send_message(baseline->view, _network_message_type_game_results, sizeof(message), &message);
		memcpy(&baseline->state, &record, sizeof(record));
		baseline->sequence++;
	}
	baseline->time = view_time_get();
}

// Sends changed results if the channel has room. Checks at the start, while final results
// await sending or when more than results_update_time milliseconds have passed since the last check.
// If the channel is busy, marks the message as waiting without restarting the timer.
// @retail 0x86bc0
void simulation_view_baseline_send_if_due(s_simulation_view_baseline *baseline)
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

// Fails the view of a distributed game if memory for an entity or event ran out or a results update was missed, and
// otherwise sends the results that are due. Every machine checks its views. Only the host has results to send. A missed
// update shows as an unexpected sequence number other than zero.
// @retail 0x859d0
void c_simulation_view::check_failures_and_send_results(void)
{
	if (failure_reason == _view_failure_none)
	{
		if (type == _view_distributed_authority || type == _view_distributed_client)
		{
			if (data->has_entity_allocation_error)
				fail(_view_failure_no_memory_for_entities);
			else if (data->has_event_allocation_error)
				fail(_view_failure_no_memory_for_events);
			else if (data->baseline.is_stale)
				fail(_view_failure_results_gap);
		}
		if (failure_reason == _view_failure_none &&
			(type == _view_distributed_authority || type == _view_distributed_client))
			simulation_view_baseline_send_if_due(&data->baseline);
	}
}

// Sends the client's player input to the host and acknowledges the tick before the next expected tick
// once both ends have synchronized. The action sequence advances with each message, even when the client
// has applied no further host ticks.
// @retail 0x85fc0
void c_simulation_view::send_player_update(dword user_mask, const s_simulation_player_state *states)
{
	if (is_synchronized)
	{
		s_synchronous_actions_message message;
		memset(&message, 0, sizeof(message));
		message.action_sequence = next_action_sequence++;
		message.acknowledged_update = world->expected_tick_sequence - 1;
		bool is_out_of_sync = false;
		if (world->role == _world_synchronous_client || world->role == _world_distributed_client)
			is_out_of_sync = world->is_out_of_sync;
		message.is_out_of_sync = is_out_of_sync;
		message.user_mask = user_mask;
		// Copy selected actions as whole states. The encoder writes individual fields.
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
		{
			if (user_mask & (1 << i))
				((s_simulation_player_state *)message.actions)[i] = states[i];
		}
		view_send_message(this, _network_message_type_synchronous_actions, sizeof(message), &message);
	}
}

// Takes a client's report of the players it knows and returns true if the view is established.
// The occupied mask includes departed players. The active mask selects players still in the game.
// The view keeps a slot only if both masks include it, its key matches the world and the session watcher,
// and the watcher still lists the player as active.
// Once the host starts transfer or, for a synchronous client, synchronizes, a confirmed player missing from the
// mask fails the view. The function still returns true then.
// @retail 0x85d00
bool c_simulation_view::update_player_mask(dword occupied_mask, dword active_mask, const t_player_key *keys)
{
	bool result = false;
	if (established())
	{
		dword mask = 0;
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if ((occupied_mask & (1 << i)) && (active_mask & (1 << i)) && simulation_world_player_valid(i, world, &keys[i]))
				mask |= 1 << i;
		}
		bool require_confirmed_players = type == _view_synchronous_client ? state >= _view_synchronized : state >= _view_start_transfer;
		if (require_confirmed_players && (~mask & simulation_world_get_confirmed_players(world)))
			fail(_view_failure_missing_player);
		this->player_mask = mask;
		result = true;
	}
	return result;
}

// Starts receiving the host's saved game and returns true once the client has a buffer and a starting tick.
// The client starts catching up at the first tick after the save. A synchronous client discards its queued ticks.
// Returns false outside a join or during another transfer. Failure to allocate the buffer also returns false
// and fails the view.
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
				if (world->role == _world_synchronous_client)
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

// Takes the next chunk of the host's compressed save, or unpacks the save after the last chunk, and returns true if that
// works. The offset must equal the number of compressed bytes received so far. A nonpositive size ends the save.
// Returns false outside a transfer.
// A bad chunk or save fails the view and returns false. An unpacking failure also requests a map unload.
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

/* Applies the host's results update to the client's snapshot. Returns true if it does, or if it ignores an update with an
   older view ID. Loads the snapshot unless local results are final.
   Returns false for a newer ID or if reception is off for the current ID. Sequence zero restarts numbering. Other
   unexpected numbers return false and fail the view at the next baseline check. */
// @retail 0x85e70
bool c_simulation_view::apply_results_update(long id, long sequence, const s_game_results_update *update)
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
	void *context, void (__stdcall *function)(void *), long count, const dword *client_flags, bool active);

/* Registers one of the three channels that fill the view's packets and reserves space for its end marker. */
static __forceinline void view_add_child(c_replication_packet_client *packet_client, long index, c_view_replicator *child)
{
	// The entity channel declares its virtual methods in c_view_replicator order without inheriting from it.
	packet_client->children[index] = (c_view_replicator *)child;
	long reserved_bits = child->get_terminator_bits();
	packet_client->total_reserved_bits += reserved_bits;
	packet_client->channel_reserved_bits[index] = reserved_bits;
	// This form stands to match the original's code.
	// All three channels keep child_index immediately after their virtual table pointer.
	*(long *)((byte *)child + (long)offsetof(c_replication_event_channel, child_index)) = index;
}

// Attaches a view to its connection. In a distributed game it also registers the three channels that share the
// view's packets: events, entities and controls.
// The final set_state call passes the current state and id, so it sends no announcement when they are valid.
// @retail 0x85650
void simulation_view_open_channel(c_simulation_view *view, s_network_observer *observer,
	const XNADDR *address, long channel_index)
{
	// Attach to the observer channel and record its connection and current sequence.
	network_observer_attach_channel(observer, _simulation_channel_owner, address);
	long connection_index = observer->channels[channel_index].connection_index;
	// As in simulation_view_close_channel, the lookup stays inline to match the original's code.
	s_link_connection *connection = &((s_link_connection *)g_link_connections)[connection_index];
	view->connection_index = connection_index;
	view->observer = observer;
	view->channel_index = channel_index;
	view->local_sequence = connection->local_sequence;
	view->failure_reason = _view_failure_none;

	// The three channels share packet space and rank updates by remote players' viewpoints. A view of the host has
	// the channels too, but no viewpoints.
	if (view->type == _view_distributed_authority || view->type == _view_distributed_client)
	{
		s_view_distribution *distribution = (s_view_distribution *)view->world->distribution;
		c_replication_view_storage *storage = (c_replication_view_storage *)view->data;
		c_replication_packet_client *packet_client = &storage->packet_client;
		packet_client->view_index = view->world_index;
		packet_client->total_reserved_bits = 0;
		for (long i = 0; i < k_packet_channel_count; i++)
		{
			packet_client->children[i] = 0;
			packet_client->channel_reserved_bits[i] = 0;
		}
		packet_client->source = 0;
		packet_client->is_initialized = true;
		VIEW_STORAGE(view)->relevance_source.remote_view = (s_replication_relevance_view *)view;
		VIEW_STORAGE(view)->packet_client.source = &VIEW_STORAGE(view)->relevance_source;

		// Register the channel that sends queued events to the remote machine.
		c_replication_event_channel *sender = &VIEW_STORAGE(view)->event_channel;
		sender->view_index = view->world_index;
		sender->sent_packets = 0;
		sender->sent_packet_count = 0;
		sender->is_initialized = 1;
		sender->has_allocation_error = 0;
		sender->pending = 0;
		sender->delivered_event_count = 0;
		sender->in_flight_event_count = 0;
		s_replication_event_queue *queue = &distribution->event_queue;
		sender->queue = queue;
		view_add_child(&VIEW_STORAGE(view)->packet_client, _packet_channel_events,
			&VIEW_STORAGE(view)->event_channel);
		long index = view->world_index;
		c_replication_event_channel *table_sender = &VIEW_STORAGE(view)->event_channel;
		queue->sender_mask |= 1 << index;
		queue->senders[index] = table_sender;

		// Track known entities, exchange controls both ways and allow client motion reports.
		replication_entity_channel_initialize(&distribution->entities, view->world_index,
			&VIEW_STORAGE(view)->entity_channel);
		view_add_child(&VIEW_STORAGE(view)->packet_client, _packet_channel_entities,
			(c_view_replicator *)&VIEW_STORAGE(view)->entity_channel);
		replication_table_attach_channel(&distribution->entities, view->world_index,
			&VIEW_STORAGE(view)->entity_channel);
		VIEW_STORAGE(view)->control_channel.reset(
			(c_control_relevance_source *)&VIEW_STORAGE(view)->relevance_source);
		view_add_child(&VIEW_STORAGE(view)->packet_client, _packet_channel_controls,
			&VIEW_STORAGE(view)->control_channel);

		// Wait for establishment before exchanging game results.
		s_simulation_view_baseline *baseline = &view->data->baseline;
		baseline->view = view;
		baseline->is_receiving_results = false;
		baseline->active = false;
		baseline->is_stale = false;
	}

	// Only distributed games add a packet client. Both kinds need the close callback.
	dword client_flags[k_connection_callback_handler_capacity];
	c_connection_client *clients[k_connection_callback_handler_capacity];
	long count = 0;
	if (view->type == _view_distributed_authority || view->type == _view_distributed_client)
	{
		// This form stands to match the original's code.
		client_flags[0] = k_view_handler_flags;
		clients[0] = (c_connection_client *)&VIEW_STORAGE(view)->packet_client;
		count = 1;
	}
	link_connection_callback_initialize((s_connection_callback *)view->connection_callback, clients, view,
		(void (__stdcall *)(void *))simulation_view_connection_closed, count, client_flags,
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

/* Drops bytes from the front of the view's join queue. */
static inline void view_buffer_advance(c_simulation_view *view, long count)
{
	s_ring_buffer *buffer = &view->join_queue;
	long next = buffer->start + count;
	next %= buffer->size;
	buffer->used -= count;
	buffer->start = next;
}

/* Takes bytes from the front of the view's join queue. */
static inline void view_buffer_read(c_simulation_view *view, long count, void *destination)
{
	s_ring_buffer *buffer = &view->join_queue;
	buffer->read_wrapped(buffer->start, count, destination);
	view_buffer_advance(view, count);
}

// Compresses the saved game into destination and returns true if the host queues every chunk.
// The final empty chunk gives the compressed size in its offset.
// Returns false if compression fails within capacity bytes or the queue cannot hold every chunk,
// including the final empty header.
// A failed write leaves earlier bytes in the queue, possibly a header without its payload.
// @retail 0x86800
bool simulation_view_queue_game_state(dword capacity, c_simulation_view *view, dword source_size, byte *destination)
{
	bool result;
	long remaining;
	long offset;
	{
		long compressed_size;
		result = zlib_block_compress(g_game_state_globals.base_address, source_size, destination, &compressed_size, capacity,
			k_join_compression_level);
		if (result)
		{
			offset = 0;
			remaining = compressed_size;
		}
	}

	// The client processes the compressed save in order, followed by a header with no payload.
	while (result)
	{
		if (remaining > 0)
		{
			// Count a chunk only after its header and payload both fit.
			s_chunk_header header;
			memset(&header, 0, sizeof(header));
			header.kind = _join_chunk_game_state;
			header.size = (short)(remaining > k_join_chunk_bytes ? k_join_chunk_bytes : remaining);
			s_ring_buffer *buffer = &view->join_queue;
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
			s_ring_buffer *buffer = &view->join_queue;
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

/* Borrows memory from the texture cache or returns null on failure. Initial retries can outlast
   the timeout. The release callback, if any, receives the block and owner. */
static __forceinline byte *view_allocate_buffer(long size, long owner, long release)
{
	return (byte *)texture_cache_borrow_with_timeout(size, owner, 0, release,
		k_join_cache_pumps, k_join_buffer_timeout_seconds);
}

/* Builds the host's join queue for this client and returns true if it queues the next tick number
   followed by the compressed saved game.
   The view keeps the queue on success and gives it back to the texture cache on failure.
   The buffer for compression goes back in either case. The ring setup and the first header write
   are separate expressions to match the original's code. */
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
			s_ring_buffer *buffer = &view->join_queue;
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
			if (view_buffer_write(&view->join_queue, sizeof(header), &header) != NONE)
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

// Queues a tick behind the saved game and returns true if both its header and the encoded tick fit.
// The client uses these ticks to catch up after loading the save.
// The encoder reports success even on overflow. A full queue can leave a header without its tick.
// The encoded tick must fit in k_join_chunk_bytes bytes. This function does not check.
// @retail 0x869a0
bool simulation_view_queue_update(c_simulation_view *view, s_simulation_block_data *block)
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
		header.sequence = block->tick_sequence;
		s_ring_buffer *buffer = &view->join_queue;
		if (view_buffer_write(buffer, sizeof(header), &header) != NONE &&
			buffer->write(encoded_size, encoded) != NONE)
		{
			view->queued_chunk_count++;
			result = true;
		}
	}
	return result;
}

// Sends queued join data while the view and link are established and the stream has room for a full packet.
// Each payload must fit in k_join_chunk_bytes bytes. An undecodable tick fails the view.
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
		long occupied = stream->m_outgoing_window.newest - stream->m_outgoing_window.last_retired;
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

// Sends a tick directly once the host sets _view_synchronized, even before the client confirms.
// Until then it queues the tick and tries to send the queue, or drops the tick without a queue.
// A failed enqueue fails the view but preserves any earlier failure.
// @retail 0x860b0
void simulation_view_send_update(c_simulation_view *view, s_simulation_block_data *block)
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
