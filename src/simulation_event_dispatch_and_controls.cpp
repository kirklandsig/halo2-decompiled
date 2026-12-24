// @flags /O2 /arch:SSE /Gr
/* What the packets of a distributed network game carry beside the entities: the event dispatcher, which
   passes each event on to the definition of its type, and the channel that sends and receives the controls
   and motions of units. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include "network_configuration_records.h"

// @retail 0x81590
c_replication_view_storage::c_replication_view_storage()
{
}

struct s_z_input_packet;
struct s_z_transform_state;
void simulation_write_player_control(s_bitstream *stream, s_z_input_packet const *state);
void simulation_write_player_motion(s_bitstream *stream, s_z_transform_state const *state);

// Writes the control and the motion that wait to be sent for one index: a set bit, the index in 5 bits, and
// each part behind a bit that tells whether it is there. node holds the index. If fewer than reserved_bits
// would be left, nothing is written.
// @retail 0x8b9e0
void c_control_replicator::v3(s_replication_event_node *node, long entity_operation, long observers, long key,
	s_bitstream *stream, long reserved_bits)
{
	long index = (long)node;
	stream_save_position(stream);
	stream_write_bit(stream, true);
	stream_write_checked(stream, index, 5);
	stream_write_bit(stream, (active_mask & (1 << index)) != 0);
	if (active_mask & (1 << index))
		simulation_write_player_control(stream, (const s_z_input_packet *)&controls[index]);
	stream_write_bit(stream, (pending_motion_mask & (1 << index)) != 0);
	if (pending_motion_mask & (1 << index))
		simulation_write_player_motion(stream, (const s_z_transform_state *)&motion_states[index]);
	if ((stream->size_in_bytes << 3) - stream->bit_position < reserved_bits)
		stream->bitstream_pop_saved_position(true);
	else
	{
		stream->checkpoint_count--;
		active_mask &= ~(1 << index);
		pending_motion_mask &= ~(1 << index);
		times[index] = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	}
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
long simulation_object_get_owned_entity(long index);
long simulation_object_get_received_entity(long index);

struct s_object_relevance_source
{
	long object_index;
	long identifier;
	byte unknown08[0x1c - 8];
	real first;
	real second;
};

struct s_object_relevance_result
{
	real first;
	real second;
	long object_index;
	long identifier;
};

// Copies an aim target for sending, with its object replaced by the entity of the object. Leaves the result
// as it is if there is no target or if it has no entity.
// @retail 0x82ac0
void simulation_aim_target_to_entity(s_object_relevance_source *source, s_object_relevance_result *result)
{
	if (source->first > 0.0f || source->second > 0.0f)
	{
		long index = source->object_index;
		if (index != NONE && object_try_get(index, (dword)NONE))
		{
			long mode = ((long *)g_simulation_shared_game)[2];
			long mapped;
			if (mode != 3 && mode != 5)
				mapped = simulation_object_get_owned_entity(index);
			else
				mapped = simulation_object_get_received_entity(index);
			if (mapped != NONE)
			{
				result->object_index = mapped;
				result->identifier = source->identifier;
				result->first = source->first;
				result->second = source->second;
			}
		}
	}
}

// Reads the data of an event into a new block and adds it to the items. Returns 0, 2 if there is no memory,
// or 3 if the type or the data is not valid.
// @retail 0x8b110
long c_simulation_event_dispatcher::v0(long index, long entity_references, long maximum_count, long *count, s_replication_payload_item *items, void *stream)
{
	long result = 0;
	if (index >= 0 && index < handlers->count)
	{
		c_simulation_event_definition *handler = handlers->handlers[index];
		long size = handler->v2();
		if (size > 0)
		{
			void *block = network_heap_allocate(size);
			long error = 0;
			s_replication_payload_item *item;
			if (block)
			{
				if (handler->v10(size, block, stream))
				{
					item = &items[(*count)++];
					item->data = block;
					item->size = (short)size;
				}
				else
					error = 3;
			}
			else
				error = 2;
			if (error == 0)
			{
				item->type = 0xe;
			}
			else
			{
				result = error;
				if (block)
				{
					s_allocator_globals * globals;
					unsigned long info;
					g_network_heap.allocator->allocator->get_info(block, &info);
					globals = g_network_heap.allocator;
					globals->allocator->release(block, NONE);
					globals->count--;
				}
			}
		}
	}
	else
		result = 3;
	return result;
}

// Applies a received event and frees its data. The definition gets no entities if its type has none.
// @retail 0x8b1e0
void c_simulation_event_dispatcher::v1(long index, long entity_references, long item_count, s_replication_payload_item *item)
{
	c_simulation_event_definition *handler = handlers->handlers[index];
	long count = handler->v3();
	long value = count > 0 ? entity_references : 0;
	long size;
	void *data;
	if (handler->v2() > 0)
	{
		data = item->data;
		size = item->size;
		item->data = 0;
	}
	else
	{
		size = 0;
		data = 0;
	}
	handler->v11(count, value, size, data);
	if (data != 0)
	{
		long result;
		g_network_heap.allocator->allocator->get_info(data, &result);
		s_allocator_globals *globals = g_network_heap.allocator;
		globals->allocator->release(data, NONE);
		globals->count--;
	}
}

// Writes the data of an event.
// @retail 0x8b270
void c_simulation_event_dispatcher::v2(long index, long data_size, long data, long stream)
{
	handlers->handlers[index]->v9(data_size, data, stream);
}

// Gets the priority of sending an event to a machine, and its size in bits. Both are 0 if the event is not
// for that machine, or while the machine does not know all entities of the event yet. An entity that this
// machine created must be known there (state 3). An entity that is being deleted only does no harm if the
// type of the event allows it.
// @retail 0x8b2a0
void c_simulation_event_dispatcher::v4(s_simulation_event_header *event, s_simulation_event_context *context, real *priority, long *size)
{
	c_simulation_event_definition *handler = handlers->handlers[event->type];
	long count = handler->v3();
	for (long i = 0; i < count; i++)
	{
		long handle = event->handles[i];
		if (handle != NONE)
		{
			s_replication_entity_channel_view *table = &context->world->a->block->table;
			long index = handle & 0x3ff;
			if (index >= 0 && (dword)index < 0x400 && table->slots[index].handle == handle)
			{
				byte flags = table->flags->entries[index].flags;
				if (!(flags & 4))
					continue;
				if (table->slots[index].state == 3 && !(flags & 2))
					continue;
			}
			if (!handler->v4() || !replication_entity_is_being_deleted(context->world, handle))
				goto fail;
		}
	}

	if (handler->v5(event, context))
	{
		handler->v6(event, context, size);
		s_simulation_event_configuration *definition = &g_network_configuration.event_definitions[event->type];
		real value;
		if (definition->fixed_priority > 0.0f)
		{
			value = definition->fixed_priority;
		}
		else
		{
			real difference = definition->maximum_priority - definition->minimum_priority;
			real fraction = 0.0f;
			if (difference > 0.0f)
				fraction = handler->v7(event, context, definition->maximum_distance);
			value = fraction * difference + definition->minimum_priority;
		}
		*priority = value;
		return;
	}

fail:
	*priority = 0.0f;
	*size = 0;
}

// Is told that nobody waits for an event any more. If the event kept its entities from being deleted, they
// are free of it now.
// @retail 0x8b450
void c_simulation_event_dispatcher::v3(s_simulation_event_header *event)
{
	if (handlers->handlers[event->type]->v4())
	{
		long handle = event->handles[0];
		if (handle != NONE)
		{
			s_simulation_event_entity *datum = simulation_event_entity_try_get(datums, handle);
			if (datum != 0)
				datum->counter--;
		}
		handle = event->handles[1];
		if (handle != NONE)
		{
			s_simulation_event_entity *datum = simulation_event_entity_try_get(datums, handle);
			if (datum != 0)
				datum->counter--;
		}
	}
}

// Writes a text about an event into the buffer.
// @retail 0x8b410
void c_simulation_event_dispatcher::v5(s_simulation_event_header *event, long context, long buffer_size, long buffer)
{
	c_simulation_event_definition *handler = handlers->handlers[event->type];
	long index = handler->v0();
	handler->v8(event, context, g_network_configuration.event_definitions[index].maximum_distance, buffer_size, buffer);
}

// Tells whether any control or motion waits to be sent.
// @retail 0x8b870
bool c_control_replicator::v0()
{
	return active_mask != 0 || pending_motion_mask != 0;
}

// Lists the indices with a control or a motion to send, with the priority and the size in bits of each. An
// index takes 8 bits, a control 50 more and a motion 113. The priority of a control depends on the
// relevance of the unit and on the time since the index was last sent: before its update interval has
// passed, after it, or much later.
// @retail 0x8b890
long c_control_replicator::v1(long observers, long max_count, void *entries)
{
	long count = 0;
	s_replication_update_candidate *entry_pointer = (s_replication_update_candidate *)entries;
	long i;
	dword *time_pointer;
	for (i = 0, time_pointer = times; i < 32; i++, time_pointer++)
	{
		if (count >= max_count)
			break;

		bool flag_a = (active_mask & (1 << i)) != 0;
		bool flag_b = (pending_motion_mask & (1 << i)) != 0;
		if (flag_a || flag_b)
		{
			s_replication_update_candidate *entry = entry_pointer;

			count++;
			entry_pointer++;

			long size = 7;
			if (flag_a)
				size = 0x39;
			size++;
			if (flag_b)
				size += 0x71;

			entry->channel_index = child_index;
			real value = g_network_configuration.motion_only_priority;
			if (flag_a)
			{
				real x;
				long y;
				source->v1(i, observers, &x, &y);
				long start = *time_pointer;
				long elapsed = time_now() - start;
				if (elapsed >= g_network_configuration.control_staleness_time)
					value = g_network_configuration.stale_control_priority;
				else if (elapsed >= y)
					value = g_network_configuration.due_control_scale * x + g_network_configuration.due_control_base;
				else
					value = g_network_configuration.early_control_scale * x + g_network_configuration.early_control_base;
			}
			entry->size = size;
			entry->priority = value;
			entry->index = i;
			entry->entity_operation = NONE;
		}
	}
	return count;
}

// Stores a received control and motion until the simulation takes them.
// @retail 0x8bf10
void c_control_replicator::v6(s_replication_receive_block *block)
{
	long index = block->index;
	if (block->data[1] != 0)
	{
		controls[index] = *(s_dword34 *)block->data[1];
		received_control_mask |= 1 << index;
	}
	if (block->data[3] != 0)
	{
		motion_states[index] = *(s_dword40 *)block->data[3];
		received_motion_mask |= 1 << index;
	}
}

// A channel ends its part of a packet with one bit.
// @retail 0x9c7c0
long c_view_replicator::v2()
{
	return 1;
}

// Ends the part of a packet with a 0 bit. The buffer is cleared, so moving on by one bit is enough.
// @retail 0x8bbc0
void c_view_replicator::v4(long key, s_replication_stream_cursor *stream)
{
	stream->count++;
}

// Makes the channel ready for use, with nothing to send and nothing received.
// @retail 0x8b760
void c_control_replicator::reset(c_control_relevance_source *new_source)
{
	source = new_source;
	initialized = true;
	active_mask = 0;
	received_control_mask = 0;
	pending_motion_mask = 0;
	received_motion_mask = 0;
	for (long i = 0; i < 32; i++)
		times[i] = 0;
}

// Takes the control received last for an index. False if none has come since the last time.
// @retail 0x8b7f0
bool c_control_replicator::take_data18(long index, s_dword34 *data)
{
	bool result = false;
	dword bit = 1 << index;
	if (received_control_mask & bit)
	{
		*data = controls[index];
		received_control_mask &= ~bit;
		result = true;
	}
	return result;
}

// Stores the motion of an index to be sent.
// @retail 0x8b830
void c_control_replicator::set_data720(long index, s_dword40 const *data)
{
	motion_states[index] = *data;
	pending_motion_mask |= 1 << index;
}

bool simulation_read_player_control(s_bitstream *stream, s_z_input_packet *state);
bool simulation_read_player_motion(s_bitstream *stream, s_z_transform_state *state);

static __forceinline void release_input_block(void *block, long *size)
{
 if (!g_network_heap.allocator->allocator->get_info(block, size))
  *size = NONE;
 s_allocator_globals *globals = g_network_heap.allocator;
 globals->allocator->release(block, NONE);
 globals->count--;
}

// Reads controls and motions from a packet until a 0 bit, each into a new block. Returns 0, 2 if there is
// no memory, or 3 if the data is not valid; an index with neither a control nor a motion counts as not
// valid.
// @retail 0x8bbd0
long c_control_replicator::v5(dword key, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count)
{
 long result = 0;
 long used = 0;
 while (stream_read_bit(stream))
 {
  long index = bitstream_read_number(stream, 5);
  if (index < 0 || index >= 32)
  {
   result = 3;
   break;
  }
  if (used >= max_blocks)
  {
   result = 3;
   break;
  }
  s_z_input_packet *input = 0;
  s_z_transform_state *transform = 0;
  bool has_input = stream_read_bit(stream);
  if (has_input)
  {
   input = (s_z_input_packet *)handle_allocate(0x34);
   if (input)
   {
    if (!simulation_read_player_control(stream, input)) result = 3;
   }
   else result = 2;
  }
  bool has_transform = stream_read_bit(stream);
  if (has_transform)
  {
   transform = (s_z_transform_state *)handle_allocate(0x40);
   if (transform)
   {
    if (!simulation_read_player_motion(stream, transform)) result = 3;
   }
   else result = 2;
  }
  if (!result && !has_input && !has_transform)
   result = 3;
  if (!result)
  {
   s_replication_receive_block *block = &blocks[used++];
   block->index = index;
   ((s_replication_payload_item *)block->data)[0].size = input ? 0x34 : 0;
   ((s_replication_payload_item *)block->data)[0].data = input;
   block->definition_index = NONE;
   block->count = 2;
   ((s_replication_payload_item *)block->data)[0].type = 9;
   ((s_replication_payload_item *)block->data)[1].type = 10;
   ((s_replication_payload_item *)block->data)[1].size = transform ? 0x40 : 0;
   ((s_replication_payload_item *)block->data)[1].data = transform;
  }
  else
  {
   if (input) { long size; release_input_block(input, &size); }
   if (transform) { long size; release_input_block(transform, &size); }
  }
  if (result)
   break;
 }
 *count = used;
 return result;
}

long simulation_entity_get_object(long index);

// Copies a received aim target, with its entity replaced by the object it stands for.
// @retail 0x82b30
void simulation_aim_target_to_object(const s_object_relevance_result *source, s_object_relevance_source *result)
{
 if (source->first > 0.0f || source->second > 0.0f)
 {
  long index = source->object_index;
  if (index != NONE)
  {
   long object = simulation_entity_get_object(index);
   if (object != NONE)
   {
    result->object_index = object;
    result->identifier = source->identifier;
    result->first = source->first;
    result->second = source->second;
   }
  }
 }
}

#include "simulation_view_records.h"
#include <string.h>

struct s_view_iterator
{
 dword mask;
 long index;
};
bool world_next_view(c_simulation_world_state *world, s_view_iterator *iterator, c_simulation_view **view);
struct s_weapon_activity_result;
struct s_unit_control_input;
void simulation_control_to_actor_state(const s_weapon_activity_result *input, s_unit_control_input *state);

// Gets the control state of the unit of an actor, newly received from the authority or stored. Fails if it
// is older than g_network_configuration.control_expiry_time seconds.
// @retail 0x8b660
bool __stdcall simulation_world_actor_get_control(s_simulation_world_actor *actor, long *object_index, s_unit_control_input *output)
{
 bool result = false;
 s_simulation_world_actor *const *actor_reference = &actor;
 c_simulation_view *view = 0;
 s_view_iterator iterator = { 0xa, 0 };
 world_next_view((c_simulation_world_state *)(*actor_reference)->world, &iterator, &view);
 if (view)
 {
  c_control_replicator *source = (c_control_replicator *)((byte *)view->data + 0x5098);
  if (source)
  {
   long index = actor->actor_index + 16;
   dword bit = 1 << index;
   if (source->received_control_mask & bit)
   {
    s_dword34 activity = source->controls[index];
    source->received_control_mask &= ~bit;
    dword state[0x1f];
    simulation_control_to_actor_state((const s_weapon_activity_result *)&activity, (s_unit_control_input *)state);
    memcpy(actor->state, state, sizeof(state));
    actor->time = g_game_time_globals->game_time;
   }
  }
 }
 if (actor->time != NONE &&
  (g_game_time_globals->game_time - actor->time) * g_game_time_globals->rate < g_network_configuration.control_expiry_time)
 {
  *object_index = actor->unit_index;
  memcpy(output, actor->state, sizeof(actor->state));
  result = true;
 }
 return result;
}
