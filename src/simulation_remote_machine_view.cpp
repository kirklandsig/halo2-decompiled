// @flags /O2 /Ob1 /arch:SSE /Gr
/* The view that a simulation world has of one other machine: how the two agree step by step that a client is
   in the game, how a joining client gets the game state in chunks, and how tick updates, player input and
   game results travel between them. Views of type 1 and 3 are a client's view of the host, types 2 and 4 the
   host's view of a client; types 1 and 2 send every tick, types 3 and 4 replicate entities. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "game_state_memory.h"
#include "session_channel_observer.h"
#include "simulation_view_records.h"
#include "network_configuration_records.h"
#include "link_connection.h"

struct s_sender;
void replication_event_channel_clear(s_sender *self);

struct s_view_distribution_senders
{
	s_handle_peers handles;
	byte unknown2048[8];
	dword sender_mask;
	s_sender *senders[15];
};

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
	return world->state != 3 && world->state != 5;
}

// Takes a view off its network channel and out of the replication tables, and resets its state.
// @retail 0x85880
void simulation_view_close_channel(c_simulation_view *view)
{
	if (view->state)
		view->set_state(0, NONE);
	((s_link_connection *)g_link_connections)[view->connection_index].callback = 0;
	view->connection_callback[0] = 0;
	if (view->type == 3 || view->type == 4)
	{
		s_view_distribution_senders *distribution = (s_view_distribution_senders *)view->world->distribution;
		view_clear_child(&((c_replication_view_storage *)view->data)->aggregate, 1);
		view_clear_child(&((c_replication_view_storage *)view->data)->aggregate, 0);
		((c_replication_view_storage *)view->data)->aggregate.source = 0;
		long index = view->world_index;
		distribution->handles.tables[index]->release_all_entities();
		distribution->handles.tables[index] = 0;
		distribution->handles.table_mask &= ~(1 << index);
		index = view->world_index;
		replication_event_channel_clear(distribution->senders[index]);
		distribution->sender_mask &= ~(1 << index);
		distribution->senders[index] = 0;
		view_clear_updates(&((c_replication_view_storage *)view->data)->updates);
		c_replication_event_channel *sender = &((c_replication_view_storage *)view->data)->sender;
		replication_event_channel_clear((s_sender *)sender);
		sender->is_initialized = 0;
		view->data->is_entity_channel_initialized = 0;
		((c_replication_view_storage *)view->data)->aggregate.view_state[0] = 0;
	}
	s_network_observer_channel *channel = &view->observer->channels[view->channel_index];
	channel->owner_mask &= ~8;
	view->observer = 0;
	view->local_sequence = NONE;
	view->connection_index = NONE;
	view->channel_index = NONE;
}

/* the establishment message (type 0x25), the state of a view and its id */
struct s_simulation_view_establishment
{
	long state;
	long id;
};

/* A creation remains pending until the peer acknowledges it. */
class c_replication_entity_channel;
long replication_entity_next_uncreated(long handle, c_replication_entity_channel *self);

/* gives memory back to the texture cache */
void texture_cache_take_back_block(long a);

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

/* Sends a message on the view's channel, if it has one. 3 is the simulation's number among the owners of the
   channel. */
static inline void view_send_message(c_simulation_view *view, long message_type, long message_size, const void *message)
{
	if (view->channel_index != NONE)
		network_observer_send_message(view->observer, 3, view->channel_index, false, message_type, message_size, message);
}

// Tells whether the game results must wait. Against its name it is true when the view has no channel or the
// connection has too little room for the message.
// @retail 0x859b0
bool c_simulation_view::channel_ready(void)
{
	bool result;
	if (channel_index != NONE)
		result = network_observer_channel_ready(observer, 3, channel_index, 0x2b);
	else
		result = true;
	return result;
}

// Reports changes through states 0 (closed), 1 (connecting), 2 (established), 3 (ready for join data),
// 4 (transferring join data) and 5 (running). States below 2 require NONE and state 2 needs a
// nonnegative id. Later transitions must keep the id and advance one state or the view fails.
// @retail 0x85a70
void c_simulation_view::set_state(long new_state, long id)
{
	bool valid;

	if (new_state < 2)
		valid = id == NONE;
	else if (new_state == 2)
		valid = id >= 0;
	else
		valid = id == state_id && new_state == state + 1;

	if (!valid)
	{
		fail(7);
	}
	else if (state != new_state || state_id != id)
	{
		s_simulation_view_establishment message;
		memset(&message, 0, sizeof(message));
		state_id = id;
		message.id = id;
		state = new_state;
		message.state = new_state;
		view_send_message(this, 0x25, sizeof(message), &message);
		update_established();
	}
}

// Only the first failure counts. Reasons 1 to 4 mean disconnect, loss of sync, failed state transfer
// and a stalled client. Reasons 5 to 8 mean a join data error, restart, invalid state and missing
// confirmed player. Reasons 9 and 10 mean entity and event allocation failures, and 11 a results gap.
// @retail 0x862c0
inline void c_simulation_view::fail(long reason)
{
	if (failure_reason == 0)
	{
		set_state(0, NONE);
		failure_reason = reason;
	}
}

static __forceinline void ring_buffer_clear_storage(long *ring)
{
	ring[0] = 0;
	ring[1] = 0;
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
	if (view->type == 2 && view->buffer && view->buffer == buffer)
		view->release_buffer();
}

// Takes the view out of its world.
// @retail 0x85600
void c_simulation_view::detach(void)
{
	if (type == 2 && buffer)
		release_buffer();
	c_simulation_world_state *previous_world = world;
	long view_slot = world_index;
	previous_world->views[view_slot] = 0;
	previous_world->view_count--;
	world = 0;
	world_index = NONE;
}

// Creates an unattached view. unknown04_ identifies the view and unknown1c_ indexes the remote machine.
// The mask 0x14 selects types 2 and 4, the host's views of clients.
// @retail 0x85540
void c_simulation_view::initialize(long unknown04_, short type_, s_simulation_view_data *data_, const s_machine_address *address_, long unknown1c_)
{
	datum_index = unknown04_;
	data = data_;
	type = type_;
	address = *address_;
	machine_index = unknown1c_;
	world = 0;
	world_index = NONE;
	observer = 0;
	channel_index = NONE;
	failure_reason = 0;
	state = 0;
	state_id = NONE;
	remote_state = 0;
	remote_id = NONE;
	connection_index = NONE;
	local_sequence = NONE;
	is_synchronized = false;
	if ((1 << type) & 0x14)
		player_mask = 0;
	if (type_ == 2)
	{
		last_action_sequence = NONE;
		last_acknowledged_update = NONE;
		state_send_attempt_count = 0;
		buffer = 0;
		buffer_size = 0;
		queued_chunk_count = 0;
		is_stalling = false;
	}
	else if (type_ == 1)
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
		if ((1 << baseline->view->type) & 0x14)
		{
			memset(&baseline->state, 0, sizeof(baseline->state));
			baseline->time = NONE;
			baseline->sequence = 0;
			baseline->active = true;
		}
		else
		{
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

// A connected view in a world needs matching ids and both states at least 2 for establishment,
// at least 5 for synchronization. The world receives a notification when either status changes.
// @retail 0x861c0
void c_simulation_view::update_established(void)
{
	bool now_established = false;
	bool synchronized = false;

	if (world && connection_index != NONE && state_id == remote_id)
	{
		now_established = state >= 2 && remote_state >= 2;
		synchronized = state >= 5 && remote_state >= 5;
	}
	if (now_established != simulation_view_is_established(this))
	{
		is_established = now_established;
		if (!now_established)
		{
			if ((1 << type) & 0x14)
			{
				player_mask = 0;
				if (type == 2)
				{
					last_action_sequence = NONE;
					last_acknowledged_update = NONE;
					if (buffer)
						release_buffer();
				}
			}
			else if (type == 1)
			{
				next_action_sequence = 0;
			}
		}
		if (type == 3 || type == 4)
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
	view_send_message(view, 0x25, sizeof(message), &message);
}

/* Takes the state that the other machine reports. The host leads: a client that does not follow its state
   makes the view fail or start again. A client takes over the host's state from 2 on. */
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
		if (failure_reason == 0)
		{
			if ((1 << type) & 0x14)
			{
				if (state < 2)
				{
					if (new_state >= 2 || new_id != NONE)
						resend = true;
				}
				else if (state == 2)
				{
					if (new_state != 2 || new_id != state_id)
					{
						if (previous_state == 2 && previous_id == state_id)
							fail(7);
						else if (new_state >= 1)
							resend = true;
						else
							set_state(1, NONE);
					}
				}
				else if (new_state == 0)
				{
					fail(6);
				}
				else if (new_id != state_id || new_state <= 2 || new_state > state || new_state != previous_state + 1)
				{
					fail(7);
				}
			}
			else if (new_state == 2 && state_id == NONE)
			{
				set_state(new_state, new_id);
			}
			else if (new_state >= 2 && state_id == new_id)
			{
				set_state(new_state, new_id);
			}
			else if (state >= 2)
			{
				fail(6);
			}
			else if (previous_state == 0 && new_state > 0)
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
void c_simulation_view::set_unknown88(bool value)
{
	if (value && !is_stalling)
		stall_start_time = view_time_get();
	is_stalling = value;
	if (value && view_time_since(stall_start_time) >= 2000)
		fail(4);
}

// A client reporting loss of sync fails the view. Otherwise the input sequence a and acknowledged
// tick b may repeat but cannot go backwards, and b must precede the world's next tick.
// Valid input is accepted but discarded outside connection state 4.
// @retail 0x85f50
bool c_simulation_view::handle_player_update(bool failed, long a, long b, dword controller_mask, const s_simulation_player_state *states)
{
	bool result = false;

	if (failed)
	{
		fail(2);
		result = true;
	}
	else if (a >= last_action_sequence && b >= last_acknowledged_update && b < world->expected_tick_sequence)
	{
		if (world->connection_state == 4)
		{
			last_acknowledged_update = b;
			last_action_sequence = a;
			simulation_world_store_remote_actions(world, (s_replication_machine_address *)&address, controller_mask, states);
		}
		result = true;
	}
	return result;
}

// When entity sending is enabled, checks for required creations still queued or awaiting
// acknowledgement. Each entity definition decides through v6 whether the join must wait for it.
// @retail 0x86ad0
bool c_simulation_view::has_pending_entity(void)
{
	bool result = false;

	if (data->can_send_entities)
	{
		s_simulation_entity_database *database = &world->distribution->replicated_entries;
		long handle = NONE;

		do
		{
			handle = replication_entity_next_uncreated(handle, (c_replication_entity_channel *)data->handles);
			if (handle == NONE)
				break;
			s_simulation_entity *entity = &database->entities[handle & 0x3ff];
			if (database->definitions->definitions[entity->type]->v6(entity))
				result = true;
		} while (!result);
	}
	return result;
}

// Types 3 and 4 wait for required entity creations. Other views are done when the join buffer
// is absent or has no chunks left to send.
// @retail 0x85cb0
bool c_simulation_view::join_data_is_delivered(void)
{
	bool result = false;
 if (type == 3)
  goto check_entities;
 if (type == 4)
 {
check_entities:
  if (!has_pending_entity())
   result = true;
 }
 else if (!buffer || queued_chunk_count <= 0)
  result = true;
	return result;
}

/* the game results message (type 0x2b): what changed since the last one, with a running number */
struct s_simulation_input_update_message
{
	long id;
	long sequence;
	s_input_update update;
};

/* the game results (game_results_record_and_updates.cpp) */
void game_results_take_snapshot(s_input_record *record);
void __stdcall game_results_build_update(const s_input_record *baseline, const s_input_record *record, s_input_update *update);

// Sends the game results that have changed since the last message and remembers what was sent. After the
// final results nothing more is sent.
// @retail 0x86c50
void simulation_view_baseline_send(s_simulation_view_baseline *baseline)
{
	s_input_record record;
	game_results_take_snapshot(&record);
	if (memcmp(&record, &baseline->state, sizeof(record)) != 0 && !baseline->state.is_final)
	{
		s_simulation_input_update_message message;
		memset(&message, 0, sizeof(message));
		message.id = baseline->view->state_id;
		message.sequence = baseline->sequence;
		game_results_build_update(&baseline->state, &record, &message.update);
		view_send_message(baseline->view, 0x2b, sizeof(message), &message);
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
	if ((baseline->view->type == 3 || baseline->view->type == 4) && simulation_view_is_established(baseline->view) && baseline->active && g_game_results.enabled)
	{
		if (baseline->time == NONE || !baseline->state.is_final && g_game_results.final || network_clock_elapsed(baseline->time) > g_network_configuration.results_update_time)
		{
			c_simulation_view *view = baseline->view;
			if (!view->channel_ready())
			{
				simulation_view_baseline_send(baseline);
			}
			else if (view->channel_index != NONE)
			{
				network_observer_mark_message(view->observer, 3, view->channel_index, 0x2b);
			}
		}
	}
}

// Fails a view that replicates entities when it ran out of memory or its game results have a gap, and
// otherwise sends the game results when it is time.
// @retail 0x859d0
void c_simulation_view::update_baseline(void)
{
	if (failure_reason == 0)
	{
		if (type == 3 || type == 4)
		{
			if (data->has_entity_allocation_error)
				fail(9);
			else if (data->has_event_allocation_error)
				fail(10);
			else if (data->baseline.is_stale)
				fail(11);
		}
		if (failure_reason == 0 && (type == 3 || type == 4))
			simulation_view_baseline_update(&data->baseline);
	}
}

/* the message with the input of a client's players (type 0x28); buffering tells that the client is out of
   step */
struct s_simulation_player_update_message
{
	long sequence;
	long last_update_number;
	bool buffering;
	byte unknown09[3];
	dword controller_mask;
	s_simulation_player_state states[4];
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
		message.sequence = next_action_sequence++;
		message.last_update_number = world->expected_tick_sequence - 1;
		bool buffering = false;
		if (world->state == 3 || world->state == 5)
			buffering = world->is_out_of_sync;
		message.buffering = buffering;
		message.controller_mask = controller_mask;
		for (long i = 0; i < 4; i++)
		{
			if (controller_mask & (1 << i))
				message.states[i] = states[i];
		}
		view_send_message(this, 0x28, sizeof(message), &message);
	}
}

// Keeps slots in both masks whose keys match the world. Missing a confirmed player fails the view
// from state 5 for type 2 and from state 3 for other types.
// @retail 0x85d00
bool c_simulation_view::update_player_mask(dword player_mask, dword valid_mask, const t_player_key *keys)
{
	bool result = false;
	if (established())
	{
		dword mask = 0;
		for (long i = 0; i < 16; i++)
		{
			if ((player_mask & (1 << i)) && (valid_mask & (1 << i)) && simulation_world_player_valid(i, world, &keys[i]))
				mask |= 1 << i;
		}
		bool synchronized = type == 2 ? state >= 5 : state >= 3;
		if (synchronized && (~mask & simulation_world_get_confirmed_players(world)))
			fail(8);
		this->player_mask = mask;
		result = true;
	}
	return result;
}

/* Allocates the client's join buffer and starts catch-up at tick field_0_4. A world in state 3
   clears its old queue and expects the first incoming tick update to have that number. */
// @retail 0x85dc0
bool c_simulation_view::join_data_begin(long field_0_4)
{
	bool result = false;
	if (world->connection_state == 3)
	{
		if (!world_receiving_join_data(world))
		{
			if (world_buffer_allocate(world))
			{
				c_simulation_world_state *world = this->world;
				world->expected_tick_sequence = field_0_4;
				if (world->state == 3)
				{
					simulation_world_update_queue_clear(world);
					world->last_queued_update = field_0_4 - 1;
					world->first_queued_update = field_0_4;
				}
				world->can_run_ticks = true;
				simulation_world_set_catching_up(this->world, true);
				result = true;
			}
			else
				fail(5);
		}
	}
	return result;
}

/* Takes a chunk of the compressed game state, or its end when size is 0; offset is then the total size. */
// @retail 0x85ed0
bool c_simulation_view::join_data_receive(long offset, const void *data, long size)
{
	bool result = false;
	c_simulation_world_state *world = this->world;
	if (world_receiving_join_data(world))
	{
		if (size > 0)
			result = world_buffer_append(world, size, data, offset);
		else
			result = world_buffer_complete(world, offset);
		if (!result)
			fail(5);
	}
	return result;
}

/* the game results (game_results_record_and_updates.cpp) */
void game_results_apply_update(s_input_record *record, s_input_update *update);
void game_results_load_snapshot(s_input_record *record);

/* Ignores older view ids successfully and rejects newer ones. While receiving results for this view,
   sequence zero always starts a new sequence. Any other unexpected number marks the results stale
   and causes the view to fail on its next baseline check. */
// @retail 0x85e70
bool c_simulation_view::baseline_update(long id, long sequence, const s_input_update *update)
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
				game_results_apply_update(&baseline->state, (s_input_update *)update);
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

long network_observer_attach_channel(s_network_observer *observer, long owner_index, const XNADDR *address);
void replication_entity_channel_initialize(s_handle_peers *peers, long index, c_replication_entity_channel *table);
void replication_table_attach_sender(s_handle_peers *peers, long index, c_replication_entity_channel *table);
void __stdcall simulation_view_connection_closed(c_simulation_view *view);
void link_connection_callback_initialize(s_connection_callback *callback, c_connection_client *const *clients,
 void *context, void (__stdcall *function)(void *), long count, const dword *types, bool active);

/* Makes a sender one of the three that fill the view's packets, and reserves the bits that it needs. */
static __forceinline void view_add_child(c_replication_packet_client *aggregate, long index, c_view_replicator *child)
{
 aggregate->children[index] = child;
 long count = child->v2();
 aggregate->total_reserved_bits += count;
 ((long *)aggregate->channel_reserved_bits)[index] = count;
 *((long *)child + 1) = index;
}

struct s_replication_sender_set
{
 void *field_00;
 void *field_04;
 dword sender_mask;
 s_sender *senders[15];
};

// Attaches the view to a channel and installs its connection callback. Types 3 and 4 also share
// packet space among event, entity and control updates. The final set_state call passes the current
// state and id, so it sends no announcement when they are valid.
// @retail 0x85650
void simulation_view_open_channel(c_simulation_view *view, s_network_observer *observer, const XNADDR *address, long channel_index)
{
 network_observer_attach_channel(observer, 3, address);
 long connection_index = observer->channels[channel_index].connection_index;
 s_link_connection *connection = &((s_link_connection *)g_link_connections)[connection_index];
 view->connection_index = connection_index;
 view->observer = observer;
 view->channel_index = channel_index;
 view->local_sequence = connection->local_sequence;
 view->failure_reason = 0;
 if (view->type == 3 || view->type == 4)
 {
  s_view_distribution_senders *distribution = (s_view_distribution_senders *)view->world->distribution;
  c_replication_view_storage *storage = (c_replication_view_storage *)view->data;
  c_replication_packet_client *aggregate = &storage->aggregate;
  *(long *)&aggregate->view_state[4] = view->world_index;
  aggregate->total_reserved_bits = 0;
  for (long i = 0; i < 3; i++)
  {
   aggregate->children[i] = 0;
   ((long *)aggregate->channel_reserved_bits)[i] = 0;
  }
  aggregate->source = 0;
  aggregate->view_state[0] = 1;
  ((c_replication_view_storage *)view->data)->source.world = (s_replication_relevance_view *)view;
  ((c_replication_view_storage *)view->data)->aggregate.source = &((c_replication_view_storage *)view->data)->source;
  c_replication_event_channel *sender = &((c_replication_view_storage *)view->data)->sender;
  sender->player = view->world_index;
  sender->requests = 0;
  sender->request_count = 0;
  sender->is_initialized = 1;
  sender->has_allocation_error = 0;
  sender->pending = 0;
  sender->delivered_event_count = 0;
  sender->in_flight_event_count = 0;
  s_replication_sender_set *owner = (s_replication_sender_set *)((byte *)distribution + 0x2048);
  sender->owner = (s_replication_event_queue *)owner;
  view_add_child(&((c_replication_view_storage *)view->data)->aggregate, 0, &((c_replication_view_storage *)view->data)->sender);
  long index = view->world_index;
  s_sender *table_sender = (s_sender *)&((c_replication_view_storage *)view->data)->sender;
  owner->sender_mask |= 1 << index;
  owner->senders[index] = table_sender;
  replication_entity_channel_initialize(&distribution->handles, view->world_index, &((c_replication_view_storage *)view->data)->handles);
  view_add_child(&((c_replication_view_storage *)view->data)->aggregate, 1,
   (c_view_replicator *)&((c_replication_view_storage *)view->data)->handles);
  replication_table_attach_sender(&distribution->handles, view->world_index,
   &((c_replication_view_storage *)view->data)->handles);
  ((c_replication_view_storage *)view->data)->updates.reset(
   (c_control_relevance_source *)&((c_replication_view_storage *)view->data)->source);
  view_add_child(&((c_replication_view_storage *)view->data)->aggregate, 2,
   &((c_replication_view_storage *)view->data)->updates);
  s_simulation_view_baseline *baseline = &view->data->baseline;
  baseline->view = view;
  *((byte *)baseline + 6) = 0;
  *((byte *)baseline + 5) = 0;
  *((byte *)baseline + 4) = 0;
 }
 dword types[4];
 c_connection_client *clients[4];
 long count = 0;
 if (view->type == 3 || view->type == 4)
 {
  types[0] = 0x1a;
  clients[0] = (c_connection_client *)&((c_replication_view_storage *)view->data)->aggregate;
  count = 1;
 }
 link_connection_callback_initialize((s_connection_callback *)view->connection_callback, clients, view,
  (void (__stdcall *)(void *))simulation_view_connection_closed, count, types, controller_world_is_authority(view->world));
 connection->callback = (s_connection_callback *)view->connection_callback;
 view->is_synchronized = false;
 view->set_state(view->state, view->state_id);
}

/* A ring buffer: used bytes from start on, which go on at the beginning of data when they reach its end. */
struct s_ring_buffer
{
 void write_wrapped(long count, long offset, const void *src);
 void read_wrapped(long offset, long count, void *dst);
 long write(long count, const void *src);
 long size;
 byte *data;
 long start;
 long used;
};

/* Adds bytes to a ring buffer and returns where they start, or NONE when they do not fit. */
static inline long view_buffer_write(s_ring_buffer *buffer, long count, const void *source)
{
 long result = NONE;
 if (buffer->used + count <= buffer->size)
 {
  result = (buffer->start + buffer->used) % buffer->size;
  if (count > 0) buffer->write_wrapped(count, result, source);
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
bool zlib_block_compress(const byte *source, dword source_size, byte *destination, long *compressed_size, dword capacity, long level);

// Compresses the game state and writes it to the ring buffer of the view in chunks of up to 1024 bytes. Each
// has a header of kind 1 with its size and offset; one of size 0 ends the state and has the total size as
// its offset. destination is the scratch memory for the compressed state, of capacity bytes.
// @retail 0x86800
bool simulation_view_queue_game_state(dword capacity, c_simulation_view *view, dword source_size, byte *destination)
{
 bool result;
 long remaining;
 long offset;
 {
  long compressed_size;
  result = zlib_block_compress(game_state_globals.base_address, source_size, destination, &compressed_size, capacity, 9);
  if (result)
  {
   offset = 0;
   remaining = compressed_size;
  }
 }
 while (result)
 {
  struct s_chunk_header { short kind; short size; long offset; };
  if (remaining > 0)
  {
   s_chunk_header header;
   memset(&header, 0, sizeof(header));
   header.kind = 1;
   header.size = (short)(remaining > 1024 ? 1024 : remaining);
   s_ring_buffer *buffer = (s_ring_buffer *)&view->ring_capacity;
   header.offset = offset;
   byte *data = destination + offset;
   if (view_buffer_write(buffer, sizeof(header), &header) == NONE ||
    view_buffer_write(buffer, header.size, data) == NONE)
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
   header.kind = 1;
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

#include "texture_cache_allocation_retry.h"
extern s_physical_object *g_texture_cache_physical_memory;
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);
void texture_cache_update_frame(void);
double timing_ticks_to_seconds(__int64 ticks);
void simulation_world_prepare_join_data(c_simulation_world_state *world, long *size);

static __forceinline byte *view_allocate_buffer(long size, long owner, long release)
{
 return (byte *)texture_cache_borrow_with_timeout(size, owner, 0, release, 30, 0.1f);
}

/* Borrows 512 KiB for the join queue and 256 KiB for compression. A kind 0 header gives the next
   tick number before the compressed state. The separate expressions for setting up the ring and
   writing the header match the original's code. */
// @retail 0x862e0
bool simulation_view_start_sending_state(c_simulation_view *view)
{
 bool result = false;
 view->state_send_attempt_count++;
 byte *memory = view_allocate_buffer(0x80000, (long)view, (long)simulation_view_buffer_disposed);
 byte *scratch = view_allocate_buffer(0x40000, 0, 0);
 if (memory)
 {
  if (scratch)
  {
   view->buffer = memory;
   view->buffer_size = 0x80000;
   s_ring_buffer *buffer = (s_ring_buffer *)&view->ring_capacity;
   buffer->size = 0x80000;
   buffer->data = memory;
   buffer->start = 0;
   buffer->used = 0;
   view->queued_chunk_count = 0;
   struct { short kind; short size; long value; } header;
   memset(&header, 0, sizeof(header));
   result = true;
   header.kind = 0;
   header.size = 0;
   header.value = view->world->expected_tick_sequence;
   if (view_buffer_write((s_ring_buffer *)&view->ring_capacity, sizeof(header), &header) != NONE)
    view->queued_chunk_count++;
   else
    result = false;
   if (result)
   {
    long size;
    simulation_world_prepare_join_data(view->world, &size);
    if (!simulation_view_queue_game_state(0x40000, view, size, scratch)) result = false;
    view->world->is_join_state_prepared = 0;
    g_game_state_module_callback_table[4](0);
   }
   if (!result) view->release_buffer();
  }
  else
   texture_cache_take_back_block((long)memory);
 }
 if (scratch) texture_cache_take_back_block((long)scratch);
 return result;
}

bool simulation_update_write_to_buffer(long capacity, byte *destination, void *block, long *size);

// Encodes a tick update and writes it to the ring buffer of the view, behind the game state, with a header of
// kind 2.
// @retail 0x869a0
bool simulation_view_queue_update(c_simulation_view *view, void *block)
{
 byte encoded[0xffff];
 long encoded_size;
 bool result = false;
 if (simulation_update_write_to_buffer(sizeof(encoded), encoded, block, &encoded_size))
 {
  struct { short kind; short size; long sequence; } header;
  memset(&header, 0, sizeof(header));
  header.kind = 2;
  header.size = (short)encoded_size;
  header.sequence = *(long *)block;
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

bool simulation_update_read_from_buffer(void *block, byte *source, long size);

// Sends chunks from the ring buffer of the view as messages while the connection has room for them. The
// stream holds 512 pieces of 32 bytes, and 0x600 bytes of it must be free for a chunk.
// @retail 0x865d0
void __stdcall simulation_view_send_queued_data(c_simulation_view *view)
{
 struct { short kind; short size; long value; } header;
 byte payload[1024];
 while (view->established() && view->queued_chunk_count != 0)
 {
  s_link_connection *connection = link_connection_get(view->connection_index);
  if (connection->state != 5 || !(connection->flags & 0x10)) break;
  s_network_stream_header *stream = network_stream_get(connection->stream_index);
  long occupied = stream->window.next - stream->window.end;
  if ((512 - occupied) * 32 < 0x600) break;
  view_buffer_read(view, sizeof(header), &header);
  if (header.size > 0)
   view_buffer_read(view, header.size, payload);
  switch (header.kind)
  {
  case 0:
   {
    long message = header.value;
    view_send_message(view, 0x29, sizeof(message), &message);
   }
   break;
  case 1:
   {
    struct { long offset; long size; byte bytes[0xfff8]; } message;
    memset(&message, 0, 2 * sizeof(long));
    message.offset = header.value;
    message.size = header.size;
    if (message.size > 0) memcpy(message.bytes, payload, message.size);
    view_send_message(view, 0x2a, message.size + 8, &message);
   }
   break;
  case 2:
   {
    union { __int64 alignment; byte bytes[0x4048]; } block;
    memset(&block, 0, sizeof(block));
    if (!simulation_update_read_from_buffer(&block, payload, header.size))
    {
     view->fail(5);
     return;
    }
    view_send_message(view, 0x27, sizeof(block), &block);
   }
   break;
  default: __assume(0);
  }
  view->queued_chunk_count--;
 }
}

// State 5 sends ticks directly. Earlier states queue and try to send them if a join buffer exists,
// or drop them otherwise. Failure to encode or queue a tick fails the view with reason 5.
// @retail 0x860b0
void simulation_view_send_update(c_simulation_view *view, void *block)
{
 if (view->state == 5)
 {
  union { __int64 alignment; byte bytes[0x4048]; } message;
  memcpy(&message, block, sizeof(message));
  view_send_message(view, 0x27, sizeof(message), &message);
 }
 else if (view->buffer)
 {
  if (simulation_view_queue_update(view, block)) simulation_view_send_queued_data(view);
  else if (!view->failure_reason)
  {
   view->set_state(0, NONE);
   view->failure_reason = 5;
  }
 }
}
