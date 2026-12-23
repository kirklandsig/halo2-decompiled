/* port/checks/pools_test.cpp: the cases of port/checks/test.py that are built
   as a game file is, with the port's compiler and the checkers on: they use
   the game's own pool code (src/unknown_16b570.cpp), a block of the host's
   allocator and their own variables the way a fault would, and the test
   reads what the checkers say. No game data is needed. */

#include "unknown_11c920.h"
#include "data_array.h"
#include "globals.h"
#include <stdlib.h>
#include <string.h>

/* the game's functions round a load and a save of the whole game state
   (src/game_state_modules.cpp; the stand-ins for the state's memory and its write are in
   pools_test_state.cpp) */
void game_state_modules_call_before_load(dword flags);
void game_state_modules_call_after_load(dword flags);
void *game_state_cache_allocate(long cpu_size, long gpu_size);
void game_state_cache_write(short slot);
struct s_saved_game_read;
void function_1241b0(s_saved_game_read *read);
bool function_1995a0(const byte *source, dword source_size, byte *destination, long *packed_size, dword capacity,
	long level);

/* the host's side, pools_test_host.c: the memory that stands for the game
   state, a copy of all of it taken and put back, and a block of the host's
   allocator */
extern "C" char *__cdecl port_checks_test_state(long *size);
extern "C" void __cdecl port_checks_test_keep(void);
extern "C" void __cdecl port_checks_test_restore(void);
extern "C" void *__cdecl port_checks_test_block(long size);
extern "C" void __cdecl port_checks_test_block_free(void *block);
/* port/checks/checks.c: a pass over the whole state begins and ends */
extern "C" void __cdecl port_checks_pools_open(void);
extern "C" void __cdecl port_checks_pools_by_content(void);

/* the modules the game calls round a load: none here */
static void __stdcall no_module(dword flags)
{
	(void)flags;
}
game_module_proc g_46e320[30] = {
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

#define RECORD_SIZE 0x44
#define RECORDS 16

static c_state_allocator state_allocator;
static c_host_allocator host_allocator;
static s_record_pool *pool;
static long first, second, third;

static void pool_begin(c_data_allocator *allocator)
{
	pool = data_new("test records", RECORDS, RECORD_SIZE, 2, allocator);
	function_16b790(pool);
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

extern "C" long __cdecl port_checks_test_case(const char *name)
{
	long whole;
	char *state = port_checks_test_state(&whole);
	if (strcmp(name, "unnamed") != 0 && game_state_cache_allocate(whole - 0x100, 0x100) != state)
		return -3;
	pool_begin(strcmp(name, "other") == 0 ? (c_data_allocator *)&host_allocator : (c_data_allocator *)&state_allocator);
	if (!pool || first == NONE || second == NONE || third == NONE)
		return -1;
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
		function_1241b0(0);
		function_1995a0((const byte *)state, whole, 0, 0, 0, 9);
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
	if (strcmp(name, "all") == 0)
	{
		record_pool_release_all(pool);
		return port_checks_test_read(record_at(first) + 12);
	}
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
	if (strcmp(name, "none") == 0)
		return 0;
	return -2;
}
