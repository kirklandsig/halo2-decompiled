/* port/checks/pools_test.cpp: the cases of pools_test.py. Each uses memory the way a fault would, or the way correct code
   does, and the test reads what the checkers say. The file is built as a game file is, with the port's compiler and the
   checkers on. No game data is needed.

   Begin at the end: port_checks_test_case gets a case's name and asks the function that has it.

   A finding is a report of one of the checkers. Every use of closed memory is a finding, and a use of open memory is
   none.
   marks.h explains these two words, and "marked" and "followed" too. XPhysicalProtect is the console's call by which a
   piece of its memory gets a new owner: checks.c opens the piece there and forgets what was marked in it.

     record_case, followed_pool_case,
     whole_state_case                   the records of a pool (src/base/record_pool.cpp)
     cache_case, small_cache_case       the page caches (src/memory/physical_memory.cpp)
     heap_case, object_case             the heaps of blocks (src/memory/loop_allocator.cpp)
     level_case                         a level's own data (stand-ins in pools_test_state.cpp)
     host_case                          what the checkers find without this folder's marks */

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "loop_allocator.h"
#include "map_tags_and_load_progress.h"
#include "object_regions.h"
#include "physical_memory.h"
#include "pools_test_level.h"
#include <stdlib.h>
#include <string.h>
#include <xtl.h>

/* the game's functions round a load and a save of the whole game state
   (src/saves/game_state_modules.cpp; the stand-ins for the state's memory and its write are in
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
/* the globals that hold the address of the animation cache's memory and of the
   font's pixels (pools_test_state.cpp); the cases set them, as the caches'
   owners do in the game */
extern dword g_animation_cache_memory;
extern byte *g_font_cache_pixel_buffer;
/* the game's heap of blocks (src/memory/loop_allocator.cpp), and what the game does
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
/* port/checks/pools.c: a pass over the whole state begins and ends */
extern "C" void __cdecl port_checks_pass_begin(void);
extern "C" void __cdecl port_checks_pass_end(void);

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

/* the game's own page allocator for its pools: src/memory/virtual_memory.cpp does
   the same two calls */
class c_pages_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size) { return VirtualAlloc(NULL, size, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE); }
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
static c_data_allocator no_allocator; /* gives nothing: for a pool built in memory that is there */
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

/* The read and the write that most cases end with. Each is a function of its own and never inlined, so that a report names
   it: pools_test.py looks for that name. */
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

/* What a case function gives back: 0 or more when the case was played, below 0 when it could not be, and then main ends
   with status 3. In "salt", "again", "pages-disposed", "pages-freed" and "level" a 100 or 200 says that the game's code
   gave another answer than it should. main prints the number, and pools_test.py does not look at it. */
enum
{
	NO_POOL = -1,            /* the pool or a record was not made */
	NO_SUCH_CASE = -2,       /* the name is none of this function's cases (small_cache_case gives 0 for such a name) */
	NO_STATE = -3,           /* the state's memory was not given */
	CALL_FAILED = -4,        /* a call of the game's failed or gave another place than it should */
	NO_CONSOLE_MEMORY = -5   /* the console's memory was not to be had */
};

/* The cases of the two small caches, "font" and "decal": an entry of 100 bytes
   is filled, read past its end, or read after it was thrown out. The font's
   pixels have pages of 16 bytes (a shift of 4) in a block of the page
   allocator. The decals' vertices have pages of 64 bytes (a shift of 6) in the
   second half of the test's game state; 0x700 is in a page that no entry has */
static long small_cache_case(const char *name, char *state)
{
	bool font = strncmp(name, "font", 4) == 0;
	long shift = font ? 4 : 6, handle;
	s_page_cache_allocator *cache = physical_memory_new(font ? "font pixel data" : "decal vertex cache", 0x20, shift, 0x20,
		block_gone, block_busy, 0, &pages_allocator);
	byte *piece = font ? (byte *)VirtualAlloc(NULL, 0x200, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE) :
		(byte *)state + 0x1000, *entry;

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
		return CALL_FAILED;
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

/* Makes a heap of the game's own kind with three filled blocks, the middle one of "middle" bytes. True when the heap gave
   all three. heap_case and object_case begin with it. The menus' heap fills its gaps again and never moves its blocks
   together, the objects' heap does the opposite. A block that is made longer can move in both */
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

/* The menus' heap, over a piece of the console's memory. Its middle block has 112 bytes, which with its header of 16 fill
   its last step of 16. In the "heap-message" cases it has 0x220, the size by which heaps.c knows a message's block */
static long heap_case(const char *name)
{
	long size, middle = strncmp(name, "heap-message", 12) == 0 ? 0x220 : 112;
	byte *piece = (byte *)port_checks_test_console(&size);
	s_loop_allocator *heap = (s_loop_allocator *)piece;
	void *block[3], *longer;

	if (!piece)
		return NO_CONSOLE_MEMORY;
	XPhysicalProtect(piece, size, PAGE_READWRITE);
	if (!heap_with_blocks(heap, false, middle, block))
		return CALL_FAILED;
	if (strcmp(name, "heap-past") == 0)
		return port_checks_test_read((byte *)block[0] + ENTRY_BYTES + 4);
	if (strcmp(name, "heap-next") == 0 || strcmp(name, "heap-off") == 0)
		/* a block that fills its last step: what comes next is its neighbour's header */
		return port_checks_test_read((byte *)block[1] + middle + 4);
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
			return CALL_FAILED;
		port_checks_test_fill((byte *)longer, 90);
		if (!loop_reallocate(heap, &block[2], 200, NULL, 0))
			return CALL_FAILED;
		port_checks_test_fill((byte *)block[2], 200);
		return 0;
	}
	if (strcmp(name, "heap-moved") == 0)
	{
		/* made longer than its place allows, so that it moves with what it holds; the old place is read */
		longer = block[0];
		if (!loop_reallocate(heap, &block[0], 300, NULL, 0) || block[0] == longer)
			return CALL_FAILED;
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

/* The objects' heap, in the game state: its middle block is an object's. The object's record in the table of objects has
   the address of that block (include/objects/object_regions.h). */
static long object_case(const char *name, char *state)
{
	s_loop_allocator *heap = (s_loop_allocator *)(state + 0x1000);
	void *block[3];
	long object;

	g_object_headers = data_new("object", 8, sizeof(s_object_header), 0, &state_allocator);
	if (!heap_with_blocks(heap, true, 112, block))
		return CALL_FAILED;
	record_pool_activate(g_object_headers);
	object = record_pool_allocate(g_object_headers);
	((s_object_header *)g_object_headers->data)[object & 0xffff].object = (s_object *)block[1];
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

/* Plays "level" and the cases that begin with "level-": a level of three parts in the console's memory (pools_test_level.h),
   with a large structure or a little one in its room. pools_test_state.cpp fills each part with a byte of its own, and the
   case "level" adds up what it reads. */
static long level_case(const char *name)
{
	enum { LARGE_SIZE = 0x1200, LITTLE_SIZE = 0x500 };
	long size;
	byte *base = (byte *)port_checks_test_console(&size);
	s_structure_bsp_header *room = (s_structure_bsp_header *)(base + LEVEL_ROOM);
	s_structure_bsp_reference large = { 0, LARGE_SIZE, room }, little = { 0, LITTLE_SIZE, room };

	if (!base)
		return NO_CONSOLE_MEMORY;
	XPhysicalProtect(base, LEVEL_PAGES_SIZE, PAGE_READWRITE);
	if (!cache_files_load_map(name) || !cache_files_load_structure_bsp(&large))
		return CALL_FAILED;
	if (strcmp(name, "level") == 0)
	{
		/* the three parts read, a structure changed for a smaller one, and the memory's next owner: no finding */
		long sum = port_checks_test_read(base + LEVEL_TABLE_SIZE - 1) +
			port_checks_test_read(base + LEVEL_ROOM + LARGE_SIZE - 1) +
			port_checks_test_read(base + LEVEL_TAGS) + port_checks_test_read(base + LEVEL_SIZE - 1);
		cache_files_unload_structure_bsp(&large);
		cache_files_load_structure_bsp(&little);
		sum += port_checks_test_read(base + LEVEL_ROOM + LITTLE_SIZE - 1);
		cache_files_dispose_map();
		XPhysicalProtect(base, LEVEL_PAGES_SIZE, PAGE_READWRITE);
		port_checks_test_fill(base, LEVEL_PAGES_SIZE);
		return sum == TABLE_BYTE + STRUCTURE_BYTE + TAGS_BYTE + TAGS_BYTE + STRUCTURE_BYTE ? 0 : 100;
	}
	if (strcmp(name, "level-behind") == 0)
		return port_checks_test_read(base + LEVEL_ROOM + LARGE_SIZE);
	if (strcmp(name, "level-end") == 0)
		return port_checks_test_read(base + LEVEL_SIZE);
	if (strcmp(name, "level-left") == 0 || strcmp(name, "level-off") == 0)
	{
		/* what a smaller structure leaves of the larger one before it, past the smaller one's last sector */
		cache_files_unload_structure_bsp(&large);
		cache_files_load_structure_bsp(&little);
		return port_checks_test_read(base + LEVEL_ROOM + LITTLE_SIZE + 0x300);
	}
	if (strcmp(name, "level-structure") == 0)
	{
		cache_files_unload_structure_bsp(&large);
		return port_checks_test_read(base + LEVEL_ROOM);
	}
	if (strcmp(name, "level-gone") == 0)
	{
		cache_files_dispose_map();
		return port_checks_test_read(base + LEVEL_TAGS);
	}
	return NO_SUCH_CASE;
}

/* Plays "cache" and the cases that begin with "cache-". One entry of 100 bytes in a page cache is filled, read past its
   end, read after it was thrown out, or left behind when the cache's memory gets a new owner. The game's page manager works
   over a piece of the console's memory, as a cache's owner sets it up. */
static long cache_case(const char *name)
{
	long size, handle;
	byte *piece = (byte *)port_checks_test_console(&size), *entry;
	s_page_cache_allocator *cache;
	s_physical_block *block;
	if (!piece)
		return NO_CONSOLE_MEMORY;
	cache = physical_memory_new("xbox animation cache", 0, CACHE_SHIFT, 0x20, block_gone, block_busy, 0,
		&pages_allocator);
	XPhysicalProtect(piece, size, PAGE_READWRITE);
	g_animation_cache_memory = (dword)piece;
	cache->set_page_count(size >> CACHE_SHIFT);
	handle = physical_memory_allocator_reserve(cache, ENTRY_BYTES, 1);
	if (handle == NONE)
		return CALL_FAILED;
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
		/* the byte after the entry's last sector, in its last page: a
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
			return CALL_FAILED;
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

/* The cases with single records of a pool: given back, handed out again, read and written. The pool lies in the game state,
   but for "other". In "off" a setting leaves the pools unmarked, and in "unnamed" the game has not taken the state's
   memory */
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
		/* the last record in use, and the first of the free ones after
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

/* The cases with a pool whose records lie outside the game state, in memory that checks.c follows from owner to
   owner: a
   pool in a block of the page allocator, and one made anew over the console's memory */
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
		again = (byte *)VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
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
			return NO_CONSOLE_MEMORY;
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
		port_checks_pass_begin();
		game_state_modules_call_before_load(0);
		port_checks_test_restore();
		game_state_modules_call_after_load(0);
		port_checks_test_keep();
		port_checks_pass_end();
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

/* What the checkers find without this folder's marks: a fault in a block of the host's allocator and on the stack, and one
   place for each kind of the undefined-behavior checker. "& 0" drops what such a place gives, since main takes a result
   below 0 for a case that could not be played */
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

/* Plays the case of this name for main (pools_test_host.c). The result is below 0 when the case could not be played. The
   state's memory is taken first, as the game does it, but for "unnamed" */
extern "C" long __cdecl port_checks_test_case(const char *name)
{
	long whole;
	char *state = port_checks_test_state(&whole);
	if (strcmp(name, "unnamed") != 0 && game_state_cache_allocate(whole - 0x100, 0x100) != state)
		return NO_STATE;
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
		return NO_POOL;
	long result = record_case(name);
	if (result == NO_SUCH_CASE)
		result = followed_pool_case(name);
	if (result == NO_SUCH_CASE)
		result = whole_state_case(name, state, whole);
	return result == NO_SUCH_CASE ? host_case(name) : result;
}
