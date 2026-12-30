/* port/checks/marks.h: what the files that mark the game's own memory for the address checker share (checks.c, pools.c,
   page_caches.c, heaps.c, level_data.c). In a program built without that checker all five are empty: everything stands under
   the compiler's own word for "the address checker is on", and run.py is what turns that on.

   The game's source is not changed for it. The linker's wrap puts a function of these files in front of one of the game's,
   for the calls that come from the game's other files: run.py gives it each NAME_ of these files. The game's own function is
   PORT_CHECKS_REAL of the name there, and the one in front of it PORT_CHECKS_WRAP. The records' layouts and the functions'
   arguments are the game source's own.

   Four words that all these files use. To close bytes is to have the checker report every use of them
   (__asan_poison_memory_region). To open them takes that back (__asan_unpoison_memory_region). Memory is marked when these
   files close and open it as the game gives it back and hands it out. Memory is followed when checks.c sees every change of
   its owner. */

#ifndef PORT_CHECKS_MARKS_H
#define PORT_CHECKS_MARKS_H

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

/* the game's functions keep fastcall (the console build's default); the console's calls are stdcall, a few of the game's
   are members */
#define PORT_CHECKS_CALL __attribute__((fastcall))
#define PORT_CHECKS_REAL(name) __asm__("__real_" name)
#define PORT_CHECKS_WRAP(name) __asm__("__wrap_" name)
#define PORT_CHECKS_STD __attribute__((stdcall))
#define PORT_CHECKS_THIS __attribute__((thiscall))

#define PORT_CHECKS_OPEN 8u /* the checker keeps one mark for so many bytes, and a free record's first ones stay open */
#define PORT_CHECKS_PAGE 0x1000u
/* rounds an address up to the start of a page */
static inline uintptr_t port_checks_page_end(uintptr_t address)
{
	return (address + PORT_CHECKS_PAGE - 1) & ~(uintptr_t)(PORT_CHECKS_PAGE - 1);
}
#define PORT_CHECKS_SECTOR 512u /* the game reads a file in whole ones */
/* the console's memory as the game addresses it: taken whole at the start
   (src/memory/physical_memory_stages.cpp) and handed out piece by piece from there */
#define PORT_CHECKS_CONSOLE_START 0x80000000u
#define PORT_CHECKS_CONSOLE_END 0x84000000u

/* the game's record pool (include/base/data_array.h, s_record_pool: 0x4c bytes) */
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
	int32_t free_search_start; /* +0x34 */
	int32_t high_water_index; /* +0x38 */
	int32_t actual_count;     /* +0x3c */
	int16_t next_salt;        /* +0x40 */
	uint16_t unknown42;       /* +0x42 */
	uint8_t *data;            /* +0x44: the records */
	uint32_t *bitmap;         /* +0x48: a bit a record in use */
};
typedef char port_checks_pool_size[sizeof(struct port_checks_pool) == 0x4c ? 1 : -1];

/* ---- checks.c: the settings, the memory that is followed, the counts ---- */

/* which pools are marked: none, the game state's, or every one that can be followed */
enum { PORT_CHECKS_NO_POOLS, PORT_CHECKS_STATE_POOLS, PORT_CHECKS_ALL_POOLS };
/* what of a page cache is closed: nothing, the pages no block has, or the bytes after an entry's last sector too */
enum { PORT_CHECKS_NO_CACHES, PORT_CHECKS_FREE_PAGES, PORT_CHECKS_ENTRY_ENDS };
extern int port_checks_pool_mode, port_checks_cache_mode; /* one of these each */
extern int port_checks_heaps_on;   /* whether the game's heaps of blocks are marked */
extern int port_checks_level_on;   /* whether the rooms of a level's own data that hold nothing are closed */
void port_checks_settings(void);   /* reads them, once */

extern uintptr_t port_checks_state_start, port_checks_state_end; /* the game state's memory */
int port_checks_in_state(uintptr_t start, uintptr_t end);
int port_checks_followed(uintptr_t start, uintptr_t end);
void port_checks_handed(uintptr_t start, size_t size);

/* the lock on the notes of checks.c and pools.c; of the other files only port_checks_heaps_new_state takes it. The thread
   that has it must not take it again */
void port_checks_take(void);
void port_checks_give(void);
int port_checks_doubled(unsigned long count); /* whether a count is a power of two, from 16 on: time to say it again */
void port_checks_say(const char *what);

/* ---- what each kind of memory does when some of it gets a new owner, or the game state is taken, read or written ---- */

/* how many passes are going on: reads or writes of the whole game state, one of which can begin inside another */
extern int port_checks_passes_running;
extern volatile unsigned long port_checks_pools_marked, port_checks_records_closed, port_checks_records_opened;
extern volatile unsigned long port_checks_passes, port_checks_pools_outside, port_checks_pools_forgotten;
void port_checks_pools_handed(uintptr_t start, uintptr_t end);
void port_checks_pools_new_state(void);
void port_checks_pass_begin(void); /* opens all that is marked in the game state: pools, heaps and caches */
void port_checks_pass_end(void);   /* after the outermost pass, closes what is free in the state again */

extern volatile unsigned long port_checks_blocks_opened, port_checks_blocks_closed, port_checks_caches_marked;
void port_checks_caches_handed(uintptr_t start, uintptr_t end);
void port_checks_caches_state_open(void);
void port_checks_caches_state_close(void);

void port_checks_heaps_handed(uintptr_t start, uintptr_t end);
void port_checks_heaps_new_state(void);
void port_checks_heaps_state_open(void);
void port_checks_heaps_state_close(void);
void port_checks_heap_released(const struct port_checks_pool *pool);

void port_checks_level_handed(uintptr_t start, uintptr_t end);

#endif
#endif
