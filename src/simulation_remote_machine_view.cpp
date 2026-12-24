// @flags /O2 /Ob1 /arch:SSE /Gr
/* SIMULATION_REMOTE_MACHINE_VIEW.CPP: a simulation world's view onto one remote machine:
   its establishment state machine (states 0..5, each with an id, mirrored by
   the remote end), its replication baseline and its buffered join data
   */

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

/* the establishment message (type 0x25) */
struct s_simulation_view_establishment
{
	long state;
	long id;
};

/* the next handle of a handle table (replication_entity_channel.cpp) */
class c_replication_entity_channel;
long replication_entity_next_uncreated(long handle, c_replication_entity_channel *self);

/* frees a block */
void texture_cache_take_back_block(long a);

/* the time source; retail inlines network_clock_now here */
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
		network_observer_send_message(view->observer, 3, view->channel_index, false, message_type, message_size, message);
}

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

// @retail 0x862c0
inline void c_simulation_view::fail(long reason)
{
	if (failure_reason == 0)
	{
		set_state(0, NONE);
		failure_reason = reason;
	}
}

static __forceinline void ring_buffer_clear_storage(long *arg_0)
{
	arg_0[0] = 0;
	arg_0[1] = 0;
}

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

/* the callback a buffer's owner calls when it goes away */
// @retail 0x86aa0
void __stdcall simulation_view_buffer_disposed(byte *buffer, c_simulation_view *view)
{
	if (view->type == 2 && view->buffer && view->buffer == buffer)
		view->release_buffer();
}

// @retail 0x85600
void c_simulation_view::detach(void)
{
	if (type == 2 && buffer)
		release_buffer();
	c_simulation_world_state *local_0 = world;
	long local_1 = world_index;
	local_0->views[local_1] = 0;
	local_0->view_count--;
	world = 0;
	world_index = NONE;
}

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

#pragma optimize("g", off)
static __forceinline bool simulation_view_is_established(const c_simulation_view *arg_0)
{
 bool local_0 = false;
 long local_1 = arg_0->connection_index;
 if (local_1 != NONE)
  local_0 = *(const bool *)&arg_0->is_established;
 return local_0;
}
#pragma optimize("", on)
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

/* sends the view's state again */
static __forceinline void view_send_establishment(c_simulation_view *view)
{
	s_simulation_view_establishment message;
	memset(&message, 0, sizeof(message));
	message.state = view->state;
	message.id = view->state_id;
	view_send_message(view, 0x25, sizeof(message), &message);
}

/* the remote end's establishment message */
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

// @retail 0x86140
void c_simulation_view::set_unknown88(bool value)
{
	if (value && !is_stalling)
		stall_start_time = view_time_get();
	is_stalling = value;
	if (value && view_time_since(stall_start_time) >= 2000)
		fail(4);
}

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

// Tells whether a joining machine has been sent all: no entity pending, or no chunk left in the buffer.
// @retail 0x85cb0
bool c_simulation_view::join_data_is_delivered(void)
{
	bool result = false;
 if (type == 3)
  goto local_0;
 if (type == 4)
 {
local_0:
  if (!has_pending_entity())
   result = true;
 }
 else if (!buffer || queued_chunk_count <= 0)
  result = true;
	return result;
}
/* the input update message (type 0x2b) */
struct s_simulation_input_update_message
{
	long id;
	long sequence;
	s_input_update update;
};

/* the input record code (game_results_record_and_updates.cpp) */
void game_results_take_snapshot(s_input_record *record);
void __stdcall game_results_build_update(const s_input_record *baseline, const s_input_record *record, s_input_update *update);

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
/* the players' update message (type 0x28) */
struct s_simulation_player_update_message
{
	long sequence;
	long last_update_number;
	bool buffering;
	byte unknown09[3];
	dword controller_mask;
	s_simulation_player_state states[4];
};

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
/* the authority starts sending the join data: the client buffers it from
   update number field_0_4 on */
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

/* a chunk of the join data (size > 0), or its end (size == 0, offset is the
   total size) */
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

/* the input record module (src/game_results_record_and_updates.cpp) */
void game_results_apply_update(s_input_record *record, s_input_update *update);
void game_results_load_snapshot(s_input_record *record);

/* a baseline update from the remote authority, for the establishment with
   this id: an old id is ignored (true), an update out of sequence marks the
   baseline stale */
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

// Puts a view on a network channel, joins it to the replication tables and sends its state.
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

// Compresses the game state and writes it to the ring buffer of the view in chunks of up to 1024 bytes.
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

/* starts sending the world's state to a joining view: allocates the view's ring buffer and a scratch buffer, writes
   the opening chunk, then the compressed state (simulation_view_queue_game_state). The ring is filled in
   through `buffer` and written through its own address expression, as simulation_view_queue_game_state takes
   the ring just before its write; with one pointer for both, the compiler tells the ring's fields apart and
   reorders the stores. */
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

// Encodes a simulation update and writes it to the ring buffer of the view, behind the game state.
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

// Sends chunks from the ring buffer of the view as messages while the connection has room for them.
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
    memset(&message, 0, 2 * sizeof(long)); // the offset and size words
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


// Sends a simulation update to a synchronized view, or queues it for a view that is still joining.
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
