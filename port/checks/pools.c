/* port/checks/pools.c: the game's own pools under the address checker. They are tables of records of one size, most of them
   inside the game state's memory (data_array.h). Each record is marked here: one that is free is closed, and a use of
   it is reported ("use-after-poison"); one that the pool hands out is opened in its own size.

   The functions in front of the game's (src/base/record_pool.cpp, record_pool_dispose.cpp, game_state_modules.cpp,
   game_state_memory.cpp, game_state_cache.cpp, zlib_block_compress.cpp):

     record_pool_allocate                    a new record: opened
     datum_new_at_index_with_salt,
     record_pool_allocate_at_index           a new record at a place asked for
     record_pool_release                     a record given back: closed. heaps.c is told too: an object's block
                                             may have become free with it
     record_pool_release_all,
     record_pool_activate,
     record_pool_adopt_records               all of them given back, or the table made anew over records that are there:
                                             each free record is closed, every other opened
     data_dispose                            a pool is given up: opened, forgotten
     game_state_modules_call_before_load,
     game_state_modules_call_after_load      around a load of the whole game state: all open while it is read, then each
                                             free record is closed
     game_state_cache_write,
     game_state_save_to_profile,
     zlib_block_compress                     the whole game state is written: to its copy on the disk, to a saved game, or
                                             packed for a player who joins; all open for as long

   What is marked. A free record's first two bytes are its mark of being free (0), which the pool's own code and every walk
   over a pool read, so the first 8 bytes of each record stay open, and so do the bytes that share a step of 8 with a
   neighbour: the checker keeps one mark for 8 bytes. A record of 16 bytes or less is never closed.

   Which pools. Those whose records lie in memory that checks.c follows; a pool in any other memory (a block of the host's
   allocator) is left alone. HALO2_PORT_CHECKS_POOLS=state marks the game state's pools alone, and =0 none.

   A pass over the whole state inside another (a saved game is written after a load of the last save) is counted, and the
   records are closed again when the outermost one ends. Such a pass is over the game state: the pools outside it stay as
   they are.

   Begin at port_checks_allocate, which opens a record before the game's function fills it, and at
   port_checks_release, which
   closes one after the game's function has taken it back. port_checks_wanted says whether a pool is marked at all. */

#include "marks.h"

#ifdef PORT_CHECKS_ADDRESS

#define NAME_ALLOCATE "?record_pool_allocate@@YIJPAUs_record_pool@@@Z"
#define NAME_NEW_AT "?datum_new_at_index_with_salt@@YIJPAUs_record_pool@@J@Z"
#define NAME_ALLOCATE_AT_INDEX "?record_pool_allocate_at_index@@YIJPAUs_record_pool@@J@Z"
#define NAME_RELEASE "?record_pool_release@@YIXPAUs_record_pool@@J@Z"
#define NAME_RELEASE_ALL "?record_pool_release_all@@YIXPAUs_record_pool@@@Z"
#define NAME_ACTIVATE "?record_pool_activate@@YIXPAUs_record_pool@@@Z"
#define NAME_ADOPT_RECORDS "?record_pool_adopt_records@@YIXPAUs_record_pool@@JPAE@Z"
#define NAME_BEFORE_LOAD "?game_state_modules_call_before_load@@YIXK@Z"
#define NAME_AFTER_LOAD "?game_state_modules_call_after_load@@YIXK@Z"
#define NAME_STATE_WRITE "?game_state_cache_write@@YIXF@Z"
#define NAME_STATE_SAVED "?game_state_save_to_profile@@YIXPAUs_saved_game_file_task_view@@@Z"
#define NAME_STATE_PACKED "?zlib_block_compress@@YI_NPBEKPAEPAJKJ@Z"
#define NAME_DISPOSE "?data_dispose@@YIXPAUs_record_pool@@@Z"

int32_t PORT_CHECKS_CALL port_checks_real_allocate(struct port_checks_pool *pool) PORT_CHECKS_REAL(NAME_ALLOCATE);
int32_t PORT_CHECKS_CALL port_checks_real_new_at(struct port_checks_pool *pool, int32_t datum_index)
	PORT_CHECKS_REAL(NAME_NEW_AT);
int32_t PORT_CHECKS_CALL port_checks_real_allocate_at_index(struct port_checks_pool *pool, int32_t index)
	PORT_CHECKS_REAL(NAME_ALLOCATE_AT_INDEX);
void PORT_CHECKS_CALL port_checks_real_release(struct port_checks_pool *pool, int32_t datum_index)
	PORT_CHECKS_REAL(NAME_RELEASE);
void PORT_CHECKS_CALL port_checks_real_release_all(struct port_checks_pool *pool) PORT_CHECKS_REAL(NAME_RELEASE_ALL);
void PORT_CHECKS_CALL port_checks_real_activate(struct port_checks_pool *pool) PORT_CHECKS_REAL(NAME_ACTIVATE);
void PORT_CHECKS_CALL port_checks_real_adopt_records(struct port_checks_pool *pool, int32_t maximum_count,
	uint8_t *records) PORT_CHECKS_REAL(NAME_ADOPT_RECORDS);
void PORT_CHECKS_CALL port_checks_real_before_load(uint32_t flags) PORT_CHECKS_REAL(NAME_BEFORE_LOAD);
void PORT_CHECKS_CALL port_checks_real_after_load(uint32_t flags) PORT_CHECKS_REAL(NAME_AFTER_LOAD);
void PORT_CHECKS_CALL port_checks_real_state_write(int32_t slot) PORT_CHECKS_REAL(NAME_STATE_WRITE);
void PORT_CHECKS_CALL port_checks_real_state_saved(void *read) PORT_CHECKS_REAL(NAME_STATE_SAVED);
uint8_t PORT_CHECKS_CALL port_checks_real_state_packed(const uint8_t *source, uint32_t source_size,
	uint8_t *destination, int32_t *packed_size, uint32_t capacity, int32_t level) PORT_CHECKS_REAL(NAME_STATE_PACKED);
void PORT_CHECKS_CALL port_checks_real_dispose(struct port_checks_pool *pool) PORT_CHECKS_REAL(NAME_DISPOSE);

int32_t PORT_CHECKS_CALL port_checks_allocate(struct port_checks_pool *pool) PORT_CHECKS_WRAP(NAME_ALLOCATE);
int32_t PORT_CHECKS_CALL port_checks_new_at(struct port_checks_pool *pool, int32_t datum_index)
	PORT_CHECKS_WRAP(NAME_NEW_AT);
int32_t PORT_CHECKS_CALL port_checks_allocate_at_index(struct port_checks_pool *pool, int32_t index)
	PORT_CHECKS_WRAP(NAME_ALLOCATE_AT_INDEX);
void PORT_CHECKS_CALL port_checks_release(struct port_checks_pool *pool, int32_t datum_index)
	PORT_CHECKS_WRAP(NAME_RELEASE);
void PORT_CHECKS_CALL port_checks_release_all(struct port_checks_pool *pool) PORT_CHECKS_WRAP(NAME_RELEASE_ALL);
void PORT_CHECKS_CALL port_checks_activate(struct port_checks_pool *pool) PORT_CHECKS_WRAP(NAME_ACTIVATE);
void PORT_CHECKS_CALL port_checks_adopt_records(struct port_checks_pool *pool, int32_t maximum_count,
	uint8_t *records) PORT_CHECKS_WRAP(NAME_ADOPT_RECORDS);
void PORT_CHECKS_CALL port_checks_before_load(uint32_t flags) PORT_CHECKS_WRAP(NAME_BEFORE_LOAD);
void PORT_CHECKS_CALL port_checks_after_load(uint32_t flags) PORT_CHECKS_WRAP(NAME_AFTER_LOAD);
void PORT_CHECKS_CALL port_checks_state_write(int32_t slot) PORT_CHECKS_WRAP(NAME_STATE_WRITE);
void PORT_CHECKS_CALL port_checks_state_saved(void *read) PORT_CHECKS_WRAP(NAME_STATE_SAVED);
uint8_t PORT_CHECKS_CALL port_checks_state_packed(const uint8_t *source, uint32_t source_size, uint8_t *destination,
	int32_t *packed_size, uint32_t capacity, int32_t level) PORT_CHECKS_WRAP(NAME_STATE_PACKED);
void PORT_CHECKS_CALL port_checks_dispose(struct port_checks_pool *pool) PORT_CHECKS_WRAP(NAME_DISPOSE);

#define PORT_CHECKS_SIGNATURE 0x64407440u /* DATA_ARRAY_SIGNATURE */
#define PORT_CHECKS_POOLS 256

/* A pool that is marked: the address of its header (the game's s_record_pool), and this file's own note of where its
   records
   were when it was marked last. With the note a pool can be opened and forgotten without a look at a header that may be
   gone. */
struct port_checks_marked
{
	struct port_checks_pool *pool;
	uint8_t *data;
	size_t bytes;
	int in_state;
};
static struct port_checks_marked port_checks_pools[PORT_CHECKS_POOLS];
static int port_checks_pool_count;
int port_checks_passes_running; /* the passes over the whole state that are going on; port_checks_passes counts all there were */
volatile unsigned long port_checks_pools_marked, port_checks_records_closed, port_checks_records_opened;
volatile unsigned long port_checks_passes, port_checks_pools_outside, port_checks_pools_forgotten;

/* whether a pool is marked, and where it lies: in the game state, or outside it in memory that can be followed */
enum { PORT_CHECKS_LEFT_ALONE, PORT_CHECKS_IN_STATE, PORT_CHECKS_OUTSIDE };

static int port_checks_wanted(const struct port_checks_pool *pool)
{
	uintptr_t records, end;
	port_checks_settings();
	if (!port_checks_pool_mode || !pool || pool->signature != PORT_CHECKS_SIGNATURE || !pool->data)
		return PORT_CHECKS_LEFT_ALONE;
	if (pool->size <= (int32_t)(2 * PORT_CHECKS_OPEN) || pool->maximum_count <= 0)
		return PORT_CHECKS_LEFT_ALONE;
	records = (uintptr_t)pool->data;
	end = records + (uintptr_t)pool->size * (uintptr_t)pool->maximum_count;
	if (end <= records)
		return PORT_CHECKS_LEFT_ALONE;
	if (port_checks_in_state(records, end))
		return PORT_CHECKS_IN_STATE;
	return port_checks_pool_mode == PORT_CHECKS_ALL_POOLS && port_checks_followed(records, end) ?
		PORT_CHECKS_OUTSIDE : PORT_CHECKS_LEFT_ALONE;
}

/* Notes where the pool's records are now. If it was noted with other records before, those are opened. wanted is what
   port_checks_wanted gave for the pool. When PORT_CHECKS_POOLS pools are noted already, a new one is not. */
static void port_checks_note_pool(struct port_checks_pool *pool, int wanted)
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
		if (wanted == PORT_CHECKS_OUTSIDE)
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
		port_checks_pools[i].in_state = wanted == PORT_CHECKS_IN_STATE;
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
	if (in_state && port_checks_passes_running)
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

/* Closes each free record of the pool and opens every other. A record is free when its first two bytes are 0. While a
   pass
   over the whole state is going on, a pool in the state is left open whole. */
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

/* Returns the index of the record that record_pool_allocate will take, or -1 when the pool is full. It is the first
   free one
   from free_search_start on, below the high water (one past the last record in use), else the high water itself
   (src/base/record_pool.cpp). The pool clears the record before it returns, so the record must be open before the
   call */
static int32_t port_checks_next_place(const struct port_checks_pool *pool)
{
	int32_t index;
	for (index = pool->free_search_start; index >= 0 && index < pool->high_water_index; index++)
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
		port_checks_note_pool(pool, wanted);
		if (port_checks_index_in(pool, place))
			port_checks_open(pool, place);
	}
	return port_checks_real_allocate(pool);
}

/* Opens the record at the place that the game's function is asked to fill, and notes the pool. Returns what
   port_checks_wanted gave for the pool, or PORT_CHECKS_LEFT_ALONE when the pool has no such place. */
static int port_checks_open_place(struct port_checks_pool *pool, int32_t index)
{
	int wanted = port_checks_wanted(pool);
	if (!wanted || !port_checks_index_in(pool, index))
		return PORT_CHECKS_LEFT_ALONE;
	port_checks_note_pool(pool, wanted);
	port_checks_open(pool, index);
	return wanted;
}

/* Marks the pool by what it holds when the game's function refused the place (result is -1): the place was in use, or is
   free as before. wanted is what port_checks_open_place gave. */
static void port_checks_close_refused(const struct port_checks_pool *pool, int wanted, int32_t result)
{
	if (wanted && result == -1)
		port_checks_by_content(pool, wanted == PORT_CHECKS_IN_STATE);
}

int32_t PORT_CHECKS_CALL port_checks_new_at(struct port_checks_pool *pool, int32_t datum_index)
{
	int wanted = port_checks_open_place(pool, datum_index & 0xffff);
	int32_t result = port_checks_real_new_at(pool, datum_index);
	port_checks_close_refused(pool, wanted, result);
	return result;
}

int32_t PORT_CHECKS_CALL port_checks_allocate_at_index(struct port_checks_pool *pool, int32_t index)
{
	int wanted = port_checks_open_place(pool, index);
	int32_t result = port_checks_real_allocate_at_index(pool, index);
	port_checks_close_refused(pool, wanted, result);
	return result;
}

void PORT_CHECKS_CALL port_checks_release(struct port_checks_pool *pool, int32_t datum_index)
{
	int32_t index = datum_index & 0xffff;
	int wanted;
	port_checks_real_release(pool, datum_index);
	port_checks_heap_released(pool);
	wanted = port_checks_wanted(pool);
	if (wanted && port_checks_index_in(pool, index))
	{
		port_checks_note_pool(pool, wanted);
		port_checks_close(pool, index, wanted == PORT_CHECKS_IN_STATE);
	}
}

/* Notes the pool, then closes each free record of it and opens every other. wanted is what port_checks_wanted gave. */
static void port_checks_mark_pool(struct port_checks_pool *pool, int wanted)
{
	port_checks_note_pool(pool, wanted);
	port_checks_by_content(pool, wanted == PORT_CHECKS_IN_STATE);
}

void PORT_CHECKS_CALL port_checks_release_all(struct port_checks_pool *pool)
{
	int wanted = port_checks_wanted(pool);
	if (wanted)
		port_checks_open_all(pool); /* the pool may fill every record with its own mark of unused memory */
	port_checks_real_release_all(pool);
	if (wanted)
		port_checks_mark_pool(pool, wanted);
}

void PORT_CHECKS_CALL port_checks_activate(struct port_checks_pool *pool)
{
	int wanted = port_checks_wanted(pool);
	if (wanted)
		port_checks_open_all(pool);
	port_checks_real_activate(pool);
	if (wanted)
		port_checks_mark_pool(pool, wanted);
}

void PORT_CHECKS_CALL port_checks_adopt_records(struct port_checks_pool *pool, int32_t maximum_count, uint8_t *records)
{
	int wanted;
	if (port_checks_wanted(pool))
		port_checks_open_all(pool); /* the records it had */
	port_checks_real_adopt_records(pool, maximum_count, records);
	wanted = port_checks_wanted(pool); /* asked again: the pool has other records now */
	if (wanted)
		port_checks_mark_pool(pool, wanted);
	else
		port_checks_forget(pool); /* its new records lie in memory that is not followed */
}

/* Opens and forgets a pool that is given up. The game's function then clears its header and hands its memory back to
   the
   pool's allocator (src/base/record_pool_dispose.cpp) */
void PORT_CHECKS_CALL port_checks_dispose(struct port_checks_pool *pool)
{
	port_checks_forget(pool);
	port_checks_real_dispose(pool);
}

/* Forgets every pool in the game state, and any pass over it that is going on, since the game takes the state's
   memory anew.
   It opens nothing: its caller, port_checks_state_memory in checks.c, opens the whole new block. */
void port_checks_pools_new_state(void)
{
	int i, kept = 0;
	port_checks_take();
	for (i = 0; i < port_checks_pool_count; i++)
		if (!port_checks_pools[i].in_state)
			port_checks_pools[kept++] = port_checks_pools[i];
	port_checks_pool_count = kept;
	port_checks_passes_running = 0;
	port_checks_give();
}

/* [start, end) gets a new owner: the pools in it, but for the game state's, are opened and forgotten */
void port_checks_pools_handed(uintptr_t start, uintptr_t end)
{
	struct port_checks_pool *pool;
	do
	{
		int i;
		pool = NULL;
		port_checks_take();
		for (i = 0; i < port_checks_pool_count && !pool; i++)
			if (!port_checks_pools[i].in_state && (uintptr_t)port_checks_pools[i].data < end &&
				(uintptr_t)port_checks_pools[i].data + port_checks_pools[i].bytes > start)
				pool = port_checks_pools[i].pool;
		port_checks_give();
		if (pool)
			port_checks_forget(pool);
	} while (pool);
}

/* Begins a pass over the whole game state: opens all that is marked in the state, its pools, its heap and its cache, since
   a whole read or write passes over the free records too. port_checks_pass_end ends the pass. */
void port_checks_pass_begin(void)
{
	int i;
	port_checks_take();
	port_checks_passes_running++;
	for (i = 0; i < port_checks_pool_count; i++)
		if (port_checks_pools[i].in_state && port_checks_wanted(port_checks_pools[i].pool) == PORT_CHECKS_IN_STATE)
			port_checks_open_all(port_checks_pools[i].pool);
	port_checks_give();
	port_checks_heaps_state_open();
	port_checks_caches_state_open();
	if (++port_checks_passes <= 16 || port_checks_doubled(port_checks_passes))
		port_checks_say("a pass over the whole game state");
}

/* Ends a pass over the whole game state. When it is the outermost one, each record is closed or left open by what it holds,
   and the heap and the cache in the state are closed again too. */
void port_checks_pass_end(void)
{
	int i;
	port_checks_take();
	if (port_checks_passes_running > 0)
		port_checks_passes_running--;
	for (i = 0; !port_checks_passes_running && i < port_checks_pool_count; i++)
		if (port_checks_pools[i].in_state && port_checks_wanted(port_checks_pools[i].pool) == PORT_CHECKS_IN_STATE)
			port_checks_by_content(port_checks_pools[i].pool, 1);
	port_checks_give();
	if (!port_checks_passes_running)
	{
		port_checks_heaps_state_close();
		port_checks_caches_state_close();
	}
}

void PORT_CHECKS_CALL port_checks_before_load(uint32_t flags)
{
	port_checks_real_before_load(flags);
	port_checks_pass_begin();
}

void PORT_CHECKS_CALL port_checks_after_load(uint32_t flags)
{
	port_checks_pass_end();
	port_checks_real_after_load(flags);
}

void PORT_CHECKS_CALL port_checks_state_write(int32_t slot)
{
	port_checks_pass_begin();
	port_checks_real_state_write(slot);
	port_checks_pass_end();
}

void PORT_CHECKS_CALL port_checks_state_saved(void *read)
{
	port_checks_pass_begin();
	port_checks_real_state_saved(read);
	port_checks_pass_end();
}

/* the game's packer takes any memory: only a call that packs the game
   state from its start is a pass over it */
uint8_t PORT_CHECKS_CALL port_checks_state_packed(const uint8_t *source, uint32_t source_size, uint8_t *destination,
	int32_t *packed_size, uint32_t capacity, int32_t level)
{
	int whole = port_checks_state_end && (uintptr_t)source == port_checks_state_start;
	uint8_t result;
	if (whole)
		port_checks_pass_begin();
	result = port_checks_real_state_packed(source, source_size, destination, packed_size, capacity, level);
	if (whole)
		port_checks_pass_end();
	return result;
}

#endif
