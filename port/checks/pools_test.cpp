/* port/checks/pools_test.cpp: the cases of pools_test.py, built
   as a game file is, with the port's compiler and the checkers on: they use
   the game's own pool code (src/record_pool.cpp), a block of the host's
   allocator and their own variables the way a fault would, and the test
   reads what the checkers say. No game data is needed. */

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "loop_allocator.h"
#include "physical_memory.h"
#include <stdlib.h>
#include <string.h>
#include <xtl.h>

/* the game's functions round a load and a save of the whole game state
   (src/game_state_modules.cpp; the stand-ins for the state's memory and its write are in
   pools_test_state.cpp) */
void game_state_modules_call_before_load(dword flags);
void game_state_modules_call_after_load(dword flags);
void *game_state_cache_allocate(long cpu_size, long gpu_size);
void game_state_cache_write(short slot);
struct s_saved_game_file_task_view;
void game_state_save_to_profile(s_saved_game_file_task_view *read);
bool zlib_block_compress(const byte *source, dword source_size, byte *destination, long *packed_size, dword capacity,
	long level);

/* the host's side, pools_test_host.c: the memory that stands for the game
   state, a copy of all of it taken and put back, and a block of the host's
   allocator */
extern "C" char *__cdecl port_checks_test_state(long *size);
extern "C" void __cdecl port_checks_test_keep(void);
extern "C" void __cdecl port_checks_test_restore(void);
extern "C" void *__cdecl port_checks_test_block(long size);
extern "C" void __cdecl port_checks_test_block_free(void *block);
extern "C" char *__cdecl port_checks_test_console(long *size);
/* the game's page manager (src/physical_memory.cpp), the global its owner keeps
   the cache's address in (pools_test_state.cpp), and the game's own way of
   giving a pool up (src/record_pool_dispose.cpp) */
extern dword g_animation_cache_memory;
extern byte *g_font_cache_pixel_buffer;
/* the game's heap of blocks (src/loop_allocator.cpp), and what the game does
   round one, a level and the decals' vertices (pools_test_state.cpp) */
bool loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);
bool loop_reallocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);
void loop_free(s_loop_allocator *loop, void **pointer);
void loop_compact(s_loop_allocator *loop);
struct s_online_message_block;
void online_message_block_free(s_online_message_block *block);
void __stdcall object_free(long object_index);
extern s_loop_allocator *port_checks_test_heap;
void *decal_vertex_cache_get_vertices(long index);
extern s_page_cache_allocator *port_checks_test_decals;
extern byte *port_checks_test_decal_piece;
struct s_structure_bsp_reference
{
	dword offset;
	long size;
	byte *address;
};
bool cache_files_load_map(char const *map_name);
void cache_files_dispose_map(void);
bool cache_files_load_structure_bsp(s_structure_bsp_reference *bsp);
void cache_files_unload_structure_bsp(s_structure_bsp_reference *bsp);
/* port/checks/checks.c: a pass over the whole state begins and ends */
extern "C" void __cdecl port_checks_pools_open(void);
extern "C" void __cdecl port_checks_pools_by_content(void);

/* the modules the game calls round a load: none here */
static void __stdcall no_module(dword flags)
{
	(void)flags;
}
game_module_proc g_game_state_module_callback_table[30] = {
	no_module, no_module, no_module, no_module, no_module, no_module, no_module, no_module, no_module, no_module,
	no_module, no_module, no_module, no_module, no_module, no_module, no_module, no_module, no_module, no_module,
	no_module, no_module, no_module, no_module, no_module, no_module, no_module, no_module, no_module, no_module,
};

/* an allocator that hands out the test's game state from its start, and
   one that hands out a block of the host's allocator */
class c_state_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size)
	{
		long whole;
		char *state = port_checks_test_state(&whole);
		return size <= whole ? state : 0;
	}
	virtual void deallocate(void *block) { (void)block; }
};

class c_host_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size) { return port_checks_test_block(size); }
	virtual void deallocate(void *block) { port_checks_test_block_free(block); }
};

/* the game's own page allocator for its pools (src/string_format_and_virtual_memory.cpp does
   the same two calls), and the allocator that gives nothing, for a pool
   built in memory that is there */
class c_pages_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size) { return VirtualAlloc(NULL, size, 0x101000, PAGE_READWRITE); }
	virtual void deallocate(void *block) { VirtualFree(block, 0, MEM_RELEASE); }
};

#define RECORD_SIZE 0x44
#define RECORDS 16
#define CACHE_SHIFT 0xb /* pages of 2 KB, as the animation cache's */
#define ENTRY_BYTES 100
#define ENTRY_SECTOR 512

static c_state_allocator state_allocator;
static c_host_allocator host_allocator;
static c_pages_allocator pages_allocator;
static c_data_allocator no_allocator;
c_data_allocator *g_memory_noop_allocator = &no_allocator;
c_data_allocator *g_memory_virtual_allocator = &no_allocator;

static void __stdcall block_gone(long block_index)
{
	(void)block_index;
}

static bool __stdcall block_busy(long block_index)
{
	(void)block_index;
	return false;
}
static s_record_pool *pool;
static long first, second, third;

static void pool_begin(c_data_allocator *allocator)
{
	pool = data_new("test records", RECORDS, RECORD_SIZE, 2, allocator);
	record_pool_activate(pool);
	first = record_pool_allocate(pool);
	second = record_pool_allocate(pool);
	third = record_pool_allocate(pool);
}

static byte *record_at(long datum_index)
{
	return pool->data + pool->size * (datum_index & 0xffff);
}

/* the read and the write the cases are named after in the reports */
__declspec(noinline) long port_checks_test_read(const byte *place)
{
	return *place;
}

__declspec(noinline) void port_checks_test_fill(byte *place, long size)
{
	long i;
	for (i = 0; i < size; i++)
		place[i] = (byte)i;
}

__declspec(noinline) long *port_checks_test_returned(void)
{
	long local[4] = { 1, 2, 3, 4 };
	long *volatile place = local;
	return place;
}

__declspec(noinline) long port_checks_test_stack(long index)
{
	long local[4] = { 1, 2, 3, 4 };
	long *volatile place = local;
	return place[index];
}

struct s_test_values
{
	long table[4];
	long after;
};
static s_test_values values = { { 1, 2, 3, 4 }, 5 };

struct s_test_object
{
	long value;
	long get(void);
};
__declspec(noinline) long s_test_object::get(void)
{
	return 7;
}

__declspec(noinline) long port_checks_test_shift(long value, long count)
{
	return value << count;
}

__declspec(noinline) long port_checks_test_index(long index)
{
	return values.table[index];
}

__declspec(noinline) long port_checks_test_sum(long a, long b)
{
	return a + b;
}

__declspec(noinline) long port_checks_test_quotient(long a, long b)
{
	return a / b;
}

__declspec(noinline) long port_checks_test_bool(const void *place)
{
	return *(const bool *)place ? 1 : 0;
}

__declspec(noinline) long port_checks_test_whole(real number)
{
	return (long)number;
}

__declspec(noinline) long port_checks_test_member(s_test_object *object)
{
	return object->get();
}

/* a name that is none of a function's cases */
enum { NO_SUCH_CASE = -2 };

/* the two page managers over memory that is no cache of the console's: the
   font's pixels in a block of the page allocator, the decals' vertices in the
   game state (the second half of the test's) */
static long small_cache_case(const char *name, char *state)
{
	bool font = strncmp(name, "font", 4) == 0;
	long shift = font ? 4 : 6, handle;
	s_page_cache_allocator *cache = physical_memory_new(font ? "font pixel data" : "decal vertex cache", 0x20, shift, 0x20,
		block_gone, block_busy, 0, &pages_allocator);
	byte *piece = font ? (byte *)VirtualAlloc(NULL, 0x200, 0x101000, PAGE_READWRITE) : (byte *)state + 0x1000, *entry;

	g_font_cache_pixel_buffer = piece;
	port_checks_test_decals = cache;
	port_checks_test_decal_piece = piece;
	handle = physical_memory_allocator_reserve(cache, ENTRY_BYTES, 1);
	if (!font)
	{
		/* the game asks where the first entry lies, and from then on every new one is seen as it is made */
		decal_vertex_cache_get_vertices(handle);
		handle = physical_memory_allocator_reserve(cache, ENTRY_BYTES, 1);
	}
	entry = piece + (((s_physical_block *)cache->blocks->data)[handle & 0xffff].offset << shift);
	if (!font && decal_vertex_cache_get_vertices(handle) != entry)
		return -4;
	port_checks_test_fill(entry, ENTRY_BYTES);
	if (strcmp(name, "font-past") == 0 || strcmp(name, "decal-past") == 0)
		return port_checks_test_read(entry + ENTRY_BYTES + 4);
	if (strcmp(name, "decal-saved") == 0)
	{
		/* a save reads the free pages too: no finding; after it they are closed as before: one */
		game_state_cache_write(0);
		return port_checks_test_read(piece + 0x700);
	}
	if (strcmp(name, "font-deleted") == 0 || strcmp(name, "decal-deleted") == 0)
	{
		cache->block_delete(handle);
		return port_checks_test_read(entry + 4);
	}
	return 0;
}

/* what heap_case and object_case begin with: a heap of the game's own kind with three blocks, each filled, the middle one
   of MIDDLE bytes. The menus' heap fills its gaps again and never moves a block, the objects' heap does the opposite */
static bool heap_with_blocks(s_loop_allocator *heap, bool objects, long middle, void *block[3])
{
	loop_allocator_initialize(heap, 0x800, objects ? "objects" : "ui memory pool", NULL);
	heap->disables_compaction = !objects;
	heap->reuses_gaps = !objects;
	port_checks_test_heap = heap;
	for (long i = 0; i < 3; i++)
	{
		long size = i == 1 ? middle : ENTRY_BYTES;
		if (!loop_allocate(heap, &block[i], size, NULL, 0))
			return false;
		port_checks_test_fill((byte *)block[i], size);
	}
	return true;
}

/* the menus' heap, over a piece of the console's memory */
static long heap_case(const char *name)
{
	long size, middle = strncmp(name, "heap-message", 12) == 0 ? 0x220 : 112;
	byte *piece = (byte *)port_checks_test_console(&size);
	s_loop_allocator *heap = (s_loop_allocator *)piece;
	void *block[3], *longer;

	if (!piece)
		return -5;
	XPhysicalProtect(piece, size, PAGE_READWRITE);
	if (!heap_with_blocks(heap, false, middle, block))
		return -4;
	if (strcmp(name, "heap-past") == 0)
		return port_checks_test_read((byte *)block[0] + ENTRY_BYTES + 4);
	if (strcmp(name, "heap-next") == 0 || strcmp(name, "heap-off") == 0)
		/* a block that fills its last step: what comes next is its neighbour's header */
		return port_checks_test_read((byte *)block[1] + middle + 4) & 0;
	if (strcmp(name, "heap-freed") == 0)
	{
		loop_free(heap, &block[1]);
		return port_checks_test_read((byte *)block[1] + 4);
	}
	if (strcmp(name, "heap-again") == 0)
	{
		/* given back, and its place taken and filled by another; then the last made longer, in its place: no finding */
		loop_free(heap, &block[1]);
		if (!loop_allocate(heap, &longer, 90, NULL, 0) || longer != block[1])
			return -4;
		port_checks_test_fill((byte *)longer, 90);
		if (!loop_reallocate(heap, &block[2], 200, NULL, 0))
			return -4;
		port_checks_test_fill((byte *)block[2], 200);
		return 0;
	}
	if (strcmp(name, "heap-moved") == 0)
	{
		/* made longer than its place allows, so that it moves with what it holds; the old place is read */
		longer = block[0];
		if (!loop_reallocate(heap, &block[0], 300, NULL, 0) || block[0] == longer)
			return -4;
		port_checks_test_fill((byte *)block[0], 300);
		return port_checks_test_read((byte *)longer + 4);
	}
	if (strcmp(name, "heap-message") == 0 || strcmp(name, "heap-message-freed") == 0)
	{
		/* the block of a message, given back by the message's own file: no finding until it is read */
		online_message_block_free((s_online_message_block *)block[1]);
		return strcmp(name, "heap-message") == 0 ? 0 : port_checks_test_read((byte *)block[1] + 4);
	}
	if (strcmp(name, "heap-handed") == 0)
	{
		/* the heap's memory has a new owner with no word from the heap: no finding */
		XPhysicalProtect(piece, size, PAGE_READWRITE);
		port_checks_test_fill(piece, size);
		return 0;
	}
	return NO_SUCH_CASE;
}

/* the objects' heap, in the game state: its middle block is an object's */
static long object_case(const char *name, char *state)
{
	s_loop_allocator *heap = (s_loop_allocator *)(state + 0x1000);
	void *block[3];
	long object;

	g_object_headers = data_new("object", 8, 12, 0, &state_allocator);
	if (!heap_with_blocks(heap, true, 112, block))
		return -4;
	record_pool_activate(g_object_headers);
	object = record_pool_allocate(g_object_headers);
	((void **)(g_object_headers->data + (object & 0xffff) * 12))[2] = block[1];
	if (strcmp(name, "object") == 0)
	{
		/* an object given back, the rest moved together, and the state saved: no finding */
		object_free(object);
		loop_compact(heap);
		game_state_cache_write(0);
		return 0;
	}
	if (strcmp(name, "object-freed") == 0)
	{
		object_free(object);
		return port_checks_test_read((byte *)block[1] + 4);
	}
	if (strcmp(name, "object-saved") == 0)
	{
		object_free(object);
		game_state_cache_write(0);
		return port_checks_test_read((byte *)block[1] + 4);
	}
	return NO_SUCH_CASE;
}

/* a level of three parts: its table, the room of its structures, its tags
   (sizes in pools_test_state.cpp) */
static long level_case(const char *name)
{
	long size;
	byte *base = (byte *)port_checks_test_console(&size);
	s_structure_bsp_reference large = { 0, 0x1200, base + 0x400 }, little = { 0, 0x500, base + 0x400 };

	if (!base)
		return -5;
	XPhysicalProtect(base, 0x3000, PAGE_READWRITE);
	if (!cache_files_load_map(name) || !cache_files_load_structure_bsp(&large))
		return -4;
	if (strcmp(name, "level") == 0)
	{
		/* the three parts read, a structure changed for a smaller one, and the memory's next owner: no finding */
		long sum = port_checks_test_read(base + 0x2ff) + port_checks_test_read(base + 0x400 + 0x11ff) +
			port_checks_test_read(base + 0x1c00) + port_checks_test_read(base + 0x1c00 + 0x8ff);
		cache_files_unload_structure_bsp(&large);
		cache_files_load_structure_bsp(&little);
		sum += port_checks_test_read(base + 0x400 + 0x4ff);
		cache_files_dispose_map();
		XPhysicalProtect(base, 0x3000, PAGE_READWRITE);
		port_checks_test_fill(base, 0x3000);
		return sum == 1 + 3 + 2 + 2 + 3 ? 0 : 100;
	}
	if (strcmp(name, "level-behind") == 0)
		return port_checks_test_read(base + 0x400 + 0x1200);
	if (strcmp(name, "level-end") == 0)
		return port_checks_test_read(base + 0x1c00 + 0x900);
	if (strcmp(name, "level-left") == 0 || strcmp(name, "level-off") == 0)
	{
		/* what a smaller structure leaves of the larger one before it */
		cache_files_unload_structure_bsp(&large);
		cache_files_load_structure_bsp(&little);
		return port_checks_test_read(base + 0x400 + 0x800);
	}
	if (strcmp(name, "level-structure") == 0)
	{
		cache_files_unload_structure_bsp(&large);
		return port_checks_test_read(base + 0x400);
	}
	if (strcmp(name, "level-gone") == 0)
	{
		cache_files_dispose_map();
		return port_checks_test_read(base + 0x1c00);
	}
	return NO_SUCH_CASE;
}

/* the game's page manager over a piece of the console's memory, as a cache's owner sets it up, and one entry of 100 bytes */
static long cache_case(const char *name)
{
	long size, handle;
	byte *piece = (byte *)port_checks_test_console(&size), *entry;
	s_page_cache_allocator *cache;
	s_physical_block *block;
	if (!piece)
		return -5;
	cache = physical_memory_new("xbox animation cache", 0, CACHE_SHIFT, 0x20, block_gone, block_busy, 0,
		&pages_allocator);
	XPhysicalProtect(piece, size, PAGE_READWRITE);
	g_animation_cache_memory = (dword)piece;
	cache->set_page_count(size >> CACHE_SHIFT);
	handle = physical_memory_allocator_reserve(cache, ENTRY_BYTES, 1);
	if (handle == NONE)
		return -4;
	block = &((s_physical_block *)cache->blocks->data)[handle & 0xffff];
	entry = piece + (block->offset << CACHE_SHIFT);
	if (strcmp(name, "cache") == 0 || strcmp(name, "cache-sector") == 0)
	{
		/* the entry's own bytes, filled, or the whole sector they end
		   in, as the game's read of an entry fills it: no finding */
		port_checks_test_fill(entry, strcmp(name, "cache") == 0 ? ENTRY_BYTES : ENTRY_SECTOR);
		return 0;
	}
	if (strcmp(name, "cache-past") == 0 || strcmp(name, "cache-pages") == 0)
		/* the byte behind the entry's last sector, in its last page: a
		   finding, unless a block's pages are opened whole */
		return port_checks_test_read(entry + ENTRY_SECTOR);
	if (strcmp(name, "cache-free") == 0 || strcmp(name, "cache-off") == 0)
		/* a page no block has: a finding, unless the caches are unmarked */
		return port_checks_test_read(entry + (block->pages << CACHE_SHIFT) + 8);
	if (strcmp(name, "cache-deleted") == 0)
	{
		cache->block_delete(handle);
		return port_checks_test_read(entry + 4);
	}
	if (strcmp(name, "cache-flushed") == 0)
	{
		physical_memory_flush(cache);
		return port_checks_test_read(entry + 4);
	}
	if (strcmp(name, "cache-again") == 0)
	{
		/* thrown out and its pages taken by a longer entry, filled whole: no finding */
		cache->block_delete(handle);
		handle = physical_memory_allocator_reserve(cache, 3000, 1);
		if (handle == NONE)
			return -4;
		block = &((s_physical_block *)cache->blocks->data)[handle & 0xffff];
		port_checks_test_fill(piece + (block->offset << CACHE_SHIFT), 3000);
		return 0;
	}
	if (strcmp(name, "cache-given-up") == 0)
	{
		/* the cache gives its memory up, and the next owner fills it: no finding */
		cache->set_page_count(0);
		g_animation_cache_memory = 0;
		port_checks_test_fill(piece, size);
		return 0;
	}
	if (strcmp(name, "cache-handed") == 0)
	{
		/* the piece gets a new owner with no word from the cache: no finding */
		XPhysicalProtect(piece, size, PAGE_READWRITE);
		port_checks_test_fill(piece, size);
		return 0;
	}
	return NO_SUCH_CASE;
}

/* a pool of the game state's, but for "off", "other" and "unnamed": its records given back, handed out, read and written */
static long record_case(const char *name)
{
	if (strcmp(name, "none") == 0)
		return 0;
	if (strcmp(name, "free") == 0 || strcmp(name, "off") == 0 || strcmp(name, "other") == 0 ||
		strcmp(name, "unnamed") == 0)
	{
		/* a record given back, and read: a finding, unless the pools are
		   left unmarked, the pool lies outside the game state, or the
		   game has not taken the state's memory */
		record_pool_release(pool, second);
		return port_checks_test_read(record_at(second) + 12);
	}
	if (strcmp(name, "salt") == 0)
	{
		/* its mark of being free is read by every walk: no finding */
		record_pool_release(pool, second);
		return port_checks_test_read(record_at(second)) + (record_pool_lookup(pool, second) ? 100 : 0) +
			(record_pool_next_used(pool, first) == third ? 0 : 200);
	}
	if (strcmp(name, "again") == 0)
	{
		/* given back, handed out again and filled whole: no finding */
		long again;
		record_pool_release(pool, second);
		again = record_pool_allocate(pool);
		port_checks_test_fill(record_at(again), RECORD_SIZE);
		return (again & 0xffff) == (second & 0xffff) ? 0 : 100;
	}
	if (strcmp(name, "past") == 0)
	{
		/* the last record of all, and the first of the free ones behind
		   the three in use: a write past a record's end into a free one */
		port_checks_test_fill(record_at(third), RECORD_SIZE + 16);
		return 0;
	}
	if (strcmp(name, "all") == 0)
	{
		record_pool_release_all(pool);
		return port_checks_test_read(record_at(first) + 12);
	}
	return NO_SUCH_CASE;
}

/* a pool in a block of the page allocator, and one made anew over the console's memory */
static long followed_pool_case(const char *name)
{
	if (strcmp(name, "pages") == 0 || strcmp(name, "pages-state") == 0)
	{
		/* a pool in a block of the game's page allocator: a free record
		   read is a finding, unless only the game state's pools are marked */
		record_pool_release(pool, second);
		return port_checks_test_read(record_at(second) + 12);
	}
	if (strcmp(name, "pages-disposed") == 0 || strcmp(name, "pages-freed") == 0)
	{
		/* the pool given up, by the game's own call or with its block
		   alone; the block taken again and filled whole: no finding */
		byte *block = (byte *)pool, *again;
		record_pool_release(pool, second);
		if (strcmp(name, "pages-disposed") == 0)
			data_dispose(pool);
		else
			VirtualFree(block, 0, MEM_RELEASE);
		again = (byte *)VirtualAlloc(NULL, 0x1000, 0x101000, PAGE_READWRITE);
		port_checks_test_fill(again, 0x1000);
		return again == block ? 0 : 100;
	}
	if (strcmp(name, "console") == 0 || strcmp(name, "console-handed") == 0)
	{
		/* a pool made anew over records in the console's memory, as a
		   level's script nodes are: a free record read is a finding; when
		   the piece has a new owner, who fills it, there is none */
		long size;
		byte *piece = (byte *)port_checks_test_console(&size);
		if (!piece)
			return -5;
		XPhysicalProtect(piece, size, PAGE_READWRITE);
		/* the three records in use, and the rest empty (the free ones of
		   the pool they come from are closed, so they are not copied) */
		memset(piece, 0, RECORDS * RECORD_SIZE);
		memcpy(piece, pool->data, 3 * RECORD_SIZE);
		record_pool_adopt_records(pool, RECORDS, piece);
		if (strcmp(name, "console") == 0)
			return port_checks_test_read(record_at(third) + RECORD_SIZE + 12);
		XPhysicalProtect(piece, size, PAGE_READWRITE);
		port_checks_test_fill(piece, RECORDS * RECORD_SIZE);
		return 0;
	}
	return NO_SUCH_CASE;
}

/* the passes over the whole game state: its writes and its loads */
static long whole_state_case(const char *name, char *state, long whole)
{
	if (strcmp(name, "save") == 0)
	{
		/* a save reads the whole state, free records too: no finding */
		record_pool_release(pool, second);
		game_state_cache_write(0);
		return 0;
	}
	if (strcmp(name, "saved") == 0)
	{
		/* and after it the free record is closed as before */
		record_pool_release(pool, second);
		game_state_cache_write(0);
		return port_checks_test_read(record_at(second) + 12);
	}
	if (strcmp(name, "written") == 0)
	{
		/* the two other writes of the whole state: no finding */
		record_pool_release(pool, second);
		game_state_save_to_profile(0);
		zlib_block_compress((const byte *)state, whole, 0, 0, 0, 9);
		return 0;
	}
	if (strcmp(name, "nested") == 0)
	{
		/* a write of the whole state with a load inside it, as a saved
		   game's is: the free records stay open until the outer one ends */
		record_pool_release(pool, second);
		game_state_cache_write(0);
		port_checks_pools_open();
		game_state_modules_call_before_load(0);
		port_checks_test_restore();
		game_state_modules_call_after_load(0);
		port_checks_test_keep();
		port_checks_pools_by_content();
		return port_checks_test_read(record_at(second) + 12);
	}
	if (strcmp(name, "keep") == 0)
	{
		/* the same read of the whole state past the game's save: a finding */
		record_pool_release(pool, second);
		port_checks_test_keep();
		return 0;
	}
	if (strcmp(name, "load") == 0)
	{
		/* a load of a state in which the record was in use: open again */
		game_state_cache_write(0);
		record_pool_release(pool, second);
		game_state_modules_call_before_load(0);
		port_checks_test_restore();
		game_state_modules_call_after_load(0);
		return port_checks_test_read(record_at(second) + 12);
	}
	if (strcmp(name, "loaded") == 0)
	{
		/* a load of a state in which it was free: closed again */
		long again;
		record_pool_release(pool, second);
		game_state_cache_write(0);
		again = record_pool_allocate(pool);
		port_checks_test_fill(record_at(again), RECORD_SIZE);
		game_state_modules_call_before_load(0);
		port_checks_test_restore();
		game_state_modules_call_after_load(0);
		return port_checks_test_read(record_at(second) + 12);
	}
	return NO_SUCH_CASE;
}

/* what the checkers know by themselves: the host's blocks, the stack, and one place for each kind of the other checker */
static long host_case(const char *name)
{
	if (strcmp(name, "heap") == 0)
	{
		byte *block = (byte *)port_checks_test_block(24);
		long result = port_checks_test_read(block + 24);
		port_checks_test_block_free(block);
		return result;
	}
	if (strcmp(name, "freed") == 0)
	{
		byte *block = (byte *)port_checks_test_block(24);
		port_checks_test_block_free(block);
		return port_checks_test_read(block + 4);
	}
	if (strcmp(name, "returned") == 0)
		return port_checks_test_read((const byte *)port_checks_test_returned());
	if (strcmp(name, "stack") == 0)
		return port_checks_test_stack(atoi("4"));
	if (strcmp(name, "shift") == 0)
		return port_checks_test_shift(1, atoi("40")) & 0;
	if (strcmp(name, "bounds") == 0)
		return port_checks_test_index(atoi("4")) & 0;
	if (strcmp(name, "overflow") == 0)
		return port_checks_test_sum(0x7fffffff, atoi("1")) & 0;
	if (strcmp(name, "divide") == 0)
		return port_checks_test_quotient(7, atoi("0")) & 0;
	if (strcmp(name, "bool") == 0)
	{
		static byte two = 2;
		return port_checks_test_bool(&two) & 0;
	}
	if (strcmp(name, "float") == 0)
		return port_checks_test_whole(1e20f) & 0;
	if (strcmp(name, "null") == 0)
		return port_checks_test_member((s_test_object *)(atoi("0"))) & 0;
	return NO_SUCH_CASE;
}

extern "C" long __cdecl port_checks_test_case(const char *name)
{
	long whole;
	char *state = port_checks_test_state(&whole);
	if (strcmp(name, "unnamed") != 0 && game_state_cache_allocate(whole - 0x100, 0x100) != state)
		return -3;
	if (strncmp(name, "font", 4) == 0 || strncmp(name, "decal", 5) == 0)
		return small_cache_case(name, state);
	if (strncmp(name, "heap-", 5) == 0)
		return heap_case(name);
	if (strncmp(name, "object", 6) == 0)
		return object_case(name, state);
	if (strncmp(name, "level", 5) == 0)
		return level_case(name);
	if (strncmp(name, "cache", 5) == 0)
		return cache_case(name);
	pool_begin(strcmp(name, "other") == 0 ? (c_data_allocator *)&host_allocator :
		strncmp(name, "pages", 5) == 0 ? (c_data_allocator *)&pages_allocator : (c_data_allocator *)&state_allocator);
	if (!pool || first == NONE || second == NONE || third == NONE)
		return -1;
	long result = record_case(name);
	if (result == NO_SUCH_CASE)
		result = followed_pool_case(name);
	if (result == NO_SUCH_CASE)
		result = whole_state_case(name, state, whole);
	return result == NO_SUCH_CASE ? host_case(name) : result;
}
