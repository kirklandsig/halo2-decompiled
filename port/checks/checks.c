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

      What is marked. A free record's first two bytes are its mark of
      being free (0), which the pool's own code and every walk over a pool
      read, so the first 8 bytes of each record stay open, and so do the
      bytes that share a step of 8 with a neighbour: the checker keeps one
      mark for 8 bytes. A record of 16 bytes or less is never closed.

      Which pools. Only those whose records lie in the game state's memory,
      which the game takes once and keeps: a pool there is at one place for
      the whole run. A pool over other memory (a level's script nodes lie
      in the level's own data) is left alone, as that memory gets another
      user when the level changes and nothing tells this file: a run with
      every pool of the console's memory marked reported the next level's
      read from the disc as a write into free records.
      HALO2_PORT_CHECKS_POOLS=0 leaves every pool unmarked.

      A pass over the whole state inside another (a saved game is written
      after a load of the last save) is counted, and the records are closed
      again when the outermost one ends.

   Names: the record's layout and the functions' names and arguments are
   the game source's own (include/data_array.h, src/unknown_16b570.cpp,
   src/game_state_modules.cpp, src/unknown_123b30.cpp, src/unknown_214f10.cpp). */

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

/* the pools that are marked, and the memory they must lie in. The game's
   pools are made and used by its main thread; the lock is for the few
   that another thread walks */
static struct port_checks_pool *port_checks_pools[PORT_CHECKS_POOLS];
static int port_checks_pool_count;
static uintptr_t port_checks_state_start, port_checks_state_end;
static int port_checks_off = -1;
static int port_checks_whole; /* passes over the whole state that are going on */
static volatile int port_checks_lock;

/* counts, said in the run's own output as they grow (each time one of
   them doubles, and at each of the first passes over the whole state), so
   a run that is ended from outside has them to its last doubling */
volatile unsigned long port_checks_pools_marked, port_checks_records_closed, port_checks_records_opened;
volatile unsigned long port_checks_passes;

static void port_checks_say(const char *what)
{
	fprintf(stderr, "port checks: %s: %lu pools marked, %lu records closed and %lu opened, %lu passes over the "
		"whole state\n", what, port_checks_pools_marked, port_checks_records_closed, port_checks_records_opened,
		port_checks_passes);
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

/* the game state's memory: a pool in [start, start + size) is marked. The
   block is new to the game, so nothing in it is closed and no pool is
   known in it (the game makes its pools after it has the block). A test
   names its own block with this */
void port_checks_state_memory(void *start, size_t size)
{
	port_checks_take();
	port_checks_state_start = (uintptr_t)start;
	port_checks_state_end = (uintptr_t)start + size;
	port_checks_pool_count = 0;
	port_checks_whole = 0;
	port_checks_give();
	if (start && size)
	{
		__asan_unpoison_memory_region(start, size);
		fprintf(stderr, "port checks: the game state's memory is at %p, %lu bytes: the pools in it are marked for "
			"the address checker\n", start, (unsigned long)size);
	}
}

static int port_checks_wanted(const struct port_checks_pool *pool)
{
	uintptr_t records, end;
	if (port_checks_off < 0)
	{
		const char *setting = getenv("HALO2_PORT_CHECKS_POOLS");
		port_checks_off = setting && setting[0] == '0' && !setting[1];
	}
	if (port_checks_off || !port_checks_state_end || !pool || pool->signature != PORT_CHECKS_SIGNATURE || !pool->data)
		return 0;
	if (pool->size <= (int32_t)(2 * PORT_CHECKS_OPEN) || pool->maximum_count <= 0)
		return 0;
	records = (uintptr_t)pool->data;
	end = records + (uintptr_t)pool->size * (uintptr_t)pool->maximum_count;
	return records >= port_checks_state_start && end <= port_checks_state_end && end > records;
}

static void port_checks_known(struct port_checks_pool *pool)
{
	int i;
	port_checks_take();
	for (i = 0; i < port_checks_pool_count; i++)
		if (port_checks_pools[i] == pool)
			break;
	if (i == port_checks_pool_count && i < PORT_CHECKS_POOLS)
	{
		port_checks_pools[port_checks_pool_count++] = pool;
		port_checks_pools_marked++;
		i = -1;
	}
	port_checks_give();
	if (i < 0 && (port_checks_pools_marked == 1 || port_checks_doubled(port_checks_pools_marked)))
		port_checks_say("a pool of the game state");
}

static uint8_t *port_checks_record(const struct port_checks_pool *pool, int32_t index)
{
	return pool->data + (size_t)pool->size * (size_t)index;
}

/* a free record: closed past its first bytes. The checker closes whole
   steps of 8 bytes only, so what a neighbour shares stays open */
static void port_checks_close(const struct port_checks_pool *pool, int32_t index)
{
	uint8_t *record = port_checks_record(pool, index);
	if (port_checks_whole)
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
static void port_checks_by_content(const struct port_checks_pool *pool)
{
	int32_t index;
	port_checks_open_all(pool);
	for (index = 0; index < pool->maximum_count; index++)
	{
		int16_t salt;
		memcpy(&salt, port_checks_record(pool, index), sizeof(salt));
		if (!salt)
			port_checks_close(pool, index);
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
	if (port_checks_wanted(pool))
	{
		int32_t place = port_checks_next_place(pool);
		port_checks_known(pool);
		if (port_checks_index_in(pool, place))
			port_checks_open(pool, place);
	}
	return port_checks_real_allocate(pool);
}

int32_t PORT_CHECKS_CALL port_checks_new_at(struct port_checks_pool *pool, int32_t datum_index)
{
	int32_t index = datum_index & 0xffff, result;
	int marked = port_checks_wanted(pool) && port_checks_index_in(pool, index);
	if (marked)
	{
		port_checks_known(pool);
		port_checks_open(pool, index);
	}
	result = port_checks_real_new_at(pool, datum_index);
	if (marked && result == -1)
		port_checks_by_content(pool); /* refused: the place was in use, or is free as before */
	return result;
}

int32_t PORT_CHECKS_CALL port_checks_new_absolute(struct port_checks_pool *pool, int32_t index)
{
	int32_t result;
	int marked = port_checks_wanted(pool) && port_checks_index_in(pool, index);
	if (marked)
	{
		port_checks_known(pool);
		port_checks_open(pool, index);
	}
	result = port_checks_real_new_absolute(pool, index);
	if (marked && result == -1)
		port_checks_by_content(pool);
	return result;
}

void PORT_CHECKS_CALL port_checks_release(struct port_checks_pool *pool, int32_t datum_index)
{
	int32_t index = datum_index & 0xffff;
	port_checks_real_release(pool, datum_index);
	if (port_checks_wanted(pool) && port_checks_index_in(pool, index))
	{
		port_checks_known(pool);
		port_checks_close(pool, index);
	}
}

void PORT_CHECKS_CALL port_checks_release_all(struct port_checks_pool *pool)
{
	int marked = port_checks_wanted(pool);
	if (marked)
		port_checks_open_all(pool); /* the pool may fill every record with its own mark of unused memory */
	port_checks_real_release_all(pool);
	if (marked && port_checks_wanted(pool))
	{
		port_checks_known(pool);
		port_checks_by_content(pool);
	}
}

void PORT_CHECKS_CALL port_checks_make_valid(struct port_checks_pool *pool)
{
	int marked = port_checks_wanted(pool);
	if (marked)
		port_checks_open_all(pool);
	port_checks_real_make_valid(pool);
	if (marked && port_checks_wanted(pool))
	{
		port_checks_known(pool);
		port_checks_by_content(pool);
	}
}

void PORT_CHECKS_CALL port_checks_over_records(struct port_checks_pool *pool, int32_t maximum_count, uint8_t *records)
{
	if (port_checks_wanted(pool))
		port_checks_open_all(pool); /* the records it had */
	port_checks_real_over_records(pool, maximum_count, records);
	if (port_checks_wanted(pool))
	{
		port_checks_known(pool);
		port_checks_by_content(pool);
	}
}

/* all marked pools open (a whole read or write of the game state passes
   over the free records too), or by what they hold again */
void port_checks_pools_open(void)
{
	int i;
	port_checks_take();
	port_checks_whole++;
	for (i = 0; i < port_checks_pool_count; i++)
		if (port_checks_wanted(port_checks_pools[i]))
			port_checks_open_all(port_checks_pools[i]);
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
		if (port_checks_wanted(port_checks_pools[i]))
			port_checks_by_content(port_checks_pools[i]);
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

#endif
