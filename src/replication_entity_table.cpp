// @flags /O2 /Gr
/* REPLICATION_ENTITY_TABLE.CPP: the table of replicated handles (1024 entries
   of 8 bytes, a 4-bit sequence in the handle's top bits) and the up to 15
   handle tables that send them */

#include "base_definitions.h"
#include "replication_entity_channel.h"
#include <string.h>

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

/* makes a chain of count handles (at most four): the first is the chain's
   head, each links the next */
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
			goto local_0;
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
local_0:
	return result;
}

// @retail 0x89660
void replication_table_release(s_handle_peers *peers, long handle)
{
	s_handle_peer *peer = &peers->peers[HANDLE_INDEX(handle)];
	peer->is_marked_for_deletion = true;
	peer->mask = 0;
	peers->owner->v10(handle);
	peers->owner->v12(handle);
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
	for (short j = 0; j < 15; j++)
	{
		if (peers->tables[j])
			peers->tables[j]->release_all_entities();
	}
	memset(peers->peers, 0, sizeof(peers->peers));
	peers->next_free = 0;
}

/* src/replication_entity_channel.cpp */
void replication_entity_queue_deletion(c_replication_entity_channel *self, long handle);

/* a handle changed: the owner and every table that sends it hear of it, and
   the owner releases it when no machine holds it */
// @retail 0x89500
void replication_table_update(s_handle_peers *peers, long handle)
{
	s_handle_peer *peer = &peers->peers[HANDLE_INDEX(handle)];
	peer->is_marked_for_deletion = true;
	peers->owner->v10(handle);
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
		peers->owner->v12(handle);
		peer->flags &= 0xfe;
	}
}

/* the same for a whole chain of handles */
// @retail 0x89570
void replication_table_update_chain(s_handle_peers *peers, long handle)
{
	s_handle_peer *head = &peers->peers[HANDLE_INDEX(handle)];
	long handles[4];
	long count = replication_table_get_chain(peers, handle, handles);
	long i;
	for (i = count - 1; i >= 0; i--)
	{
		peers->peers[HANDLE_INDEX(handles[i])].is_marked_for_deletion = true;
		peers->owner->v10(handles[i]);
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
			peers->owner->v12(handles[i]);
			peer->flags &= 0xfe;
		}
	}
}

/* marks a handle in every table that sends it (as the tables' own
   mark_entity_changed, inlined) */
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
	virtual bool slot13(long handle) = 0;
	virtual void slot14() = 0;
	virtual dword get_pending_mask(long handle) = 0;
};

// Makes the handles that another machine created its own when this one takes over, and renews all sequences.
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
					if (!((c_handle_owner_with_mask *)peers->owner)->slot13(handles[j]))
					{
						replication_table_update_chain(peers, handle);
						break;
					}
				}
			}
			else if (!(peer->flags & 16))
			{
				long handle = (peer->sequence << 28) | i;
				peer->flags |= 4;
				if (!((c_handle_owner_with_mask *)peers->owner)->slot13(handle))
					replication_table_update(peers, handle);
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
	((c_handle_owner_with_mask *)peers->owner)->slot14();
}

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
			dword mask = ((c_handle_owner_with_mask *)peers->owner)->get_pending_mask(handle);
			if (mask)
				peers->tables[index]->mark_entity_changed(handle, mask);
		}
	}
}

/* what the owner is given with each handle it is told of */
struct s_handle_creation
{
	dword data[4];
};

/* takes a chain of handles another machine created: the peers record them
   and the owner is told of each */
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
		peers->owner->v2(handles[i], values[i], others[i], 2, &blocks[i]);
}
