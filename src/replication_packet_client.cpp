#include "base_definitions.h"
#include "globals.h"
#include "replication_entity_channel.h"
#include "simulation_event_dispatch_and_controls.h"

// @flags /O2 /Gr

/* ---- class A: an aggregate of three child objects ---- */
struct c_child;

struct s_block_item
{
	c_child *object;
	long unknown04;
};

struct s_block
{
	byte unknown00[0x3c];
	long count;
	long unknown40;
	s_block_item items[7];
	long unknown7c;
};

struct c_child
{
	virtual void v0(long, long) {}
	virtual bool v1(c_child *, long *) { return false; }
	virtual void v2() {}
	virtual void v3() {}
	virtual void v4() {}
	virtual long v5(dword, void *, long, s_block *, long *) { return 0; }
	virtual void v6(s_block *) {}
	virtual void v7(void *) {}
	virtual void v8(long, long) {}
};

struct s_request
{
	byte unknown00[0xc];
	long type;
};

/* asks each child for its blocks (up to 256 in all), lets each child handle its own range unless the
   request is of type 4, then hands every block item back to the allocator */
// @retail 0x97d80
long c_replication_packet_client::v5(dword *source, s_request *request)
{
	s_block blocks[256];
	long starts[4];
	long error = 0;
	long total = 0;

	for (long i = 0; i < 3; i++)
	{
		c_child *child = ((c_child **)children)[i];
		starts[i] = total;
		if (child != 0 && error == 0)
		{
			long produced = 0;
			error = child->v5(*source, request, 256 - total, &blocks[total], &produced);
			total += produced;
		}
	}
	starts[3] = total;

	if (error == 0 && request->type != 4)
	{
		for (long i = 0; i < 3; i++)
		{
			c_child *object = ((c_child **)children)[i];
			for (long j = starts[i], end_block = starts[i + 1]; j < end_block; j++)
				object->v6(&blocks[j]);
		}
	}

	for (long k = 0; k < total; k++)
	{
		s_block *block = &blocks[k];
		for (long j = 0; j < block->count; j++)
		{
			if (block->items[j].object != 0)
			{
				c_child *object = block->items[j].object;
				long result;
				if (!g_network_heap.allocator->allocator->get_info(object, &result))
					result = NONE;
				allocator_globals_release(g_network_heap.allocator, object);
				block->items[j].object = 0;
			}
		}
	}

	return error;
}

// @retail 0x97f00
void c_replication_packet_client::v6(void *a)
{
	for (long i = 0; i < 3; i++)
	{
		c_child *child = (c_child *)children[i];
		if (child != 0)
			child->v7(a);
	}
}

// @retail 0x97f30
void c_replication_packet_client::v7(long a, long b)
{
	long local_0 = *(volatile long *)&a;
	for (long i = 0; i < 3; i++)
	{
		c_child *child = (c_child *)children[i];
		if (child != 0)
			child->v8(local_0, b);
	}
}

/* ---- class B: a handle table ---- */
// @retail 0x97f60
void replication_entity_channel_initialize(s_handle_peers *t, long a, c_replication_entity_channel *self)
{
	self->table = t;
	long local_0 = 1 << a;
	self->head = 0;
	self->shift = a;
	self->bit = local_0;
	self->node = 0;
	for (long i = 0; i < 1024; i++)
	{
		self->entries[i].handle = NONE;
		self->entries[i].dirty_fields = 0;
		self->entries[i].state = 0;
		self->entries[i].next_active_index = NONE;
		self->entries[i].last_send_time = 0;
		self->entries[i].was_creation_sent = 0;
	}
	self->first_active_index = NONE;
	self->pending_creation_count = 0;
	self->acknowledged_creation_count = 0;
	self->pending_deletion_count = 0;
	self->completed_deletion_count = 0;
	self->pending_update_count = 0;
	self->acknowledged_update_count = 0;
	self->can_send = 0;
	self->has_allocation_error = 0;
	self->is_initialized = 1;
}

// Settles all packets under way as lost and forgets every entity, freeing deleted ones nobody else waits for.
// @retail 0x97fe0
void c_replication_entity_channel::release_all_entities()
{
	while (head != 0)
		v8(head->handle, false);

	long local_0 = 0;
	s_handle_entry *entry = entries;
	for (long i = 0; i < 1024; i++, entry++)
	{
		if (entry->state != local_0)
		{
			long handle = entry->handle;
			s_handle_peer *item = &table->peers[handle & 0x3ff];
			word mask = item->mask;
			if (mask & (1 << shift))
			{
				item->mask = mask & ~(1 << shift);
				s_handle_peers *t = table;
				if (t->peers[handle & 0x3ff].mask == 0)
				{
					t->owner->v12(handle);
					byte *local_1 = &t->peers[handle & 0x3ff].flags;
					*local_1 &= 0xfe;
				}
			}
			entry->state = (short)local_0;
			entry->handle = NONE;
			entry->next_active_index = NONE;
			entry->was_creation_sent = (word)local_0;
		}
	}

	pending_creation_count = 0;
	acknowledged_creation_count = 0;
	pending_update_count = 0;
	acknowledged_update_count = 0;
	first_active_index = NONE;
}

// Adds the given parts of an entity to those that are still to be sent to the other machine.
// @retail 0x980d0
void c_replication_entity_channel::mark_entity_changed(long handle, dword mask)
{
	long index = handle & 0x3ff;
	s_handle_entry *entry = &entries[index];
	if (entry->state == 3)
	{
		if (!((1 << shift) & table->peers[index].mask) && entry->dirty_fields == 0)
			pending_update_count++;
	}
	entry->dirty_fields |= mask;
}

// @retail 0x98120
bool c_replication_entity_channel::v0()
{
	bool result = false;
	if (can_send)
		result = (pending_deletion_count != 0) | (pending_update_count != 0) | (pending_creation_count != 0);
	return result;
}
