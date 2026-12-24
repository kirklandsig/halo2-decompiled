// @flags /O2 /Gr
/* Each memory stage reserves space for connections, streams, simulation views and the network
   heap from the top of physical memory. The observer can rebuild its connections once the
   pools and heap are ready. The stage calls network_memory_dispose when it ends. */

#include "base_definitions.h"
#include "globals.h"
#include "physical_memory_stages.h"
#include "link_connection.h"
#include "data_array.h"
#include "simulation_entity_table.h"
#include "simulation_event_dispatch_and_controls.h"
#include "network_streams.h"
#include "session_channel_observer.h"
#include "ring_buffer_and_page_heap.h"
#include "network_lifecycle.h"
#include <new>
#include <string.h>

/* During cleanup the game only needs the two virtual table pointers and each pool's validity flag. */
struct s_simulation_distribution_dispatchers
{
	byte unknown00[0x2098];
	void *vtable2098;
	byte unknown209c[0xa0ac - 0x209c];
	void *vtable_a0ac;
};

struct s_flagged
{
	byte unknown00[0x29];
	bool field29;
};

extern s_simulation_distribution_dispatchers *g_simulation_distribution;
extern s_flagged *g_simulation_distributed_views;
extern s_flagged *g_simulation_views;
extern void *g_network_heap_memory;
extern long g_simulation_view_capacity;
extern byte g_simulation_distribution_available;
extern long g_network_memory_size;
extern long g_network_memory_start;
extern long g_network_memory_end;

/* The stage selects the size in bytes of the page heap at g_network_heap_memory. */
long g_network_heap_size;

/* The allocator groups requests into small buckets from 4 to 960 bytes and large buckets
   from 1 to 64 KB. A row of zeros ends each table. */
dword g_network_heap_small_bucket_table[0x80] =
{
	4, 0, 0x20, 0x200, 8, 0, 0x20, 0x200,
	12, 0, 0x40, 0x200, 0x10, 0, 0x40, 0x200,
	0x14, 0, 0x40, 0x200, 0x18, 0, 0x200, 0x200,
	0x1c, 0, 0x200, 0x200, 0x20, 0, 0x200, 0x200,
	0x28, 0, 0x200, 0x200, 0x30, 0, 0x200, 0x200,
	0x38, 0, 0x200, 0x200, 0x40, 0, 0x400, 0x400,
	0x50, 0, 0x400, 0x400, 0x60, 0, 0x400, 0x400,
	0x70, 0, 0x400, 0x400, 0x80, 0, 0x800, 0x800,
	0xa0, 0, 0x800, 0x800, 0xc0, 0, 0x800, 0x800,
	0xe0, 0, 0x800, 0x800, 0x100, 0, 0x1000, 0x1000,
	0x140, 0, 0x1000, 0x1000, 0x180, 0, 0x1000, 0x1000,
	0x1c0, 0, 0x1000, 0x1000, 0x200, 0, 0x1000, 0x1000,
	0x240, 0, 0x2000, 0x2000, 0x280, 0, 0x1000, 0x1000,
	0x2c0, 0, 0x1000, 0x1000, 0x300, 0, 0x1000, 0x1000,
	0x340, 0, 0x2000, 0x2000, 0x380, 0, 0x2000, 0x2000,
	0x3c0, 0, 0x1000, 0x1000, 0, 0, 0, 0
};
dword g_network_heap_large_bucket_table[0x44] =
{
	0x400, 0, 0x2000, 0x2000, 0x800, 0, 0x2000, 0x2000,
	0xc00, 0, 0x2000, 0x2000, 0x1000, 0, 0x10000, 0x10000,
	0x1400, 0, 0x10000, 0x10000, 0x1800, 0, 0x10000, 0x10000,
	0x1c00, 0, 0x10000, 0x10000, 0x2000, 0, 0x10000, 0x10000,
	0x2400, 0, 0x10000, 0x10000, 0x2800, 0, 0x10000, 0x10000,
	0x3000, 0, 0x10000, 0x10000, 0x4000, 0, 0x10000, 0x10000,
	0x5400, 0, 0x10000, 0x10000, 0x8000, 0, 0x10000, 0x10000,
	0x10000, 0, 0x10000, 0x10000, 0x10000, 0, 0x10000, 0x10000,
	0, 0, 0, 0
};
dword g_network_heap_bucket_scale_table[4] = { 1, 4, 16, 64 };

struct s_network_observer;
void network_observer_recreate_connections(s_network_observer *observer);

/* Each stream tracks a range of sequence numbers. The window is empty until the stream opens. */
static __forceinline void stream_window_construct(s_sequence_window *window, long capacity)
{
	window->head = 0;
	window->count = 0;
	window->valid = false;
	window->capacity = capacity;
}

/* A reliable stream occupies 0x97c bytes and uses the virtual table at 0x450dd8.
   Its send and acknowledgement windows each cover 128 packet sequence numbers. */
class c_reliable_stream_storage : public c_network_reliable_stream
{
public:
	__forceinline c_reliable_stream_storage()
	{
		m_acknowledgement_window.size = 0x80;
		stream_window_construct(&m_acknowledgement_window, 0x80);
		m_message_window.size = 0x80;
		stream_window_construct(&m_message_window, 0x80);
		m_active = false;
		m_owner = 0;
	}
};

/* An unreliable stream occupies 0x2850 bytes and uses the virtual table at 0x450db8.
   It tracks up to 512 outgoing and 512 incoming fragments in separate windows. */
class c_unreliable_stream_storage : public c_network_unreliable_stream
{
public:
	__forceinline c_unreliable_stream_storage()
	{
		m_message_window.size = 0x200;
		stream_window_construct(&m_message_window, 0x200);
		m_fragment_window.size = 0x200;
		stream_window_construct(&m_fragment_window, 0x200);
		m_active = false;
		m_owner = 0;
		codec_table = 0;
	}
};

/* The 0xa0c4-byte block at g_simulation_distribution holds both the entity table and the
   event dispatcher. Their constructors leave them unbound until the simulation starts. */
class c_entity_table_storage : public c_entry_table
{
public:
	__forceinline c_entity_table_storage()
	{
		initialized = false;
		world = 0;
		distribution = 0;
		handlers = 0;
	}
};

class c_event_dispatcher_storage : public c_simulation_event_dispatcher
{
public:
	__forceinline c_event_dispatcher_storage()
	{
		world_binding[0] = 0;
		*(long *)&world_binding[4] = 0;
		*(long *)&world_binding[8] = 0;
		handlers = 0;
		datums = 0;
	}
};

struct s_simulation_distribution_storage
{
	byte unknown00[0x2098];
	c_entity_table_storage first;
	c_event_dispatcher_storage second;
};

class c_paged_heap_allocator
{
public:
	c_paged_heap_allocator(void *small_buckets, void *large_buckets, long a3, long a4, long a5, long a6, void *bucket_scales, void *heap, long a9, long a10, long a11, long a12, long a13);
	virtual void v0() {}

	byte unknown04[0x30];
};

/* The network allocator draws pages from the stage's heap and uses the virtual table at 0x454980. */
class c_network_page_allocator : public c_paged_heap_allocator
{
public:
	virtual void v0() {}

	__forceinline c_network_page_allocator(void *heap) :
		c_paged_heap_allocator(g_network_heap_small_bucket_table, g_network_heap_large_bucket_table, 0x800, 0, 0x400, 0x100000, g_network_heap_bucket_scale_table, heap, 1, 0, 4, 0x400, 0)
	{
	}
};

/* The first fields match s_allocator_globals at g_network_heap.allocator. The page heap
   tracks pages in use in the final field, separately from the count of live allocations. */
struct s_allocator_holder
{
	c_network_page_allocator *allocator;
	long count;
	byte unknown08;
	long blocks;

	__forceinline s_allocator_holder(void *memory, long size)
	{
		allocator = new c_network_page_allocator(new (memory) c_page_heap(size, &blocks));
		count = 0;
		unknown08 = 0;
	}
};

/* The records and their allocation bitmap follow the pool header, as in
   record_pool_initialize_in_place. The caller then performs the steps of record_pool_activate. */
static __forceinline void network_data_array_new(s_record_pool *data, const char *name, long maximum_count, long size, c_data_allocator *allocator)
{
	byte *elements = (byte *)data + sizeof(s_record_pool);

	memset(data, 0, sizeof(s_record_pool));
	strncpy(data->name, name, 0x20);
	data->uses_external_storage = 1;
	data->is_disconnected = 1;
	data->name[0x1f] = 0;
	data->maximum_count = maximum_count;
	data->size = size;
	data->alignment_bits = 0;
	data->data = 0;
	data->signature = DATA_ARRAY_SIGNATURE;
	data->valid = 0;
	data->bitmap = (dword *)(elements + maximum_count * size);
	data->allocator = allocator;
	data->uses_external_storage = 0;
	data->is_disconnected = 0;
	data->data = elements;
	memset(data->bitmap, 0, ((maximum_count + 31) >> 5) * 4);
}

// The bounds run from the lowest address to just past the highest block. The total counts
// requested bytes and excludes the padding that rounds each allocation up to whole pages.
static __forceinline void network_memory_track(void *block, long size)
{
	dword end = (dword)block + size;

	if (!g_network_memory_size)
	{
		g_network_memory_start = (long)block;
		g_network_memory_end = end;
	}
	else
	{
		if ((dword)g_network_memory_start > (dword)block)
		{
			g_network_memory_start = (long)block;
		}
		if ((dword)g_network_memory_end <= end)
		{
			g_network_memory_end = end;
		}
	}
	g_network_memory_size += size;
}

// Stage 1 supports 15 connections with simulation replication. Stages 2 through 5 reserve
// one connection and one simulation view without the extra tables and views for replication.
// @retail 0x81780
void __stdcall network_memory_initialize(long stage)
{
	long size;
	long i;

	if (stage <= 1)
	{
		g_simulation_view_capacity = g_link_connection_capacity = 15;
		g_network_heap_size = g_network_configuration.distributed_heap_size;
		g_simulation_distribution_available = 1;
	}
	else
	{
		g_network_heap_size = g_network_configuration.single_connection_heap_size;
		g_simulation_view_capacity = g_link_connection_capacity = 1;
		g_simulation_distribution_available = 0;
	}
	size = g_link_connection_capacity * sizeof(s_link_connection);
	g_link_connections = physical_memory_malloc_fixed(size, PAGE_READWRITE);
	network_memory_track(g_link_connections, size);
	// The separate byte offset and repeated loop test match the original code.
	i = 0;
	if (i < g_link_connection_capacity)
	{
		long offset = 0;
		while (i < g_link_connection_capacity)
		{
			new ((s_link_connection *)((byte *)g_link_connections + offset)) s_link_connection;
			i++;
			offset += sizeof(s_link_connection);
		}
	}

	size = g_link_connection_capacity * sizeof(c_reliable_stream_storage);
	g_network_reliable_streams = physical_memory_malloc_fixed(size, PAGE_READWRITE);
	network_memory_track(g_network_reliable_streams, size);
	for (i = 0; i < g_link_connection_capacity; i++)
	{
		new ((c_reliable_stream_storage *)g_network_reliable_streams + i) c_reliable_stream_storage;
	}

	size = g_link_connection_capacity * sizeof(c_unreliable_stream_storage);
	g_network_unreliable_streams = physical_memory_malloc_fixed(size, PAGE_READWRITE);
	network_memory_track(g_network_unreliable_streams, size);
	for (i = 0; i < g_link_connection_capacity; i++)
	{
		new ((c_unreliable_stream_storage *)g_network_unreliable_streams + i) c_unreliable_stream_storage;
	}

	size = sizeof(s_record_pool) + g_simulation_view_capacity * 0xb4 + ((g_simulation_view_capacity + 31) >> 5) * 4;
	g_simulation_views = (s_flagged *)physical_memory_malloc_fixed(size, PAGE_READWRITE);
	network_memory_track(g_simulation_views, size);
	network_data_array_new((s_record_pool *)g_simulation_views, "simulation view", g_simulation_view_capacity, 0xb4, g_memory_noop_allocator);
	((s_record_pool *)g_simulation_views)->valid = 1;
	record_pool_release_all((s_record_pool *)g_simulation_views);

	if (g_simulation_distribution_available)
	{
		g_simulation_distribution = (s_simulation_distribution_dispatchers *)physical_memory_malloc_fixed(sizeof(s_simulation_distribution_storage), PAGE_READWRITE);
		network_memory_track(g_simulation_distribution, sizeof(s_simulation_distribution_storage));
		new (g_simulation_distribution) s_simulation_distribution_storage;

		size = sizeof(s_record_pool) + g_simulation_view_capacity * 0xad30 + ((g_simulation_view_capacity + 31) >> 5) * 4;
		g_simulation_distributed_views = (s_flagged *)physical_memory_malloc_fixed(size, PAGE_READWRITE);
		network_memory_track(g_simulation_distributed_views, size);
		network_data_array_new((s_record_pool *)g_simulation_distributed_views, "simulation distributed view", g_simulation_view_capacity, 0xad30, g_memory_noop_allocator);
		((s_record_pool *)g_simulation_distributed_views)->valid = 1;
		record_pool_release_all((s_record_pool *)g_simulation_distributed_views);
	}

	g_network_heap_memory = physical_memory_malloc_fixed(g_network_heap_size, PAGE_READWRITE);
	network_memory_track(g_network_heap_memory, g_network_heap_size);
	g_network_heap.allocator = (s_allocator_globals *)new s_allocator_holder(g_network_heap_memory, g_network_heap_size);

	network_observer_recreate_connections(&g_network_runtime_objects.observer);
}
