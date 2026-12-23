/* port/checks/checks.c: what a program built with the compiler's address
   checker needs of the port. In any other program this file is empty: all
   of it stands under the compiler's own word for "the address checker is
   on", and port/checks/run.py is what turns that on.

   1. How the checker starts (the two functions it asks the program for
      its options): it goes on after a finding, so one run lists many; it
      looks for no memory left at the end, as the game ends the way the
      console's did, with everything still in use; it takes no signal stack
      of its own, as the runtime gives each thread one and takes it back
      (two owners would free one stack twice); and it keeps its own memory
      small, since the game, its fixed places and the checker's map of the
      memory share the 4 GB of addresses a 32-bit program has.

   2. The game's own pools. The checker knows the blocks of the host's
      allocator. The game keeps most of what it makes in pools of its own,
      tables of records of one size inside the game state's memory
      (include/data_array.h), which the checker would take for one piece
      that is always in use. This file marks each record there for it: a
      record that is free is closed, and a use of one is reported
      ("use-after-poison"); a record that the pool hands out is opened in
      its own size.

      The game's source is not changed for it. The linker's wrap puts a
      function of this file in front of the pool's own (run.py names them
      to it), for the calls that come from other files:

        record_pool_allocate            a new record: opened
        datum_new_at_index_with_salt,
        function_16b990                 a new record at a place asked for
        record_pool_release             a record given back: closed
        record_pool_release_all,
        function_16b790, function_16b6b0  all of them given back, or the
                                        table made anew over records that
                                        are there: every record by what it
                                        holds
        game_state_cache_allocate       the game state's memory is taken:
                                        its place and size are kept
        game_state_modules_call_before_load,
        game_state_modules_call_after_load  around a load of the whole game
                                        state: all open while it is read,
                                        then every record by what it holds
        game_state_cache_write,
        function_1241b0, function_1995a0  the whole game state is written:
                                        to its copy on the disk, to a
                                        saved game, or packed for a player
                                        who joins; all open for as long
        data_dispose                    a pool is given up: opened, forgotten
        XPhysicalProtect, VirtualAlloc,
        VirtualFree                     memory gets a new owner or goes
                                        back: opened, and what was marked
                                        in it forgotten

      What is marked. A free record's first two bytes are its mark of
      being free (0), which the pool's own code and every walk over a pool
      read, so the first 8 bytes of each record stay open, and so do the
      bytes that share a step of 8 with a neighbour: the checker keeps one
      mark for 8 bytes. A record of 16 bytes or less is never closed.

      Which pools. Those whose records lie in memory this file can follow
      from owner to owner:

        the game state's memory, which the game takes once and keeps;
        the console's memory outside it (a level's own data, the menus'
        heap, the caches), where every piece the game hands out passes
        through one call of the console's (XPhysicalProtect): the piece is
        opened there and the pools in it are forgotten, so the next owner
        finds it whole. A run that marked such pools without this reported
        the next level's read from the disc as a write into free records;
        a block of the game's own page allocator (VirtualAlloc), opened and
        forgotten when it is given back (VirtualFree).

      A pool given up (data_dispose) is opened and forgotten too. A pool
      in any other memory (a block of the host's allocator) is left alone.
      HALO2_PORT_CHECKS_POOLS=state marks the game state's pools alone, and
      =0 none.

      A pass over the whole state inside another (a saved game is written
      after a load of the last save) is counted, and the records are closed
      again when the outermost one ends. Such a pass is over the game
      state: the pools outside it stay as they are.

   3. The game's page caches. Textures, geometry, animations and sounds
      each live in one piece of the console's memory that a manager of the
      game's cuts into blocks of whole pages (include/physical_memory.h,
      src/unknown_13d170.cpp). The manager keeps no address, only page
      numbers, so the piece's address is read from the global its owner
      keeps it in. The pages no block has are closed, and of a new block
      only the bytes its owner asked for are opened, with the rest of the
      512 bytes they end in: the game reads an entry from the map file in
      whole sectors (the three callers round the size up so), on the
      console as here. A read or a write further past an entry's end is
      reported unless it lands in the next block.
      The manager's functions are called from other files (the linker's
      wrap stands in front of them there); what it throws out by itself
      inside such a call is found by comparing its blocks with those marked
      before. HALO2_PORT_CHECKS_CACHES=pages opens a block's pages whole,
      and =0 leaves the caches unmarked.

   Names: the records' layouts and the functions' names and arguments are
   the game source's own (include/data_array.h, include/physical_memory.h,
   src/unknown_16b570.cpp, src/unknown_16b5d0.cpp, src/unknown_13d170.cpp,
   src/game_state_modules.cpp, src/unknown_123b30.cpp,
   src/unknown_214f10.cpp, and the caches' owners src/unknown_12c0d0.cpp,
   src/unknown_12d9f0.cpp, src/animation_cache.cpp, src/unknown_218850.cpp). */

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define PORT_CHECKS_ADDRESS 1
#endif
#endif

#ifndef PORT_CHECKS_ADDRESS

/* a program without the address checker: nothing */
typedef int port_checks_nothing;

#else

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the checker's own calls for memory a program marks by hand */
void __asan_poison_memory_region(void const volatile *address, size_t size);
void __asan_unpoison_memory_region(void const volatile *address, size_t size);
const char *__asan_default_options(void);
const char *__ubsan_default_options(void);

__attribute__((no_sanitize("address"))) const char *__asan_default_options(void)
{
	return "halt_on_error=0:detect_leaks=0:use_sigaltstack=0:detect_stack_use_after_return=1:"
	       "max_uar_stack_size_log=17:quarantine_size_mb=32:malloc_context_size=8:detect_odr_violation=0:"
	       "allow_user_segv_handler=1:print_stacktrace=1";
}

__attribute__((no_sanitize("address"))) const char *__ubsan_default_options(void)
{
	return "halt_on_error=0:print_stacktrace=1";
}

/* the game's record pool (include/data_array.h, s_record_pool: 0x4c bytes) */
struct port_checks_pool
{
	char name[0x20];
	int32_t maximum_count;    /* +0x20 */
	int32_t size;             /* +0x24: of one record */
	uint8_t alignment_bits;   /* +0x28 */
	uint8_t valid;            /* +0x29 */
	uint16_t flags;           /* +0x2a */
	uint32_t signature;       /* +0x2c */
	void *allocator;          /* +0x30 */
	int32_t first_free_index; /* +0x34 */
	int32_t high_water_index; /* +0x38 */
	int32_t actual_count;     /* +0x3c */
	int16_t next_salt;        /* +0x40 */
	uint16_t unknown42;       /* +0x42 */
	uint8_t *data;            /* +0x44: the records */
	uint32_t *bitmap;         /* +0x48: a bit a record in use */
};

#define PORT_CHECKS_SIGNATURE 0x64407440u /* DATA_ARRAY_SIGNATURE */
#define PORT_CHECKS_OPEN 8u               /* a record's bytes that stay open: its mark of being free is in them */
#define PORT_CHECKS_POOLS 256

typedef char port_checks_pool_size[sizeof(struct port_checks_pool) == 0x4c ? 1 : -1];

/* the game's functions keep fastcall (the console build's default) */
#define PORT_CHECKS_CALL __attribute__((fastcall))
#define PORT_CHECKS_REAL(name) __asm__("__real_" name)
#define PORT_CHECKS_WRAP(name) __asm__("__wrap_" name)

#define NAME_ALLOCATE "?record_pool_allocate@@YIJPAUs_record_pool@@@Z"
#define NAME_NEW_AT "?datum_new_at_index_with_salt@@YIJPAUs_record_pool@@J@Z"
#define NAME_NEW_ABSOLUTE "?function_16b990@@YIJPAUs_record_pool@@J@Z"
#define NAME_RELEASE "?record_pool_release@@YIXPAUs_record_pool@@J@Z"
#define NAME_RELEASE_ALL "?record_pool_release_all@@YIXPAUs_record_pool@@@Z"
#define NAME_MAKE_VALID "?function_16b790@@YIXPAUs_record_pool@@@Z"
#define NAME_OVER_RECORDS "?function_16b6b0@@YIXPAUs_record_pool@@JPAE@Z"
#define NAME_BEFORE_LOAD "?game_state_modules_call_before_load@@YIXK@Z"
#define NAME_AFTER_LOAD "?game_state_modules_call_after_load@@YIXK@Z"
#define NAME_STATE_BLOCK "?game_state_cache_allocate@@YIPAXJJ@Z"
#define NAME_STATE_WRITE "?game_state_cache_write@@YIXF@Z"
#define NAME_STATE_SAVED "?function_1241b0@@YIXPAUs_saved_game_read@@@Z"
#define NAME_STATE_PACKED "?function_1995a0@@YI_NPBEKPAEPAJKJ@Z"
#define NAME_DISPOSE "?data_dispose@@YIXPAUs_record_pool@@@Z"
#define NAME_PAGES_NEW "_VirtualAlloc@16"
#define NAME_PAGES_FREE "_VirtualFree@12"
#define NAME_NEW_OWNER "_XPhysicalProtect@12"
#define NAME_BLOCK_NEW "?function_13d370@@YGJPAUs_physical_object@@JJ@Z"
#define NAME_BLOCK_DELETE "?block_delete@s_physical_object@@QAEXJ@Z"
#define NAME_BLOCKS_FLUSH "?physical_memory_flush@@YIXPAUs_physical_object@@@Z"
#define NAME_CACHE_PAGES "?method_13d8b0@s_physical_object@@QAEXJ@Z"

int32_t PORT_CHECKS_CALL port_checks_real_allocate(struct port_checks_pool *pool) PORT_CHECKS_REAL(NAME_ALLOCATE);
int32_t PORT_CHECKS_CALL port_checks_real_new_at(struct port_checks_pool *pool, int32_t datum_index)
	PORT_CHECKS_REAL(NAME_NEW_AT);
int32_t PORT_CHECKS_CALL port_checks_real_new_absolute(struct port_checks_pool *pool, int32_t index)
	PORT_CHECKS_REAL(NAME_NEW_ABSOLUTE);
void PORT_CHECKS_CALL port_checks_real_release(struct port_checks_pool *pool, int32_t datum_index)
	PORT_CHECKS_REAL(NAME_RELEASE);
void PORT_CHECKS_CALL port_checks_real_release_all(struct port_checks_pool *pool) PORT_CHECKS_REAL(NAME_RELEASE_ALL);
void PORT_CHECKS_CALL port_checks_real_make_valid(struct port_checks_pool *pool) PORT_CHECKS_REAL(NAME_MAKE_VALID);
void PORT_CHECKS_CALL port_checks_real_over_records(struct port_checks_pool *pool, int32_t maximum_count,
	uint8_t *records) PORT_CHECKS_REAL(NAME_OVER_RECORDS);
void PORT_CHECKS_CALL port_checks_real_before_load(uint32_t flags) PORT_CHECKS_REAL(NAME_BEFORE_LOAD);
void PORT_CHECKS_CALL port_checks_real_after_load(uint32_t flags) PORT_CHECKS_REAL(NAME_AFTER_LOAD);
void *PORT_CHECKS_CALL port_checks_real_state_block(int32_t cpu_size, int32_t gpu_size)
	PORT_CHECKS_REAL(NAME_STATE_BLOCK);
void PORT_CHECKS_CALL port_checks_real_state_write(int32_t slot) PORT_CHECKS_REAL(NAME_STATE_WRITE);
void PORT_CHECKS_CALL port_checks_real_state_saved(void *read) PORT_CHECKS_REAL(NAME_STATE_SAVED);
uint8_t PORT_CHECKS_CALL port_checks_real_state_packed(const uint8_t *source, uint32_t source_size,
	uint8_t *destination, int32_t *packed_size, uint32_t capacity, int32_t level) PORT_CHECKS_REAL(NAME_STATE_PACKED);

int32_t PORT_CHECKS_CALL port_checks_allocate(struct port_checks_pool *pool) PORT_CHECKS_WRAP(NAME_ALLOCATE);
int32_t PORT_CHECKS_CALL port_checks_new_at(struct port_checks_pool *pool, int32_t datum_index)
	PORT_CHECKS_WRAP(NAME_NEW_AT);
int32_t PORT_CHECKS_CALL port_checks_new_absolute(struct port_checks_pool *pool, int32_t index)
	PORT_CHECKS_WRAP(NAME_NEW_ABSOLUTE);
void PORT_CHECKS_CALL port_checks_release(struct port_checks_pool *pool, int32_t datum_index)
	PORT_CHECKS_WRAP(NAME_RELEASE);
void PORT_CHECKS_CALL port_checks_release_all(struct port_checks_pool *pool) PORT_CHECKS_WRAP(NAME_RELEASE_ALL);
void PORT_CHECKS_CALL port_checks_make_valid(struct port_checks_pool *pool) PORT_CHECKS_WRAP(NAME_MAKE_VALID);
void PORT_CHECKS_CALL port_checks_over_records(struct port_checks_pool *pool, int32_t maximum_count,
	uint8_t *records) PORT_CHECKS_WRAP(NAME_OVER_RECORDS);
void PORT_CHECKS_CALL port_checks_before_load(uint32_t flags) PORT_CHECKS_WRAP(NAME_BEFORE_LOAD);
void PORT_CHECKS_CALL port_checks_after_load(uint32_t flags) PORT_CHECKS_WRAP(NAME_AFTER_LOAD);
void *PORT_CHECKS_CALL port_checks_state_block(int32_t cpu_size, int32_t gpu_size) PORT_CHECKS_WRAP(NAME_STATE_BLOCK);
void PORT_CHECKS_CALL port_checks_state_write(int32_t slot) PORT_CHECKS_WRAP(NAME_STATE_WRITE);
void PORT_CHECKS_CALL port_checks_state_saved(void *read) PORT_CHECKS_WRAP(NAME_STATE_SAVED);
uint8_t PORT_CHECKS_CALL port_checks_state_packed(const uint8_t *source, uint32_t source_size, uint8_t *destination,
	int32_t *packed_size, uint32_t capacity, int32_t level) PORT_CHECKS_WRAP(NAME_STATE_PACKED);

/* the game's other calls this file stands in front of: a pool given up,
   the console's two page calls as the game makes them (stdcall), and the
   page manager's four functions (two of them members, thiscall) */
#define PORT_CHECKS_STD __attribute__((stdcall))
#define PORT_CHECKS_THIS __attribute__((thiscall))
struct port_checks_manager;
void PORT_CHECKS_CALL port_checks_real_dispose(struct port_checks_pool *pool) PORT_CHECKS_REAL(NAME_DISPOSE);
void *PORT_CHECKS_STD port_checks_real_pages_new(void *address, uint32_t size, uint32_t type, uint32_t protection)
	PORT_CHECKS_REAL(NAME_PAGES_NEW);
int32_t PORT_CHECKS_STD port_checks_real_pages_free(void *address, uint32_t size, uint32_t type)
	PORT_CHECKS_REAL(NAME_PAGES_FREE);
void PORT_CHECKS_STD port_checks_real_new_owner(void *address, uint32_t size, uint32_t protection)
	PORT_CHECKS_REAL(NAME_NEW_OWNER);
int32_t PORT_CHECKS_STD port_checks_real_block_new(struct port_checks_manager *manager, int32_t size, int32_t type)
	PORT_CHECKS_REAL(NAME_BLOCK_NEW);
void PORT_CHECKS_THIS port_checks_real_block_delete(struct port_checks_manager *manager, int32_t handle)
	PORT_CHECKS_REAL(NAME_BLOCK_DELETE);
void PORT_CHECKS_CALL port_checks_real_blocks_flush(struct port_checks_manager *manager)
	PORT_CHECKS_REAL(NAME_BLOCKS_FLUSH);
void PORT_CHECKS_THIS port_checks_real_cache_pages(struct port_checks_manager *manager, int32_t pages)
	PORT_CHECKS_REAL(NAME_CACHE_PAGES);

void PORT_CHECKS_CALL port_checks_dispose(struct port_checks_pool *pool) PORT_CHECKS_WRAP(NAME_DISPOSE);
void *PORT_CHECKS_STD port_checks_pages_new(void *address, uint32_t size, uint32_t type, uint32_t protection)
	PORT_CHECKS_WRAP(NAME_PAGES_NEW);
int32_t PORT_CHECKS_STD port_checks_pages_free(void *address, uint32_t size, uint32_t type)
	PORT_CHECKS_WRAP(NAME_PAGES_FREE);
void PORT_CHECKS_STD port_checks_new_owner(void *address, uint32_t size, uint32_t protection)
	PORT_CHECKS_WRAP(NAME_NEW_OWNER);
int32_t PORT_CHECKS_STD port_checks_block_new(struct port_checks_manager *manager, int32_t size, int32_t type)
	PORT_CHECKS_WRAP(NAME_BLOCK_NEW);
void PORT_CHECKS_THIS port_checks_block_delete(struct port_checks_manager *manager, int32_t handle)
	PORT_CHECKS_WRAP(NAME_BLOCK_DELETE);
void PORT_CHECKS_CALL port_checks_blocks_flush(struct port_checks_manager *manager)
	PORT_CHECKS_WRAP(NAME_BLOCKS_FLUSH);
void PORT_CHECKS_THIS port_checks_cache_pages(struct port_checks_manager *manager, int32_t pages)
	PORT_CHECKS_WRAP(NAME_CACHE_PAGES);

/* ---- the memory this file can follow ---- */

/* the console's memory as the game addresses it: taken whole at the start
   (src/unknown_12b400.cpp) and handed out piece by piece from there */
#define PORT_CHECKS_CONSOLE_START 0x80000000u
#define PORT_CHECKS_CONSOLE_END 0x84000000u
#define PORT_CHECKS_PAGE 0x1000u
#define PORT_CHECKS_REGIONS 1024

/* the pools that are marked: the game's record, and this file's own note
   of where its records were when it was marked last, so that a pool can
   be opened and forgotten without a look at a record that may be gone */
struct port_checks_marked
{
	struct port_checks_pool *pool;
	uint8_t *data;
	size_t bytes;
	int in_state;
};
static struct port_checks_marked port_checks_pools[PORT_CHECKS_POOLS];
static int port_checks_pool_count;
static uintptr_t port_checks_state_start, port_checks_state_end;
/* the blocks of the game's page allocator that are in use */
static struct { uintptr_t start, end; } port_checks_regions[PORT_CHECKS_REGIONS];
static int port_checks_region_count, port_checks_regions_lost;
static int port_checks_pool_mode = -1;  /* 0 none, 1 the game state's, 2 every pool that can be followed */
static int port_checks_cache_mode = -1; /* 0 none, 1 pages no block has, 2 and the bytes behind an entry's last sector */
static int port_checks_whole; /* passes over the whole state that are going on */
static volatile int port_checks_lock;

/* counts, said in the run's own output as they grow (each time one of
   them doubles, and at each of the first passes over the whole state), so
   a run that is ended from outside has them to its last doubling */
volatile unsigned long port_checks_pools_marked, port_checks_records_closed, port_checks_records_opened;
volatile unsigned long port_checks_passes, port_checks_pools_outside, port_checks_pools_forgotten;
volatile unsigned long port_checks_blocks_opened, port_checks_blocks_closed, port_checks_caches_marked;

static void port_checks_say(const char *what)
{
	fprintf(stderr, "port checks: %s: %lu pools marked (%lu outside the game state, %lu forgotten), %lu records "
		"closed and %lu opened, %lu passes over the whole state; %lu caches marked, %lu blocks opened and %lu "
		"closed\n", what, port_checks_pools_marked, port_checks_pools_outside, port_checks_pools_forgotten,
		port_checks_records_closed, port_checks_records_opened, port_checks_passes, port_checks_caches_marked,
		port_checks_blocks_opened, port_checks_blocks_closed);
}

static int port_checks_doubled(unsigned long count)
{
	return count >= 16 && !(count & (count - 1));
}

static void port_checks_take(void)
{
	while (__sync_lock_test_and_set(&port_checks_lock, 1))
		while (port_checks_lock)
			__asm__ __volatile__("pause");
}

static void port_checks_give(void)
{
	__sync_lock_release(&port_checks_lock);
}

static void port_checks_settings(void)
{
	const char *setting;
	if (port_checks_pool_mode >= 0)
		return;
	setting = getenv("HALO2_PORT_CHECKS_CACHES");
	port_checks_cache_mode = !setting ? 2 : !strcmp(setting, "0") ? 0 : !strcmp(setting, "pages") ? 1 : 2;
	setting = getenv("HALO2_PORT_CHECKS_POOLS");
	port_checks_pool_mode = !setting ? 2 : !strcmp(setting, "0") ? 0 : !strcmp(setting, "state") ? 1 : 2;
}

/* the game state's memory: a pool in [start, start + size) is marked. The
   block is new to the game, so nothing in it is closed and no pool is
   known in it (the game makes its pools after it has the block). A test
   names its own block with this */
void port_checks_state_memory(void *start, size_t size)
{
	int i, kept = 0;
	port_checks_take();
	port_checks_state_start = (uintptr_t)start;
	port_checks_state_end = (uintptr_t)start + size;
	for (i = 0; i < port_checks_pool_count; i++)
		if (!port_checks_pools[i].in_state)
			port_checks_pools[kept++] = port_checks_pools[i];
	port_checks_pool_count = kept;
	port_checks_whole = 0;
	port_checks_give();
	if (start && size)
	{
		__asan_unpoison_memory_region(start, size);
		fprintf(stderr, "port checks: the game state's memory is at %p, %lu bytes: the pools in it are marked for "
			"the address checker\n", start, (unsigned long)size);
	}
}

static int port_checks_in_state(uintptr_t start, uintptr_t end)
{
	return port_checks_state_end && start >= port_checks_state_start && end <= port_checks_state_end;
}

/* whether [start, end) lies in memory whose every change of owner passes
   through this file: the console's memory, or a block of the game's page
   allocator that is in use */
static int port_checks_followed(uintptr_t start, uintptr_t end)
{
	int i, found = 0;
	if (start >= PORT_CHECKS_CONSOLE_START && end <= PORT_CHECKS_CONSOLE_END)
		return 1;
	if (port_checks_regions_lost)
		return 0;
	port_checks_take();
	for (i = 0; i < port_checks_region_count && !found; i++)
		found = start >= port_checks_regions[i].start && end <= port_checks_regions[i].end;
	port_checks_give();
	return found;
}

/* 0: the pool is left alone; 1: it lies in the game state; 2: outside it,
   in memory that can be followed */
static int port_checks_wanted(const struct port_checks_pool *pool)
{
	uintptr_t records, end;
	port_checks_settings();
	if (!port_checks_pool_mode || !pool || pool->signature != PORT_CHECKS_SIGNATURE || !pool->data)
		return 0;
	if (pool->size <= (int32_t)(2 * PORT_CHECKS_OPEN) || pool->maximum_count <= 0)
		return 0;
	records = (uintptr_t)pool->data;
	end = records + (uintptr_t)pool->size * (uintptr_t)pool->maximum_count;
	if (end <= records)
		return 0;
	if (port_checks_in_state(records, end))
		return 1;
	return port_checks_pool_mode == 2 && port_checks_followed(records, end) ? 2 : 0;
}

/* the pool is noted with where its records are now; one that was noted
   with other records has those opened first */
static void port_checks_known(struct port_checks_pool *pool, int wanted)
{
	int i, new_pool = 0;
	uint8_t *old = NULL;
	size_t old_bytes = 0, bytes = (size_t)pool->size * (size_t)pool->maximum_count;
	port_checks_take();
	for (i = 0; i < port_checks_pool_count; i++)
		if (port_checks_pools[i].pool == pool)
			break;
	if (i == port_checks_pool_count && i < PORT_CHECKS_POOLS)
	{
		port_checks_pool_count++;
		port_checks_pools[i].pool = pool;
		port_checks_pools[i].data = NULL;
		port_checks_pools[i].bytes = 0;
		port_checks_pools_marked++;
		if (wanted == 2)
			port_checks_pools_outside++;
		new_pool = 1;
	}
	if (i < port_checks_pool_count)
	{
		if (port_checks_pools[i].data && (port_checks_pools[i].data != pool->data || port_checks_pools[i].bytes != bytes))
		{
			old = port_checks_pools[i].data;
			old_bytes = port_checks_pools[i].bytes;
		}
		port_checks_pools[i].data = pool->data;
		port_checks_pools[i].bytes = bytes;
		port_checks_pools[i].in_state = wanted == 1;
	}
	port_checks_give();
	if (old)
		__asan_unpoison_memory_region(old, old_bytes);
	if (new_pool && (port_checks_pools_marked == 1 || port_checks_doubled(port_checks_pools_marked)))
		port_checks_say("a pool");
}

/* the pool is opened and forgotten, by this file's own note of it */
static void port_checks_forget(struct port_checks_pool *pool)
{
	int i;
	uint8_t *data = NULL;
	size_t bytes = 0;
	port_checks_take();
	for (i = 0; i < port_checks_pool_count; i++)
		if (port_checks_pools[i].pool == pool)
		{
			data = port_checks_pools[i].data;
			bytes = port_checks_pools[i].bytes;
			port_checks_pools[i] = port_checks_pools[--port_checks_pool_count];
			port_checks_pools_forgotten++;
			break;
		}
	port_checks_give();
	if (data)
		__asan_unpoison_memory_region(data, bytes);
}

static uint8_t *port_checks_record(const struct port_checks_pool *pool, int32_t index)
{
	return pool->data + (size_t)pool->size * (size_t)index;
}

/* a free record: closed past its first bytes. The checker closes whole
   steps of 8 bytes only, so what a neighbour shares stays open */
static void port_checks_close(const struct port_checks_pool *pool, int32_t index, int in_state)
{
	uint8_t *record = port_checks_record(pool, index);
	if (in_state && port_checks_whole)
		return; /* a pass over the whole state is going on: its end closes what is free then */
	__asan_poison_memory_region(record + PORT_CHECKS_OPEN, (size_t)pool->size - PORT_CHECKS_OPEN);
	if (port_checks_doubled(++port_checks_records_closed) && port_checks_records_closed >= 4096)
		port_checks_say("records closed");
}

static void port_checks_open(const struct port_checks_pool *pool, int32_t index)
{
	__asan_unpoison_memory_region(port_checks_record(pool, index), (size_t)pool->size);
	port_checks_records_opened++;
}

static void port_checks_open_all(const struct port_checks_pool *pool)
{
	__asan_unpoison_memory_region(pool->data, (size_t)pool->size * (size_t)pool->maximum_count);
}

/* every record by what it holds: its first two bytes are 0 when it is free */
static void port_checks_by_content(const struct port_checks_pool *pool, int in_state)
{
	int32_t index;
	port_checks_open_all(pool);
	for (index = 0; index < pool->maximum_count; index++)
	{
		int16_t salt;
		memcpy(&salt, port_checks_record(pool, index), sizeof(salt));
		if (!salt)
			port_checks_close(pool, index, in_state);
	}
}

static int port_checks_index_in(const struct port_checks_pool *pool, int32_t index)
{
	return index >= 0 && index < pool->maximum_count;
}

/* the place record_pool_allocate will take: the first free one from its
   first_free_index below the high water, else the high water itself
   (src/unknown_16b570.cpp). The pool clears the record before it returns,
   so the record must be open before the call */
static int32_t port_checks_next_place(const struct port_checks_pool *pool)
{
	int32_t index;
	for (index = pool->first_free_index; index >= 0 && index < pool->high_water_index; index++)
		if (!(pool->bitmap[index >> 5] & (1u << (index & 0x1f))))
			return index;
	return pool->high_water_index < pool->maximum_count ? pool->high_water_index : -1;
}

int32_t PORT_CHECKS_CALL port_checks_allocate(struct port_checks_pool *pool)
{
	int wanted = port_checks_wanted(pool);
	if (wanted)
	{
		int32_t place = port_checks_next_place(pool);
		port_checks_known(pool, wanted);
		if (port_checks_index_in(pool, place))
			port_checks_open(pool, place);
	}
	return port_checks_real_allocate(pool);
}

int32_t PORT_CHECKS_CALL port_checks_new_at(struct port_checks_pool *pool, int32_t datum_index)
{
	int32_t index = datum_index & 0xffff, result;
	int wanted = port_checks_wanted(pool);
	int marked = wanted && port_checks_index_in(pool, index);
	if (marked)
	{
		port_checks_known(pool, wanted);
		port_checks_open(pool, index);
	}
	result = port_checks_real_new_at(pool, datum_index);
	if (marked && result == -1)
		port_checks_by_content(pool, wanted == 1); /* refused: the place was in use, or is free as before */
	return result;
}

int32_t PORT_CHECKS_CALL port_checks_new_absolute(struct port_checks_pool *pool, int32_t index)
{
	int32_t result;
	int wanted = port_checks_wanted(pool);
	int marked = wanted && port_checks_index_in(pool, index);
	if (marked)
	{
		port_checks_known(pool, wanted);
		port_checks_open(pool, index);
	}
	result = port_checks_real_new_absolute(pool, index);
	if (marked && result == -1)
		port_checks_by_content(pool, wanted == 1);
	return result;
}

void PORT_CHECKS_CALL port_checks_release(struct port_checks_pool *pool, int32_t datum_index)
{
	int32_t index = datum_index & 0xffff;
	int wanted;
	port_checks_real_release(pool, datum_index);
	wanted = port_checks_wanted(pool);
	if (wanted && port_checks_index_in(pool, index))
	{
		port_checks_known(pool, wanted);
		port_checks_close(pool, index, wanted == 1);
	}
}

void PORT_CHECKS_CALL port_checks_release_all(struct port_checks_pool *pool)
{
	int wanted = port_checks_wanted(pool);
	if (wanted)
		port_checks_open_all(pool); /* the pool may fill every record with its own mark of unused memory */
	port_checks_real_release_all(pool);
	wanted = wanted ? port_checks_wanted(pool) : 0;
	if (wanted)
	{
		port_checks_known(pool, wanted);
		port_checks_by_content(pool, wanted == 1);
	}
}

void PORT_CHECKS_CALL port_checks_make_valid(struct port_checks_pool *pool)
{
	int wanted = port_checks_wanted(pool);
	if (wanted)
		port_checks_open_all(pool);
	port_checks_real_make_valid(pool);
	wanted = wanted ? port_checks_wanted(pool) : 0;
	if (wanted)
	{
		port_checks_known(pool, wanted);
		port_checks_by_content(pool, wanted == 1);
	}
}

void PORT_CHECKS_CALL port_checks_over_records(struct port_checks_pool *pool, int32_t maximum_count, uint8_t *records)
{
	int wanted;
	if (port_checks_wanted(pool))
		port_checks_open_all(pool); /* the records it had */
	port_checks_real_over_records(pool, maximum_count, records);
	wanted = port_checks_wanted(pool);
	if (wanted)
	{
		port_checks_known(pool, wanted);
		port_checks_by_content(pool, wanted == 1);
	}
	else
		port_checks_forget(pool); /* its new records lie where this file cannot follow */
}

/* a pool is given up: the game clears its record and hands its memory
   back to the pool's allocator (src/unknown_16b5d0.cpp) */
void PORT_CHECKS_CALL port_checks_dispose(struct port_checks_pool *pool)
{
	port_checks_forget(pool);
	port_checks_real_dispose(pool);
}

/* all marked pools of the game state open (a whole read or write of the
   state passes over the free records too), or by what they hold again */
void port_checks_pools_open(void)
{
	int i;
	port_checks_take();
	port_checks_whole++;
	for (i = 0; i < port_checks_pool_count; i++)
		if (port_checks_pools[i].in_state && port_checks_wanted(port_checks_pools[i].pool) == 1)
			port_checks_open_all(port_checks_pools[i].pool);
	port_checks_give();
	if (++port_checks_passes <= 16 || port_checks_doubled(port_checks_passes))
		port_checks_say("a pass over the whole game state");
}

void port_checks_pools_by_content(void)
{
	int i;
	port_checks_take();
	if (port_checks_whole > 0)
		port_checks_whole--;
	for (i = 0; !port_checks_whole && i < port_checks_pool_count; i++)
		if (port_checks_pools[i].in_state && port_checks_wanted(port_checks_pools[i].pool) == 1)
			port_checks_by_content(port_checks_pools[i].pool, 1);
	port_checks_give();
}

void PORT_CHECKS_CALL port_checks_before_load(uint32_t flags)
{
	port_checks_real_before_load(flags);
	port_checks_pools_open();
}

void PORT_CHECKS_CALL port_checks_after_load(uint32_t flags)
{
	port_checks_pools_by_content();
	port_checks_real_after_load(flags);
}

void *PORT_CHECKS_CALL port_checks_state_block(int32_t cpu_size, int32_t gpu_size)
{
	void *block = port_checks_real_state_block(cpu_size, gpu_size);
	if (block && cpu_size > 0 && gpu_size >= 0)
		port_checks_state_memory(block, (size_t)cpu_size + (size_t)gpu_size);
	return block;
}

void PORT_CHECKS_CALL port_checks_state_write(int32_t slot)
{
	port_checks_pools_open();
	port_checks_real_state_write(slot);
	port_checks_pools_by_content();
}

void PORT_CHECKS_CALL port_checks_state_saved(void *read)
{
	port_checks_pools_open();
	port_checks_real_state_saved(read);
	port_checks_pools_by_content();
}

/* the game's packer takes any memory: only a call that packs the game
   state from its start is a pass over it */
uint8_t PORT_CHECKS_CALL port_checks_state_packed(const uint8_t *source, uint32_t source_size, uint8_t *destination,
	int32_t *packed_size, uint32_t capacity, int32_t level)
{
	int whole = port_checks_state_end && (uintptr_t)source == port_checks_state_start;
	uint8_t result;
	if (whole)
		port_checks_pools_open();
	result = port_checks_real_state_packed(source, source_size, destination, packed_size, capacity, level);
	if (whole)
		port_checks_pools_by_content();
	return result;
}

/* ---- the page caches ---- */

/* the game's page manager (include/physical_memory.h, s_physical_object:
   0x70 bytes) and one of its blocks (s_physical_block: 0x18 bytes) */
struct port_checks_manager
{
	char name[0x20];
	void *delete_proc, *busy_proc, *state_proc; /* +0x20 */
	int32_t state;                              /* +0x2c */
	int32_t page_count;                         /* +0x30 */
	int32_t page_shift;                         /* +0x34 */
	int32_t time, first, last;                  /* +0x38 */
	int32_t limits[8];                          /* +0x44 */
	struct port_checks_pool *blocks;            /* +0x64 */
	uint32_t signature;                         /* +0x68 */
	void *allocator;                            /* +0x6c */
};
struct port_checks_block
{
	int16_t salt, unknown02;
	int32_t pages;  /* +0x4 */
	int32_t offset; /* +0x8: its first page */
	int32_t next, previous, time;
};
typedef char port_checks_manager_size[sizeof(struct port_checks_manager) == 0x70 ? 1 : -1];
typedef char port_checks_block_size[sizeof(struct port_checks_block) == 0x18 ? 1 : -1];

#define PORT_CHECKS_MANAGER_SIGNATURE 0x77656565u
#define PORT_CHECKS_BLOCKS 0x400

/* the globals the caches' owners keep their piece's address in; weak, so
   that a program without the game's files links */
extern uint32_t port_checks_texture_base __asm__("?g_4e6460@@3KA") __attribute__((weak));
extern uint32_t port_checks_geometry_base __asm__("?g_4e6494@@3KA") __attribute__((weak));
extern uint32_t port_checks_animation_base __asm__("?g_animation_cache_memory@@3KA") __attribute__((weak));
extern uint32_t port_checks_sound_base __asm__("?g_502108@@3KA") __attribute__((weak));

struct port_checks_cache
{
	const char *name;      /* the manager's own name */
	uint32_t *base_place;  /* where its owner keeps the piece's address */
	struct port_checks_manager *manager; /* NULL: not marked now */
	uintptr_t base;
	int32_t pages, shift;
	struct { int16_t salt; int32_t offset, pages; } mine[PORT_CHECKS_BLOCKS]; /* the blocks as marked */
};
static struct port_checks_cache port_checks_caches[] = {
	{ "xbox texture cache", &port_checks_texture_base },
	{ "xbox geometry cache", &port_checks_geometry_base },
	{ "xbox animation cache", &port_checks_animation_base },
	{ "xbox sound cache", &port_checks_sound_base },
};
#define PORT_CHECKS_CACHE_COUNT ((int)(sizeof(port_checks_caches) / sizeof(port_checks_caches[0])))

static uintptr_t port_checks_cache_bytes(const struct port_checks_cache *cache, int32_t pages)
{
	return (uintptr_t)pages << cache->shift;
}

/* a block of the manager's as it is now, or 0 when the record is free (a
   free record is closed past its first bytes, so only those are read) */
static int port_checks_block_now(const struct port_checks_manager *manager, int32_t index, int16_t *salt,
	int32_t *offset, int32_t *pages)
{
	const uint8_t *record = manager->blocks->data + (size_t)index * sizeof(struct port_checks_block);
	memcpy(salt, record, sizeof(*salt));
	if (!*salt)
		return 0;
	memcpy(pages, record + 4, sizeof(*pages));
	memcpy(offset, record + 8, sizeof(*offset));
	return 1;
}

static int32_t port_checks_block_count(const struct port_checks_manager *manager)
{
	int32_t count = manager->blocks ? manager->blocks->maximum_count : 0;
	return count < 0 ? 0 : count > PORT_CHECKS_BLOCKS ? PORT_CHECKS_BLOCKS : count;
}

static void port_checks_cache_open(struct port_checks_cache *cache)
{
	if (cache->manager)
		__asan_unpoison_memory_region((void *)cache->base, port_checks_cache_bytes(cache, cache->pages));
	cache->manager = NULL;
}

/* the cache is marked from the manager's blocks as they are: the pages no
   block has are closed, in the order of the pages, so that no byte of a
   block in use is closed at any moment (other threads read them) */
static void port_checks_cache_mark(struct port_checks_cache *cache, struct port_checks_manager *manager)
{
	int32_t count = port_checks_block_count(manager), index, cursor = 0;
	uintptr_t base = cache->base_place ? *cache->base_place : 0;
	uintptr_t bytes = (uintptr_t)manager->page_count << manager->page_shift;
	port_checks_cache_open(cache);
	if (!base || manager->page_count <= 0 || manager->page_shift < 3 || manager->page_shift > 20 ||
		base < PORT_CHECKS_CONSOLE_START || base + bytes > PORT_CHECKS_CONSOLE_END || base + bytes <= base)
		return;
	cache->base = base;
	cache->pages = manager->page_count;
	cache->shift = manager->page_shift;
	for (index = 0; index < PORT_CHECKS_BLOCKS; index++)
		cache->mine[index].salt = 0;
	for (index = 0; index < count; index++)
	{
		int16_t salt;
		int32_t offset = 0, pages = 0;
		if (port_checks_block_now(manager, index, &salt, &offset, &pages) && offset >= 0 && pages > 0 &&
			offset + pages <= cache->pages)
		{
			cache->mine[index].salt = salt;
			cache->mine[index].offset = offset;
			cache->mine[index].pages = pages;
		}
	}
	for (;;)
	{
		/* the block that begins lowest at or after the cursor */
		int32_t next = cache->pages, end = cache->pages;
		for (index = 0; index < count; index++)
			if (cache->mine[index].salt && cache->mine[index].offset + cache->mine[index].pages > cursor &&
				cache->mine[index].offset < next)
			{
				next = cache->mine[index].offset;
				end = next + cache->mine[index].pages;
			}
		if (next > cursor)
			__asan_poison_memory_region((void *)(base + port_checks_cache_bytes(cache, cursor)),
				port_checks_cache_bytes(cache, next - cursor));
		if (next >= cache->pages)
			break;
		cursor = end;
	}
	cache->manager = manager;
	port_checks_caches_marked++;
	fprintf(stderr, "port checks: the %s is at %p, %ld pages of %ld bytes: the pages no block has are closed%s\n",
		cache->name, (void *)base, (long)cache->pages, 1L << cache->shift,
		port_checks_cache_mode == 2 ? ", and the bytes behind each new entry's last 512" : "");
}

/* the cache of a manager, marked when it can be; NULL for a manager this
   file does not mark (the fonts' pixels, the decals' vertices, the vertex
   programs: no piece of the console's memory of their own) */
static struct port_checks_cache *port_checks_cache_of(struct port_checks_manager *manager, int mark)
{
	int i;
	port_checks_settings();
	if (!port_checks_cache_mode || !manager || manager->signature != PORT_CHECKS_MANAGER_SIGNATURE || !manager->blocks)
		return NULL;
	for (i = 0; i < PORT_CHECKS_CACHE_COUNT; i++)
	{
		struct port_checks_cache *cache = &port_checks_caches[i];
		if (!cache->base_place || strncmp(manager->name, cache->name, sizeof(manager->name)) != 0)
			continue;
		if (cache->manager == manager && (cache->base != *cache->base_place || cache->pages != manager->page_count))
			port_checks_cache_open(cache); /* its owner gave it another piece */
		if (cache->manager != manager && mark)
			port_checks_cache_mark(cache, manager);
		return cache->manager == manager ? cache : NULL;
	}
	return NULL;
}

/* after a call of the manager's: the blocks that are gone are closed, then
   the new ones are opened, the one just made in the bytes asked for and
   the rest of their last sector */
#define PORT_CHECKS_SECTOR 512u
static void port_checks_cache_follow(struct port_checks_cache *cache, int32_t handle, int32_t size)
{
	struct port_checks_manager *manager = cache->manager;
	int32_t count = port_checks_block_count(manager), index;
	for (index = 0; index < count; index++)
	{
		int16_t salt;
		int32_t offset = 0, pages = 0;
		int live = port_checks_block_now(manager, index, &salt, &offset, &pages);
		if (cache->mine[index].salt && (!live || cache->mine[index].salt != salt ||
			cache->mine[index].offset != offset || cache->mine[index].pages != pages))
		{
			__asan_poison_memory_region((void *)(cache->base + port_checks_cache_bytes(cache, cache->mine[index].offset)),
				port_checks_cache_bytes(cache, cache->mine[index].pages));
			cache->mine[index].salt = 0;
			port_checks_blocks_closed++;
		}
	}
	for (index = 0; index < count; index++)
	{
		int16_t salt;
		int32_t offset = 0, pages = 0;
		uintptr_t bytes;
		if (cache->mine[index].salt || !port_checks_block_now(manager, index, &salt, &offset, &pages))
			continue;
		if (offset < 0 || pages <= 0 || offset + pages > cache->pages)
			continue;
		bytes = port_checks_cache_bytes(cache, pages);
		if (port_checks_cache_mode == 2 && handle != -1 && index == (handle & 0xffff) && size > 0 &&
			(((uintptr_t)size + PORT_CHECKS_SECTOR - 1) & ~(uintptr_t)(PORT_CHECKS_SECTOR - 1)) < bytes)
			bytes = ((uintptr_t)size + PORT_CHECKS_SECTOR - 1) & ~(uintptr_t)(PORT_CHECKS_SECTOR - 1);
		__asan_unpoison_memory_region((void *)(cache->base + port_checks_cache_bytes(cache, offset)), bytes);
		cache->mine[index].salt = salt;
		cache->mine[index].offset = offset;
		cache->mine[index].pages = pages;
		if (port_checks_doubled(++port_checks_blocks_opened))
			port_checks_say("blocks of the caches");
	}
}

int32_t PORT_CHECKS_STD port_checks_block_new(struct port_checks_manager *manager, int32_t size, int32_t type)
{
	struct port_checks_cache *cache = port_checks_cache_of(manager, 1);
	int32_t handle = port_checks_real_block_new(manager, size, type);
	if (cache && cache->manager == manager)
		port_checks_cache_follow(cache, handle, size);
	return handle;
}

void PORT_CHECKS_THIS port_checks_block_delete(struct port_checks_manager *manager, int32_t handle)
{
	struct port_checks_cache *cache = port_checks_cache_of(manager, 1);
	port_checks_real_block_delete(manager, handle);
	if (cache && cache->manager == manager)
		port_checks_cache_follow(cache, -1, 0);
}

void PORT_CHECKS_CALL port_checks_blocks_flush(struct port_checks_manager *manager)
{
	struct port_checks_cache *cache = port_checks_cache_of(manager, 1);
	port_checks_real_blocks_flush(manager);
	if (cache && cache->manager == manager)
		port_checks_cache_follow(cache, -1, 0);
}

/* the cache gets its piece of memory (its owner has put the address in
   its global just before) or gives it up (0 pages) */
void PORT_CHECKS_THIS port_checks_cache_pages(struct port_checks_manager *manager, int32_t pages)
{
	struct port_checks_cache *cache = port_checks_cache_of(manager, 0);
	if (cache)
		port_checks_cache_open(cache);
	port_checks_real_cache_pages(manager, pages);
	if (pages > 0)
		port_checks_cache_of(manager, 1);
}

/* ---- memory that gets a new owner ---- */

/* [start, start + size) is handed out or given back: opened, and what was
   marked in it is forgotten. The game state's own pools in it are marked
   again by what they hold */
static void port_checks_handed(uintptr_t start, size_t size)
{
	uintptr_t end = start + size;
	int i, again;
	if (!size || end <= start)
		return;
	do
	{
		struct port_checks_pool *pool = NULL;
		again = 0;
		port_checks_take();
		for (i = 0; i < port_checks_pool_count && !pool; i++)
			if (!port_checks_pools[i].in_state && (uintptr_t)port_checks_pools[i].data < end &&
				(uintptr_t)port_checks_pools[i].data + port_checks_pools[i].bytes > start)
				pool = port_checks_pools[i].pool;
		port_checks_give();
		if (pool)
		{
			port_checks_forget(pool);
			again = 1;
		}
	} while (again);
	for (i = 0; i < PORT_CHECKS_CACHE_COUNT; i++)
	{
		struct port_checks_cache *cache = &port_checks_caches[i];
		if (cache->manager && cache->base < end && cache->base + port_checks_cache_bytes(cache, cache->pages) > start)
			port_checks_cache_open(cache);
	}
	__asan_unpoison_memory_region((void *)start, size);
	if (port_checks_state_end && start < port_checks_state_end && end > port_checks_state_start && !port_checks_whole)
	{
		port_checks_whole++; /* as a pass over the state that ends at once */
		port_checks_pools_by_content();
	}
}

/* the console's call that every piece of its memory passes through when
   the game hands it out (include/unknown_12b400.h) */
void PORT_CHECKS_STD port_checks_new_owner(void *address, uint32_t size, uint32_t protection)
{
	uintptr_t start = (uintptr_t)address & ~(uintptr_t)(PORT_CHECKS_PAGE - 1);
	uintptr_t end = ((uintptr_t)address + size + PORT_CHECKS_PAGE - 1) & ~(uintptr_t)(PORT_CHECKS_PAGE - 1);
	if (port_checks_pool_mode != 0 || port_checks_cache_mode != 0)
		port_checks_handed(start, end - start);
	port_checks_real_new_owner(address, size, protection);
}

/* the game's page allocator: a new block is noted, so that the pools in it
   can be followed, and one given back is opened and forgotten */
void *PORT_CHECKS_STD port_checks_pages_new(void *address, uint32_t size, uint32_t type, uint32_t protection)
{
	void *block = port_checks_real_pages_new(address, size, type, protection);
	if (block && !address && size)
	{
		uintptr_t end = ((uintptr_t)block + size + PORT_CHECKS_PAGE - 1) & ~(uintptr_t)(PORT_CHECKS_PAGE - 1);
		__asan_unpoison_memory_region(block, end - (uintptr_t)block);
		port_checks_take();
		if (port_checks_region_count < PORT_CHECKS_REGIONS)
		{
			port_checks_regions[port_checks_region_count].start = (uintptr_t)block;
			port_checks_regions[port_checks_region_count++].end = end;
		}
		else
			port_checks_regions_lost = 1; /* more blocks than this file notes: no pool in such memory from here on */
		port_checks_give();
	}
	return block;
}

int32_t PORT_CHECKS_STD port_checks_pages_free(void *address, uint32_t size, uint32_t type)
{
	uintptr_t start = 0, end = 0;
	int i;
	port_checks_take();
	for (i = 0; i < port_checks_region_count; i++)
		if (port_checks_regions[i].start == (uintptr_t)address)
		{
			start = port_checks_regions[i].start;
			end = port_checks_regions[i].end;
			port_checks_regions[i] = port_checks_regions[--port_checks_region_count];
			break;
		}
	port_checks_give();
	if (end)
		port_checks_handed(start, end - start);
	return port_checks_real_pages_free(address, size, type);
}

#endif
