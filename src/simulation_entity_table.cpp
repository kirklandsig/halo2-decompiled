// @flags /O2 /arch:SSE /Gr
// The simulation entity table (c_simulation_entity_database) keeps creation data and current state for each entity
// in a distributed game. An entity represents something the machines share, such as a weapon or the score.
// The host makes an entity in entity_table_new_entity, fills it in capture_from_game and
// marks its changes for sending in entry_table_flush_updates. The replication channels, one for each other
// machine, ask the table to rate, write, read and apply creations and updates.
// The simulation world starts at simulation_world_initialize, at the end, and
// simulation_world_reset_replication empties its replicated state.
// The two packet methods of c_link_connection_own_client check whether both ends expect all clients
// of the connection to take part in the packet. c_lifecycle_watcher::channel_may_retry_connection
// gives the simulation's answer when the network observer asks to retry a connection.

#include "base_definitions.h"
#include "globals.h"
#include "bitstream.h"
#include "replication_entity_channel.h"
#include "simulation_view_records.h"
#include "simulation_entity_table.h"
#include "simulation_event_dispatch_and_controls.h"
#include "network_lifecycle.h"
#include <string.h>
#include <xtl.h>
#include "replication_entity_table.h"
#include "replication_sender_reset.h"
#include "replication_event_channel.h"
#include "simulation_relevance.h"
#include "entity_relevance.h"
#include "simulation_objects.h"
#include "simulation_world_and_updates.h"
#include "game_loop.h"
#include "object_script_values.h"
#include "port_differences.h"

enum
{
	k_entity_type_bits = 5,
	k_initial_state_buffer_size = 1024,
	_connection_clients_agree = 0,
	_connection_clients_disagree = 1
};

#define k_entity_deletion_priority 0.85f
#define ENTRY_INDEX(identifier) ((identifier) & k_entity_index_mask)

// Clears the world's replicated state before the game restarts. Distributed games clear entities,
// pending events and actors. A synchronous client clears its queue of tick updates.
// @retail 0x68dc0
void simulation_world_reset_replication(c_simulation_world_state *world)
{
	world->is_catching_up = false;
	world->is_out_of_sync = false;
	world->save_sync_pending = false;
	if (world->state == _world_distributed_authority || world->state == _world_distributed_client)
	{
		// The distribution holds the entity table and event queue in fixed byte arrays.
		replication_table_reset((s_replication_entity_table *)world->distribution->entities);
		replication_table_clear_senders((s_replication_event_queue *)world->distribution->event_queue);
		world->distribution->replicated_entries.reset_entries();
		world->clear_actors();
	}
	if (world->state == _world_synchronous_client)
		simulation_world_update_queue_clear(world);
}

// Queues the fields that each entity definition requests and clears the marks for fields awaiting comparison.
// Once a frame the host checks dirty fields, those that may have changed since the last call.
// A definition can request a repeat, as an empty weapon does for its ammunition.
// @retail 0x8a090
void entry_table_flush_updates(c_simulation_entity_database *table)
{
	// Written this way to match the original's code.
	c_simulation_entity_database *const *table_reference = &table;
	for (long i = 0; i < (long)NUMBEROF(table->entries); i++)
	{
		s_simulation_entity *entry = &table->entries[i];
		if (entry->identifier != NONE && entry->dirty_fields)
		{
			if (entry->has_game_entity)
			{
				c_simulation_entity_definition *handler = table->handlers->handlers[entry->handler_index];
				long mask = entry->dirty_fields;
				if (handler->collect_state_changes(entry, &mask, entry->state_size, entry->state) && mask)
					replication_table_mark(table->slot_table, entry->identifier, mask);
			}
			entry->dirty_fields = 0;
		}
	}
}

// Always answers no when the network observer asks whether it may try a connection again. The simulation's watcher,
// which follows who is in the session, leaves that permission to the other owners of the channel.
// @retail 0x843e0
bool c_lifecycle_watcher::channel_may_retry_connection(long channel_index, long was_connected)
{
	return false;
}

// Tells a new host whether it can keep an entity that the old host owned.
// @retail 0x8ad30
bool c_simulation_entity_database::is_entity_valid(dword identifier)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
	bool result = false;
	// The check can change the game state. The new host queues an invalid entity or its whole chain for deletion.
	if (handler->accept_on_host_change(entry))
	{
		result = true;
	}
	return result;
}

// Gives every entity in use the next salt in its identifier and tells its definition. The salt tells successive
// entities in one slot apart. A new host does this so that identifiers from the old one no longer match.
// @retail 0x8ad70
void c_simulation_entity_database::advance_identifiers()
{
	for (long i = 0; i < (long)NUMBEROF(entries); i++)
	{
		s_simulation_entity *entry = &entries[i];
		if (entry->identifier != NONE)
		{
			c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
			byte salt = (byte)(((long)(entry->identifier >> (long)k_entity_salt_shift) + 1) % k_entity_salt_count);
			entry->identifier = (entry->identifier & k_entity_index_mask) | ((dword)salt << (long)k_entity_salt_shift);
			handler->on_identifier_changed(entry);
		}
	}
}

// Returns the mask of fields that a new channel must send with or after the entity's creation.
// The definition compares the game with the state implied by the creation data and can also request
// unchanged fields. Returns zero if the comparison fails.
// @retail 0x8add0
dword c_simulation_entity_database::get_initial_update_mask(dword identifier)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
	dword result;
	long size = handler->get_state_size();
	byte buffer[k_initial_state_buffer_size];
	memset(buffer, 0, size);
	handler->initialize_state(entry->creation_data_size, (long)entry->creation_data, size, buffer);
	long bits = handler->get_update_field_count();
	result = (1 << bits) - 1;
	// The definition takes the field mask as a signed long.
	if (!handler->collect_state_changes(entry, (long *)&result, size, buffer))
	{
		result = 0;
	}
	return result;
}

// Frees a block of the network heap.
PRIVATE void free_block(void *block)
{
	// The allocator query precedes release even though its result is discarded.
	long allocation_size;
	g_network_heap.allocator->allocator->get_info(block, &allocation_size);
	s_allocator_globals *globals = g_network_heap.allocator;
	g_network_heap.allocator->allocator->release(block, NONE);
	if (block)
	{
		globals->count--;
	}
}

// Frees the creation data and state of an entity and empties its entry.
// @retail 0x8aed0
void c_simulation_entity_database::release_entity_blocks(dword identifier)
{
	/* The two arms are the same, to match the original's code. */
	if (busy)
	{
		s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
		if (entry->creation_data)
		{
			free_block(entry->creation_data);
			entry->creation_data_size = 0;
			entry->creation_data = 0;
		}
		if (entry->state)
		{
			free_block(entry->state);
			entry->state_size = 0;
			entry->state = 0;
		}
		entry->identifier = NONE;
		entry->handler_index = NONE;
	}
	else
	{
		s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
		if (entry->creation_data)
		{
			free_block(entry->creation_data);
			entry->creation_data_size = 0;
			entry->creation_data = 0;
		}
		if (entry->state)
		{
			free_block(entry->state);
			entry->state_size = 0;
			entry->state = 0;
		}
		entry->identifier = NONE;
		entry->handler_index = NONE;
	}
}

// Fills a new entity's table entry with its identifier, type, creation data and state.
// The entry owns both blocks even before there is an object in the game.
// @retail 0x8ae80
void c_simulation_entity_database::fill_entry(dword identifier, long handler_index, long creation_size, long creation_address,
	long state_size, long state_address)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	entry->identifier = identifier;
	entry->handler_index = (short)handler_index;
	entry->has_game_entity = 0;
	entry->object_index = NONE;
	entry->dirty_fields = 0;
	entry->pending_event_count = 0;
	entry->creation_data_size = creation_size;
	entry->creation_data = (void *)creation_address;
	entry->state_size = state_size;
	entry->state = (void *)state_address;
}

// Allocates a block from the network heap. If there is no room it compacts the heap and tries once more.
// Returns null if that fails too. Nothing calls it: the two functions below have their own copies.
PRIVATE void *allocate_block(long block_size)
{
	s_allocator_globals *globals = g_network_heap.allocator;
	void *block = globals->allocator->allocate(block_size, 0, 0);
	if (!block)
	{
		globals->allocator->compact(0);
		block = globals->allocator->allocate(block_size, 0, 0);
	}
	if (block)
	{
		globals->count++;
	}
	return block;
}

// Allocates a block for creation data like allocate_block. The copy and the pragmas are there to match
// the original's code.
#pragma optimize("g", off)
static __forceinline void *entity_creation_data_block_allocate(long block_size, s_allocator_globals *globals)
{
	void *block = globals->allocator->allocate(block_size, 0, 0);
	if (!block)
	{
		globals->allocator->compact(0);
		block = globals->allocator->allocate(block_size, 0, 0);
	}
	if (block)
		globals->count++;
	return block;
}
#pragma optimize("", on)

// Returns true if it allocates and clears the creation data or the entity type needs none.
// Reports the size in bytes. A size of zero gives a null pointer.
// @retail 0x8af70
bool c_simulation_entity_database::allocate_creation_data(long handler_index, long *size, void **creation_data)
{
	void *block = 0;
	bool result = true;
	long block_size = handlers->handlers[handler_index]->get_creation_data_size();
	if (block_size > 0)
	{
		block = entity_creation_data_block_allocate(block_size, g_network_heap.allocator);
		if (block)
		{
			memset(block, 0, block_size);
		}
		else
		{
			result = false;
		}
	}
	*size = block_size;
	*creation_data = block;
	return result;
}

// Allocates a state block from the network heap. If allocation fails, compacts the heap and tries
// once more. Returns null if the second attempt fails.
#pragma optimize("g", off)
static __forceinline void *entity_state_block_allocate(long block_size, s_allocator_globals *globals)
{
	void *block = globals->allocator->allocate(block_size, 0, 0);
	if (!block)
	{
		globals->allocator->compact(0);
		block = globals->allocator->allocate(block_size, 0, 0);
	}
	if (block)
		globals->count++;
	return block;
}
#pragma optimize("", on)

// Returns true if it allocates and clears the state block for this entity type.
// Reports the size in bytes and sets the state pointer to null on failure.
// @retail 0x8b010
bool c_simulation_entity_database::allocate_state(long handler_index, long *size, void **state)
{
	bool result = true;
	long block_size = handlers->handlers[handler_index]->get_state_size();
	void *block = entity_state_block_allocate(block_size, g_network_heap.allocator);
	if (block)
	{
		memset(block, 0, block_size);
	}
	else
	{
		result = false;
	}
	*size = block_size;
	*state = block;
	return result;
}

/* The two flags that follow own_client in s_link_connection (link_connection.h). The packet methods get only
   the address of that client, so they reach the flags through this view of the connection's middle. */
struct s_own_client_view
{
	void *vtable; /* all that own_client itself holds */
	bool sent_to_all_clients;
	bool read_by_all_clients;
};

// Writes one bit to say whether all clients of the connection take part in the packet and always returns false.
// False means this client has no data to defer to a later packet. The clients are the parts of the game
// that put data into its packets. All take part once the connection's simulation view is established.
// @retail 0x89340
bool c_link_connection_own_client::write_packet(long sequence, s_bitstream *stream, long client_bits, long reserved_bits)
{
	stream_write_bit(stream, ((s_own_client_view const *)this)->sent_to_all_clients);
	return false;
}

// Checks that the other end wrote the packet with the same set of clients that this end reads it with, by the bit
// from write_packet. Returns 0 if they agree. Returns 1 if they differ, and the rest of the packet is not read.
// @retail 0x89390
long c_link_connection_own_client::read_packet(dword *sequence, s_bitstream *stream)
{
	long result = _connection_clients_agree;
	if (bitstream_read_flag(stream) != ((s_own_client_view const *)this)->read_by_all_clients)
		result = _connection_clients_disagree;
	return result;
}

// Writes an entity's creation and returns true if the write succeeds for every requested field allowed at creation.
// The packet carries the type in 5 bits, followed by the creation data and any such state fields.
// A partial initial update fails.
// @retail 0x8a5c0
bool c_simulation_entity_database::write_creation(dword identifier, dword flags, long observers, s_bitstream *stream,
	long reserved_bits, dword *written_mask)
{
	bool result = true;
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
	*written_mask = 0;
	stream_write_checked(stream, entry->handler_index, k_entity_type_bits);
	handler->write_creation_data(entry->creation_data_size, entry->creation_data, observers, stream);
	dword mask = handler->get_creation_update_mask();
	if (mask)
	{
		dword update_flags = mask & flags;
		stream_write_bit(stream, update_flags != 0);
		if (update_flags)
		{
			if (!handler->write_update(true, update_flags, written_mask, entry->state_size, entry->state,
				observers, stream, reserved_bits) ||
				*written_mask != update_flags)
			{
				result = false;
				goto done;
			}
		}
	}
done:
	return result;
}

/* Frees a block. The allocator is read again to match the original's code. */
PRIVATE __forceinline void entity_received_block_free(s_allocator_globals *source_globals, void *block)
{
	long allocation_size;
	source_globals->allocator->get_info(block, &allocation_size);
	s_allocator_globals *globals = g_network_heap.allocator;
	globals->allocator->release(block, NONE);
	globals->count--;
}

// Reads an entity's creation from the packet and builds its full state, including any initial update.
// Returns _replication_read_ok with both blocks, _replication_read_failed if allocation fails
// or _replication_read_bad_data for an unknown type or invalid data.
// The caller must leave room for both blocks, even when the creation data is empty.
// Reusing result for the mask matches the original's code.
// @retail 0x8a6f0
long c_simulation_entity_database::read_creation(long identifier, long *handler_index_out, dword *mask_out,
	long block_capacity, long *block_count, s_update_block *blocks, s_bitstream *stream)
{
	long result = _replication_read_bad_data;
	long handler_index = bitstream_read_number(stream, k_entity_type_bits);
	c_simulation_entity_definition *handler = handlers->handlers[handler_index];
	if (handler)
	{
		long creation_size = handler->get_creation_data_size();
		long state_size = handler->get_state_size();
		void *creation_data = 0;
		void *state;
		if (creation_size > 0)
		{
			creation_data = network_heap_allocate(creation_size);
			if (!creation_data)
				result = _replication_read_failed;
		}
		state = handle_allocate(state_size);
		if (!state)
			result = _replication_read_failed;
		if ((!creation_size || creation_data) && state)
		{
			if (creation_size > 0)
				memset(creation_data, 0, creation_size);
			if (handler->read_creation_data(creation_size, creation_data, stream) &&
				handler->initialize_state(creation_size, (long)creation_data, state_size, state))
			{
				// Only fields allowed at creation may override the initial state.
				dword mask = handler->get_creation_update_mask();
				result = 0;
				if (!mask || !bitstream_read_flag(stream) ||
					(handler->read_update(true, (dword *)&result, state_size, state, stream) && !(result & ~mask)))
				{
					*handler_index_out = handler_index;
					*mask_out = result;
					blocks[*block_count].type = _payload_entity_creation;
					blocks[*block_count].size = (short)creation_size;
					blocks[*block_count].block = creation_data;
					blocks[*block_count + 1].type = _payload_entity_state;
					blocks[*block_count + 1].size = (short)state_size;
					blocks[*block_count + 1].block = state;
					*block_count += k_items_per_creation;
					return _replication_read_ok;
				}
			}
			result = _replication_read_bad_data;
		}

		// Only a successful read gives the blocks to the caller.
		if (creation_data)
			entity_received_block_free(g_network_heap.allocator, creation_data);
		if (state)
			entity_received_block_free(g_network_heap.allocator, state);
		return result;
	}
	return _replication_read_bad_data;
}

// Adds an entity that another machine created and tries to make what it stands for in the game. The entry takes
// over the blocks and clears the list, so that the caller does not free them.
// @retail 0x8a920
void c_simulation_entity_database::create(dword identifier, long handler_index, long update_flags,
	long block_count, s_update_block *blocks)
{
	long creation_size = blocks[0].size;
	void *creation_data = blocks[0].block;
	long state_size = blocks[1].size;
	void *state = blocks[1].block;
	memset(blocks, 0, block_count * sizeof(s_update_block));
	c_simulation_entity_definition *handler = handlers->handlers[handler_index];
	fill_entry(identifier, handler_index, creation_size, (long)creation_data, state_size, (long)state);
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	entry->has_game_entity = handler->create_in_game(entry, entry->creation_data_size, entry->creation_data,
		update_flags, entry->state_size, entry->state) != false;
}

// Rates the priority and estimates the bit cost of sending an entity's creation to this view.
// Both are zero if creation is ruled out. If the type allows an initial update, the estimate includes
// its presence bit and an update estimate even when none of the requested fields can accompany creation.
// @retail 0x8a460
void c_simulation_entity_database::creation_relevance(dword identifier, dword flags,
	s_replication_observer_set const *observers, real *relevance, long *bits)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
	if ((observers->is_unsynchronized && !handler->required_for_join(entry)) || !handler->can_create_for_view(entry, observers))
	{
		*relevance = 0.0f;
		*bits = 0;
	}
	else
	{
		// Read the same entry as g_network_configuration.creation_weights[entry->handler_index].
		// The cast between the two views of the settings matches the original's code.
		s_creation_weight const *weight = (s_creation_weight const *)&g_network_configuration.simulation_entity_settings[entry->handler_index];
		real priority;
		real priority_range;
		// A positive weight overrides distance for this entity type.
		// Otherwise the distance and aim score from 0 to 1 selects a priority between the two bounds.
		if (weight->weight > 0.0f)
		{
			priority = weight->weight;
		}
		else
		{
			priority_range = weight->relevance_bounds[1] - weight->relevance_bounds[0];
			priority = simulation_entities_get_relevance(1, (long const *)&entry->identifier, weight->maximum_distance,
				(s_relevance_observers const *)observers, 0);
			priority = priority_range * priority + weight->relevance_bounds[0];
		}
		*relevance = priority;
		handler->estimate_creation_bits(entry, observers, bits);
		dword mask = handler->get_creation_update_mask();
		if (mask)
		{
			(*bits)++;
			s_update_state state;
			state.flags = mask & flags;
			state.time = 0;
			state.observers = (s_relevance_observers const *)observers;
			long update_bits;
			handler->estimate_update_bits(entry, &state, &update_bits);
			*bits += update_bits;
		}
	}
}

// Asks the entity's definition to write its creation relevance to the text buffer.
// A type with a positive fixed weight can report -1 here even though its creation has a positive priority.
// @retail 0x8a580
void c_simulation_entity_database::describe_creation(dword identifier, long observers, long buffer_size, long buffer)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	handlers->handlers[entry->handler_index]->describe_creation(entry, observers, buffer_size, buffer);
}

// Writes the requested state fields that fit and returns true if the definition succeeds and writes
// at least one field.
// @retail 0x8aa50
bool c_simulation_entity_database::write_update(dword identifier, dword flags, long observers, s_bitstream *stream,
	long reserved_bits, dword *written_mask)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
	*written_mask = 0;
	if (handler->write_update(false, flags, written_mask, entry->state_size, entry->state,
		observers, stream, reserved_bits) && *written_mask != 0)
		return true;
	return false;
}

// Reads an entity update into a separate state so a bad packet cannot change the live entry.
// The caller must leave room for one state block. Allocation failure returns the same error as an invalid update.
// @retail 0x8aac0
long c_simulation_entity_database::read_update(dword identifier, long *updated_flags_out,
	long block_capacity, long *block_count, s_update_block *blocks, s_bitstream *stream)
{
	long result = _replication_read_bad_data;
	s_simulation_entity *entry = 0;
	if (identifier != NONE)
		entry = entries[ENTRY_INDEX(identifier)].identifier == identifier ? &entries[ENTRY_INDEX(identifier)] : 0;
	if (entry)
	{
		c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
		// The retry reloads the saved size after compaction.
		long volatile state_size = entry->state_size;
		s_allocator_globals *globals = g_network_heap.allocator;
		void *state = globals->allocator->allocate(entry->state_size, 0, 0);
		if (state == 0)
		{
			globals->allocator->compact(0);
			state = globals->allocator->allocate(state_size, 0, 0);
		}
		if (state != 0)
			globals->count++;
		if (state)
		{
			// In bitstream skip mode, rebuild the starting state from creation data.
			// An ordinary read starts from the latest state in the table.
			bool success = false;
			if (stream->mode == _bitstream_mode_skipping)
			{
				memset(state, 0, entry->state_size);
				if (handler->initialize_state(entry->creation_data_size, (long)entry->creation_data, entry->state_size, state))
					success = true;
			}
			else
			{
				memcpy(state, entry->state, entry->state_size);
				success = true;
			}
			if (success)
			{
				long updated_flags = 0;
				if (handler->read_update(false, (dword *)&updated_flags, entry->state_size, state, stream))
				{
					*updated_flags_out = updated_flags;
					blocks[*block_count].type = _payload_entity_state;
					blocks[*block_count].size = (short)entry->state_size;
					blocks[*block_count].block = state;
					(*block_count)++;
					result = _replication_read_ok;
				}
				else
					success = false;
			}
			if (!success)
			{
				result = _replication_read_bad_data;
				entity_received_block_free(g_network_heap.allocator, state);
			}
		}
	}
	else
	{
		result = _replication_read_bad_data;
	}
	return result;
}

// Copies the full received state into the table and asks the definition to update the game.
// The definition gets the full state and a mask of the fields that came in the update.
// The surface group definition uses the whole mask of broken surfaces regardless of the field flags.
// @retail 0x8ac40
void c_simulation_entity_database::apply_update(dword identifier, long update_flags, long block_count, s_update_block const *blocks)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	// The update was read for this entity, but an earlier message of the same packet can have removed or replaced it.
	PORT_LEAVE_IF(entry->identifier != identifier || entry->state_size != blocks->size);
	c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
	memcpy(entry->state, blocks->block, entry->state_size);
	handler->apply_update(entry, update_flags, entry->state_size, entry->state);
}

// Gets the priority of sending an entity's update and an estimate of the fewest bits it takes. Both are 0 while the other
// machine is not synchronized.
// @retail 0x8a9c0
void c_simulation_entity_database::update_relevance(dword identifier, dword flags, long last_send_time,
	s_replication_observer_set const *observers, real *relevance, long *bits)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
	if (observers->is_unsynchronized)
	{
		*relevance = 0.0f;
		*bits = 0;
	}
	else
	{
		s_update_state state;
		state.flags = flags;
		state.time = last_send_time;
		state.observers = (s_relevance_observers const *)observers;
		handler->estimate_update_bits(entry, &state, bits);
		*relevance = simulation_entity_get_update_relevance(0, (struct s_creation_request const *)entry, &state, 0);
	}
}

// Gets the priority of sending an entity's deletion. It is 0.85, or zero while a queued event still needs
// the entity.
// @retail 0x8aca0
void c_simulation_entity_database::deletion_relevance(dword identifier, long observers, real *relevance)
{
	if (entries[ENTRY_INDEX(identifier)].pending_event_count > 0)
		*relevance = 0.0f;
	else
		*relevance = k_entity_deletion_priority;
}

// Takes an entity out of the game. Its entry stays until free_entry frees it.
// @retail 0x8ace0
void c_simulation_entity_database::remove_from_game(dword identifier)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	if (entry->has_game_entity)
	{
		handlers->handlers[entry->handler_index]->remove_from_game(entry);
		entry->has_game_entity = 0;
		entry->dirty_fields = 0;
	}
}

// Frees an entity's blocks and empties its entry, once no channel needs the entity.
// @retail 0x8ad20
void c_simulation_entity_database::free_entry(dword identifier)
{
	release_entity_blocks(identifier);
}

// Frees every entity of the table, or marks all entries empty when the table is new.
// @retail 0x8a030
void c_simulation_entity_database::reset_entries()
{
	busy = true;
	if (!initialized)
		memset(entries, 0, sizeof(entries));
	for (long i = 0; i < (long)NUMBEROF(entries); i++)
	{
		s_simulation_entity *entry = &entries[i];
		if (initialized)
		{
			if (entry->identifier != NONE)
				release_entity_blocks(entry->identifier);
		}
		else
		{
			entry->identifier = NONE;
			entry->handler_index = NONE;
		}
	}
	busy = false;
}

// Builds the initial state from the creation data and marks every field for comparison with the game.
// entry_table_flush_updates queues only the changes reported by the entity definition.
// @retail 0x8a400
void c_simulation_entity_database::capture_from_game(dword identifier)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *handler = handlers->handlers[entry->handler_index];
	handler->capture_creation_data(entry, entry->creation_data_size, entry->creation_data);
	handler->initialize_state(entry->creation_data_size, (long)entry->creation_data, entry->state_size, entry->state);
	entry->has_game_entity = true;
	entry->dirty_fields = (1 << handler->get_update_field_count()) - 1;
}

// Frees a block that a failed chain leaves over. The unused query is there to match the original's code.
static __forceinline void discard_block(s_allocator_globals *source_globals, void *block)
{
	long allocation_size;
	if (!source_globals->allocator->get_info(block, &allocation_size))
		allocation_size = NONE;
	s_allocator_globals *globals = g_network_heap.allocator;
	globals->allocator->release(block, NONE);
	globals->count--;
}

/* Frees a block. info is a spare variable of the caller, to match the original's code. */
PRIVATE __forceinline void entity_new_block_free(s_allocator_globals *source_globals, void *block, long *info)
{
	source_globals->allocator->get_info(block, info);
	s_allocator_globals *globals = g_network_heap.allocator;
	globals->allocator->release(block, NONE);
	globals->count--;
}

/* Creates an entity of the given type on this machine, with cleared creation data and state. Returns its
   identifier, or NONE. The copies of the parameters are there to match the original's code. */
// @retail 0x8a110
long entity_table_new_entity(c_simulation_entity_database *table, long handler_index)
{
	c_simulation_entity_database *entity_table = table;
	long definition_index = *(volatile long *)&handler_index;
	long result = NONE;
	c_simulation_entity_database *const *table_reference = &table;
	long creation_size;
	void *creation_data = 0;
	long state_size;
	void *state = 0;

	if (entity_table->allocate_creation_data(definition_index, &creation_size, &creation_data) &&
		entity_table->allocate_state(definition_index, &state_size, &state))
	{
		s_replication_entity_table *slots = entity_table->slot_table;
		long identifier = NONE;
		long index = replication_table_allocate(slots);
		if (index != NONE)
			identifier = replication_table_create(slots, index);
		result = identifier;
		if (identifier != NONE)
		{
			entity_table->fill_entry(identifier, handler_index, creation_size, (long)creation_data, state_size, (long)state);
			goto done;
		}
	}
	if (creation_data)
		entity_new_block_free(g_network_heap.allocator, creation_data, &handler_index);
	if (state)
		entity_new_block_free(g_network_heap.allocator, state, &handler_index);
done:
	return result;
}

/* Returns true if it allocates every block and slot and fills the entries for the whole chain.
   Up to four entities are created and deleted together. The entries are filled only after the whole
   chain has identifiers. On failure returns false and frees the data and state blocks, but
   replication_table_create_chain leaves any slots it already reserved in use. */
// @retail 0x8a210
bool entity_table_new_entities(long *identifiers, c_simulation_entity_database *table, long count, long const *handler_indices)
{
	void *creation_blocks[k_entity_chain_limit];
	void *states[k_entity_chain_limit];
	long creation_sizes[k_entity_chain_limit];
	long state_sizes[k_entity_chain_limit];
	bool result = true;
	long i;

	memset(creation_sizes, 0, sizeof(creation_sizes));
	memset(creation_blocks, 0, sizeof(creation_blocks));
	memset(state_sizes, 0, sizeof(state_sizes));
	memset(states, 0, sizeof(states));

	for (i = 0; i < count; i++)
	{
		if (!table->allocate_creation_data(handler_indices[i], &creation_sizes[i], &creation_blocks[i]) ||
			!table->allocate_state(handler_indices[i], &state_sizes[i], &states[i]))
		{
			result = false;
			break;
		}
	}
	if (result && !replication_table_create_chain(table->slot_table, count, identifiers))
		result = false;
	if (result)
	{
		for (i = 0; i < count; i++)
			table->fill_entry(identifiers[i], handler_indices[i], creation_sizes[i], (long)creation_blocks[i],
				state_sizes[i], (long)states[i]);
	}
	else
	{
		for (i = 0; i < count; i++)
		{
			if (creation_blocks[i])
				discard_block(g_network_heap.allocator, creation_blocks[i]);
			if (states[i])
				discard_block(g_network_heap.allocator, states[i]);
		}
	}
	return result;
}

// Tells whether the world belongs to a distributed game, on either side.
inline bool simulation_world_distributes(c_simulation_world_state const *world)
{
	return world->state == _world_distributed_authority || world->state == _world_distributed_client;
}

/* Sets up an empty event queue. */
inline void event_queue_initialize(s_replication_event_queue *queue, s_replication_entity_table *entities)
{
	queue->entities = entities;
	queue->manager = 0;
	queue->sender_mask = 0;
	memset(queue->senders, 0, sizeof(queue->senders));
	queue->count = 0;
	queue->head = 0;
}

/* Connects the entity table to its world, its definitions and the replication code, and empties it. */
inline void entry_table_initialize(c_simulation_entity_database *table, c_simulation_world_state *world, s_simulation_distribution *distribution,
	void *definitions)
{
	table->busy = false;
	table->world = (long)world;
	table->distribution = (long)distribution;
	table->handlers = (c_simulation_entity_database::s_entity_handlers *)definitions;
	table->slot_table->owner = (c_replication_entity_owner *)table;
	table->reset_entries();
	table->initialized = true;
}

/* Connects the event dispatcher to its world, queue, entity table and definitions. */
inline void distribution_events_initialize(s_event_distribution *events, c_simulation_world_state *world,
	s_replication_event_queue *senders, c_simulation_entity_database *entities, void *definitions)
{
	events->definitions = (s_simulation_event_definitions *)definitions;
	events->world = world;
	events->owner = senders;
	events->entities = entities;
	senders->manager = (c_replication_event_dispatch *)events;
	events->initialized = true;
}

// Sets up the world for the selected simulation mode before connecting to other machines.
// Only a distributed game needs the entity table and the event queue.
// @retail 0x68c00
void simulation_world_initialize(s_simulation_world_owner *owner, void *definitions,
	s_simulation_distribution *distribution, c_simulation_world_state *world)
{
	// Simulation modes and world roles use different numbers for host and client.
	world->owner = owner;
	switch (g_current_game->simulation_mode)
	{
	case _simulation_local:
		world->state = _world_local;
		break;
	case _simulation_synchronous_authority:
		world->state = _world_synchronous_authority;
		break;
	case _simulation_synchronous_client:
		world->state = _world_synchronous_client;
		break;
	case _simulation_distributed_authority:
		world->state = _world_distributed_authority;
		break;
	case _simulation_distributed_client:
		world->state = _world_distributed_client;
		break;
	default:
		__assume(0);
	}

	// Reset the join and recovery counters before the watcher adds any views.
	world->connection_state = _world_connection_unused;
	world->can_run_ticks = false;
	world->is_catching_up = false;
	world->view_creation_enabled = false;
	world->is_out_of_sync = false;
	world->expected_tick_sequence = 0;
	world->save_sync_pending = false;
	world->failed_join_count = 0;
	world->recovery_start_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	world->next_state_id = 0;

	// Distributed games link the sender queue and entity database to their dispatchers.
	if (simulation_world_distributes(world))
	{
		// The distribution starts with the slot table and event queue, stored as byte arrays.
		world->distribution = distribution;
		replication_table_initialize((s_replication_entity_table *)distribution->entities);
		event_queue_initialize((s_replication_event_queue *)world->distribution->event_queue,
			(s_replication_entity_table *)world->distribution->entities);
		entry_table_initialize(&world->distribution->replicated_entries, world, world->distribution, definitions);
		distribution_events_initialize(&world->distribution->events, world,
			(s_replication_event_queue *)world->distribution->event_queue, &world->distribution->replicated_entries,
			definitions);
	}
	else
	{
		world->is_join_state_prepared = false;
		world->buffer_size = NONE;
		world->buffer = 0;
		world->last_send_failure_time = NONE;
	}

	// Only synchronous clients play ticks from a queue.
	if (world->state == _world_synchronous_client)
	{
		world->block_count = 0;
		world->first_block = 0;
		world->last_block = 0;
		simulation_world_update_queue_clear(world);
	}

	// The watcher supplies the local address and remote views when the session is ready.
	world->view_count = 0;
	memset(world->views, 0, sizeof(world->views));
	world->local_member_index = NONE;
	world->has_local_address = false;
	if (world->connection_state != _world_connection_disconnected)
	{
		world_set_connection_state(world, _world_connection_disconnected);
		world->connection_state_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	}
}
