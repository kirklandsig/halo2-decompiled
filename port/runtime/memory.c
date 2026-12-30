/* port/runtime/memory.c: the memory the game asks the console for (its virtual
   memory, its physical memory at a fixed address, the default heap, how much is
   free), and one block seen at two addresses for the graphics memory
   (host_memory.h), called the twin block here. The game's code has some of
   these addresses in it, so the
   program holds them from its start, before a driver can take them.

   Start with port_places_hold and port_places_start. They reserve the
   fixed addresses and identify the part the game shares with the first
   graphics view. port_host_map_twin maps the graphics memory.
   port_XPhysicalAlloc gives the game its physical memory.
   The host maps pages in memory_linux.h and memory_windows.h. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows, and its pages */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/sysinfo.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_settings.h"
#include "host_memory.h"
#include "memory_pages.h"
#include "host_player.h"

/* The console aligns addresses to 4 KB even when the host maps larger units. */
#define PORT_CONSOLE_PAGE_SIZE 0x1000u
#define PORT_CONSOLE_PAGE_MASK (PORT_CONSOLE_PAGE_SIZE - 1)

/* the console's physical memory is seen at a | 0x80000000 (physical_memory_reserve_game_range,
   physical_memory_malloc_low) */
#define PORT_PHYSICAL_BASE 0x80000000u
/* the game's physical memory runs from 0x61000 to 0x3145000
   (physical_memory_reserve_game_range) */
#define PORT_PHYSICAL_START 0x61000u
#define PORT_PHYSICAL_END 0x3145000u

/* ---- the host's pages ----

   Each of the two files has these over its own system's calls:
   port_protection            the host's word for the game's PAGE_ word, -1
                              for one that the game does not use
   port_pages_new             pages at a free address, or anywhere for NULL:
                              their address, or NULL
   port_pages_free            those given back: 0, or -1 with errno set
   port_pages_reserve         holds a range with nothing behind it; whether
                              it could
   port_pages_in_reservation  pages inside a held range, in place: their
                              address, or NULL
   port_pages_to_reservation  those given back to it; whether it worked
   port_pages_protect         another protection: 0, or -1
   port_twin_map_views        one block seen at two addresses: 0,
                              PORT_HOST_TWIN_TAKEN or -1
   port_twin_unmap_view       removes a view, or leaves it in a held place
                              on Linux for port_twin_place_close: 0, or -1
   port_free_memory           the free memory in bytes
   port_heap_alloc, _free     a block with an alignment
   PORT_HOST_UNIT             where a mapping may begin: at its multiples
   PORT_HOST_READ_WRITE, _NO_ACCESS   two protections */

#ifdef _WIN32
#include "memory_windows.h"
#else
#include "memory_linux.h"
#endif

/* ---- the allocation list (address and size, for the frees) ---- */

#define PORT_REGION_COUNT 1024
static struct port_region port_regions[PORT_REGION_COUNT];
static pthread_mutex_t port_region_lock = PTHREAD_MUTEX_INITIALIZER;

static int port_region_add(void *address, size_t size)
{
	int i, result = -1;
	pthread_mutex_lock(&port_region_lock);
	for (i = 0; i < PORT_REGION_COUNT; i++)
	{
		if (port_regions[i].address == 0)
		{
			port_regions[i].address = (uintptr_t)address;
			port_regions[i].size = size;
			result = 0;
			break;
		}
	}
	pthread_mutex_unlock(&port_region_lock);
	return result;
}

/* takes an allocation off the list: its size, or 0 where there is none at the
   address. With release its pages go too; where the host does not take them
   the entry stays, for another try, and the answer is 0 */
static size_t port_region_remove(void *address, int release)
{
	int i;
	DWORD error = PORT_ERROR_INVALID_PARAMETER;
	size_t size = 0;
	pthread_mutex_lock(&port_region_lock);
	for (i = 0; i < PORT_REGION_COUNT; i++)
	{
		if (port_regions[i].address == (uintptr_t)address && address)
		{
			if (release && port_pages_free(address, port_regions[i].size) != 0)
			{
				error = PORT_ERROR_HOST(errno);
				break;
			}
			size = port_regions[i].size;
			port_regions[i].address = 0;
			port_regions[i].size = 0;
			break;
		}
	}
	pthread_mutex_unlock(&port_region_lock);
	if (release && !size)
		port_set_error(error);
	return size;
}

/* whether a range overlaps an allocation on the list */
static int port_region_overlaps(uintptr_t address, size_t size)
{
	int i, result = 0;
	pthread_mutex_lock(&port_region_lock);
	for (i = 0; i < PORT_REGION_COUNT; i++)
	{
		if (port_regions[i].address && port_regions[i].address < address + size &&
			address < port_regions[i].address + port_regions[i].size)
		{
			result = 1;
			break;
		}
	}
	pthread_mutex_unlock(&port_region_lock);
	return result;
}

/* ---- virtual memory ---- */

/* VirtualAlloc maps whole host pages and returns their address or NULL on failure.
   The caller must include MEM_COMMIT. If the caller gives an address, the
   mapping must start there. Otherwise Windows chooses the address.
   The Linux page allocator tries addresses below 0x80000000 first
   because the game's cache allocator compares pointers as signed numbers. */

PORT_EXPORT(VirtualAlloc, "_VirtualAlloc@16");
LPVOID WINAPI port_VirtualAlloc(LPVOID address, SIZE_T size, DWORD allocation_type, DWORD protection)
{
	int host_protection = port_protection(protection);
	size_t length = port_page_round(size);
	void *result;
	if (!(allocation_type & MEM_COMMIT) || host_protection < 0 || size == 0)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return NULL;
	}
#ifdef PORT_APP
	if (length > PORT_VIRTUAL_END || (uintptr_t)address > PORT_VIRTUAL_END - length)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
#endif
	/* MEM_TOP_DOWN only asks for high addresses: no host meaning */
	result = port_pages_new(address, length, host_protection);
	if (!result)
	{
		port_set_error(errno == ENOMEM ? PORT_ERROR_NOT_ENOUGH_MEMORY : PORT_ERROR_HOST(errno));
		return NULL;
	}
	if (port_region_add(result, length) != 0)
	{
		port_pages_free(result, length);
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	return result;
}

PORT_EXPORT(VirtualFree, "_VirtualFree@12");
BOOL WINAPI port_VirtualFree(LPVOID address, SIZE_T size, DWORD free_type)
{
	if (free_type != MEM_RELEASE || size != 0)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	return port_region_remove(address, 1) != 0;
}

/* ---- the fixed places (host_memory.h) ----

   Every range the port needs at an address of its own, held from the
   program's start until its user asks for it: a reservation, with no
   access and nothing behind it. A place starts and ends on a unit
   boundary: 64 KB on Windows, 16 KB in a build whose image another program
   puts at a low address (PORT_LOW_IMAGE), otherwise 4 KB. The game's memory ends
   inside a 64 KB unit (0x83145000), whose rest the graphics memory's
   first view takes, and Windows gives a unit to one allocation only: so
   there the first place ends at the last boundary (0x83140000) and the
   second holds the game's last 0x5000 bytes with the graphics memory. */

#define PORT_VIEW_START PORT_PHYSICAL_END /* the graphics memory (port/graphics/graphics_memory.c) */
#define PORT_VIEW_END 0x4000000u
#define PORT_SECOND_BASE 0xf0000000u
#define PORT_VIEW_UNIT (PORT_VIEW_START & ~(PORT_HOST_UNIT - 1))
#define PORT_PLACE(from, to, what) {(void *)(uintptr_t)(from), (size_t)((to) - (from)), what, 0}

enum { PORT_PLACE_GAME, PORT_PLACE_FIRST_VIEW, PORT_PLACE_SECOND_VIEW, PORT_PLACES };
static struct port_host_place port_places[PORT_PLACES] = {
	PORT_PLACE((PORT_PHYSICAL_BASE | PORT_PHYSICAL_START) & ~(PORT_HOST_UNIT - 1), PORT_PHYSICAL_BASE | PORT_VIEW_UNIT,
		"the game's memory"),
	PORT_PLACE(PORT_PHYSICAL_BASE | PORT_VIEW_UNIT, PORT_PHYSICAL_BASE | PORT_VIEW_END, "the graphics memory's place"),
	PORT_PLACE(PORT_SECOND_BASE | PORT_VIEW_UNIT, PORT_SECOND_BASE | PORT_VIEW_END, "the graphics memory's fixed place")
};
/* whether a view of the twin block stands in the place, under
   port_twin_lock */
static int port_place_in_use[PORT_PLACES];

/* the number of restart attempts and what sat in the way the first time.
   On Windows the count includes children that never run. */
static int port_again_count;
static char port_again_holder[PORT_PLACE_HOLDER];

/* The program's end where the game cannot run for want of its places: the
   status a start file may look for, as drives.c's. */
#define PORT_PLACES_STATUS 2

const struct port_host_place *PORT_HOST_CALL port_host_places(int *count)
{
	*count = PORT_PLACES;
	return port_places;
}

int PORT_HOST_CALL port_host_places_again(const char **holder)
{
	if (holder)
		*holder = port_again_holder;
	return port_again_count;
}

/* player.c's, settings.c's and start_beside.c's; weak names, null in a
   program that has this file without those (the graphics' and the library's
   tests) */
void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text) __attribute__((weak));
#ifndef _WIN32
void port_player_start(void) __attribute__((weak));
void PORT_HOST_CALL port_settings_load(void) __attribute__((weak));
void port_settings_say(void) __attribute__((weak));
void port_start_beside(int argc, char **argv, char **envp) __attribute__((weak));
#endif

static void port_place_say(const char *line)
{
	if (port_host_player_say)
		port_host_player_say("port runtime: ", line);
	else
		fprintf(stderr, "port runtime: %s\n", line);
}

#define PORT_PLACE_MESSAGE_SIZE 700

/* what a player can do where something else has one of those places */
#ifdef _WIN32
#define PORT_PLACE_HELP "A program that puts itself into others may have put it there (an overlay, a screen recorder): " \
	"end that program and start the game again. Leave a virus scanner on; check-pc.exe looks at the same place."
#else
#define PORT_PLACE_HELP "Start it again without what was added to it (LD_PRELOAD, an overlay)."
#endif
/* and where the system refuses the memory itself */
#ifdef _WIN32
#define PORT_MEMORY_HELP "End other programs, or restart the PC, and start the game again."
#else
#define PORT_MEMORY_HELP "End other programs and start the game again. A sandbox can refuse it too: start the game without one."
#endif

static __attribute__((noreturn)) void port_places_end(void)
{
	fflush(NULL);
	exit(PORT_PLACES_STATUS);
}

/* holds each place not held yet; given: a start before this one may have
   held them for this process already (places_windows.c). How many are
   lacking. */
int port_places_hold(int given)
{
	int i, lacking = 0;
	for (i = 0; i < PORT_PLACES; i++)
	{
		struct port_host_place *place = &port_places[i];
#ifdef _WIN32
		if (!place->held && given)
			place->held = port_host_pages_given(place->start, place->length);
#endif
		if (!place->held)
			place->held = port_pages_reserve(place->start, place->length);
		lacking += !place->held;
	}
	(void)given; /* Linux: an exec keeps no mapping */
	return lacking;
}

/* Records how many new starts Windows tried and what blocked the first
   start when restarting fails (places_windows.c). */
void port_places_tried(int count, const char *holder)
{
	port_again_count = count;
	snprintf(port_again_holder, sizeof(port_again_holder), "%s", holder);
}

/* Reads the retry count and the description of what blocked the first
   start from PORT_AGAIN_SETTING. Returns 0 if the setting is absent
   or empty. Otherwise it removes the setting from the environment
   so a program we start keeps its own count, and returns 1. */
int port_places_before(void)
{
	const char *before = port_setting(PORT_AGAIN_SETTING);
	char *words;
	if (!before)
		return 0;
	port_again_count = (int)strtol(before, &words, 10);
	if (port_again_count < 0)
		port_again_count = 0;
	snprintf(port_again_holder, sizeof(port_again_holder), "%s", *words == ' ' ? words + 1 : words);
	unsetenv(PORT_AGAIN_SETTING);
	return 1;
}

/* the reservation of the game's physical memory: its range, or 0 when the
   host had something there already */
static uintptr_t port_reserved_start;
static size_t port_reserved_length;

/* The reservation's tail: the end of the game's memory that shares a unit
   with the graphics memory (on Windows, and with pages of 16 KB). port_tail is
   the boundary at which the game's range is split (0x83140000 on Windows), 0
   where it is whole. The part above it is the second place's beginning, or, once
   port_host_map_twin has taken that place, the first bytes of the twin
   block (port_tail_in_twin). After the start-up both change only under
   port_twin_lock. port_tail_split reads port_tail without the lock. */
static uintptr_t port_tail;
static int port_tail_in_twin;
static pthread_mutex_t port_twin_lock = PTHREAD_MUTEX_INITIALIZER;
/* the block was asked for at both its addresses and could not be had */
static int port_twin_lacking;

/* Sets up the game's physical memory reservation from the address ranges held at startup.
   Gives up the reservation if the part shared with the first graphics view could not be held. */
static void port_places_start(void)
{
	uintptr_t start = PORT_PHYSICAL_BASE | PORT_PHYSICAL_START;
	uintptr_t end = PORT_PHYSICAL_BASE | PORT_PHYSICAL_END;
	uintptr_t split = (uintptr_t)port_places[PORT_PLACE_FIRST_VIEW].start;
	if (!port_places[PORT_PLACE_GAME].held)
		return;
	if (split < end && !port_places[PORT_PLACE_FIRST_VIEW].held)
	{
		/* all or nothing: XPhysicalAlloc then tries the fixed address without a reservation */
		port_pages_free(port_places[PORT_PLACE_GAME].start, port_places[PORT_PLACE_GAME].length);
		port_places[PORT_PLACE_GAME].held = 0;
		return;
	}
	port_reserved_start = start;
	port_reserved_length = end - start;
	port_tail = split < end ? split : 0;
}

/* The program's start, before the game's own static constructors and main. On
   Windows the start-up has held the places already (places_windows.c), and what
   it could not hold is tried once more */
#ifdef _WIN32
__attribute__((constructor(101))) static void port_physical_reserve(void)
{
	port_places_hold(0);
	port_places_start();
}
#elif defined(PORT_APP)
/* Reserves the app's fixed memory ranges. When available, the settings functions
   run first to load settings and report problems. They list the settings only
   when HALO2_PORT_DATA_CHECK is set to "settings".
   If a range is unavailable, reports the first missing range and ends the program.
   The app runs inside an existing program, so it cannot restart to get a
   different memory layout. It keeps its log in the app's session. */
__attribute__((constructor(101))) static void port_app_start(void)
{
	int i = 0;
	if (port_settings_load)
		port_settings_load();
	if (port_settings_say)
		port_settings_say();
	if (port_places_hold(0))
	{
		char holder[PORT_PLACE_HOLDER], line[PORT_PLACE_MESSAGE_SIZE];
		while (port_places[i].held)
			i++;
		port_host_place_holder(port_places[i].start, port_places[i].length, holder, sizeof(holder));
		snprintf(line, sizeof(line), "fixed place %p+%zx for %s (%s)", port_places[i].start, port_places[i].length,
			port_places[i].what, holder);
		port_app_no_room(line);
		port_places_end();
	}
	port_places_start();
}
#else
/* Sets up the Linux launch, settings, log and fixed memory ranges before
   the game starts. The Linux C library passes the program's arguments
   and environment to this function so it can hand them to port_start_beside. */
__attribute__((constructor(101))) static void port_linux_start(int argc, char **argv, char **envp)
{
	if (port_start_beside)
		port_start_beside(argc, argv, envp); /* a double click on the program: play.sh takes over */
	if (port_settings_load)
		port_settings_load(); /* before the player's log starts; its lines wait for a place to go */
	if (port_player_start)
		port_player_start(); /* before the first lines go to the player's log */
	if (port_settings_say)
		port_settings_say();
	port_linux_places(argv, port_again_holder);
	port_places_start();
}
#endif

/* whether a range lies inside the start-up reservation */
static int port_in_reservation(uintptr_t address, size_t length)
{
	return port_reserved_length && address >= port_reserved_start &&
		address + length <= port_reserved_start + port_reserved_length;
}

/* where a range is cut in two at the tail's boundary: the boundary when the
   range crosses it, else the range's end (all below) or start (all above) */
static uintptr_t port_tail_split(uintptr_t address, uintptr_t end)
{
	if (!port_tail || end <= port_tail)
		return end;
	return address < port_tail ? port_tail : address;
}

/* where the pages of a block in the reservation begin: with 16 KB pages the
   game's memory begins inside one, whose first bytes the place holds too */
static uintptr_t port_reservation_page(uintptr_t address)
{
#ifdef PORT_LOW_IMAGE
	if (address == port_reserved_start)
		return (uintptr_t)port_places[PORT_PLACE_GAME].start;
#endif
	return address;
}

/* Gives the game pages at their reserved addresses. Returns 1 if every
   part of the request succeeds and 0 otherwise.
   Below the tail boundary, commits pages in the game's reservation.
   Above it, commits pages in the tail's reservation if it still exists.
   If the twin block holds the tail, clears those bytes and applies the
   requested protection where possible. A shared 16 KB page stays writable. */
static int port_reservation_commit(uintptr_t address, size_t length, int protection)
{
	uintptr_t end = address + length, split = port_tail_split(address, end);
	int result = 1;
	address = port_reservation_page(address);
	if (split > address)
		result = port_pages_in_reservation((void *)address, split - address, protection) == (void *)address;
	if (result && split < end)
	{
		pthread_mutex_lock(&port_twin_lock);
		if (!port_tail_in_twin)
			result = port_pages_in_reservation((void *)split, end - split, protection) == (void *)split;
		else
		{
			result = port_pages_protect((void *)split, end - split, PORT_HOST_READ_WRITE) == 0;
			if (result)
			{
				memset((void *)split, 0, end - split);
				if (protection != PORT_HOST_READ_WRITE)
					result = port_pages_protect((void *)split, end - split, protection) == 0;
			}
		}
		pthread_mutex_unlock(&port_twin_lock);
		if (!result && split > address)
			port_pages_to_reservation((void *)address, split - address);
	}
	return result;
}

/* Returns the pages to each part of the reservation. Returns 1 if every
   part succeeds and 0 otherwise. Pages in the twin block stay mapped.
   They lose access except on a shared 16 KB page. The next commit clears
   the requested bytes in place. */
static int port_reservation_decommit(uintptr_t address, size_t length)
{
	uintptr_t end = address + length, split = port_tail_split(address, end);
	int result = 1;
	address = port_reservation_page(address);
	if (split > address)
		result = port_pages_to_reservation((void *)address, split - address);
	if (split < end)
	{
		pthread_mutex_lock(&port_twin_lock);
		if (port_tail_in_twin)
			result = port_pages_protect((void *)split, end - split, PORT_HOST_NO_ACCESS) == 0 && result;
		else
			result = port_pages_to_reservation((void *)split, end - split) && result;
		pthread_mutex_unlock(&port_twin_lock);
	}
	return result;
}

/* a protection change, made in each part (Windows changes one allocation's
   pages at a time): 0, or -1 with errno set */
static int port_physical_protect(uintptr_t address, size_t length, int protection)
{
	uintptr_t end = address + length, split = port_tail_split(address, end);
	if (split > address && split < end)
		return port_pages_protect((void *)address, split - address, protection) == 0 ?
			port_pages_protect((void *)split, end - split, protection) : -1;
	return port_pages_protect((void *)address, length, protection);
}

/* says that the game's memory could not be had, and ends the program: the
   game takes no answer from XPhysicalAlloc and writes to the addresses
   next, so it would only end at a fault that says nothing of the cause */
static __attribute__((noreturn)) void port_physical_refused(uintptr_t start, size_t length)
{
	unsigned long low = (unsigned long)start, high = (unsigned long)(start + length);
	char line[PORT_PLACE_MESSAGE_SIZE], holder[PORT_PLACE_HOLDER];
	port_host_place_holder((const void *)start, length, holder, sizeof(holder));
	snprintf(line, sizeof(line), "the game's memory (0x%08lx to 0x%08lx) could not be had: %s; the game "
		"cannot run without it. " PORT_PLACE_HELP, low, high, holder);
	port_place_say(line);
	port_places_end();
}

/* ---- physical memory ---- */

/* A competing physical allocation must see the whole transition,
   including a return to the reservation. */
static pthread_mutex_t port_physical_lock = PTHREAD_MUTEX_INITIALIZER;

PORT_EXPORT(XPhysicalAlloc, "_XPhysicalAlloc@16");
void WINAPI port_XPhysicalAlloc(SIZE_T size, DWORD address, DWORD alignment, DWORD protection)
{
	int host_protection = port_protection(protection);
	size_t length = port_page_round(size);
	void *wanted = (void *)(uintptr_t)(PORT_PHYSICAL_BASE | address);
	void *result;
	(void)alignment; /* the game passes 0 */
	pthread_mutex_lock(&port_physical_lock);
	if (host_protection < 0 || size == 0 || length < size || port_region_overlaps((uintptr_t)wanted, length))
	{
		pthread_mutex_unlock(&port_physical_lock);
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return;
	}
	if (port_region_add(wanted, length) != 0)
	{
		pthread_mutex_unlock(&port_physical_lock);
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return;
	}
	/* inside the reservation the block takes its place there, so no other
	   mapping can come between */
	if (port_in_reservation((uintptr_t)wanted, length))
		result = port_reservation_commit((uintptr_t)wanted, length, host_protection) ? wanted : NULL;
	else
		result = port_pages_new(wanted, length, host_protection);
	if (result != wanted)
		port_region_remove(wanted, 0);
	pthread_mutex_unlock(&port_physical_lock);
	/* the graphics memory was asked for and could not be had, which has
	   been said: the game writes there soon (host_memory.h). On Windows the
	   game's memory can be lacking with it, as the two share a unit */
	if (__atomic_load_n(&port_twin_lacking, __ATOMIC_ACQUIRE))
		port_places_end();
	if (result != wanted)
		port_physical_refused((uintptr_t)wanted, length); /* ends the program */
}

/* The function that host code wants called after a successful XPhysicalProtect
   request, since the memory may have a new user then (host_memory.h), or NULL.
   The call also runs when no whole host page qualifies for read-only protection.
   It is set and read whole, so a change from another thread is seen either
   before or after. */
static port_host_physical_protected port_physical_protected_call;

void PORT_HOST_CALL port_host_physical_protect_call(port_host_physical_protected call)
{
	__atomic_store_n(&port_physical_protected_call, call, __ATOMIC_RELEASE);
}

PORT_EXPORT(XPhysicalProtect, "_XPhysicalProtect@12");
void WINAPI port_XPhysicalProtect(LPVOID address, SIZE_T size, DWORD protection)
{
	int host_protection = port_protection(protection);
	size_t page = (size_t)sysconf(_SC_PAGESIZE);
	uintptr_t start = (uintptr_t)address & ~(uintptr_t)(page - 1);
	uintptr_t end = ((uintptr_t)address + size + page - 1) & ~(uintptr_t)(page - 1);
	if (host_protection < 0 || size == 0)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return;
	}
	uintptr_t low = start, high = end;
	/* Where host pages are larger than the console's, only the pages that lie
	   whole inside the range become read-only. The others may also hold a
	   writable neighbor. The callback still gets the whole range rounded out. */
	if (page > PORT_CONSOLE_PAGE_SIZE && (protection & 0xff) == PAGE_READONLY)
	{
		low = ((uintptr_t)address + page - 1) & ~(uintptr_t)(page - 1);
		high = ((uintptr_t)address + size) & ~(uintptr_t)(page - 1);
	}
	if (low < high && port_physical_protect(low, high - low, host_protection) != 0)
		port_set_error(PORT_ERROR_HOST(errno));
	else
	{
		port_host_physical_protected call = __atomic_load_n(&port_physical_protected_call, __ATOMIC_ACQUIRE);
		if (call)
			call((void *)start, end - start, protection);
	}
}

PORT_EXPORT(MmFreeContiguousMemory, "_MmFreeContiguousMemory@4");
void WINAPI port_MmFreeContiguousMemory(PVOID address)
{
	size_t length;
	pthread_mutex_lock(&port_physical_lock);
	length = port_region_remove(address, 0);
	/* Return memory inside the reservation to it in place.
	   For other blocks or if that fails, try to free the mapping. */
	if (length && (!port_in_reservation((uintptr_t)address, length) ||
		!port_reservation_decommit((uintptr_t)address, length)))
		port_pages_free(address, length);
	pthread_mutex_unlock(&port_physical_lock);
}

/* ---- one block seen at two addresses (host_memory.h) ---- */

/* Returns the number of the held place that a new view takes, or -1 for a view
   elsewhere. On Windows a reservation goes whole, so the view has to start
   where it does. The same is asked where the unit is 16 KB. */
static int port_twin_place(uintptr_t base, size_t size)
{
	int i;
	for (i = PORT_PLACE_FIRST_VIEW; i < PORT_PLACES; i++)
	{
		uintptr_t start = (uintptr_t)port_places[i].start;
		if (port_places[i].held && !port_place_in_use[i] && base >= start && base + size <= start + port_places[i].length &&
			(PORT_HOST_UNIT == PORT_CONSOLE_PAGE_SIZE || base == start))
			return i;
	}
	return -1;
}

/* port_twin_place_open lets a place's reservation go for a view (Windows; on
   Linux the view replaces it in one step). port_twin_place_close takes it back
   when the view is gone or did not come. Both do nothing for place -1. */
#ifdef _WIN32
static void port_twin_place_open(int place)
{
	if (place >= 0)
		port_pages_free(port_places[place].start, port_places[place].length);
}

static void port_twin_reserve_again(int place)
{
	port_places[place].held = port_pages_reserve(port_places[place].start, port_places[place].length);
	if (!port_places[place].held && place == PORT_PLACE_FIRST_VIEW && port_tail)
	{
		/* something took the addresses in the moment between (another
		   thread's mapping): the reservation ends at the boundary, and the
		   game's whole block then fails as with any host mapping in its
		   way (docs/memory.md) */
		port_reserved_length = port_tail - port_reserved_start;
		port_tail = 0;
	}
}
#else
static void port_twin_place_open(int place) { (void)place; }

static void port_twin_reserve_again(int place)
{
	/* over the view, or what is left of the reservation, in one step */
	port_places[place].held = port_pages_to_reservation(port_places[place].start, port_places[place].length);
}
#endif

static void port_twin_place_close(int place)
{
	if (place < 0)
		return;
	port_place_in_use[place] = 0;
	port_twin_reserve_again(place);
}

/* Reports what blocks a graphics view when mapping fails.
   Only the first mapping failure gets a report until both views map
   successfully. The game writes to both views and needs both to run.
   Its first call for memory, XPhysicalAlloc, ends the program if the
   views are still missing. */
static void port_twin_say_taken(uintptr_t from, uintptr_t to)
{
	char line[PORT_PLACE_MESSAGE_SIZE], holder[PORT_PLACE_HOLDER], starts[60] = "";
	if (__atomic_exchange_n(&port_twin_lacking, 1, __ATOMIC_ACQ_REL))
		return;
#ifdef _WIN32
	/* a 32-bit Windows gives a program addresses below 0x80000000 alone */
	if (port_host_highest_address() < to - 1)
	{
		snprintf(line, sizeof(line), "the game cannot run on this Windows: it needs a 64-bit one, and this is a "
			"32-bit one. (The graphics memory, 0x%08lx to 0x%08lx, lies past the highest address this system gives the "
			"program, 0x%08lx.)", (unsigned long)from, (unsigned long)to, (unsigned long)port_host_highest_address());
		port_place_say(line);
		return;
	}
#endif
	port_host_place_holder((const void *)from, to - from, holder, sizeof(holder));
	if (port_again_count)
		snprintf(starts, sizeof(starts), ", after %d more start%s", port_again_count, port_again_count == 1 ? "" : "s");
	snprintf(line, sizeof(line), "the graphics memory's fixed place (0x%08lx to 0x%08lx) is taken: %s%s; the game "
		"cannot run without it. " PORT_PLACE_HELP,
		(unsigned long)from, (unsigned long)to, holder, starts);
	port_place_say(line);
}

/* Reports why the system refuses graphics memory. The system can refuse
   it before trying either address. This shares the limit of one report
   with port_twin_say_taken until both views map successfully. */
static void port_twin_say_refused(int error)
{
	char line[PORT_PLACE_MESSAGE_SIZE];
	if (__atomic_exchange_n(&port_twin_lacking, 1, __ATOMIC_ACQ_REL))
		return;
	snprintf(line, sizeof(line), "the system gave no memory for the graphics (%s); the game cannot run without it. "
		PORT_MEMORY_HELP, strerror(error));
	port_place_say(line);
}

/* port_twin_lead returns the number of bytes from the start of the
   host's mapping unit to the requested address. The view starts at
   that boundary. port_twin_size includes these extra bytes and rounds
   the total up to a whole number of console pages. */
static uintptr_t port_twin_lead(uintptr_t address)
{
	return address & (PORT_HOST_UNIT - 1);
}

static size_t port_twin_size(uintptr_t lead, size_t length)
{
	return (size_t)((lead + length + PORT_CONSOLE_PAGE_MASK) & ~(uintptr_t)PORT_CONSOLE_PAGE_MASK);
}

/* whether the game has memory in the part of the reservation that lies in
   the first view's place */
static int port_tail_allocated(void)
{
	return port_region_overlaps(port_tail, port_reserved_start + port_reserved_length - port_tail);
}

/* whether the range overlaps a place already in use by a view */
static int port_twin_overlaps(uintptr_t from, uintptr_t to)
{
	int i;
	for (i = PORT_PLACE_FIRST_VIEW; i < PORT_PLACES; i++)
		if (port_place_in_use[i] && from < (uintptr_t)port_places[i].start + port_places[i].length &&
			(uintptr_t)port_places[i].start < to)
			return 1;
	return 0;
}

/* Returns true if the view has no assigned place or the runtime no
   longer holds that place. */
static int port_twin_lacks_place(int place)
{
	return place < 0 || !port_places[place].held;
}

/* the block is there: its places are in use, and the game's part of it waits
   without access for XPhysicalAlloc, except on a shared 16 KB page */
static void port_twin_placed(int first_place, int second_place)
{
	if (first_place >= 0)
		port_place_in_use[first_place] = 1;
	if (second_place >= 0)
		port_place_in_use[second_place] = 1;
	if (first_place == PORT_PLACE_FIRST_VIEW && port_tail)
	{
		port_tail_in_twin = 1;
		port_pages_protect((void *)port_tail, port_reserved_start + port_reserved_length - port_tail, PORT_HOST_NO_ACCESS);
	}
}

int PORT_HOST_CALL port_host_map_twin(void *first, void *second, size_t length)
{
	const uintptr_t a = (uintptr_t)first, b = (uintptr_t)second, lead = port_twin_lead(a);
	const size_t size = port_twin_size(lead, length);
	uintptr_t lacking = 0; /* the view that something of the host's keeps out */
	int result, error = 0, first_place, second_place, ours;
	if (!first || length == 0 || (a & PORT_CONSOLE_PAGE_MASK) || (b & PORT_CONSOLE_PAGE_MASK) || size < length ||
		(second && (port_twin_lead(b) != lead || (a < b + length && b < a + length))))
	{
		errno = EINVAL;
		return -1;
	}
	pthread_mutex_lock(&port_twin_lock);
	first_place = port_twin_place(a - lead, size);
	second_place = second ? port_twin_place(b - lead, size) : -1;
	/* a place the block itself has already is no fault */
	ours = port_twin_overlaps(a - lead, a + length) || (second && port_twin_overlaps(b - lead, b + length));
	if (first_place == PORT_PLACE_FIRST_VIEW && port_tail &&
		(a < port_reserved_start + port_reserved_length || port_tail_allocated()))
	{
		/* the game's memory is in use there and cannot move, or the view
		   itself would begin inside it */
		pthread_mutex_unlock(&port_twin_lock);
		return PORT_HOST_TWIN_TAKEN;
	}
	port_twin_place_open(first_place);
	port_twin_place_open(second_place);
	result = port_twin_map_views(a - lead, second ? b - lead : 0, size, first_place >= 0, second_place >= 0);
	if (result != 0)
	{
		error = errno;
		port_twin_place_close(first_place);
		port_twin_place_close(second_place);
		if (second && result == PORT_HOST_TWIN_TAKEN && !ours)
			lacking = port_twin_lacks_place(second_place) ? b : port_twin_lacks_place(first_place) ? a : 0;
	}
	else
	{
		port_twin_placed(first_place, second_place);
		if (second)
			__atomic_store_n(&port_twin_lacking, 0, __ATOMIC_RELEASE);
	}
	pthread_mutex_unlock(&port_twin_lock);
	if (lacking)
		port_twin_say_taken(lacking - lead, lacking + length);
	if (second && result < 0)
		port_twin_say_refused(error);
	if (result != 0)
		errno = error;
	return result;
}

/* the place a view stands in, or -1 */
static int port_twin_place_of_view(uintptr_t base)
{
	int i;
	for (i = PORT_PLACE_FIRST_VIEW; i < PORT_PLACES; i++)
		if (port_place_in_use[i] && base >= (uintptr_t)port_places[i].start &&
			base < (uintptr_t)port_places[i].start + port_places[i].length)
			return i;
	return -1;
}

int PORT_HOST_CALL port_host_unmap_twin(void *first, void *second, size_t length)
{
	const uintptr_t a = (uintptr_t)first, b = (uintptr_t)second, lead = port_twin_lead(a);
	const size_t size = port_twin_size(lead, length);
	int result, first_place, second_place;
	if (!first || length == 0 || (second && port_twin_lead(b) != lead))
	{
		errno = EINVAL;
		return -1;
	}
	pthread_mutex_lock(&port_twin_lock);
	first_place = port_twin_place_of_view(a - lead);
	second_place = second ? port_twin_place_of_view(b - lead) : -1;
	if (first_place == PORT_PLACE_FIRST_VIEW && port_tail_in_twin && port_tail_allocated())
	{
		pthread_mutex_unlock(&port_twin_lock);
		errno = EBUSY;
		return -1;
	}
	result = port_twin_unmap_view(a - lead, size, first_place >= 0);
	if (second && port_twin_unmap_view(b - lead, size, second_place >= 0) != 0)
		result = -1;
	if (first_place == PORT_PLACE_FIRST_VIEW)
		port_tail_in_twin = 0;
	/* Try to reserve the places again. */
	port_twin_place_close(first_place);
	port_twin_place_close(second_place);
	pthread_mutex_unlock(&port_twin_lock);
	return result;
}

/* ---- status ---- */

/* the free physical memory: the host's free memory, at most 1 GB (the
   port's choice: what a 32-bit process can sensibly hand Bink) */
#define PORT_STATUS_MAXIMUM 0x40000000u

PORT_EXPORT(GlobalMemoryStatus, "_GlobalMemoryStatus@4");
void WINAPI port_GlobalMemoryStatus(MEMORYSTATUS *status)
{
	uint64_t available = port_free_memory();
	memset(status, 0, sizeof(*status));
	status->dwLength = sizeof(*status);
	status->dwAvailPhys = available > PORT_STATUS_MAXIMUM ? PORT_STATUS_MAXIMUM : (DWORD)available;
}

/* ---- the default heap ---- */

/* blocks are 16-byte aligned (the port's choice: the game's own allocators
   align to 16, sound_driver_static_block_initialize) */
#define PORT_HEAP_ALIGNMENT 16
#define PORT_ZERO_INITIALIZE 0x40000000u /* sound_driver_static_block_allocate tests it */

PORT_EXPORT(XMemAllocDefault, "_XMemAllocDefault@8");
LPVOID WINAPI port_XMemAllocDefault(SIZE_T size, DWORD attributes)
{
	void *block = port_heap_alloc(size ? size : 1, PORT_HEAP_ALIGNMENT);
	if (!block)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	if (attributes & PORT_ZERO_INITIALIZE)
		memset(block, 0, size);
	return block;
}

PORT_EXPORT(XMemFreeDefault, "_XMemFreeDefault@8");
void WINAPI port_XMemFreeDefault(PVOID address, DWORD attributes)
{
	(void)attributes;
	port_heap_free(address);
}
