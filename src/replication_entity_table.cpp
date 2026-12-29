// @flags /O2 /Gr
// Manages slots for entities that machines in a network game can share and the chains that link some of them.
// The channels of all other machines share this table. Its owner is the simulation entity database, which creates
// received entities, takes entities out of the game and frees their data.
// A handle combines the slot index with a sequence number, which the constants call the salt, so a reused slot
// can be distinguished from its previous occupant.
// Start at replication_table_create for a local entity and at replication_table_add_chain for a received chain
// (c_replication_entity_channel::apply_block puts a single received entity into its slot). When this machine becomes
// the host, replication_table_take_ownership makes the received entities its own.

#include "base_definitions.h"
#include "replication_entity_channel.h"
#include <string.h>
#include "replication_entity_table.h"

#define HANDLE_INDEX(handle) ((handle) & k_entity_index_mask)

// Copies the handles of a chain from the given member through the tail and returns their number.
// @retail 0x89d20
long replication_table_get_chain(s_replication_entity_table *entities, long handle, long *handles)
{
	long count;

	for (count = 0; handle != NONE; count++)
	{
		handles[count] = handle;
		handle = entities->slots[HANDLE_INDEX(handle)].next_entity_handle;
	}
	return count;
}

// Copies the whole chain containing the handle and returns its length. A miss returns zero
// but leaves the last chain examined in handles.
// @retail 0x89d50
long replication_table_find_in_chains(s_replication_entity_table *entities, long *handles, long handle)
{
	long i;
	s_replication_entity_slot *slot;
	for (i = 0, slot = entities->slots; i < k_entity_slot_count; i++, slot++)
	{
		byte flags = slot->flags;
		if ((flags & _replication_slot_used_flag) && (flags & _replication_slot_chain_head_flag))
		{
			long count = replication_table_get_chain(entities, (slot->sequence << k_entity_salt_shift) | i, handles);
			for (long j = 0; j < count; j++)
			{
				if (handles[j] == handle)
					return count;
			}
		}
	}
	return 0;
}

// Reserves a free slot and returns its index, or NONE when the table is full. The search starts at the slot after the
// last allocation and wraps once.
// @retail 0x89c40
long replication_table_allocate(s_replication_entity_table *entities)
{
	long first = entities->free_search_start;
	long result = NONE;

	for (long i = first; i < k_entity_slot_count; i++)
	{
		if (!(entities->slots[i].flags & _replication_slot_used_flag))
		{
			result = i;
			break;
		}
	}
	if (result == NONE)
	{
		for (long i = 0; i < entities->free_search_start; i++)
		{
			if (!(entities->slots[i].flags & _replication_slot_used_flag))
			{
				result = i;
				break;
			}
		}
	}
	if (result != NONE)
	{
		entities->slots[result].flags = _replication_slot_used_flag;
		entities->free_search_start = (result + 1) % k_entity_slot_count;
	}
	return result;
}

// Gives a reserved slot to a new local entity and returns its handle. Advances the slot's sequence and queues the
// creation on every attached channel.
// @retail 0x89cc0
long replication_table_create(s_replication_entity_table *entities, long slot_index)
{
	entities->slots[slot_index].flags |= _replication_slot_locally_owned_flag;
	entities->slots[slot_index].next_entity_handle = NONE;
	byte sequence = (entities->slots[slot_index].sequence + 1) % k_entity_salt_count;
	entities->slots[slot_index].sequence = sequence;
	long handle = (sequence << k_entity_salt_shift) | slot_index;
	for (short i = 0; i < k_replication_entity_channel_count; i++)
	{
		if (entities->channels[i])
			replication_entity_set_state(entities->channels[i], handle, _replication_entity_awaits_creation);
	}
	return handle;
}

/* Creates a chain of local entities and returns true if it reserves and links all the slots.
   It builds the chain from tail to head and puts the head at handles[0].
   If allocation fails, it returns false and the slots already reserved remain in use. */
// @retail 0x89470
bool replication_table_create_chain(s_replication_entity_table *entities, long count, long *handles)
{
	bool result = true;
	long indices[k_maximum_replication_chain_length];
	long i;

	for (i = 0; i < count; i++)
	{
		indices[i] = replication_table_allocate(entities);
		if (indices[i] == NONE)
		{
			result = false;
			goto finish_chain;
		}
	}
	for (i = count - 1; i >= 0; i--)
	{
		handles[i] = replication_table_create(entities, indices[i]);
		s_replication_entity_slot *slot = &entities->slots[HANDLE_INDEX(handles[i])];
		if (i == 0)
			slot->flags |= _replication_slot_chain_head_flag;
		else
			slot->flags |= _replication_slot_chain_member_flag;
		slot->next_entity_handle = i + 1 < count ? handles[i + 1] : NONE;
	}
finish_chain:
	return result;
}

// Removes a received entity from the game, frees its data and then makes its slot available again.
// @retail 0x89660
void replication_table_release(s_replication_entity_table *entities, long handle)
{
	s_replication_entity_slot *slot = &entities->slots[HANDLE_INDEX(handle)];
	slot->is_marked_for_deletion = true;
	slot->deletion_views = 0;
	entities->owner->remove_from_game(handle);
	entities->owner->free_entry(handle);
	slot->flags &= (byte)~_replication_slot_used_flag;
}

// Releases the members of a received chain, given from head to tail. All links are broken before the first member
// is released, and the tail goes first.
// @retail 0x89690
void replication_table_release_chain(s_replication_entity_table *entities, long count, const long *handles)
{
	long i;

	for (i = count - 1; i >= 0; i--)
	{
		s_replication_entity_slot *slot = &entities->slots[HANDLE_INDEX(handles[i])];
		slot->flags &= (byte)~(_replication_slot_chain_head_flag | _replication_slot_chain_member_flag);
		slot->next_entity_handle = NONE;
	}
	for (i = count - 1; i >= 0; i--)
		replication_table_release(entities, handles[i]);
}

// Empties the table before a game starts again. Each channel releases its entities. The owner and the channels stay
// attached.
// @retail 0x89430
void replication_table_reset(s_replication_entity_table *entities)
{
	for (short i = 0; i < k_replication_entity_channel_count; i++)
	{
		if (entities->channels[i])
			entities->channels[i]->release_all_entities();
	}
	memset(entities->slots, 0, sizeof(entities->slots));
	entities->free_search_start = 0;
}

// Starts an empty table without an owner or channels.
// @retail 0x893c0
void replication_table_initialize(s_replication_entity_table *entities)
{
	entities->owner = 0;
	entities->channel_mask = 0;
	for (long i = 0; i < k_replication_entity_channel_count; i++)
		entities->channels[i] = 0;
	// The second pass over the cleared table matches the original's code.
	for (short j = 0; j < k_replication_entity_channel_count; j++)
	{
		if (entities->channels[j])
			entities->channels[j]->release_all_entities();
	}
	memset(entities->slots, 0, sizeof(entities->slots));
	entities->free_search_start = 0;
}

/* Removes the entity from the game and queues deletion on every attached channel.
   Frees the slot immediately if no channel needs to send the deletion. */
// @retail 0x89500
void replication_table_queue_deletion(s_replication_entity_table *entities, long handle)
{
	s_replication_entity_slot *slot = &entities->slots[HANDLE_INDEX(handle)];
	slot->is_marked_for_deletion = true;
	entities->owner->remove_from_game(handle);
	if (entities->channel_mask)
	{
		for (long i = 0; i < k_replication_entity_channel_count; i++)
		{
			if (entities->channel_mask & (1 << i))
				replication_entity_queue_deletion(entities->channels[i], handle);
		}
	}
	if (slot->deletion_views == 0)
	{
		entities->owner->free_entry(handle);
		slot->flags &= (byte)~_replication_slot_used_flag;
	}
}

/* Removes the chain with this head from the game and queues deletions from tail to head on every attached channel.
   Frees the whole chain immediately if no channel needs to send the head's deletion. */
// @retail 0x89570
void replication_table_queue_deletion_chain(s_replication_entity_table *entities, long handle)
{
	s_replication_entity_slot *head = &entities->slots[HANDLE_INDEX(handle)];
	long handles[k_maximum_replication_chain_length];
	long count = replication_table_get_chain(entities, handle, handles);
	long i;
	for (i = count - 1; i >= 0; i--)
	{
		entities->slots[HANDLE_INDEX(handles[i])].is_marked_for_deletion = true;
		entities->owner->remove_from_game(handles[i]);
	}
	if (entities->channel_mask)
	{
		for (long channel = 0; channel < k_replication_entity_channel_count; channel++)
		{
			if (entities->channel_mask & (1 << channel))
			{
				for (i = count - 1; i >= 0; i--)
					replication_entity_queue_deletion(entities->channels[channel], handles[i]);
			}
		}
	}
	if (head->deletion_views == 0)
	{
		for (i = count - 1; i >= 0; i--)
		{
			s_replication_entity_slot *slot = &entities->slots[HANDLE_INDEX(handles[i])];
			entities->owner->free_entry(handles[i]);
			slot->flags &= (byte)~_replication_slot_used_flag;
		}
	}
}

/* Marks fields of an entity as changed on every channel. A known entity with no pending deletion counts as a new
   update if its old field mask is empty, even when the supplied mask is zero. */
// @retail 0x89710
void replication_table_mark(s_replication_entity_table *entities, long handle, dword dirty_fields)
{
	for (long i = 0; i < k_replication_entity_channel_count; i++)
	{
		c_replication_entity_channel *channel = entities->channels[i];
		if (channel)
		{
			long index = HANDLE_INDEX(handle);
			s_replication_channel_entity *entry = &channel->entries[index];
			if (entry->state == _replication_entity_known && !((1 << channel->view_index) & channel->table->slots[index].deletion_views) &&
				entry->dirty_fields == 0)
				channel->pending_update_count++;
			entry->dirty_fields |= dirty_fields;
		}
	}
}

// The table's owner with the three methods that only this table calls. They are the last three virtual methods of
// c_simulation_entity_database and follow the common owner methods.
class c_replication_entity_database_owner : public c_replication_entity_owner
{
public:
	virtual bool is_entity_valid(long handle) = 0;
	virtual void advance_identifiers() = 0;
	virtual dword get_initial_update_mask(long handle) = 0;
};

// Makes the entities of the old host local when this machine becomes the host. Queues the deletion of each entity
// that the simulation database does not accept, or of its whole chain.
// Advances the sequences of all occupied slots and their links together, so that handles from the old host no
// longer match.
// @retail 0x89a20
void replication_table_take_ownership(s_replication_entity_table *entities)
{
	for (long i = 0; i < k_entity_slot_count; i++)
	{
		s_replication_entity_slot *slot = &entities->slots[i];
		if ((slot->flags & _replication_slot_used_flag) && !(slot->flags & _replication_slot_locally_owned_flag))
		{
			if (slot->flags & _replication_slot_chain_head_flag)
			{
				long handle = (slot->sequence << k_entity_salt_shift) | i;
				long handles[k_maximum_replication_chain_length];
				// Collect the whole chain before a rejected member can trigger deletion.
				long count = 0;
				for (long current = handle; current != NONE;
					current = entities->slots[HANDLE_INDEX(current)].next_entity_handle)
					handles[count++] = current;
				for (long j = 0; j < count; j++)
				{
					entities->slots[HANDLE_INDEX(handles[j])].flags |= _replication_slot_locally_owned_flag;
					if (!((c_replication_entity_database_owner *)entities->owner)->is_entity_valid(handles[j]))
					{
						replication_table_queue_deletion_chain(entities, handle);
						break;
					}
				}
			}
			else if (!(slot->flags & _replication_slot_chain_member_flag))
			{
				long handle = (slot->sequence << k_entity_salt_shift) | i;
				slot->flags |= _replication_slot_locally_owned_flag;
				if (!((c_replication_entity_database_owner *)entities->owner)->is_entity_valid(handle))
					replication_table_queue_deletion(entities, handle);
			}
		}
	}

	// Keep the sequence in each surviving link in step with the slot it names.
	for (long i = 0; i < k_entity_slot_count; i++)
	{
		s_replication_entity_slot *slot = &entities->slots[i];
		if (slot->flags & _replication_slot_used_flag)
		{
			slot->sequence = (slot->sequence + 1) % k_entity_salt_count;
			long next_handle = slot->next_entity_handle;
			if (next_handle != NONE)
			{
				byte sequence = ((long)((dword)next_handle >> k_entity_salt_shift) + 1) % k_entity_salt_count;
				slot->next_entity_handle = (sequence << k_entity_salt_shift) | HANDLE_INDEX(next_handle);
			}
		}
	}
	((c_replication_entity_database_owner *)entities->owner)->advance_identifiers();
}

// Attaches a channel and queues the creation of all local entities on it, except those marked for deletion.
// The entity definition compares the current state with the state the receiver can build from creation data.
// It can request unchanged fields as well as changed ones for the initial update.
// @retail 0x898c0
void replication_table_attach_channel(s_replication_entity_table *entities, long channel_index, c_replication_entity_channel *channel)
{
	entities->channels[channel_index] = channel;
	entities->channel_mask |= 1 << channel_index;
	for (long i = 0; i < k_entity_slot_count; i++)
	{
		s_replication_entity_slot *slot = &entities->slots[i];
		if ((slot->flags & _replication_slot_used_flag) && (slot->flags & _replication_slot_locally_owned_flag) &&
			!(slot->flags & _replication_slot_marked_for_deletion_flag))
		{
			long handle = (slot->sequence << k_entity_salt_shift) | i;
			replication_entity_set_state(entities->channels[channel_index], handle, _replication_entity_awaits_creation);
			dword initial_fields = ((c_replication_entity_database_owner *)entities->owner)->get_initial_update_mask(handle);
			if (initial_fields)
				entities->channels[channel_index]->mark_entity_changed(handle, initial_fields);
		}
	}
}

/* Puts a received chain into its slots and has the owner create its members, which takes over their payloads. All
   links stand before the first member is created. */
// @retail 0x89950
void replication_table_add_chain(s_replication_entity_table *entities, long count, const long *handles,
	const long *entity_type_list, const long *update_masks,
	s_replication_entity_creation *creations)
{
	long i;
	for (i = 0; i < count; i++)
	{
		long handle = handles[i];
		s_replication_entity_slot *slot = &entities->slots[HANDLE_INDEX(handle)];
		slot->flags = _replication_slot_used_flag;
		slot->sequence = (byte)((dword)handle >> k_entity_salt_shift);
		slot->deletion_views = 0;
		// Reload the slot after the stores to preserve the original load order.
		slot = &entities->slots[HANDLE_INDEX(handles[i])];
		if (i == 0)
			slot->flags |= _replication_slot_chain_head_flag;
		else
			slot->flags |= _replication_slot_chain_member_flag;
		slot->next_entity_handle = i + 1 < count ? handles[i + 1] : NONE;
	}
	for (i = 0; i < count; i++)
		entities->owner->create(handles[i], entity_type_list[i], update_masks[i], k_items_per_creation, &creations[i]);
}
