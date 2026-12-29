// @flags /O2 /Gr
/* Sets up the network's memory for one memory stage, the division of the game's memory for one kind of
   game (e_game_memory_stage). The connections, streams, simulation views and network heap come from the
   top of physical memory. A view is the simulation's record of one other machine.
   network_memory_initialize, at the end, does the work. The tables and classes before it describe the
   heap's allocator and put each object into its first state.
   The observer, which manages a channel to each remote machine, can rebuild its connections once the
   pools and heap are ready. game_memory_switch_stage calls network_memory_dispose when the stage
   changes, and network shutdown calls it too. */

#include "base_definitions.h"
#include "globals.h"
#include "physical_memory_stages.h"
#include "link_connection.h"
#include "data_array.h"
#include "simulation_entity_table.h"
#include "simulation_event_dispatch_and_controls.h"
#include "network_streams.h"
#include "session_channel_observer.h"
#include "page_heap.h"
#include "network_lifecycle.h"
#include "simulation_view_records.h"
#include "layout_checks.h"
#include <new>
#include <string.h>
#include "network_memory_initialize.h"
#include "network_memory_dispose.h"
#include "record_pool.h"
#include "game_memory_stage_callbacks.h"

/* The stage selects the size in bytes of the page heap at g_network_heap_memory. */
long g_network_heap_size;

enum
{
	k_single_connection_capacity = 1
};

// The lengths of the blocks that the network heap hands out, for the allocator of a library that is linked into the game.
// All blocks of one length make up a bucket. A request goes to the bucket with the shortest length that holds it. The
// first table covers 4 to 960 bytes and the second 1 to 64 KB. A row of zeros ends each table.
// Each row has four numbers:
// - the length of the blocks in bytes;
// - how many blocks of this length are kept ready outside their pages, here none;
// - the size of a chunk in bytes. Blocks do not cross from one chunk into the next, so what is left of a chunk is lost;
// - the size in bytes of a page, the piece of memory that is divided into blocks of this length.
// The game itself reads none of them. halo2-xbox-libs (README.md), the project for the console's libraries, has the
// allocator. The port has one of its own (port/library/pages.c) and reads only the first and the third number.
// It uses the third as the preferred number of bytes to fetch from the page heap, rounded up to whole pages.
// If that fails, it can try the fewest pages that hold one block.
dword g_network_heap_small_bucket_table[] =
{
	4, 0, 0x20, 0x200,
	8, 0, 0x20, 0x200,
	12, 0, 0x40, 0x200,
	0x10, 0, 0x40, 0x200,
	0x14, 0, 0x40, 0x200,
	0x18, 0, 0x200, 0x200,
	0x1c, 0, 0x200, 0x200,
	0x20, 0, 0x200, 0x200,
	0x28, 0, 0x200, 0x200,
	0x30, 0, 0x200, 0x200,
	0x38, 0, 0x200, 0x200,
	0x40, 0, 0x400, 0x400,
	0x50, 0, 0x400, 0x400,
	0x60, 0, 0x400, 0x400,
	0x70, 0, 0x400, 0x400,
	0x80, 0, 0x800, 0x800,
	0xa0, 0, 0x800, 0x800,
	0xc0, 0, 0x800, 0x800,
	0xe0, 0, 0x800, 0x800,
	0x100, 0, 0x1000, 0x1000,
	0x140, 0, 0x1000, 0x1000,
	0x180, 0, 0x1000, 0x1000,
	0x1c0, 0, 0x1000, 0x1000,
	0x200, 0, 0x1000, 0x1000,
	0x240, 0, 0x2000, 0x2000,
	0x280, 0, 0x1000, 0x1000,
	0x2c0, 0, 0x1000, 0x1000,
	0x300, 0, 0x1000, 0x1000,
	0x340, 0, 0x2000, 0x2000,
	0x380, 0, 0x2000, 0x2000,
	0x3c0, 0, 0x1000, 0x1000,
	0, 0, 0, 0
};

dword g_network_heap_large_bucket_table[] =
{
	0x400, 0, 0x2000, 0x2000,
	0x800, 0, 0x2000, 0x2000,
	0xc00, 0, 0x2000, 0x2000,
	0x1000, 0, 0x10000, 0x10000,
	0x1400, 0, 0x10000, 0x10000,
	0x1800, 0, 0x10000, 0x10000,
	0x1c00, 0, 0x10000, 0x10000,
	0x2000, 0, 0x10000, 0x10000,
	0x2400, 0, 0x10000, 0x10000,
	0x2800, 0, 0x10000, 0x10000,
	0x3000, 0, 0x10000, 0x10000,
	0x4000, 0, 0x10000, 0x10000,
	0x5400, 0, 0x10000, 0x10000,
	0x8000, 0, 0x10000, 0x10000,
	0x10000, 0, 0x10000, 0x10000,
	0x10000, 0, 0x10000, 0x10000,
	0, 0, 0, 0
};

// The lengths of the bit vectors that the allocator keeps, in words of 32 bits. Each page has one, with two bits for each
// of its blocks. The allocator takes the shortest of the four that is long enough.
dword g_network_heap_bit_vector_sizes[] =
{
	1, 4, 16, 64
};

/* Initialize an empty window with room for the given number of sequence numbers.
   The window stays inactive until the stream opens. */
static __forceinline void stream_window_construct(s_sequence_window *window, long capacity)
{
	window->head = 0;
	window->count = 0;
	window->valid = false;
	window->capacity = capacity;
}

/* An acknowledgement stream. Its windows of sent and of received packets each cover
   k_sent_packet_window_size sequence numbers. */
class c_acknowledgement_stream_storage : public c_network_acknowledgement_stream
{
public:
	__forceinline c_acknowledgement_stream_storage()
	{
		m_receive_window.size = k_sent_packet_window_size;
		stream_window_construct(&m_receive_window, k_sent_packet_window_size);
		m_send_window.size = k_sent_packet_window_size;
		stream_window_construct(&m_send_window, k_sent_packet_window_size);
		m_active = false;
		m_owner = 0;
	}
};

/* A message stream. It tracks up to k_stream_window_size outgoing and as many incoming fragments. */
class c_message_stream_storage : public c_network_message_stream
{
public:
	__forceinline c_message_stream_storage()
	{
		m_outgoing_window.size = k_stream_window_size;
		stream_window_construct(&m_outgoing_window, k_stream_window_size);
		m_incoming_window.size = k_stream_window_size;
		stream_window_construct(&m_incoming_window, k_stream_window_size);
		m_active = false;
		m_owner = 0;
		codec_table = 0;
	}
};

// The entity database in its first state, without a world. It lists the things in the game that the host keeps the
// same on all machines. The simulation binds it and the event dispatcher below to a distributed world during map
// initialization.
class c_entity_database_storage : public c_simulation_entity_database
{
public:
	__forceinline c_entity_database_storage()
	{
		initialized = false;
		world = 0;
		distribution = 0;
		definitions = 0;
	}
};

// world_binding starts at the initialized byte of s_event_distribution, just after the virtual table.
#define WORLD_BINDING_OFFSET(field) ((long)offsetof(s_event_distribution, field) - (long)offsetof(s_event_distribution, initialized))

// The event dispatcher in its first state, without a world. It sends single events, such as a hit, to other machines.
class c_event_dispatcher_storage : public c_simulation_event_dispatcher
{
public:
	__forceinline c_event_dispatcher_storage()
	{
		// The first three stores use offsets from world_binding to match the original's code.
		// Casting the whole dispatcher changes the code.
		world_binding[WORLD_BINDING_OFFSET(initialized)] = 0;
		*(long *)&world_binding[WORLD_BINDING_OFFSET(world)] = 0;
		*(long *)&world_binding[WORLD_BINDING_OFFSET(queue)] = 0;
		definitions = 0;
		entities = 0;
	}
};

#undef WORLD_BINDING_OFFSET

// The replication data of a distributed world. Constructing it puts the entity database and the event dispatcher into
// their first state. Disposal needs only their virtual tables, exposed by s_simulation_distribution_dispatchers.
struct s_simulation_distribution_storage
{
	byte peers_and_event_senders[offsetof(s_simulation_distribution, entity_store)];
	c_entity_database_storage entity_store;
	c_event_dispatcher_storage events;
};
CHECK_OFFSET(s_simulation_distribution_storage, events, offsetof(s_simulation_distribution, events));
CHECK_SIZE(s_simulation_distribution_storage, sizeof(s_simulation_distribution));

// The library's allocator, which hands out blocks of memory from pages. Its methods are not part of this source.
// The empty slot gives each class its own virtual table.
// Both declarations of v0 match the library stand-in in src/stubs/page_allocator.cpp.
// The arguments of the constructor, as the library uses them:
// - small_sizes and large_sizes: the two tables above, small_step and large_step the steps in bytes between the entries of
//   its own tables that lead from a size to a row;
// - page_list_count: the number of lists in the table that finds the page of an address. recent_page_count is the size of a
//   second table for the pages looked up last, which is in use after recent_page_delay look-ups;
// - kept_free_bytes: how much empty memory it keeps instead of giving the pages back to heap;
// - bit_vector_sizes: the table above; heap: the c_page_heap that the pages come from;
// - reuses_freed_blocks: whether a freed block may be handed out again at once;
// - shares_pages: whether other heaps may free its blocks; needs_locks: whether several threads use it.
// port/library/docs/network_pages.md tells what the port makes of each.
class c_paged_heap_allocator
{
public:
	c_paged_heap_allocator(void *small_sizes, void *large_sizes, long recent_page_count, long recent_page_delay,
		long page_list_count, long kept_free_bytes, void *bit_vector_sizes, void *heap, long reuses_freed_blocks,
		long shares_pages, long small_step, long large_step, long needs_locks);
	virtual void v0()
	{
	}

	byte unknown04[0x30];
};

/* The network allocator draws pages from the stage's heap. */
class c_network_page_allocator : public c_paged_heap_allocator
{
public:
	virtual void v0()
	{
	}

	__forceinline c_network_page_allocator(void *heap) :
		c_paged_heap_allocator(g_network_heap_small_bucket_table, g_network_heap_large_bucket_table,
			0x800, 0, 0x400, 0x100000, g_network_heap_bit_vector_sizes,
			heap, 1, 0, 4, 0x400, 0)
	{
	}
};

/* Holds the network heap's allocator and the counts of its live allocations and used pages.
   The first fields match s_allocator_globals at g_network_heap.allocator. The page heap
   tracks pages in use in the final field, separately from the count of live allocations. */
struct s_allocator_holder
{
	c_network_page_allocator *allocator;
	long count;
	byte unknown08;
	long pages_in_use;

	__forceinline s_allocator_holder(void *memory, long size)
	{
		allocator = new c_network_page_allocator(new (memory) c_page_heap(size, &pages_in_use));
		count = 0;
		unknown08 = 0;
	}
};

/* The bytes of a bitmap with one bit for each of count records. */
#define BITMAP_SIZE(count) ((((count) + k_record_pool_bit_mask) >> k_record_pool_word_shift) * (long)sizeof(dword))

/* Sets up an empty record pool in memory that the caller supplies. The pool is not valid yet. The caller then
   performs the steps of record_pool_activate. The records and their allocation bitmap follow the pool header,
   as in record_pool_initialize_in_place. */
static __forceinline void network_data_array_new(s_record_pool *pool, const char *name, long maximum_count,
	long size, c_data_allocator *allocator)
{
	byte *elements = (byte *)pool + sizeof(s_record_pool);

	memset(pool, 0, sizeof(s_record_pool));
	strncpy(pool->name, name, sizeof(pool->name));
	pool->uses_external_storage = 1;
	pool->is_disconnected = 1;
	pool->name[sizeof(pool->name) - 1] = 0;
	pool->maximum_count = maximum_count;
	pool->size = size;
	pool->alignment_bits = 0;
	pool->data = 0;
	pool->signature = DATA_ARRAY_SIGNATURE;
	pool->valid = 0;
	pool->bitmap = (dword *)(elements + maximum_count * size);
	pool->allocator = allocator;
	pool->uses_external_storage = 0;
	pool->is_disconnected = 0;
	pool->data = elements;
	memset(pool->bitmap, 0, BITMAP_SIZE(maximum_count));
}

// Adds a block to the stage's record of the memory that the network uses.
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

// Allocates the connections, streams, simulation views and network heap for the current memory stage.
// The shared stage supports a connection to each other machine and simulation replication.
// Distributed campaigns use this stage too. Other campaigns have one connection and one
// simulation view without the extra replication storage.
// @retail 0x81780
void __stdcall network_memory_initialize(long stage)
{
	long size;
	long i;

	// Choose how many peers and views fit in this memory stage.
	if (stage <= _game_memory_stage_shared)
	{
		g_simulation_view_capacity = g_link_connection_capacity = k_maximum_link_connections;
		g_network_heap_size = g_network_configuration.distributed_heap_size;
		g_simulation_distribution_available = 1;
	}
	else
	{
		g_network_heap_size = g_network_configuration.single_connection_heap_size;
		g_simulation_view_capacity = g_link_connection_capacity = k_single_connection_capacity;
		g_simulation_distribution_available = 0;
	}

	// Construct the connections before their streams.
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

	// Give each connection a delivery history and a stream for message fragments.
	size = g_link_connection_capacity * sizeof(c_acknowledgement_stream_storage);
	g_network_acknowledgement_streams = physical_memory_malloc_fixed(size, PAGE_READWRITE);
	network_memory_track(g_network_acknowledgement_streams, size);
	for (i = 0; i < g_link_connection_capacity; i++)
	{
		new ((c_acknowledgement_stream_storage *)g_network_acknowledgement_streams + i) c_acknowledgement_stream_storage;
	}

	size = g_link_connection_capacity * sizeof(c_message_stream_storage);
	g_network_message_streams = physical_memory_malloc_fixed(size, PAGE_READWRITE);
	network_memory_track(g_network_message_streams, size);
	for (i = 0; i < g_link_connection_capacity; i++)
	{
		new ((c_message_stream_storage *)g_network_message_streams + i) c_message_stream_storage;
	}

	// Make every view slot available for a new connection.
	size = sizeof(s_record_pool) + g_simulation_view_capacity * (long)sizeof(c_simulation_view) +
		BITMAP_SIZE(g_simulation_view_capacity);
	g_simulation_views = (s_record_pool *)physical_memory_malloc_fixed(size, PAGE_READWRITE);
	network_memory_track(g_simulation_views, size);
	network_data_array_new(g_simulation_views, "simulation view", g_simulation_view_capacity,
		sizeof(c_simulation_view), g_memory_noop_allocator);
	g_simulation_views->valid = 1;
	record_pool_release_all(g_simulation_views);

	// Distributed games also need replication tables and a second pool indexed by view.
	if (g_simulation_distribution_available)
	{
		g_simulation_distribution = (s_simulation_distribution_dispatchers *)physical_memory_malloc_fixed(
			sizeof(s_simulation_distribution_storage), PAGE_READWRITE);
		network_memory_track(g_simulation_distribution, sizeof(s_simulation_distribution_storage));
		new (g_simulation_distribution) s_simulation_distribution_storage;

		size = sizeof(s_record_pool) + g_simulation_view_capacity * k_simulation_distributed_view_size +
			BITMAP_SIZE(g_simulation_view_capacity);
		g_simulation_distributed_views = (s_record_pool *)physical_memory_malloc_fixed(size, PAGE_READWRITE);
		network_memory_track(g_simulation_distributed_views, size);
		network_data_array_new(g_simulation_distributed_views, "simulation distributed view",
			g_simulation_view_capacity, k_simulation_distributed_view_size, g_memory_noop_allocator);
		g_simulation_distributed_views->valid = 1;
		record_pool_release_all(g_simulation_distributed_views);
	}

	// Build the page heap before the observer starts allocating from it.
	g_network_heap_memory = physical_memory_malloc_fixed(g_network_heap_size, PAGE_READWRITE);
	network_memory_track(g_network_heap_memory, g_network_heap_size);
	g_network_heap.allocator = (s_allocator_globals *)new s_allocator_holder(g_network_heap_memory, g_network_heap_size);

	network_observer_recreate_connections(&g_network_runtime_objects.observer);
}
