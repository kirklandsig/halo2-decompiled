// @flags /O2 /Gr
/* Up to 15 channels share 1024 eight-byte entity slots. A handle combines the slot index
   in its low ten bits with a four-bit sequence at the top to distinguish successive occupants. */

#include "base_definitions.h"
#include "replication_entity_channel.h"
#include <string.h>
#include "replication_entity_table.h"

#define HANDLE_INDEX(handle) ((handle) & 0x3ff)

// @retail 0x89d20
long replication_table_get_chain(s_handle_peers *peers, long handle, long *handles)
{
	long count;

	for (count = 0; handle != NONE; count++)
	{
		handles[count] = handle;
		handle = peers->peers[HANDLE_INDEX(handle)].next_entity_index;
	}
	return count;
}

// Copies the whole chain containing the handle and returns its length, or zero if no chain matches.
// @retail 0x89d50
long replication_table_find_in_chains(s_handle_peers *peers, long *handles, long handle)
{
	long i;
	s_handle_peer *peer;
	for (i = 0, peer = peers->peers; i < 1024; i++, peer++)
	{
		byte flags = peer->flags;
		if ((flags & 1) && (flags & 8))
		{
			long count = replication_table_get_chain(peers, (peer->sequence << 28) | i, handles);
			for (long j = 0; j < count; j++)
			{
				if (handles[j] == handle)
					return count;
			}
		}
	}
	return 0;
}

// Searches from the slot after the last allocation and wraps once. Returns NONE when the table is full.
// @retail 0x89c40
long replication_table_allocate(s_handle_peers *peers)
{
	long first = peers->next_free;
	long result = NONE;

	for (long i = first; i < 1024; i++)
	{
		if (!(peers->peers[i].flags & 1))
		{
			result = i;
			break;
		}
	}
	if (result == NONE)
	{
		for (long i = 0; i < peers->next_free; i++)
		{
			if (!(peers->peers[i].flags & 1))
			{
				result = i;
				break;
			}
		}
	}
	if (result != NONE)
	{
		peers->peers[result].flags = 1;
		peers->next_free = (result + 1) % 1024;
	}
	return result;
}

// Advances the slot sequence and queues the new local entity for creation on every attached channel.
// @retail 0x89cc0
long replication_table_create(s_handle_peers *peers, long index)
{
	peers->peers[index].flags |= 4;
	peers->peers[index].next_entity_index = NONE;
	byte sequence = (peers->peers[index].sequence + 1) % 16;
	peers->peers[index].sequence = sequence;
	long handle = (sequence << 28) | index;
	for (short i = 0; i < 15; i++)
	{
		if (peers->tables[i])
			replication_entity_set_state(peers->tables[i], handle, 1);
	}
	return handle;
}

/* Builds a chain of up to four handles from the tail back to the head.
   If allocation fails, the slots already reserved remain in use. */
// @retail 0x89470
bool replication_table_create_chain(s_handle_peers *peers, long count, long *handles)
{
	bool result = true;
	long indices[4];
	long i;

	for (i = 0; i < count; i++)
	{
		indices[i] = replication_table_allocate(peers);
		if (indices[i] == NONE)
		{
			result = false;
			goto finish_chain;
		}
	}
	for (i = count - 1; i >= 0; i--)
	{
		handles[i] = replication_table_create(peers, indices[i]);
		s_handle_peer *peer = &peers->peers[HANDLE_INDEX(handles[i])];
		if (i == 0)
			peer->flags |= 8;
		else
			peer->flags |= 0x10;
		peer->next_entity_index = i + 1 < count ? handles[i + 1] : NONE;
	}
finish_chain:
	return result;
}

// @retail 0x89660
void replication_table_release(s_handle_peers *peers, long handle)
{
	s_handle_peer *peer = &peers->peers[HANDLE_INDEX(handle)];
	peer->is_marked_for_deletion = true;
	peer->mask = 0;
	peers->owner->remove_from_game(handle);
	peers->owner->free_entry(handle);
	peer->flags &= 0xfe;
}

// @retail 0x89690
void replication_table_release_chain(s_handle_peers *peers, long count, const long *handles)
{
	long i;

	for (i = count - 1; i >= 0; i--)
	{
		s_handle_peer *peer = &peers->peers[HANDLE_INDEX(handles[i])];
		peer->flags &= 0xe7;
		peer->next_entity_index = NONE;
	}
	for (i = count - 1; i >= 0; i--)
		replication_table_release(peers, handles[i]);
}

// @retail 0x89430
void replication_table_reset(s_handle_peers *peers)
{
	for (short i = 0; i < 15; i++)
	{
		if (peers->tables[i])
			peers->tables[i]->release_all_entities();
	}
	memset(peers->peers, 0, sizeof(peers->peers));
	peers->next_free = 0;
}

// @retail 0x893c0
void replication_table_initialize(s_handle_peers *peers)
{
	peers->owner = 0;
	peers->table_mask = 0;
	for (long i = 0; i < 15; i++)
		peers->tables[i] = 0;
	// The second pass over the cleared table matches the original's code.
	for (short j = 0; j < 15; j++)
	{
		if (peers->tables[j])
			peers->tables[j]->release_all_entities();
	}
	memset(peers->peers, 0, sizeof(peers->peers));
	peers->next_free = 0;
}

/* Queues deletion on every attached channel. The owner can release the slot immediately
   if no channel needs to send the deletion. */
// @retail 0x89500
void replication_table_queue_deletion(s_handle_peers *peers, long handle)
{
	s_handle_peer *peer = &peers->peers[HANDLE_INDEX(handle)];
	peer->is_marked_for_deletion = true;
	peers->owner->remove_from_game(handle);
	if (peers->table_mask)
	{
		for (long i = 0; i < 15; i++)
		{
			if (peers->table_mask & (1 << i))
				replication_entity_queue_deletion(peers->tables[i], handle);
		}
	}
	if (peer->mask == 0)
	{
		peers->owner->free_entry(handle);
		peer->flags &= 0xfe;
	}
}

/* Queues deletions from tail to head. An empty head mask lets the whole chain be released at once. */
// @retail 0x89570
void replication_table_queue_deletion_chain(s_handle_peers *peers, long handle)
{
	s_handle_peer *head = &peers->peers[HANDLE_INDEX(handle)];
	long handles[4];
	long count = replication_table_get_chain(peers, handle, handles);
	long i;
	for (i = count - 1; i >= 0; i--)
	{
		peers->peers[HANDLE_INDEX(handles[i])].is_marked_for_deletion = true;
		peers->owner->remove_from_game(handles[i]);
	}
	if (peers->table_mask)
	{
		for (long table = 0; table < 15; table++)
		{
			if (peers->table_mask & (1 << table))
			{
				for (i = count - 1; i >= 0; i--)
					replication_entity_queue_deletion(peers->tables[table], handles[i]);
			}
		}
	}
	if (head->mask == 0)
	{
		for (i = count - 1; i >= 0; i--)
		{
			s_handle_peer *peer = &peers->peers[HANDLE_INDEX(handles[i])];
			peers->owner->free_entry(handles[i]);
			peer->flags &= 0xfe;
		}
	}
}

/* Marks fields on every channel. A known entity with no pending deletion counts as a new update
   if its old field mask is empty, even when the supplied mask is zero. */
// @retail 0x89710
void replication_table_mark(s_handle_peers *peers, long handle, dword mask)
{
	for (long i = 0; i < 15; i++)
	{
		c_replication_entity_channel *table = peers->tables[i];
		if (table)
		{
			long index = HANDLE_INDEX(handle);
			s_handle_entry *entry = &table->entries[index];
			if (entry->state == 3 && !((1 << table->shift) & table->table->peers[index].mask) && entry->dirty_fields == 0)
				table->pending_update_count++;
			entry->dirty_fields |= mask;
		}
	}
}

class c_handle_owner_with_mask : public c_handle_owner
{
public:
	virtual bool is_entity_valid(long handle) = 0;
	virtual void advance_identifiers() = 0;
	virtual dword get_initial_update_mask(long handle) = 0;
};

// Takes ownership of remote entities and queues rejected entities or chains for deletion.
// Advances the sequences of all occupied slots and their links together.
// @retail 0x89a20
void replication_table_take_ownership(s_handle_peers *peers)
{
	for (long i = 0; i < 1024; i++)
	{
		s_handle_peer *peer = &peers->peers[i];
		if ((peer->flags & 1) && !(peer->flags & 4))
		{
			if (peer->flags & 8)
			{
				long handle = (peer->sequence << 28) | i;
				long handles[4];
				long count = 0;
				for (long current = handle; current != NONE;
					current = peers->peers[HANDLE_INDEX(current)].next_entity_index)
					handles[count++] = current;
				for (long j = 0; j < count; j++)
				{
					peers->peers[HANDLE_INDEX(handles[j])].flags |= 4;
					if (!((c_handle_owner_with_mask *)peers->owner)->is_entity_valid(handles[j]))
					{
						replication_table_queue_deletion_chain(peers, handle);
						break;
					}
				}
			}
			else if (!(peer->flags & 16))
			{
				long handle = (peer->sequence << 28) | i;
				peer->flags |= 4;
				if (!((c_handle_owner_with_mask *)peers->owner)->is_entity_valid(handle))
					replication_table_queue_deletion(peers, handle);
			}
		}
	}
	for (long i = 0; i < 1024; i++)
	{
		s_handle_peer *peer = &peers->peers[i];
		if (peer->flags & 1)
		{
			peer->sequence = (peer->sequence + 1) % 16;
			long next = peer->next_entity_index;
			if (next != NONE)
			{
				byte sequence = ((long)((dword)next >> 28) + 1) % 16;
				peer->next_entity_index = (sequence << 28) | HANDLE_INDEX(next);
			}
		}
	}
	((c_handle_owner_with_mask *)peers->owner)->advance_identifiers();
}

// Queues existing local entities and their pending fields for a new sender, skipping pending deletions.
// @retail 0x898c0
void replication_table_attach_sender(s_handle_peers *peers, long index, c_replication_entity_channel *sender)
{
	peers->tables[index] = sender;
	peers->table_mask |= 1 << index;
	for (long i = 0; i < 1024; i++)
	{
		s_handle_peer *peer = &peers->peers[i];
		if ((peer->flags & 1) && (peer->flags & 4) && !(peer->flags & 2))
		{
			long handle = (peer->sequence << 28) | i;
			replication_entity_set_state(peers->tables[index], handle, 1);
			dword mask = ((c_handle_owner_with_mask *)peers->owner)->get_initial_update_mask(handle);
			if (mask)
				peers->tables[index]->mark_entity_changed(handle, mask);
		}
	}
}

/* Each chain member carries two payload items for creation data and state. */
struct s_handle_creation
{
	dword data[4];
};

/* Installs all links in the received chain before notifying the owner about individual members. */
// @retail 0x89950
void replication_table_add_chain(s_handle_peers *peers, long count, const long *handles, const long *values, const long *others, s_handle_creation *blocks)
{
	long i;
	for (i = 0; i < count; i++)
	{
		long handle = handles[i];
		s_handle_peer *peer = &peers->peers[HANDLE_INDEX(handle)];
		peer->flags = 1;
		peer->sequence = (byte)((dword)handle >> 28);
		peer->mask = 0;
		peer = &peers->peers[HANDLE_INDEX(handles[i])];
		if (i == 0)
			peer->flags |= 8;
		else
			peer->flags |= 0x10;
		peer->next_entity_index = i + 1 < count ? handles[i + 1] : NONE;
	}
	for (i = 0; i < count; i++)
		peers->owner->create(handles[i], values[i], others[i], 2, &blocks[i]);
}
