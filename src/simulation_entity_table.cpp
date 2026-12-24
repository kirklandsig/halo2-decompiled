// @flags /O2 /arch:SSE /Gr
/* SIMULATION_ENTITY_TABLE.CPP: the simulation entity table (1024 entries of 0x20
   bytes, each owned by one of the entity definitions) and its interface to
   the replication code, the vtable at g_simulation_entity_stub_table (16 slots); also the link
   connection's own client's two packet slots (0x89340, 0x89390) and the
   world watcher's third slot (0x843e0), which sit in the tables on either
   side of it */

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

#define ENTRY_INDEX(identifier) ((identifier) & 0x3ff)

struct s_sender_tables;
void replication_table_reset(s_handle_peers *peers);
void replication_table_clear_senders(s_sender_tables *senders);

// @retail 0x68dc0
void simulation_world_reset_replication(c_simulation_world_state *world)
{
	world->is_catching_up = false;
	world->is_out_of_sync = false;
	world->save_sync_pending = false;
	if (world->state == 4 || world->state == 5)
	{
		replication_table_reset((s_handle_peers *)world->distribution->peers);
		replication_table_clear_senders((s_sender_tables *)world->distribution->event_senders);
		((c_entry_table *)&world->distribution->replicated_entries)->reset_entries();
		world->clear_actors();
	}
	if (world->state == 3)
		simulation_world_update_queue_clear(world);
}

void replication_table_mark(s_handle_peers *peers, long handle, dword mask);

// @retail 0x8a090
void entry_table_flush_updates(c_entry_table *table)
{
	// The table argument remains on the stack across the handler calls.
	c_entry_table *const *table_reference = &table;
	for (long i = 0; i < 1024; i++)
	{
		s_entry *entry = &table->entries[i];
		if (entry->identifier != NONE && entry->dirty_fields)
		{
			if (entry->has_game_entity)
			{
				c_entry_handler *handler = table->handlers->handlers[entry->handler_index];
				long mask = entry->dirty_fields;
				if (handler->load(entry, &mask, entry->state_size, entry->state) && mask)
					replication_table_mark((s_handle_peers *)table->distribution, entry->identifier, mask);
			}
			entry->dirty_fields = 0;
		}
	}
}

// @retail 0x843e0
bool c_lifecycle_watcher::slot2(long a, long b)
{
	return false;
}

// Asks the definition of an entity whether the entity is valid.
// @retail 0x8ad30
bool c_entry_table::is_entity_valid(dword identifier)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	c_entry_handler *handler = handlers->handlers[entry->handler_index];
	bool result = false;
	if (handler->is_valid(entry))
	{
		result = true;
	}
	return result;
}

// Gives every entity in use the next salt in its identifier and tells its definition.
// @retail 0x8ad70
void c_entry_table::advance_identifiers()
{
	for (long i = 0; i < 1024; i++)
	{
		s_entry *entry = &entries[i];
		if (entry->identifier != NONE)
		{
			c_entry_handler *handler = handlers->handlers[entry->handler_index];
			byte salt = (byte)(((long)(entry->identifier >> 28) + 1) % 16);
			entry->identifier = (entry->identifier & 0x3ff) | ((dword)salt << 28);
			handler->advance(entry);
		}
	}
}

// Gets the parts of the state of an entity that differ from what its creation data gives.
// @retail 0x8add0
dword c_entry_table::get_initial_update_mask(dword identifier)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	c_entry_handler *handler = handlers->handlers[entry->handler_index];
	dword result;
	long size = handler->get_state_size();
	byte buffer[1024];
	memset(buffer, 0, size);
	handler->save(entry->data_size, (long)entry->data, size, buffer);
	long bits = handler->get_bit_count();
	result = (1 << bits) - 1;
	if (!handler->load(entry, (long *)&result, size, buffer))
	{
		result = 0;
	}
	return result;
}

PRIVATE void free_block(void *block)
{
	long dummy;
	g_network_heap.allocator->allocator->get_info(block, &dummy);
	s_allocator_globals *globals = g_network_heap.allocator;
	g_network_heap.allocator->allocator->release(block, -1);
	if (block)
	{
		globals->count--;
	}
}

// Frees the creation data and state of an entity and empties its entry.
// @retail 0x8aed0
void c_entry_table::release_entity_blocks(dword identifier)
{
	/* both arms are the same code; retail still reads busy (a dead load) */
	if (busy)
	{
		s_entry *entry = &entries[ENTRY_INDEX(identifier)];
		if (entry->data)
		{
			free_block(entry->data);
			entry->data_size = 0;
			entry->data = 0;
		}
		if (entry->state)
		{
			free_block(entry->state);
			entry->state_size = 0;
			entry->state = 0;
		}
		entry->identifier = NONE;
		entry->handler_index = -1;
	}
	else
	{
		s_entry *entry = &entries[ENTRY_INDEX(identifier)];
		if (entry->data)
		{
			free_block(entry->data);
			entry->data_size = 0;
			entry->data = 0;
		}
		if (entry->state)
		{
			free_block(entry->state);
			entry->state_size = 0;
			entry->state = 0;
		}
		entry->identifier = NONE;
		entry->handler_index = -1;
	}
}

// Fills in the entry of a new entity with its definition, creation data and state.
// @retail 0x8ae80
void c_entry_table::fill_entry(dword identifier, long handler_index, long a, long b, long c, long d)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	entry->identifier = identifier;
	entry->handler_index = (short)handler_index;
	entry->has_game_entity = 0;
	entry->object_index = NONE;
	entry->dirty_fields = 0;
	entry->pending_event_count = 0;
	entry->data_size = a;
	entry->data = (void *)b;
	entry->state_size = c;
	entry->state = (void *)d;
}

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

#pragma optimize("g", off)
static __forceinline void *entity_creation_data_block_allocate(long arg_0, s_allocator_globals *arg_1)
{
 void *local_0 = arg_1->allocator->allocate(arg_0, 0, 0);
 if (!local_0)
 {
  arg_1->allocator->compact(0);
  local_0 = arg_1->allocator->allocate(arg_0, 0, 0);
 }
 if (local_0)
  arg_1->count++;
 return local_0;
}
#pragma optimize("", on)
// Allocates cleared creation data for an entity of the given definition, if that kind has any.
// @retail 0x8af70
bool c_entry_table::allocate_creation_data(long handler_index, long *size, void **data)
{
	void *block = 0;
	bool result = true;
	long block_size = handlers->handlers[handler_index]->get_data_size();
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
	*data = block;
	return result;
}

#pragma optimize("g", off)
static __forceinline void *entity_state_block_allocate(long arg_0, s_allocator_globals *arg_1)
{
 void *local_0 = arg_1->allocator->allocate(arg_0, 0, 0);
 if (!local_0)
 {
  arg_1->allocator->compact(0);
  local_0 = arg_1->allocator->allocate(arg_0, 0, 0);
 }
 if (local_0)
  arg_1->count++;
 return local_0;
}
#pragma optimize("", on)
// Allocates a cleared state block for an entity of the given definition.
// @retail 0x8b010
bool c_entry_table::allocate_state(long handler_index, long *size, void **data)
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
	*data = block;
	return result;
}

/* src/replication_event_channel.cpp: the allocation, out of line */
void *network_heap_allocate(long size);

/* src/simulation_relevance.cpp */
real simulation_entities_get_relevance(long count, long const *entity_indices, real maximum_distance,
	s_relevance_observers const *observers, bool *exact);
real simulation_entity_get_update_relevance(real *relevance_out, struct s_creation_request const *request, s_update_state const *state, long *period_out);

/* the creation weights of the entity types (globals.h) */
struct s_creation_weight_view
{
	real weight;
	real maximum_distance;
	real relevance_bounds[2];
	byte update[0x3c];
};

/* a link connection's own client as its two packet slots see it: the
   connection's two flags follow it (s_link_connection::own_client at +0x18,
   sent_to_all_clients at +0x1c, read_by_all_clients at +0x1d,
   include/link_connection.h) */
struct s_own_client_view
{
	void *vtable;
	bool sent_to_all_clients;
	bool read_by_all_clients;
};

// @retail 0x89340
bool c_link_connection_own_client::v4(long a, s_bitstream *stream, long c, long d)
{
	stream_write_bit(stream, ((s_own_client_view const *)this)->sent_to_all_clients);
	return false;
}

// @retail 0x89390
long c_link_connection_own_client::v5(dword *sequence, s_request *request)
{
	long result = 0;
	if (bitstream_read_flag((s_bitstream *)request) != ((s_own_client_view const *)this)->read_by_all_clients)
		result = 1;
	return result;
}

// @retail 0x8a5c0
bool c_entry_table::write_creation(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask)
{
	bool local_0 = true;
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	c_entry_handler *handler = handlers->handlers[entry->handler_index];
	*written_mask = 0;
	stream_write_checked(stream, entry->handler_index, 5);
	handler->v12(entry->data_size, entry->data, a, stream);
	dword mask = handler->get_update_mask();
	if (mask)
	{
		dword local_2 = mask & flags;
		stream_write_bit(stream, local_2 != 0);
		if (local_2)
		{
			if (!handler->v14(true, local_2, written_mask, entry->state_size, entry->state, a, stream, b) || *written_mask != local_2)
				{ local_0 = false; goto local_1; }
		}
	}
local_1:
	return local_0;
}

PRIVATE __forceinline void entity_received_block_free(s_allocator_globals *arg_0, void *arg_1)
{
 long local_1;
 arg_0->allocator->get_info(arg_1, &local_1);
 s_allocator_globals *local_0 = g_network_heap.allocator;
 local_0->allocator->release(arg_1, NONE);
 local_0->count--;
}
// @retail 0x8a6f0
long c_entry_table::read_creation(long a, long *handler_index_out, dword *mask_out, long b, long *count, s_update_block *blocks, s_bitstream *stream)
{
	long result = 3;
	long handler_index = bitstream_read_number(stream, 5);
	c_entry_handler *handler = handlers->handlers[handler_index];
	if (handler)
	{
		long data_size = handler->get_data_size();
		long state_size = handler->get_state_size();
		void *data = 0;
		void *state;
		if (data_size > 0)
		{
			data = network_heap_allocate(data_size);
			if (!data)
				result = 2;
		}
		state = handle_allocate(state_size);
		if (!state)
			result = 2;
		if ((!data_size || data) && state)
		{
			if (data_size > 0)
				memset(data, 0, data_size);
			if (handler->v13(data_size, data, stream) && handler->save(data_size, (long)data, state_size, state))
			{
				dword mask = handler->get_update_mask();
				result = 0;
				if (!mask || !bitstream_read_flag(stream) || (handler->v15(true, (dword *)&result, state_size, state, stream) && !(result & ~mask)))
				{
					*handler_index_out = handler_index;
					*mask_out = result;
					blocks[*count].type = 0xc;
					blocks[*count].size = (short)data_size;
					blocks[*count].block = data;
					blocks[*count + 1].type = 0xd;
					blocks[*count + 1].size = (short)state_size;
					blocks[*count + 1].block = state;
					*count += 2;
					return 0;
				}
			}
			result = 3;
		}
		if (data)
			entity_received_block_free(g_network_heap.allocator, data);
		if (state)
			entity_received_block_free(g_network_heap.allocator, state);
		return result;
	}
	return 3;
}

// @retail 0x8a920
void c_entry_table::create(dword identifier, long handler_index, long a, long count, s_update_block *blocks)
{
	long data_size = blocks[0].size;
	void *data = blocks[0].block;
	long state_size = blocks[1].size;
	void *state = blocks[1].block;
	memset(blocks, 0, count * sizeof(s_update_block));
	c_entry_handler *handler = handlers->handlers[handler_index];
	fill_entry(identifier, handler_index, data_size, (long)data, state_size, (long)state);
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	entry->has_game_entity = handler->v22(entry, entry->data_size, entry->data, a, entry->state_size, entry->state) != false;
}

// @retail 0x8a460
void c_entry_table::creation_relevance(dword identifier, dword flags, s_update_observers const *observers, real *relevance, long *bits)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	c_entry_handler *handler = handlers->handlers[entry->handler_index];
	if ((observers->none && !handler->v6(entry)) || !handler->v8(entry, observers))
	{
		*relevance = 0.0f;
		*bits = 0;
	}
	else
	{
		s_creation_weight_view const *weight = (s_creation_weight_view const *)&g_network_configuration.creation_weights[entry->handler_index];
		real value;
		real local_0;
		if (weight->weight > 0.0f)
		{
			value = weight->weight;
		}
		else
		{
			local_0 = weight->relevance_bounds[1] - weight->relevance_bounds[0];
			value = simulation_entities_get_relevance(1, (long const *)&entry->identifier, weight->maximum_distance, (s_relevance_observers const *)observers, 0);
			value = local_0 * value + weight->relevance_bounds[0];
		}
		*relevance = value;
		handler->v9(entry, observers, bits);
		dword mask = handler->get_update_mask();
		if (mask)
		{
			(*bits)++;
			s_update_state state;
			state.flags = mask & flags;
			state.time = 0;
			state.observers = (s_relevance_observers const *)observers;
			long update_bits;
			handler->v11(entry, &state, &update_bits);
			*bits += update_bits;
		}
	}
}

// @retail 0x8a580
void c_entry_table::v9(dword identifier, long a, long b, long c)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	handlers->handlers[entry->handler_index]->v10(entry, a, b, c);
}

// @retail 0x8aa50
bool c_entry_table::write_update(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	c_entry_handler *handler = handlers->handlers[entry->handler_index];
	*written_mask = 0;
	if (handler->v14(false, flags, written_mask, entry->state_size, entry->state, a, stream, b) && *written_mask != 0)
		return true;
	return false;
}

/* src/simulation_objects.cpp */
struct s_simulation_entity_table;
struct s_simulation_entity;
s_simulation_entity *simulation_entity_try_get(s_simulation_entity_table *table, long entity_index);

// @retail 0x8aac0
long c_entry_table::read_update(dword identifier, long *size_out, long a, long *count, s_update_block *blocks, s_bitstream *stream)
{
	long result = 3;
	s_entry *entry = 0;
	if (identifier != NONE)
		entry = entries[ENTRY_INDEX(identifier)].identifier == identifier ? &entries[ENTRY_INDEX(identifier)] : 0;
	if (entry)
	{
		c_entry_handler *handler = handlers->handlers[entry->handler_index];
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
			bool success = false;
			if (stream->mode == 4)
			{
				memset(state, 0, entry->state_size);
				if (handler->save(entry->data_size, (long)entry->data, entry->state_size, state))
					success = true;
			}
			else
			{
				memcpy(state, entry->state, entry->state_size);
				success = true;
			}
			if (success)
			{
				long read_size = 0;
				if (handler->v15(false, (dword *)&read_size, entry->state_size, state, stream))
				{
					*size_out = read_size;
					blocks[*count].type = 0xd;
					blocks[*count].size = (short)entry->state_size;
					blocks[*count].block = state;
					(*count)++;
					result = 0;
				}
				else
					success = false;
			}
			if (!success)
			{
				result = 3;
				entity_received_block_free(g_network_heap.allocator, state);
			}
		}
	}
	else
	{
		result = 3;
	}
	return result;
}

// @retail 0x8ac40
void c_entry_table::apply_update(dword identifier, long a, long b, s_update_source const *source)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	c_entry_handler *handler = handlers->handlers[entry->handler_index];
	memcpy(entry->state, source->state, entry->state_size);
	handler->v23(entry, a, entry->state_size, entry->state);
}

// @retail 0x8a9c0
void c_entry_table::update_relevance(dword identifier, dword flags, long time, s_update_observers const *observers, real *relevance, long *bits)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	c_entry_handler *handler = handlers->handlers[entry->handler_index];
	if (observers->none)
	{
		*relevance = 0.0f;
		*bits = 0;
	}
	else
	{
		s_update_state state;
		state.flags = flags;
		state.time = time;
		state.observers = (s_relevance_observers const *)observers;
		handler->v11(entry, &state, bits);
		*relevance = simulation_entity_get_update_relevance(0, (struct s_creation_request const *)entry, &state, 0);
	}
}

// @retail 0x8aca0
void c_entry_table::deletion_relevance(dword identifier, long a, real *relevance)
{
	if (entries[ENTRY_INDEX(identifier)].pending_event_count > 0)
		*relevance = 0.0f;
	else
		*relevance = 0.85f;
}

// @retail 0x8ace0
void c_entry_table::v15(dword identifier)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	if (entry->has_game_entity)
	{
		handlers->handlers[entry->handler_index]->v24(entry);
		entry->has_game_entity = 0;
		entry->dirty_fields = 0;
	}
}

// @retail 0x8ad20
void c_entry_table::v17(dword identifier)
{
	release_entity_blocks(identifier);
}

// Frees every entity of the table, or marks all entries empty when the table is new.
// @retail 0x8a030
void c_entry_table::reset_entries()
{
	busy = true;
	if (!initialized)
		memset(entries, 0, sizeof(entries));
	for (long i = 0; i < 1024; i++)
	{
		s_entry *entry = &entries[i];
		if (initialized)
		{
			if (entry->identifier != NONE)
				release_entity_blocks(entry->identifier);
		}
		else
		{
			entry->identifier = NONE;
			entry->handler_index = -1;
		}
	}
	busy = false;
}

// Fills the creation data and state of a new entity from the game and marks all of it to be sent.
// @retail 0x8a400
void c_entry_table::capture_from_game(dword identifier)
{
	s_entry *entry = &entries[ENTRY_INDEX(identifier)];
	c_entry_handler *handler = handlers->handlers[entry->handler_index];
	handler->v18(entry, entry->data_size, entry->data);
	handler->save(entry->data_size, (long)entry->data, entry->state_size, entry->state);
	entry->has_game_entity = true;
	entry->dirty_fields = (1 << handler->get_bit_count()) - 1;
}

/* src/replication_entity_table.cpp */
long replication_table_allocate(s_handle_peers *peers);
long replication_table_create(s_handle_peers *peers, long index);
bool replication_table_create_chain(s_handle_peers *peers, long count, long *handles);

/* frees a block the way the failed creations do */
static __forceinline void discard_block(s_allocator_globals *arg_0, void *block)
{
	long local_0;
	if (!arg_0->allocator->get_info(block, &local_0))
		local_0 = NONE;
	s_allocator_globals *globals = g_network_heap.allocator;
	globals->allocator->release(block, NONE);
	globals->count--;
}

/* makes a new entity of a handler, with its data and state; the identifier,
   or NONE */
PRIVATE __forceinline void entity_new_block_free(s_allocator_globals *arg_0, void *arg_1, long *arg_2)
{
 arg_0->allocator->get_info(arg_1, arg_2);
 s_allocator_globals *local_0 = g_network_heap.allocator;
 local_0->allocator->release(arg_1, NONE);
 local_0->count--;
}
// @retail 0x8a110
long entity_table_new_entity(c_entry_table *table, long handler_index)
{
	c_entry_table *local_2 = table;
	long local_1 = *(volatile long *)&handler_index;
	long result = NONE;
	c_entry_table *const *local_0 = &table;
	long data_size;
	void *data = 0;
	long state_size;
	void *state = 0;

	if (local_2->allocate_creation_data(local_1, &data_size, &data) && local_2->allocate_state(local_1, &state_size, &state))
	{
		s_handle_peers *peers = (s_handle_peers *)local_2->distribution;
		long identifier = NONE;
		long index = replication_table_allocate(peers);
		if (index != NONE)
			identifier = replication_table_create(peers, index);
		result = identifier;
		if (identifier != NONE)
		{
			local_2->fill_entry(identifier, handler_index, data_size, (long)data, state_size, (long)state);
			goto local_3;
		}
	}
	if (data)
		entity_new_block_free(g_network_heap.allocator, data, &handler_index);
	if (state)
		entity_new_block_free(g_network_heap.allocator, state, &handler_index);
local_3:
	return result;
}

/* makes count (at most four) new entities, chained, of the given handlers */
// @retail 0x8a210
bool entity_table_new_entities(long *identifiers, c_entry_table *table, long count, long const *handler_indices)
{
	void *datas[4];
	void *states[4];
	long field_34[4];
	long state_sizes[4];
	bool result = true;
	long i;

	memset(field_34, 0, sizeof(field_34));
	memset(datas, 0, sizeof(datas));
	memset(state_sizes, 0, sizeof(state_sizes));
	memset(states, 0, sizeof(states));

	for (i = 0; i < count; i++)
	{
		if (!table->allocate_creation_data(handler_indices[i], &field_34[i], &datas[i]) ||
			!table->allocate_state(handler_indices[i], &state_sizes[i], &states[i]))
		{
			result = false;
			break;
		}
	}
	if (result && !replication_table_create_chain((s_handle_peers *)table->distribution, count, identifiers))
		result = false;
	if (result)
	{
		for (i = 0; i < count; i++)
			table->fill_entry(identifiers[i], handler_indices[i], field_34[i], (long)datas[i], state_sizes[i], (long)states[i]);
	}
	else
	{
		for (i = 0; i < count; i++)
		{
			if (datas[i])
				discard_block(g_network_heap.allocator, datas[i]);
			if (states[i])
				discard_block(g_network_heap.allocator, states[i]);
		}
	}
	return result;
}

void replication_table_initialize(s_handle_peers *peers);
void world_set_substate(c_simulation_world_state *world, long substate);

struct s_distribution_sender_setup
{
 s_handle_peers *peers;
 void *owner;
 dword mask;
 void *senders[15];
 long count;
 void *head;
};

struct s_distribution_event_setup
{
 void *vtable;
 bool initialized;
 byte unknown05[3];
 c_simulation_world_state *world;
 s_distribution_sender_setup *senders;
 void *definitions;
 c_entry_table *entities;
};

/* whether the world replicates entities through a distribution (states 4 and 5) */
inline bool simulation_world_distributes(c_simulation_world_state const *world)
{
 return world->state == 4 || world->state == 5;
}

/* the sender tables of a distribution, empty and bound to its handle peers */
inline void distribution_senders_initialize(s_distribution_sender_setup *senders, s_handle_peers *peers)
{
 senders->peers = peers;
 senders->owner = 0;
 senders->mask = 0;
 memset(senders->senders, 0, sizeof(senders->senders));
 senders->count = 0;
 senders->head = 0;
}

/* binds the entity table to its world and handlers and resets its entries */
inline void entry_table_initialize(c_entry_table *table, c_simulation_world_state *world, s_simulation_distribution *distribution,
 void *definitions)
{
 table->busy = false;
 table->world = (long)world;
 table->distribution = (long)distribution;
 *(void **)&table->handlers = definitions;
 ((s_handle_peers *)distribution->peers)->owner = (c_handle_owner *)table;
 table->reset_entries();
 table->initialized = true;
}

inline void distribution_events_initialize(s_distribution_event_setup *events, c_simulation_world_state *world,
 s_distribution_sender_setup *senders, c_entry_table *entities, void *definitions)
{
 events->definitions = definitions;
 events->world = world;
 events->senders = senders;
 events->entities = entities;
 senders->owner = events;
 events->initialized = true;
}

// Sets up the world for the game mode, with entity and event tables if it has any, not yet connected.
// @retail 0x68c00
void simulation_world_initialize(s_simulation_world_owner *owner, void *definitions,
 s_simulation_distribution *distribution, c_simulation_world_state *world)
{
 world->owner = owner;
 switch (g_current_game_options->mode)
 {
 case 1: world->state = 1; break;
 case 3: world->state = 2; break;
 case 2: world->state = 3; break;
 case 5: world->state = 4; break;
 case 4: world->state = 5; break;
 default: __assume(0);
 }
 world->connection_state = 0;
 world->can_run_ticks = false;
 world->is_catching_up = false;
 world->can_create_views = false;
 world->is_out_of_sync = false;
 world->expected_tick_sequence = 0;
 world->save_sync_pending = false;
 world->failed_join_count = 0;
 world->recovery_start_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
 world->next_state_id = 0;
 if (simulation_world_distributes(world))
 {
  world->distribution = distribution;
  replication_table_initialize((s_handle_peers *)distribution->peers);
  distribution_senders_initialize((s_distribution_sender_setup *)world->distribution->event_senders,
   (s_handle_peers *)world->distribution->peers);
  entry_table_initialize((c_entry_table *)&world->distribution->replicated_entries, world, world->distribution, definitions);
  distribution_events_initialize((s_distribution_event_setup *)((byte *)world->distribution + 0xa0ac), world,
   (s_distribution_sender_setup *)world->distribution->event_senders, (c_entry_table *)&world->distribution->replicated_entries,
   definitions);
 }
 else
 {
  world->is_join_state_prepared = false;
  world->buffer_size = NONE;
  world->buffer = 0;
  *(long *)world->last_send_failure_time = NONE;
 }
 if (world->state == 3)
 {
  world->block_count = 0;
  world->first_block = 0;
  world->last_block = 0;
  simulation_world_update_queue_clear(world);
 }
 world->view_count = 0;
 memset(world->views, 0, sizeof(world->views));
 *(long *)((byte *)world + 0x14) = NONE;
 world->has_local_address = false;
 if (world->connection_state != 2)
 {
  world_set_substate(world, 2);
  world->connection_state_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
 }
}
