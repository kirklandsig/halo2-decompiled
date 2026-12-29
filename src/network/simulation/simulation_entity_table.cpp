// @flags /O2 /arch:SSE /Gr
// The simulation entity table keeps creation data and current state for each entity in a distributed game.
// An entity represents something the machines share, such as a weapon or the score.
// The host creates an entry in entity_table_new_entity, fills it in capture_from_game
// and marks changes for sending in entry_table_flush_updates.
// Each remote machine has a channel that asks the table to rate, write, read and apply creations and updates.
// simulation_world_initialize starts the world. simulation_world_reset_replication clears its replicated state.
// What is special to a type of entity is in its definition (c_simulation_entity_definition), which the table finds by
// entity_type, an e_simulation_entity_type.
// Three small functions here belong to other subjects. c_lifecycle_watcher::channel_may_retry_connection answers the
// network observer. The two of c_link_connection_own_client write and read one bit of a connection's packets.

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
#include "network_heap.h"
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
	k_initial_state_buffer_size = 1024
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
	if (world->role == _world_distributed_authority || world->role == _world_distributed_client)
	{
		// The distribution holds the entity table and event queue in fixed byte arrays.
		replication_table_reset((s_replication_entity_table *)world->distribution->entity_table);
		replication_event_queue_clear_events((s_replication_event_queue *)world->distribution->event_queue);
		world->distribution->entity_store.reset_entries();
		world->clear_actors();
	}
	if (world->role == _world_synchronous_client)
		simulation_world_update_queue_clear(world);
}

// Once a frame the host checks fields marked as possibly changed and clears their marks.
// It queues the fields each definition requests, including repeats such as an empty weapon's ammunition.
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
				c_simulation_entity_definition *definition = table->definitions->definitions[entry->entity_type];
				long mask = entry->dirty_fields;
				if (definition->collect_state_changes(entry, &mask, entry->state_size, entry->state) && mask)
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
	c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
	bool result = false;
	// The check can change the game state. The new host queues an invalid entity or its whole chain for deletion.
	if (definition->accept_on_host_change(entry))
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
			c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
			byte salt = (byte)(((long)(entry->identifier >> (long)k_entity_salt_shift) + 1) % k_entity_salt_count);
			entry->identifier = (entry->identifier & k_entity_index_mask) | ((dword)salt << (long)k_entity_salt_shift);
			definition->on_identifier_changed(entry);
		}
	}
}

// Returns the mask of fields a new channel must send with or after creation.
// The definition compares the game with the state built from creation data, even if initialization
// fails, and can request unchanged fields. Returns zero if the comparison fails.
// @retail 0x8add0
dword c_simulation_entity_database::get_initial_update_mask(dword identifier)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
	dword result;
	long size = definition->get_state_size();
	byte buffer[k_initial_state_buffer_size];
	memset(buffer, 0, size);
	definition->initialize_state(entry->creation_data_size, (long)entry->creation_data, size, buffer);
	long bits = definition->get_update_field_count();
	result = (1 << bits) - 1;
	// The definition takes the field mask as a signed long.
	if (!definition->collect_state_changes(entry, (long *)&result, size, buffer))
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
		entry->entity_type = NONE;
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
		entry->entity_type = NONE;
	}
}

// Fills a new entity's table entry with its identifier, type, creation data and state.
// The entry owns both blocks even before there is an object in the game.
// @retail 0x8ae80
void c_simulation_entity_database::fill_entry(dword identifier, long entity_type, long creation_size, long creation_address,
	long state_size, long state_address)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	entry->identifier = identifier;
	entry->entity_type = (short)entity_type;
	entry->has_game_entity = 0;
	entry->object_index = NONE;
	entry->dirty_fields = 0;
	entry->deletion_hold_count = 0;
	entry->creation_data_size = creation_size;
	entry->creation_data = (void *)creation_address;
	entry->state_size = state_size;
	entry->state = (void *)state_address;
}

// Allocates a network heap block. On failure it compacts the heap and retries once.
// Returns null if the retry fails. This unused function has two copies below.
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
bool c_simulation_entity_database::allocate_creation_data(long entity_type, long *size, void **creation_data)
{
	void *block = 0;
	bool result = true;
	long block_size = definitions->definitions[entity_type]->get_creation_data_size();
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
bool c_simulation_entity_database::allocate_state(long entity_type, long *size, void **state)
{
	bool result = true;
	long block_size = definitions->definitions[entity_type]->get_state_size();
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

// Reads that bit. Returns _packet_read_done if both ends agree whether all clients take part. Otherwise returns
// _packet_read_discard_rest, and the connection skips the rest of the packet.
// @retail 0x89390
long c_link_connection_own_client::read_packet(dword *sequence, s_bitstream *stream)
{
	long result = _packet_read_done;
	if (bitstream_read_flag(stream) != ((s_own_client_view const *)this)->read_by_all_clients)
		result = _packet_read_discard_rest;
	return result;
}

// Writes the entity's 5-bit type, creation data and any initial update.
// Returns true if no update is needed or all requested fields allowed at creation are written successfully.
// @retail 0x8a5c0
bool c_simulation_entity_database::write_creation(dword identifier, dword flags, long observers, s_bitstream *stream,
	long reserved_bits, dword *written_mask)
{
	bool result = true;
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
	*written_mask = 0;
	stream_write_checked(stream, entry->entity_type, k_entity_type_bits);
	definition->write_creation_data(entry->creation_data_size, entry->creation_data, observers, stream);
	dword mask = definition->get_creation_update_mask();
	if (mask)
	{
		dword update_flags = mask & flags;
		stream_write_bit(stream, update_flags != 0);
		if (update_flags)
		{
			if (!definition->write_update(true, update_flags, written_mask, entry->state_size, entry->state,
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

// Reads an entity's creation and builds its full state, including any initial update.
// On success it appends both blocks and returns _replication_read_ok.
// The caller must leave room for two blocks even when creation data is empty.
// Allocation failure returns _replication_read_failed. Other failures return _replication_read_bad_data.
// Reusing result for the mask matches the original's code.
// @retail 0x8a6f0
long c_simulation_entity_database::read_creation(long identifier, long *entity_type_out, dword *mask_out,
	long block_capacity, long *block_count, s_update_block *blocks, s_bitstream *stream)
{
	long result = _replication_read_bad_data;
	long entity_type = bitstream_read_number(stream, k_entity_type_bits);
	c_simulation_entity_definition *definition = definitions->definitions[entity_type];
	if (definition)
	{
		long creation_size = definition->get_creation_data_size();
		long state_size = definition->get_state_size();
		void *creation_data = 0;
		void *state;
		if (creation_size > 0)
		{
			creation_data = network_heap_allocate(creation_size);
			if (!creation_data)
				result = _replication_read_failed;
		}
		state = network_heap_allocate_inline(state_size);
		if (!state)
			result = _replication_read_failed;
		if ((!creation_size || creation_data) && state)
		{
			if (creation_size > 0)
				memset(creation_data, 0, creation_size);
			if (definition->read_creation_data(creation_size, creation_data, stream) &&
				definition->initialize_state(creation_size, (long)creation_data, state_size, state))
			{
				// Only fields allowed at creation may override the initial state.
				dword mask = definition->get_creation_update_mask();
				result = 0;
				if (!mask || !bitstream_read_flag(stream) ||
					(definition->read_update(true, (dword *)&result, state_size, state, stream) && !(result & ~mask)))
				{
					*entity_type_out = entity_type;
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
void c_simulation_entity_database::create(dword identifier, long entity_type, long update_flags,
	long block_count, s_update_block *blocks)
{
	long creation_size = blocks[0].size;
	void *creation_data = blocks[0].block;
	long state_size = blocks[1].size;
	void *state = blocks[1].block;
	memset(blocks, 0, block_count * sizeof(s_update_block));
	c_simulation_entity_definition *definition = definitions->definitions[entity_type];
	fill_entry(identifier, entity_type, creation_size, (long)creation_data, state_size, (long)state);
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	entry->has_game_entity = definition->create_in_game(entry, entry->creation_data_size, entry->creation_data,
		update_flags, entry->state_size, entry->state) != false;
}

// Rates the priority and estimates the bit cost of sending an entity's creation to one remote machine.
// The observers are the players on that machine.
// Both are zero if creation is ruled out. If the type allows an initial update, the estimate includes
// its presence bit and an update estimate even when no requested fields can accompany creation.
// @retail 0x8a460
void c_simulation_entity_database::creation_relevance(dword identifier, dword flags,
	s_replication_observer_set const *observers, real *relevance, long *bits)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
	if ((observers->is_unsynchronized && !definition->required_for_join(entry)) || !definition->can_create_for_view(entry, observers))
	{
		*relevance = 0.0f;
		*bits = 0;
	}
	else
	{
		// The entry is g_network_configuration.creation_settings[entry->entity_type].
		// The cast between the two views of the settings matches the original's code.
		s_creation_settings const *settings = (s_creation_settings const *)&g_network_configuration.simulation_entity_settings[entry->entity_type];
		real priority;
		real priority_range;
		// A positive fixed priority counts as it is. Otherwise relevance selects a priority in the range.
		// An observer's own entity gets the top of the range.
		if (settings->fixed_creation_priority > 0.0f)
		{
			priority = settings->fixed_creation_priority;
		}
		else
		{
			priority_range = settings->creation_priority[1] - settings->creation_priority[0];
			priority = simulation_entities_get_relevance(1, (long const *)&entry->identifier, settings->creation_maximum_distance,
				(s_relevance_observers const *)observers, 0);
			priority = priority_range * priority + settings->creation_priority[0];
		}
		*relevance = priority;
		definition->estimate_creation_bits(entry, observers, bits);
		dword mask = definition->get_creation_update_mask();
		if (mask)
		{
			(*bits)++;
			s_pending_update pending_update;
			pending_update.flags = mask & flags;
			pending_update.time = 0;
			pending_update.observers = (s_relevance_observers const *)observers;
			long update_bits;
			definition->estimate_update_bits(entry, &pending_update, &update_bits);
			*bits += update_bits;
		}
	}
}

// Asks the entity's definition to write its creation relevance to the text buffer.
// A type with a positive fixed priority can report -1 here even though its creation has a positive priority.
// @retail 0x8a580
void c_simulation_entity_database::describe_creation(dword identifier, long observers, long buffer_size, long buffer)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	definitions->definitions[entry->entity_type]->describe_creation(entry, observers, buffer_size, buffer);
}

// Writes the requested state fields that fit and returns true if the definition succeeds and writes
// at least one field.
// @retail 0x8aa50
bool c_simulation_entity_database::write_update(dword identifier, dword flags, long observers, s_bitstream *stream,
	long reserved_bits, dword *written_mask)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
	*written_mask = 0;
	if (definition->write_update(false, flags, written_mask, entry->state_size, entry->state,
		observers, stream, reserved_bits) && *written_mask != 0)
		return true;
	return false;
}

// Reads an update into a separate state so a failed read leaves the live entry unchanged.
// The caller must leave room for one state block. Allocation failure counts as bad data.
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
		c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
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
				if (definition->initialize_state(entry->creation_data_size, (long)entry->creation_data, entry->state_size, state))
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
				if (definition->read_update(false, (dword *)&updated_flags, entry->state_size, state, stream))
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
// Surface groups use the whole mask of broken surfaces regardless of the field flags.
// @retail 0x8ac40
void c_simulation_entity_database::apply_update(dword identifier, long update_flags, long block_count, s_update_block const *blocks)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	// The update was read for this entity, but an earlier message of the same packet can have removed or replaced it.
	PORT_LEAVE_IF(entry->identifier != identifier || entry->state_size != blocks->size);
	c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
	memcpy(entry->state, blocks->block, entry->state_size);
	definition->apply_update(entry, update_flags, entry->state_size, entry->state);
}

// Estimates the priority and minimum bit cost of an update.
// Both are zero while the receiving machine is unsynchronized.
// @retail 0x8a9c0
void c_simulation_entity_database::update_relevance(dword identifier, dword flags, long last_send_time,
	s_replication_observer_set const *observers, real *relevance, long *bits)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
	if (observers->is_unsynchronized)
	{
		*relevance = 0.0f;
		*bits = 0;
	}
	else
	{
		s_pending_update pending_update;
		pending_update.flags = flags;
		pending_update.time = last_send_time;
		pending_update.observers = (s_relevance_observers const *)observers;
		definition->estimate_update_bits(entry, &pending_update, bits);
		*relevance = simulation_entity_get_update_priority(0, (struct s_entity_relevance_request const *)entry, &pending_update, 0);
	}
}

// Gets the priority of sending an entity's deletion. It is 0.85, or zero while a queued event still needs
// the entity.
// @retail 0x8aca0
void c_simulation_entity_database::deletion_relevance(dword identifier, long observers, real *relevance)
{
	if (entries[ENTRY_INDEX(identifier)].deletion_hold_count > 0)
		*relevance = 0.0f;
	else
		*relevance = k_entity_deletion_priority;
}

// Requests removal from the game. The object can stay in play, and the entry remains until free_entry.
// @retail 0x8ace0
void c_simulation_entity_database::remove_from_game(dword identifier)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	if (entry->has_game_entity)
	{
		definitions->definitions[entry->entity_type]->remove_from_game(entry);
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
			entry->entity_type = NONE;
		}
	}
	busy = false;
}

// Captures creation data, builds the initial state and marks every field for comparison with the game.
// entry_table_flush_updates queues the fields the definition requests.
// @retail 0x8a400
void c_simulation_entity_database::capture_from_game(dword identifier)
{
	s_simulation_entity *entry = &entries[ENTRY_INDEX(identifier)];
	c_simulation_entity_definition *definition = definitions->definitions[entry->entity_type];
	definition->capture_creation_data(entry, entry->creation_data_size, entry->creation_data);
	definition->initialize_state(entry->creation_data_size, (long)entry->creation_data, entry->state_size, entry->state);
	entry->has_game_entity = true;
	entry->dirty_fields = (1 << definition->get_update_field_count()) - 1;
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
long entity_table_new_entity(c_simulation_entity_database *table, long entity_type)
{
	c_simulation_entity_database *entity_table = table;
	long entity_type_copy = *(volatile long *)&entity_type;
	long result = NONE;
	c_simulation_entity_database *const *table_reference = &table;
	long creation_size;
	void *creation_data = 0;
	long state_size;
	void *state = 0;

	if (entity_table->allocate_creation_data(entity_type_copy, &creation_size, &creation_data) &&
		entity_table->allocate_state(entity_type_copy, &state_size, &state))
	{
		s_replication_entity_table *slots = entity_table->slot_table;
		long identifier = NONE;
		long index = replication_table_allocate(slots);
		if (index != NONE)
			identifier = replication_table_create(slots, index);
		result = identifier;
		if (identifier != NONE)
		{
			entity_table->fill_entry(identifier, entity_type, creation_size, (long)creation_data, state_size, (long)state);
			goto done;
		}
	}
	if (creation_data)
		entity_new_block_free(g_network_heap.allocator, creation_data, &entity_type);
	if (state)
		entity_new_block_free(g_network_heap.allocator, state, &entity_type);
done:
	return result;
}

/* Returns true if it allocates every block and slot and fills the entries for the whole chain.
   Up to four entities are created and deleted together. The entries are filled only after the whole
   chain has identifiers. On failure returns false and frees the data and state blocks, but
   replication_table_create_chain leaves any slots it already reserved in use. */
// @retail 0x8a210
bool entity_table_new_entities(long *identifiers, c_simulation_entity_database *table, long count, long const *entity_type_list)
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
		if (!table->allocate_creation_data(entity_type_list[i], &creation_sizes[i], &creation_blocks[i]) ||
			!table->allocate_state(entity_type_list[i], &state_sizes[i], &states[i]))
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
			table->fill_entry(identifiers[i], entity_type_list[i], creation_sizes[i], (long)creation_blocks[i],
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
	return world->role == _world_distributed_authority || world->role == _world_distributed_client;
}

/* Sets up an empty event queue. */
inline void event_queue_initialize(s_replication_event_queue *queue, s_replication_entity_table *entities)
{
	queue->entities = entities;
	queue->dispatcher = 0;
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
	table->definitions = (c_simulation_entity_database::s_definition_table *)definitions;
	table->slot_table->owner = (c_replication_entity_owner *)table;
	table->reset_entries();
	table->initialized = true;
}

/* Connects the event dispatcher to its world, queue, entity table and definitions. */
inline void distribution_events_initialize(s_event_distribution *events, c_simulation_world_state *world,
	s_replication_event_queue *queue, c_simulation_entity_database *entities, void *definitions)
{
	events->definitions = (s_simulation_event_definitions *)definitions;
	events->world = world;
	events->queue = queue;
	events->entity_store = entities;
	queue->dispatcher = (c_replication_event_dispatch *)events;
	events->initialized = true;
}

// Sets up the world for the selected simulation mode before connecting to other machines.
// Only a distributed game needs the entity table and the event queue.
// @retail 0x68c00
void simulation_world_initialize(s_simulation_world_owner *watcher, void *definitions,
	s_simulation_distribution *distribution, c_simulation_world_state *world)
{
	// Simulation modes and world roles use different numbers for host and client.
	world->watcher = watcher;
	switch (g_current_game->simulation_mode)
	{
	case _simulation_local:
		world->role = _world_local;
		break;
	case _simulation_synchronous_authority:
		world->role = _world_synchronous_authority;
		break;
	case _simulation_synchronous_client:
		world->role = _world_synchronous_client;
		break;
	case _simulation_distributed_authority:
		world->role = _world_distributed_authority;
		break;
	case _simulation_distributed_client:
		world->role = _world_distributed_client;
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

	// Distributed games link the event queue and entity database to their dispatchers.
	if (simulation_world_distributes(world))
	{
		// The distribution starts with the slot table and event queue, stored as byte arrays.
		world->distribution = distribution;
		replication_table_initialize((s_replication_entity_table *)distribution->entity_table);
		event_queue_initialize((s_replication_event_queue *)world->distribution->event_queue,
			(s_replication_entity_table *)world->distribution->entity_table);
		entry_table_initialize(&world->distribution->entity_store, world, world->distribution, definitions);
		distribution_events_initialize(&world->distribution->events, world,
			(s_replication_event_queue *)world->distribution->event_queue, &world->distribution->entity_store,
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
	if (world->role == _world_synchronous_client)
	{
		world->block_count = 0;
		world->first_block = 0;
		world->last_block = 0;
		simulation_world_update_queue_clear(world);
	}

	// The watcher supplies the address and views. A caller changing roles can restore the old address.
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
