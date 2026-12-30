/* port/checks/checks.c: what a program built with the compiler's address checker needs of the port.

   1. How the checker starts (the two functions it asks the program for its options): it goes on after a finding, so one run
      lists many; it looks for no memory left at the end, as the game ends the way the console's did, with everything still
      in use; it takes no signal stack of its own, as the runtime gives each thread one and takes it back (two owners would
      free one stack twice); and it keeps its own memory small, since the game, its fixed places and the checker's map of
      the memory share the 4 GB of addresses a 32-bit program has. These options are for a start by hand. A run by run.py
      gets its own through ASAN_OPTIONS and UBSAN_OPTIONS (ADDRESS_RUN and UNDEFINED_RUN there), so change both places.
      The address checker's options here are those of ADDRESS_RUN and two more: allow_user_segv_handler and
      print_stacktrace.

   2. The settings that say what of the game's own memory is marked.

   3. The memory that is followed from owner to owner. The checker knows the blocks of the host's allocator, and the game
      cuts most of what it makes from pieces of its own, each of which the checker would take for one block that is always
      in use. The other files mark what is free in them: pools.c the tables of records, page_caches.c the caches, heaps.c
      the heaps of blocks, level_data.c a level's own data. They can do so where every change of owner is seen here:

        the game state's memory, which the game takes once and keeps (game_state_cache_allocate);
        the console's memory outside it (a level's own data, the menus' heap, the caches), where every piece the game hands
        out passes through one call of the console's (XPhysicalProtect): the piece is opened there and what was marked in it
        is forgotten, so the next owner finds it whole. A run that marked such pools without this reported the next level's
        read from the disc as a write into free records;
        a block of the game's own page allocator (VirtualAlloc), opened and forgotten when it is given back (VirtualFree). */

#include "marks.h"

#ifdef PORT_CHECKS_ADDRESS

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

#define NAME_STATE_BLOCK "?game_state_cache_allocate@@YIPAXJJ@Z"
#define NAME_PAGES_NEW "_VirtualAlloc@16"
#define NAME_PAGES_FREE "_VirtualFree@12"
#define NAME_NEW_OWNER "_XPhysicalProtect@12"

void *PORT_CHECKS_CALL port_checks_real_state_block(int32_t cpu_size, int32_t gpu_size)
	PORT_CHECKS_REAL(NAME_STATE_BLOCK);
void *PORT_CHECKS_STD port_checks_real_pages_new(void *address, uint32_t size, uint32_t type, uint32_t protection)
	PORT_CHECKS_REAL(NAME_PAGES_NEW);
int32_t PORT_CHECKS_STD port_checks_real_pages_free(void *address, uint32_t size, uint32_t type)
	PORT_CHECKS_REAL(NAME_PAGES_FREE);
void PORT_CHECKS_STD port_checks_real_new_owner(void *address, uint32_t size, uint32_t protection)
	PORT_CHECKS_REAL(NAME_NEW_OWNER);

void *PORT_CHECKS_CALL port_checks_state_block(int32_t cpu_size, int32_t gpu_size) PORT_CHECKS_WRAP(NAME_STATE_BLOCK);
void *PORT_CHECKS_STD port_checks_pages_new(void *address, uint32_t size, uint32_t type, uint32_t protection)
	PORT_CHECKS_WRAP(NAME_PAGES_NEW);
int32_t PORT_CHECKS_STD port_checks_pages_free(void *address, uint32_t size, uint32_t type)
	PORT_CHECKS_WRAP(NAME_PAGES_FREE);
void PORT_CHECKS_STD port_checks_new_owner(void *address, uint32_t size, uint32_t protection)
	PORT_CHECKS_WRAP(NAME_NEW_OWNER);

int port_checks_pool_mode, port_checks_cache_mode, port_checks_heaps_on, port_checks_level_on;
static int port_checks_settings_read;
uintptr_t port_checks_state_start, port_checks_state_end;
#define PORT_CHECKS_REGIONS 1024
/* the blocks of the game's page allocator that are in use */
static struct { uintptr_t start, end; } port_checks_regions[PORT_CHECKS_REGIONS];
static int port_checks_region_count, port_checks_regions_lost;
static volatile int port_checks_lock;

/* Writes the counts to the standard error in one line. "what" names what was counted last. The callers do so when a count
   of theirs has doubled, and at each of the first passes over the whole state, so a run that is ended from outside has the
   counts to its last doubling. heaps.c calls it for its blocks too, whose count is not in the line. */
void port_checks_say(const char *what)
{
	fprintf(stderr, "port checks: %s: %lu pools marked (%lu outside the game state, %lu forgotten), %lu records "
		"closed and %lu opened, %lu passes over the whole state; %lu caches marked, %lu blocks opened and %lu "
		"closed\n", what, port_checks_pools_marked, port_checks_pools_outside, port_checks_pools_forgotten,
		port_checks_records_closed, port_checks_records_opened, port_checks_passes, port_checks_caches_marked,
		port_checks_blocks_opened, port_checks_blocks_closed);
}

int port_checks_doubled(unsigned long count)
{
	return count >= 16 && !(count & (count - 1));
}

void port_checks_take(void)
{
	while (__sync_lock_test_and_set(&port_checks_lock, 1))
		while (port_checks_lock)
			__asm__ __volatile__("pause");
}

void port_checks_give(void)
{
	__sync_lock_release(&port_checks_lock);
}

static int port_checks_setting_is(const char *name, const char *value)
{
	const char *setting = getenv(name);
	return setting && !strcmp(setting, value);
}

void port_checks_settings(void)
{
	if (port_checks_settings_read)
		return;
	port_checks_pool_mode = port_checks_setting_is("HALO2_PORT_CHECKS_POOLS", "0") ? PORT_CHECKS_NO_POOLS :
		port_checks_setting_is("HALO2_PORT_CHECKS_POOLS", "state") ? PORT_CHECKS_STATE_POOLS : PORT_CHECKS_ALL_POOLS;
	port_checks_cache_mode = port_checks_setting_is("HALO2_PORT_CHECKS_CACHES", "0") ? PORT_CHECKS_NO_CACHES :
		port_checks_setting_is("HALO2_PORT_CHECKS_CACHES", "pages") ? PORT_CHECKS_FREE_PAGES : PORT_CHECKS_ENTRY_ENDS;
	port_checks_heaps_on = !port_checks_setting_is("HALO2_PORT_CHECKS_HEAPS", "0");
	port_checks_level_on = !port_checks_setting_is("HALO2_PORT_CHECKS_LEVEL", "0");
	port_checks_settings_read = 1;
}

/* Notes where the game state's memory is: from here on a pool in
   [start, start + size) is marked. Opens all of it, and forgets the pools and
   heaps that were noted in the game state before. The block is new to the
   game, which makes its pools after it has the block */
void port_checks_state_memory(void *start, size_t size)
{
	port_checks_state_start = (uintptr_t)start;
	port_checks_state_end = (uintptr_t)start + size;
	port_checks_pools_new_state();
	port_checks_heaps_new_state();
	if (start && size)
	{
		__asan_unpoison_memory_region(start, size);
		fprintf(stderr, "port checks: the game state's memory is at %p, %lu bytes: the pools in it are marked for "
			"the address checker\n", start, (unsigned long)size);
	}
}

void *PORT_CHECKS_CALL port_checks_state_block(int32_t cpu_size, int32_t gpu_size)
{
	void *block = port_checks_real_state_block(cpu_size, gpu_size);
	if (block && cpu_size > 0 && gpu_size >= 0)
		port_checks_state_memory(block, (size_t)cpu_size + (size_t)gpu_size);
	return block;
}

int port_checks_in_state(uintptr_t start, uintptr_t end)
{
	return port_checks_state_end && start >= port_checks_state_start && end <= port_checks_state_end;
}

/* whether [start, end) lies in memory whose every change of owner passes
   through this file: the console's memory, or a block of the game's page
   allocator that is in use */
int port_checks_followed(uintptr_t start, uintptr_t end)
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

/* [start, start + size) is handed out or given back: opened, and what was
   marked in it is forgotten. The game state's own pools, heaps and caches in
   it are marked again by what they hold, unless a pass over them is going on */
void port_checks_handed(uintptr_t start, size_t size)
{
	uintptr_t end = start + size;
	if (!size || end <= start)
		return;
	port_checks_pools_handed(start, end);
	port_checks_caches_handed(start, end);
	port_checks_heaps_handed(start, end);
	port_checks_level_handed(start, end);
	__asan_unpoison_memory_region((void *)start, size);
	if (port_checks_state_end && start < port_checks_state_end && end > port_checks_state_start && !port_checks_passes_running)
	{
		port_checks_passes_running++; /* as a pass over the state that ends at once */
		port_checks_pass_end();
	}
}

/* Opens the pages that [address, address + size) touches and forgets what was
   marked in them, then makes the console's call, XPhysicalProtect. With all
   marks turned off it only makes the call. Every piece of the console's memory
   passes through that call when the game hands it out
   (include/memory/physical_memory_stages.h) */
void PORT_CHECKS_STD port_checks_new_owner(void *address, uint32_t size, uint32_t protection)
{
	uintptr_t start = (uintptr_t)address & ~(uintptr_t)(PORT_CHECKS_PAGE - 1);
	uintptr_t end = port_checks_page_end((uintptr_t)address + size);
	port_checks_settings();
	if (port_checks_pool_mode || port_checks_cache_mode || port_checks_heaps_on || port_checks_level_on)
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
		uintptr_t end = port_checks_page_end((uintptr_t)block + size);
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
