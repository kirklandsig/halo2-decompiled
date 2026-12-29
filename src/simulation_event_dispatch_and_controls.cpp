// @flags /O2 /arch:SSE /Gr
/* The event dispatcher and the control channel of a distributed game. The dispatcher
   (c_simulation_event_dispatcher) routes each network event to the definition for its type. The control channel
   (c_control_replicator) carries unit controls and motion between machines. Its sending side starts at
   list_candidates and its receiving side at read_blocks. The two aim target helpers convert between objects and
   entities for player controls and weapon fire. simulation_world_actor_get_control gives the simulation the latest
   controls of an actor. */

#include "simulation_control.h"
#include "simulation_controller_action.h"
#include <string.h>
#include "unit_control_input.h"
#include "mouse_aim.h"
#include "base_definitions.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include "network_configuration_records.h"
#include "simulation_player_control_encoding.h"
#include "object_queries.h"
#include "simulation_objects.h"
#include "network_heap.h"
#include "simulation_entity_object.h"
#include "simulation_world_and_updates.h"
#include "simulation_control_packets.h"
#include "port_differences.h"

enum
{
	k_control_index_bits = 5,
	/* Estimates for one control slot, in bits. The header is the bit before each block, the index and the bit
	   that says whether a control follows. */
	k_control_header_bits = 7,
	k_control_header_and_input_bits = 0x39,
	k_motion_estimate_bits = 0x71,
	k_channel_terminator_bits = 1,
	_control_input_item = 0,
	_control_motion_item = 1,
	k_control_item_count = 2
};

// Constructs the packet client and its channels. The slot header belongs to the view pool and stays as it is.
// @retail 0x81590
c_replication_view_storage::c_replication_view_storage()
{
}

// Writes the pending control, motion or both for one control slot. The slot's index comes in the argument that
// holds an event node for the event channel. If the write would leave fewer than reserved_bits, it is taken back
// and the pending bits stay unchanged.
// @retail 0x8b9e0
void c_control_replicator::write_item(s_replication_event_node *control_slot, long entity_operation, long observers,
	long key, s_bitstream *stream, long reserved_bits)
{
	long index = (long)control_slot;
	stream_save_position(stream);
	stream_write_bit(stream, true);
	stream_write_checked(stream, index, k_control_index_bits);
	stream_write_bit(stream, (pending_control_mask & (1 << index)) != 0);
	if (pending_control_mask & (1 << index))
		simulation_write_player_control(stream, &controls[index]);
	stream_write_bit(stream, (pending_motion_mask & (1 << index)) != 0);
	if (pending_motion_mask & (1 << index))
		simulation_write_player_motion(stream, &motion_states[index]);
	if ((stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position < reserved_bits)
		stream->bitstream_pop_saved_position(true);
	else
	{
		stream->checkpoint_count--;
		pending_control_mask &= ~(1 << index);
		pending_motion_mask &= ~(1 << index);
		last_send_times[index] = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	}
}

CHECK_OFFSET(c_simulation_world_state, role, 0x8);

// Copies an aim target for sending, replacing the object with its simulation entity.
// Leaves the result unchanged unless at least one aim strength is positive and the object has an entity.
// @retail 0x82ac0
void simulation_aim_target_to_entity(s_object_aim_target *source, s_entity_aim_target *result)
{
	if (source->primary_aim_strength > 0.0f || source->secondary_aim_strength > 0.0f)
	{
		long index = source->target_object_index;
		if (index != NONE && object_try_get(index, (dword)NONE))
		{
			// A client knows the target by the entity it received from the authority.
			long role = ((c_simulation_world_state *)g_simulation_shared_game)->role;
			long entity_identifier;
			if (role != _world_synchronous_client && role != _world_distributed_client)
				entity_identifier = simulation_object_get_owned_entity(index);
			else
				entity_identifier = simulation_object_get_received_entity(index);
			if (entity_identifier != NONE)
			{
				result->entity_identifier = entity_identifier;
				result->marker_index = source->target_marker_index;
				result->primary_strength = source->primary_aim_strength;
				result->secondary_strength = source->secondary_aim_strength;
			}
		}
	}
}

// Decodes the event into a new payload item. Events without data need no item.
// The caller supplies room for one item. maximum_count is ignored.
// Returns _replication_read_ok, _replication_read_failed if allocation fails or _replication_read_bad_data if the type
// or data is invalid.
// @retail 0x8b110
long c_simulation_event_dispatcher::decode_event(long event_type, long entity_references, long maximum_count,
	long *count, s_replication_payload_item *items, void *stream)
{
	long result = _replication_read_ok;
	if (event_type >= 0 && event_type < definitions->count)
	{
		c_simulation_event_definition *definition = definitions->definitions[event_type];
		long size = definition->payload_size();
		if (size > 0)
		{
			void *block = network_heap_allocate(size);
			long error = _replication_read_ok;
			s_replication_payload_item *item;
			if (block)
			{
				if (definition->decode(size, block, stream))
				{
					item = &items[(*count)++];
					item->data = block;
					item->size = (short)size;
				}
				else
					error = _replication_read_bad_data;
			}
			else
				error = _replication_read_failed;
			if (error == _replication_read_ok)
			{
				item->type = _payload_event;
			}
			else
			{
				result = error;
				if (block)
				{
					// The unused size is queried before release to match the original's code.
					s_allocator_globals *globals;
					unsigned long allocation_size;
					g_network_heap.allocator->allocator->get_info(block, &allocation_size);
					globals = g_network_heap.allocator;
					globals->allocator->release(block, NONE);
					globals->count--;
				}
			}
		}
	}
	else
		result = _replication_read_bad_data;
	return result;
}

// Applies a received event and frees its data. The definition gets no entities if its type has none.
// @retail 0x8b1e0
void c_simulation_event_dispatcher::apply_event(long event_type, long entity_references, long item_count,
	s_replication_payload_item *item)
{
	c_simulation_event_definition *definition = definitions->definitions[event_type];
	long entity_count = definition->entity_count();
	long entities = entity_count > 0 ? entity_references : 0;
	long size;
	void *payload;
	if (definition->payload_size() > 0)
	{
		// Take ownership so the packet cleanup skips this payload.
		payload = item->data;
		size = item->size;
		item->data = 0;
	}
	else
	{
		size = 0;
		payload = 0;
	}
	definition->apply(entity_count, entities, size, payload);
	if (payload != 0)
	{
		long allocation_size;
		g_network_heap.allocator->allocator->get_info(payload, &allocation_size);
		s_allocator_globals *globals = g_network_heap.allocator;
		globals->allocator->release(payload, NONE);
		globals->count--;
	}
}

// Has the event's definition write the event's data into the packet.
// @retail 0x8b270
void c_simulation_event_dispatcher::encode_event(long event_type, long data_size, long payload, long stream)
{
	definitions->definitions[event_type]->encode(data_size, payload, stream);
}

// Gets the event's priority for this recipient and estimates the size of its payload in bits.
// The event channel adds the header and entity references. Both outputs are zero if the event
// does not apply or an entity handle is stale. A current handle suffices for an entity another machine owns.
// A local entity must be known to the recipient if unmarked. If marked for deletion, it passes only when
// the event permits pending deletion, whether the recipient knows it or not.
// @retail 0x8b2a0
void c_simulation_event_dispatcher::rate_event(s_simulation_event_header *event, s_replication_observer_set *observers,
	real *priority, long *estimated_bits)
{
	c_simulation_event_definition *definition = definitions->definitions[event->type];
	long count = definition->entity_count();
	for (long i = 0; i < count; i++)
	{
		long handle = event->handles[i];
		if (handle != NONE)
		{
			c_replication_entity_channel *channel = OBSERVERS_ENTITY_CHANNEL(observers);
			long index = handle & k_entity_index_mask;
			if (index >= 0 && (dword)index < k_entity_slot_count && channel->entries[index].handle == handle)
			{
				byte flags = channel->table->slots[index].flags;
				if (!(flags & _replication_slot_locally_owned_flag))
					continue;
				if (channel->entries[index].state == _replication_entity_known && !(flags & _replication_slot_marked_for_deletion_flag))
					continue;
			}
			if (!definition->allows_pending_deletion() || !replication_entity_is_being_deleted(observers->owner, handle))
				goto fail;
		}
	}

	// Only eligible events need a size estimate or a relevance test.
	if (definition->applies_to_recipient(event, observers))
	{
		definition->estimate_bits(event, observers, estimated_bits);
		s_simulation_event_settings *settings = &g_network_configuration.simulation_event_settings[event->type];
		real event_priority;
		if (settings->fixed_priority > 0.0f)
		{
			event_priority = settings->fixed_priority;
		}
		else
		{
			real difference = settings->maximum_priority - settings->minimum_priority;
			real fraction = 0.0f;
			if (difference > 0.0f)
				fraction = definition->relevance(event, observers, settings->maximum_distance_bits);
			event_priority = fraction * difference + settings->minimum_priority;
		}
		*priority = event_priority;
		return;
	}

fail:
	*priority = 0.0f;
	*estimated_bits = 0;
}

// Releases the event's hold on each entity as the event leaves the queue.
// Deletion can proceed once the last event that needs the entity releases it.
// @retail 0x8b450
void c_simulation_event_dispatcher::release_entity_holds(s_simulation_event_header *event)
{
	if (definitions->definitions[event->type]->allows_pending_deletion())
	{
		long handle = event->handles[0];
		if (handle != NONE)
		{
			s_simulation_entity *datum = simulation_event_entity_try_get(entities, handle);
			if (datum != 0)
				datum->deletion_hold_count--;
		}
		handle = event->handles[1];
		if (handle != NONE)
		{
			s_simulation_entity *datum = simulation_event_entity_try_get(entities, handle);
			if (datum != 0)
				datum->deletion_hold_count--;
		}
	}
}

// Asks the event definition to describe the event. It supplies the maximum distance configured
// for this type so the definition can include the event's relevance to the recipient.
// @retail 0x8b410
void c_simulation_event_dispatcher::describe_event(s_simulation_event_header *event, long observers,
	long buffer_size, long buffer)
{
	c_simulation_event_definition *definition = definitions->definitions[event->type];
	long event_type = definition->event_type();
	definition->describe(event, observers,
		g_network_configuration.simulation_event_settings[event_type].maximum_distance_bits,
		buffer_size, buffer);
}

// Tells whether any control or motion waits to be sent.
// @retail 0x8b870
bool c_control_replicator::has_pending_work()
{
	return pending_control_mask != 0 || pending_motion_mask != 0;
}

// Lists up to max_count pending control slots, each with a priority and an estimate of its size in the packet.
// Returns the number listed. The estimate is 8 bits for the slot's index and the bits around it, 50 more for control
// and 113 more for motion. Actual lengths can vary. Motion alone and stale controls have fixed priorities.
// Other controls use the unit's relevance, scaled according to whether its update interval has elapsed.
// @retail 0x8b890
long c_control_replicator::list_candidates(long observers, long max_count, void *entries)
{
	long count = 0;
	s_replication_update_candidate *next_entry = (s_replication_update_candidate *)entries;
	long i;
	dword *send_time;
	for (i = 0, send_time = last_send_times; i < k_control_count; i++, send_time++)
	{
		if (count >= max_count)
			break;

		bool has_control = (pending_control_mask & (1 << i)) != 0;
		bool has_motion = (pending_motion_mask & (1 << i)) != 0;
		if (has_control || has_motion)
		{
			s_replication_update_candidate *entry = next_entry;

			count++;
			next_entry++;

			long estimated_bits = k_control_header_bits;
			if (has_control)
				estimated_bits = k_control_header_and_input_bits;
			// The motion presence bit follows the optional control.
			estimated_bits++;
			if (has_motion)
				estimated_bits += (long)k_motion_estimate_bits;

			entry->channel_index = child_index;
			real priority = g_network_configuration.motion_only_priority;
			if (has_control)
			{
				real relevance;
				long interval_milliseconds;
				source->get_update_interval(i, observers, &relevance, &interval_milliseconds);
				long last_sent = *send_time;
				long elapsed_milliseconds = time_now() - last_sent;
				if (elapsed_milliseconds >= g_network_configuration.control_staleness_time)
					priority = g_network_configuration.stale_control_priority;
				else if (elapsed_milliseconds >= interval_milliseconds)
					priority = g_network_configuration.due_control_scale * relevance + g_network_configuration.due_control_base;
				else
					priority = g_network_configuration.early_control_scale * relevance + g_network_configuration.early_control_base;
			}
			entry->size = estimated_bits;
			entry->priority = priority;
			entry->index = i;
			entry->entity_operation = NONE;
		}
	}
	return count;
}

// Stores a received control and motion until the simulation takes them.
// @retail 0x8bf10
void c_control_replicator::apply_block(s_replication_receive_block *block)
{
	long index = block->index;
	if (block->items[_control_input_item].data != 0)
	{
		controls[index] = *(s_simulation_control_packet *)block->items[_control_input_item].data;
		received_control_mask |= 1 << index;
	}
	if (block->items[_control_motion_item].data != 0)
	{
		motion_states[index] = *(s_player_object_motion *)block->items[_control_motion_item].data;
		received_motion_mask |= 1 << index;
	}
}

// Returns the size of a channel's end marker in bits. The event and control channels each end their part of
// a packet with one bit.
// @retail 0x9c7c0
long c_view_replicator::get_terminator_bits()
{
	return k_channel_terminator_bits;
}

// Ends a channel's part of a packet with a 0 bit. The buffer is cleared, so moving on by one bit is enough.
// @retail 0x8bbc0
void c_view_replicator::write_terminator(long key, s_replication_stream_cursor *stream)
{
	stream->bit_position++;
}

// Makes the channel ready for use, with nothing to send and nothing received.
// @retail 0x8b760
void c_control_replicator::reset(c_control_relevance_source *new_source)
{
	source = new_source;
	initialized = true;
	pending_control_mask = 0;
	received_control_mask = 0;
	pending_motion_mask = 0;
	received_motion_mask = 0;
	for (long i = 0; i < k_control_count; i++)
		last_send_times[i] = 0;
}

// Returns true if it copies the latest received control for this slot and clears its received bit.
// Returns false if no new control has arrived since the last call.
// @retail 0x8b7f0
bool c_control_replicator::take_received_control(long index, s_simulation_control_packet *packet)
{
	bool result = false;
	dword bit = 1 << index;
	if (received_control_mask & bit)
	{
		*packet = controls[index];
		received_control_mask &= ~bit;
		result = true;
	}
	return result;
}

// Stores the unit's motion for this control slot and marks it for sending.
// The new motion replaces any motion still waiting in the slot.
// @retail 0x8b830
void c_control_replicator::set_pending_motion(long index, s_player_object_motion const *motion)
{
	motion_states[index] = *motion;
	pending_motion_mask |= 1 << index;
}

// Frees a control or motion after a read error. A failed block never reaches packet cleanup.
// The allocator is queried for the unused block size before release to match the original's code.
static __forceinline void release_input_block(void *block, long *size)
{
	if (!g_network_heap.allocator->allocator->get_info(block, size))
		*size = NONE;
	s_allocator_globals *globals = g_network_heap.allocator;
	globals->allocator->release(block, NONE);
	globals->count--;
}

// Reads the channel's part of a packet into blocks, one for each control slot sent, until a zero bit or an error.
// Indices can repeat. Earlier blocks still count on error. Returns _replication_read_ok, _replication_read_failed if
// allocation fails or _replication_read_bad_data for invalid data or too many blocks.
// Each index must carry a control, a motion or both.
// @retail 0x8bbd0
long c_control_replicator::read_blocks(dword key, s_bitstream *stream, long max_blocks,
	s_replication_receive_block *blocks, long *count_out)
{
	long result = _replication_read_ok;
	long block_count = 0;
	while (stream_read_bit(stream))
	{
		long index = bitstream_read_number(stream, k_control_index_bits);
		if (index < 0 || index >= k_control_count)
		{
			result = _replication_read_bad_data;
			break;
		}
		if (block_count >= max_blocks)
		{
			result = _replication_read_bad_data;
			break;
		}

		// Read both presence bits even if the control failed to decode.
		s_simulation_control_packet *input = 0;
		s_player_object_motion *motion = 0;
		bool has_input = stream_read_bit(stream);
		if (has_input)
		{
			input = (s_simulation_control_packet *)network_heap_allocate_inline((long)sizeof(*input));
			if (input)
			{
				if (!simulation_read_player_control(stream, input))
					result = _replication_read_bad_data;
			}
			else
				result = _replication_read_failed;
		}
		bool has_motion = stream_read_bit(stream);
		if (has_motion)
		{
			motion = (s_player_object_motion *)network_heap_allocate_inline((long)sizeof(*motion));
			if (motion)
			{
				if (!simulation_read_player_motion(stream, motion))
					result = _replication_read_bad_data;
			}
			else
				result = _replication_read_failed;
		}

		// A valid block owns both item slots, even if one has no payload.
		if (!result && !has_input && !has_motion)
			result = _replication_read_bad_data;
		if (!result)
		{
			s_replication_receive_block *block = &blocks[block_count++];
			block->index = index;
			block->items[_control_input_item].size = input ? (long)sizeof(*input) : 0;
			block->items[_control_input_item].data = input;
			block->definition_index = NONE;
			block->count = k_control_item_count;
			block->items[_control_input_item].type = _payload_control;
			block->items[_control_motion_item].type = _payload_motion;
			block->items[_control_motion_item].size = motion ? (long)sizeof(*motion) : 0;
			block->items[_control_motion_item].data = motion;
		}
		else
		{
			if (input)
			{
				long size;
				release_input_block(input, &size);
			}
			if (motion)
			{
				long size;
				release_input_block(motion, &size);
			}
		}
		if (result)
			break;
	}
	*count_out = block_count;
	return result;
}

// Copies a received aim target, replacing its entity with the object it stands for.
// The console requires a positive aim strength. On PC, two zero strengths mark a target that serves only shots
// that track it. The result then gets the flag k_aim_tracking_only and a primary strength of 1.
// @retail 0x82b30
void simulation_aim_target_to_object(const s_entity_aim_target *source, s_object_aim_target *result)
{
	CONSOLE_ONLY(if (source->primary_strength > 0.0f || source->secondary_strength > 0.0f))
	{
		long entity_identifier = source->entity_identifier;
		if (entity_identifier != NONE)
		{
			long object_index = simulation_entity_get_object(entity_identifier);
			if (object_index != NONE)
			{
				result->target_object_index = object_index;
				result->target_marker_index = source->marker_index;
				result->primary_aim_strength = source->primary_strength;
				result->secondary_aim_strength = source->secondary_strength;
				PORT_ONLY(restore_tracking_target(result);)
			}
		}
	}
}

// First copies the latest control waiting in the authority's channel into the actor's cache, if any.
// Returns true if it supplies the actor's unit index and unexpired controls.
// Returns false without changing either output if the cache is empty or expired.
// @retail 0x8b660
bool __stdcall simulation_world_actor_get_control(s_simulation_world_actor *actor, long *object_index, s_unit_control_input *output)
{
	bool result = false;
	// The actor pointer stays on the stack across the view lookup to match the original's code.
	s_simulation_world_actor *const *actor_reference = &actor;
	c_simulation_view *view = 0;
	s_view_iterator iterator = { k_authority_view_mask, 0 };
	world_next_view((c_simulation_world_state *)(*actor_reference)->world, &iterator, &view);
	if (view)
	{
		c_control_replicator *source = &VIEW_STORAGE(view)->control_channel;
		if (source)
		{
			long index = actor->actor_slot_index + k_player_control_count;
			dword bit = 1 << index;
			if (source->received_control_mask & bit)
			{
				s_simulation_control_packet packet = source->controls[index];
				source->received_control_mask &= ~bit;
				// Copy the complete unit input as words, including its unused bytes.
				dword state[sizeof(s_unit_control_input) / sizeof(dword)];
				simulation_control_to_actor_state(&packet, (s_unit_control_input *)state);
				memcpy(actor->state, state, sizeof(state));
				actor->time = g_game_time_globals->game_time;
			}
		}
	}
	if (actor->time != NONE &&
		(g_game_time_globals->game_time - actor->time) * g_game_time_globals->seconds_per_tick <
			g_network_configuration.control_expiry_time)
	{
		*object_index = actor->unit_index;
		memcpy(output, actor->state, sizeof(actor->state));
		result = true;
	}
	return result;
}
