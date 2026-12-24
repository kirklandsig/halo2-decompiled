/* port/runtime/memory.c: virtual memory (VirtualAlloc, VirtualFree), the
   console's physical memory (XPhysicalAlloc, XPhysicalProtect,
   MmFreeContiguousMemory), the memory status, and the default heap behind
   the game's own XMemAlloc and XMemFree, on mmap, mprotect and the host's
   allocator (on Windows: VirtualAllocEx and the rest, host_windows.h).

   What the callers rely on:
   - VirtualAlloc returns committed, zero-filled, page-aligned memory or
     NULL (the game tests NULL and logs GetLastError); the game passes no
     address, MEM_COMMIT alone (render_device.cpp's pool) or with
     MEM_TOP_DOWN, and PAGE_READWRITE. VirtualFree(address, 0, MEM_RELEASE)
     frees a whole allocation and returns nonzero (the game tests it).
   - Such memory lies below 0x80000000, as the console's does (its physical
     memory is what lies above). The game's block allocator counts on it
     (physical_memory_allocator_reserve, physical_memory.cpp): for every priority above seven
     it reads one place past its table of limits, the pointer to its
     blocks, and compares it as a signed number. Above 0x80000000 that is
     negative and the request is refused: no animation was read ahead of
     its use. Windows gives low addresses by itself; Linux gives high ones,
     so there the runtime picks the place (port_pages_in).
   - The game keeps its own memory map of the console's physical memory
     (physical_memory_reserve_game_range): XPhysicalAlloc(0x3145000 - 0x61000, 0x61000, 0,
     PAGE_READWRITE) once at startup, after which it uses physical address
     a at the address a | 0x80000000 (physical_memory_malloc_low,
     map_tags_and_load_progress.cpp), so the port maps the block at
     0x80000000 | 0x61000 = 0x80061000. MmFreeContiguousMemory(0x80061000)
     frees it (render_device.cpp). Nothing else may take those addresses
     before the game asks for them (its own large VirtualAllocs, the host's
     allocator, a graphics driver's mappings), so the runtime reserves the
     range when the program starts (no access, no memory behind it), maps
     the block over the reservation, and reserves the range again when the
     block is freed. The graphics memory's two places are held the same
     way ("the fixed places", below).
   - XPhysicalProtect changes the protection of part of that memory:
     PAGE_READONLY, PAGE_READWRITE, and PAGE_READWRITE | PAGE_WRITECOMBINE
     for memory the graphics device reads (game_state_lifecycle.cpp,
     movie_player.cpp); write-combining has no host meaning. The game
     calls it right after it hands memory to a new user, so once the
     protection has changed the runtime passes the range on to host code
     that keeps copies of the game's memory, through the call that code
     gave (port_host_physical_protect_call, host_memory.h).
   - GlobalMemoryStatus: the game reads only the free physical memory
     (+0xc) to size Bink's buffers (bink_update_memory_available).
   - XMemAllocDefault and XMemFreeDefault: the default case of the game's
     XMemAlloc and XMemFree (xmemalloc_overrides.cpp, sound_driver_static_block_allocate); bit 30
     of the attributes asks for zero-filled memory.

   Also, for the port's host code, one block seen at two fixed addresses
   (host_memory.h: the graphics memory above the game's own, which the
   game reads at 0x80000000 | p and 0xf0000000 | p): an in-memory file
   mapped twice on Linux, a section with two views on Windows. It lives
   here because on Windows its first 64 KB unit is shared with the end of
   the physical memory's reservation (below).

   The host may have put something of its own in one of these places before
   the program's first instruction ran, a library as a rule: hosts lay a
   program's libraries out anew at each start. The program then starts
   again by itself, on Linux from here (port_start_again), on Windows as a
   new process whose places are held before it runs (places_windows.c).

   And memory the port's host code writes instructions into and runs
   (host_memory.h, port_host_code_memory and port_host_code_pages): pages
   from mmap on Linux and from VirtualAllocEx on Windows, runnable and
   writable at once or, for port_host_code_pages, never both. */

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
#include <sys/personality.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/sysinfo.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_settings.h"
#include "host_memory.h"
#include "host_player.h"

#if !defined(_WIN32) && !defined(MAP_FIXED_NOREPLACE)
#define MAP_FIXED_NOREPLACE 0x100000
#endif
/* Linux's name for an anonymous mapping (the prctl's numbers, for C
   library headers older than the call) */
#if !defined(_WIN32) && !defined(PR_SET_VMA)
#define PR_SET_VMA 0x53564d41
#endif
#if !defined(_WIN32) && !defined(PR_SET_VMA_ANON_NAME)
#define PR_SET_VMA_ANON_NAME 0
#endif

/* the console's physical memory is seen at a | 0x80000000 (physical_memory_reserve_game_range,
   physical_memory_malloc_low) */
#define PORT_PHYSICAL_BASE 0x80000000u
/* the game's physical memory runs from 0x61000 to 0x3145000
   (physical_memory_reserve_game_range) */
#define PORT_PHYSICAL_START 0x61000u
#define PORT_PHYSICAL_END 0x3145000u

/* ---- the allocation list (address and size, for the frees) ---- */

struct port_region
{
	uintptr_t address;
	size_t size;
};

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

static int port_pages_free(void *address, size_t length);

/* A failed release leaves the entry available for a retry. */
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

static size_t port_page_round(size_t size)
{
	size_t page = (size_t)sysconf(_SC_PAGESIZE);
	return (size + page - 1) & ~(page - 1);
}

/* ---- the host's pages ---- */

#ifdef _WIN32

/* Windows's page words are the console's (write-combining dropped) */
static int port_protection(DWORD protection)
{
	switch (protection & 0xff)
	{
	case PAGE_READONLY:
	case PAGE_READWRITE:
		return (int)(protection & 0xff);
	default:
		return -1;
	}
}

/* committed pages anywhere, or exactly at an address that is free; NULL
   (errno set) otherwise */
static void *port_pages_new(void *address, size_t length, int protection)
{
	void *result = port_host_virtual_alloc(address, length, PORT_HOST_MEM_RESERVE | PORT_HOST_MEM_COMMIT,
		(unsigned long)protection);
	if (result && address && result != address)
	{
		port_host_virtual_free(result, 0, PORT_HOST_MEM_RELEASE);
		errno = ENOMEM;
		return NULL;
	}
	return result;
}

static int port_pages_free(void *address, size_t length)
{
	(void)length; /* Windows releases a whole allocation from its start */
	if (port_host_virtual_free(address, 0, PORT_HOST_MEM_RELEASE) == 0)
		return 0;
	errno = EINVAL;
	return -1;
}

/* a reservation over a range (no access, nothing behind it); whether it
   covers the range (Windows starts a reservation at a 64 KB boundary, so
   it may begin a little lower) */
static int port_pages_reserve(void *address, size_t length)
{
	void *result = port_host_virtual_alloc(address, length, PORT_HOST_MEM_RESERVE, 0x01 /* PAGE_NOACCESS */);
	if (!result)
		return 0;
	if ((uintptr_t)result <= (uintptr_t)address && (uintptr_t)address - (uintptr_t)result < 0x10000)
		return 1;
	port_host_virtual_free(result, 0, PORT_HOST_MEM_RELEASE);
	return 0;
}

/* committed pages inside the reservation, in place */
static void *port_pages_in_reservation(void *address, size_t length, int protection)
{
	return port_host_virtual_alloc(address, length, PORT_HOST_MEM_COMMIT, (unsigned long)protection);
}

/* pages inside the reservation given back to it */
static int port_pages_to_reservation(void *address, size_t length)
{
	return port_host_virtual_free(address, length, PORT_HOST_MEM_DECOMMIT) == 0;
}

static int port_pages_protect(void *start, size_t length, int protection)
{
	return port_host_virtual_protect(start, length, (unsigned long)protection);
}

static uint64_t port_free_memory(void)
{
	return port_host_free_memory();
}

static void *port_heap_alloc(size_t size, size_t alignment)
{
	return _aligned_malloc(size, alignment);
}

static void port_heap_free(void *block)
{
	_aligned_free(block);
}

/* a new allocation, and a view of shared memory, start on a 64 KB
   boundary on Windows; protections for the twin block's pages */
#define PORT_HOST_UNIT PORT_HOST_SHARED_UNIT
#define PORT_HOST_READ_WRITE 0x04 /* PAGE_READWRITE */
#define PORT_HOST_NO_ACCESS 0x01  /* PAGE_NOACCESS */

/* the twin block: page-file memory with a view at each address (each a
   64 KB boundary); 0, PORT_HOST_TWIN_TAKEN or -1 */
static int port_twin_map_views(uintptr_t first, uintptr_t second, size_t size, int first_held, int second_held)
{
	void *block = port_host_shared_new(size);
	int result = 0;
	(void)first_held; /* Windows maps nothing over a reservation: the caller has let the places go */
	(void)second_held;
	if (!block)
		return -1;
	if (!port_host_shared_map(block, (void *)first, size))
		result = errno == EEXIST ? PORT_HOST_TWIN_TAKEN : -1;
	else if (second && !port_host_shared_map(block, (void *)second, size))
	{
		result = errno == EEXIST ? PORT_HOST_TWIN_TAKEN : -1;
		port_host_shared_unmap((void *)first);
	}
	port_host_shared_close(block); /* the views keep the memory */
	return result;
}

static int port_twin_unmap_view(uintptr_t address, size_t size, int held)
{
	(void)size; /* a view goes whole */
	(void)held; /* the caller holds the place again */
	return port_host_shared_unmap((void *)address);
}

/* pages for written code, an allocation of their own; Windows has no name
   for them. At once: the program may read, write and run them
   (PAGE_EXECUTE_READWRITE), else read and write them (PAGE_READWRITE) */
static void *port_code_pages_new(size_t length, const char *name, int at_once)
{
	(void)name;
	return port_host_virtual_alloc(NULL, length, PORT_HOST_MEM_RESERVE | PORT_HOST_MEM_COMMIT, at_once ? 0x40 : 0x04);
}

/* pages made runnable (PAGE_EXECUTE_READ) or writable (PAGE_READWRITE) */
static int port_code_pages_run(void *address, size_t length, int run)
{
	return port_host_virtual_protect(address, length, run ? 0x20 : 0x04);
}

static int port_code_pages_free(void *address, size_t length)
{
	(void)length; /* a whole allocation, from its start */
	return port_host_virtual_free(address, 0, PORT_HOST_MEM_RELEASE);
}

#else

/* the host protection for the game's PAGE_ word (write-combining dropped) */
static int port_protection(DWORD protection)
{
	switch (protection & 0xff)
	{
	case PAGE_READONLY: return PROT_READ;
	case PAGE_READWRITE: return PROT_READ | PROT_WRITE;
	default: return -1;
	}
}

/* pages the caller has no address for, below 0x80000000: right under the
   last such pages, at a multiple of 64 KB as on the console, or 1 MB
   further down each time something is there; once more from the top when
   the bottom is reached, so freed places come back into use. The program's
   own image and the C library's heap after it lie below the range. NULL
   when it has no room: the caller then takes what the host gives */
#ifdef PORT_APP
#define PORT_VIRTUAL_START 0x10000u
#define PORT_VIRTUAL_STEP 0x10000u
#else
#define PORT_VIRTUAL_START 0x10000000u
#define PORT_VIRTUAL_STEP 0x100000u
#endif
#define PORT_VIRTUAL_END 0x80000000u

static void *port_pages_in(size_t length, int protection, uintptr_t bottom, uintptr_t top, uintptr_t *last)
{
	uintptr_t from = __atomic_load_n(last, __ATOMIC_RELAXED);
	int turn;
#ifdef PORT_APP
	if (length <= top - bottom)
#else
	if (length < top - bottom)
#endif
	{
		for (turn = 0; turn < 2; turn++, from = top)
		{
			uintptr_t at = (from - length) & ~(uintptr_t)0xffff;
			/* (at < from: the length may be more than is left below) */
			for (; at >= bottom && at < from; at -= PORT_VIRTUAL_STEP)
			{
				void *result = mmap((void *)at, length, protection, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
				if (result == (void *)at)
				{
					__atomic_store_n(last, at, __ATOMIC_RELAXED);
					return result;
				}
				if (result != MAP_FAILED)
					munmap(result, length); /* a kernel without MAP_FIXED_NOREPLACE put it elsewhere */
				else if (errno != EEXIST)
					return NULL;
			}
		}
	}
	return NULL;
}

static void *port_pages_low(size_t length, int protection)
{
	static uintptr_t last = PORT_VIRTUAL_END;
	return port_pages_in(length, protection, PORT_VIRTUAL_START, PORT_VIRTUAL_END, &last);
}

static void *port_pages_new(void *address, size_t length, int protection)
{
	void *result = address ? NULL : port_pages_low(length, protection);
#ifdef PORT_APP
	if (!address && !result)
	{
		port_app_no_room("virtual pages below 2 GB");
		errno = ENOMEM;
		return NULL;
	}
#elif defined(__aarch64__)
	/* A free choice by the kernel would usually be above 4 GB. Leave
	   the fixed places to their owners on either side. */
	if (!address && !result)
	{
		static uintptr_t high = 0xf0000000u;
		return port_pages_in(length, protection, 0x84000000u, 0xf0000000u, &high);
	}
#endif
	if (result)
		return result;
	result = mmap(address, length, protection, MAP_PRIVATE | MAP_ANONYMOUS | (address ? MAP_FIXED_NOREPLACE : 0), -1, 0);
	if (result == MAP_FAILED)
		return NULL;
#if defined(__aarch64__)
	if ((uintptr_t)result > UINT32_MAX || length - 1 > UINT32_MAX - (uintptr_t)result || (address && result != address))
#else
	if (address && result != address)
#endif
	{
		/* The game's last byte must fit too. A kernel without MAP_FIXED_NOREPLACE put it elsewhere */
		munmap(result, length);
		errno = ENOMEM;
		return NULL;
	}
	return result;
}

static int port_pages_free(void *address, size_t length)
{
	return munmap(address, length);
}

static void *port_reserve(void *address, size_t length, int flags)
{
	return mmap(address, length, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | flags, -1, 0);
}

static int port_pages_reserve(void *address, size_t length)
{
	void *result = port_reserve(address, length, MAP_FIXED_NOREPLACE);
	if (result == address)
		return 1;
	if (result != MAP_FAILED)
		munmap(result, length); /* a kernel without MAP_FIXED_NOREPLACE put it elsewhere */
	return 0;
}

/* the block replaces the reservation in place (MAP_FIXED), so no other
   mapping can come between */
static void *port_pages_in_reservation(void *address, size_t length, int protection)
{
	void *result = mmap(address, length, protection, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
	return result == MAP_FAILED ? NULL : result;
}

static int port_pages_to_reservation(void *address, size_t length)
{
	return port_reserve(address, length, MAP_FIXED) == address;
}

static int port_pages_protect(void *start, size_t length, int protection)
{
#ifdef PORT_LOW_IMAGE
	/* The last 4 KB share a host page with live graphics memory.
	   They cannot be protected separately on a 16 KB kernel. */
	const uintptr_t tail = (PORT_PHYSICAL_BASE | PORT_PHYSICAL_END) & ~(uintptr_t)0x3fff;
	if ((uintptr_t)start == tail && sysconf(_SC_PAGESIZE) == 0x4000 && length <= 0x4000)
		return 0;
#endif
	return mprotect(start, length, protection);
}

static uint64_t port_free_memory(void)
{
	struct sysinfo info;
	return sysinfo(&info) == 0 ? (uint64_t)info.freeram * info.mem_unit : 0;
}

static void *port_heap_alloc(size_t size, size_t alignment)
{
	void *block = NULL;
	return posix_memalign(&block, alignment, size) == 0 ? block : NULL;
}

static void port_heap_free(void *block)
{
	free(block);
}

/* a new mapping starts on a page boundary; protections for the twin
   block's pages */
#ifdef PORT_LOW_IMAGE
/* On a phone's 16 KB pages the two views start 4 KB into a
   page. Share that page with the game's tail as on Windows. */
#define PORT_HOST_UNIT 0x4000u
#else
#define PORT_HOST_UNIT 0x1000u
#endif
#define PORT_HOST_READ_WRITE (PROT_READ | PROT_WRITE)
#define PORT_HOST_NO_ACCESS PROT_NONE

/* one view of the twin block's file at an address: 0,
   PORT_HOST_TWIN_TAKEN when something sits in the range, or -1. In a held
   place it takes the reservation's room in one step, so nothing can come
   between */
static int port_twin_view(int fd, uintptr_t address, size_t size, int held)
{
	void *wanted = (void *)address;
	void *result = mmap(wanted, size, PROT_READ | PROT_WRITE, MAP_SHARED | (held ? MAP_FIXED : MAP_FIXED_NOREPLACE), fd, 0);
	if (result == MAP_FAILED)
		return errno == EEXIST ? PORT_HOST_TWIN_TAKEN : -1;
	if (result != wanted)
	{
		/* a kernel without MAP_FIXED_NOREPLACE took it as a hint: the
		   address is in use */
		munmap(result, size);
		return PORT_HOST_TWIN_TAKEN;
	}
	return 0;
}

/* a view taken away; in a held place the reservation replaces it in one
   step (port_twin_place_close) */
static int port_twin_unmap_view(uintptr_t address, size_t size, int held)
{
	return held ? 0 : munmap((void *)address, size);
}

/* the twin block: an in-memory file mapped at each address; 0,
   PORT_HOST_TWIN_TAKEN or -1 */
static int port_twin_map_views(uintptr_t first, uintptr_t second, size_t size, int first_held, int second_held)
{
	int fd = memfd_create("halo2-port-twin", MFD_CLOEXEC), result;
	if (fd < 0)
		return -1;
	if (ftruncate(fd, (off_t)size) != 0)
		result = -1;
	else
	{
		result = port_twin_view(fd, first, size, first_held);
		if (result == 0 && second)
		{
			result = port_twin_view(fd, second, size, second_held);
			if (result != 0)
				port_twin_unmap_view(first, size, first_held);
		}
	}
	close(fd); /* the views keep the memory */
	return result;
}

/* pages for written code, a private mapping of their own, with the name in
   the process's map where the kernel keeps names for such mappings (it
   copies the name; a kernel without them, or a name it does not take,
   leaves the mapping unnamed). At once: the program may read, write and
   run them, else read and write them */
static void *port_code_pages_new(size_t length, const char *name, int at_once)
{
	void *result = mmap(NULL, length, PROT_READ | PROT_WRITE | (at_once ? PROT_EXEC : 0), MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (result == MAP_FAILED)
		return NULL;
	if (name && name[0])
	{
		int kept = errno;
		prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, (unsigned long)(uintptr_t)result, (unsigned long)length,
			(unsigned long)(uintptr_t)name);
		errno = kept;
	}
	return result;
}

/* pages made runnable or writable */
static int port_code_pages_run(void *address, size_t length, int run)
{
	return mprotect(address, length, PROT_READ | (run ? PROT_EXEC : PROT_WRITE));
}

static int port_code_pages_free(void *address, size_t length)
{
	return munmap(address, length);
}

#endif

/* ---- virtual memory ---- */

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

/* ---- physical memory ---- */

/* ---- the fixed places (host_memory.h) ----

   Every range the port needs at an address of its own, held from the
   program's start until its user asks for it: a reservation, with no
   access and nothing behind it. A place starts and ends on a unit
   boundary (64 KB on Windows, a page on Linux). The game's memory ends
   inside a 64 KB unit (0x83145000), whose rest the graphics memory's
   first view takes, and Windows gives a unit to one allocation only: so
   there the first place ends at the last boundary (0x83140000) and the
   second holds the game's last 0x5000 bytes with the graphics memory. */

#define PORT_VIEW_START 0x3145000u /* the graphics memory (port/graphics/graphics_memory.c) */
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

/* the times the program started again before this start, and what sat in
   the way the first time */
#define PORT_PLACE_LINE 700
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

/* what a player can do where something else has one of those places */
#ifdef _WIN32
#define PORT_PLACE_HELP "A program that puts itself into others may have put it there (an overlay, a screen recorder): " \
	"end that program and start the game again. Leave a virus scanner on; check-pc.exe looks at the same place."
#else
#define PORT_PLACE_HELP "Start it again without what was added to it (LD_PRELOAD, an overlay)."
#endif

static __attribute__((noreturn)) void port_places_end(void)
{
	fflush(NULL);
	exit(PORT_PLACES_STATUS);
}

#ifndef _WIN32
/* what sits in a range, in words: the first mapping's file without its
   folder, or its kind (Windows's: places_windows.c) */
void PORT_HOST_CALL port_host_place_holder(const void *start, size_t length, char *words, size_t size)
{
	const unsigned long first = (unsigned long)start, end = first + (unsigned long)length;
	char line[512];
	FILE *map = fopen("/proc/self/maps", "r");
#ifdef PORT_APP
	snprintf(words, size, "%s", map ? "mapping no longer present" : "owner unavailable");
#else
	snprintf(words, size, "nothing sits there now");
#endif
	while (map && fgets(line, sizeof(line), map))
	{
		unsigned long from = 0, to = 0;
		char *name = strrchr(line, '/');
		if (sscanf(line, "%lx-%lx", &from, &to) != 2 || from >= end || to <= first)
			continue;
		line[strcspn(line, "\n")] = 0;
#ifdef PORT_APP
		if (strchr(line, '['))
			snprintf(words, size, "%.80s sits there", strchr(line, '['));
		else
#endif
		if (name)
			snprintf(words, size, "%.80s sits there", name + 1);
		else
			snprintf(words, size, "other memory of the program sits there");
		break;
	}
	if (map)
		fclose(map);
}
#endif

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

#ifndef _WIN32

extern char **environ;

/* the most starts the program makes by itself; one is the rule */
#define PORT_AGAIN_MOST 20
/* the stack's usual room. Linux lays a program's libraries out below the
   room its stack may take, so a limit of about 200 MB puts them into the
   second view's place at every start */
#define PORT_STACK_USUAL ((rlim_t)8 << 20)

/* Starts the program again, with its arguments: the libraries then lie
   elsewhere. First with the host's address randomisation off, where they
   sit above 0xf4000000; should that not be allowed (a container may forbid
   it) or not help, with it on, as often as it takes. Returns when the
   program cannot be started again. Before main, and before anything is
   written to the console. */
static void port_start_again(char **argv)
{
	int persona = personality(0xffffffff);
	struct rlimit stack;
	char left[PORT_PLACE_HOLDER + 16];
	int i, lower;
	if (persona != -1 && port_again_count >= PORT_AGAIN_MOST)
		/* no start helped. The graphics folder starts the program again
		   too when its views have no place, unless the randomisation is
		   off (graphics_memory.c): off, so that the two do not start it
		   for ever */
		personality((unsigned long)persona | ADDR_NO_RANDOMIZE);
	if (!argv || !argv[0] || port_again_count >= PORT_AGAIN_MOST)
		return;
	lower = getrlimit(RLIMIT_STACK, &stack) == 0 && stack.rlim_cur != RLIM_INFINITY && stack.rlim_cur > PORT_STACK_USUAL;
	if (lower)
	{
		stack.rlim_cur = PORT_STACK_USUAL;
		lower = setrlimit(RLIMIT_STACK, &stack) == 0;
	}
	if (persona != -1 && !port_again_count && !(persona & ADDR_NO_RANDOMIZE))
		personality((unsigned long)persona | ADDR_NO_RANDOMIZE);
	else if (persona != -1 && (persona & ADDR_NO_RANDOMIZE) && !lower)
		personality((unsigned long)persona & ~(unsigned long)ADDR_NO_RANDOMIZE); /* it did not help */
	for (i = 0; !port_again_holder[0] && i < PORT_PLACES; i++)
		if (!port_places[i].held)
			port_host_place_holder(port_places[i].start, port_places[i].length, port_again_holder,
				sizeof(port_again_holder));
	snprintf(left, sizeof(left), "%d %s", port_again_count + 1, port_again_holder);
	if (setenv(PORT_AGAIN_SETTING, left, 1) != 0)
		return;
	fflush(NULL);
	execve("/proc/self/exe", argv, environ);
	if (persona != -1)
		personality((unsigned long)persona); /* the run goes on as it is */
}

#endif

/* new starts were made, and none had every place (places_windows.c) */
void port_places_tried(int count, const char *holder)
{
	port_again_count = count;
	snprintf(port_again_holder, sizeof(port_again_holder), "%s", holder);
}

/* the start before this one's words, taken out of the environment: a
   program this one starts has a start of its own. Whether there was one */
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
#ifdef _WIN32
	_putenv(PORT_AGAIN_SETTING "=");
#else
	unsetenv(PORT_AGAIN_SETTING);
#endif
	return 1;
}

/* the reservation of the game's physical memory: its range, or 0 when the
   host had something there already */
static uintptr_t port_reserved_start;
static size_t port_reserved_length;

/* The reservation's tail, on Windows: port_tail is the boundary at which
   the game's range is split (0x83140000), 0 where it is whole, as on
   Linux. The part above it is the second place's beginning, or, once
   port_host_map_twin has taken that place, the first bytes of the twin
   block (port_tail_in_twin). Under port_twin_lock. */
static uintptr_t port_tail;
static int port_tail_in_twin;
static pthread_mutex_t port_twin_lock = PTHREAD_MUTEX_INITIALIZER;
/* a second view was asked for and its place could not be had */
static int port_twin_lacking;

/* before the game's own static constructors and main. On Windows the
   start-up has been here before (places_windows.c), and what it could not
   hold is tried once more */
static void port_places_start(void)
{
	uintptr_t start = PORT_PHYSICAL_BASE | PORT_PHYSICAL_START;
	uintptr_t end = PORT_PHYSICAL_BASE | PORT_PHYSICAL_END;
	uintptr_t split = (uintptr_t)port_places[PORT_PLACE_FIRST_VIEW].start;
	if (!port_places[PORT_PLACE_GAME].held)
		return;
	if (split < end && !port_places[PORT_PLACE_FIRST_VIEW].held)
	{
		/* all or nothing: XPhysicalAlloc then maps the block where it can */
		port_pages_free(port_places[PORT_PLACE_GAME].start, port_places[PORT_PLACE_GAME].length);
		port_places[PORT_PLACE_GAME].held = 0;
		return;
	}
	port_reserved_start = start;
	port_reserved_length = end - start;
	port_tail = split < end ? split : 0;
}

#ifdef _WIN32
__attribute__((constructor(101))) static void port_physical_reserve(void)
{
	port_places_hold(0);
	port_places_start();
}
#else
/* The system names a program after the file it was told to start, and a new
   start is told "/proc/self/exe": a list of tasks then had the game as "exe",
   where a player looks for halo2-port. The file's own name again; before any
   thread is made, since a thread takes the name of the one that makes it */
static void port_name_again(void)
{
	char place[1024];
	ssize_t length = readlink("/proc/self/exe", place, sizeof(place) - 1);
	const char *name;
	if (length <= 0)
		return;
	place[length] = 0;
	name = strrchr(place, '/');
	prctl(PR_SET_NAME, (unsigned long)(uintptr_t)(name ? name + 1 : place), 0, 0, 0); /* 15 letters of it, as at a first start */
}

/* the Linux C library passes a start-up function the program's arguments */
__attribute__((constructor(101))) static void port_physical_reserve(int argc, char **argv, char **envp)
{
#ifdef PORT_APP
	/* No second exec, terminal setup or process-wide log in a host. */
	if (port_settings_load)
		port_settings_load();
	if (port_settings_say)
		port_settings_say();
	if (port_places_hold(0))
	{
		for (int i = 0; i < PORT_PLACES; i++)
		{
			struct port_host_place *place = &port_places[i];
			if (!place->held)
			{
				char holder[PORT_PLACE_HOLDER], line[PORT_PLACE_LINE];
				port_host_place_holder(place->start, place->length, holder, sizeof(holder));
				snprintf(line, sizeof(line), "fixed place %p+%zx for %s (%s)",
					place->start, place->length, place->what, holder);
				port_app_no_room(line);
				break;
			}
		}
		port_places_end();
	}
#else
	if (port_start_beside)
		port_start_beside(argc, argv, envp); /* a double click on the program: play.sh takes over */
	if (port_settings_load)
		port_settings_load(); /* before anything reads a setting; its lines wait for a place to go */
	if (port_player_start)
		port_player_start(); /* before any line, and any file, of the program */
	if (port_settings_say)
		port_settings_say();
	if (port_places_before())
		port_name_again();
	if (port_places_hold(0))
		port_start_again(argv);
#endif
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

/* pages of the reservation given to the game, in place, in each part:
   below the tail's boundary committed in the reservation; above it
   committed in the tail's own reservation, or, when the twin block holds
   the tail, the block's pages zero-filled and given the protection
   (they are committed already). Whether it worked. */
static int port_reservation_commit(uintptr_t address, size_t length, int protection)
{
	uintptr_t end = address + length, split = port_tail_split(address, end);
	int result = 1;
#ifdef PORT_LOW_IMAGE
	/* The first page starts in the padding held for the game. */
	if (address == port_reserved_start)
		address = (uintptr_t)port_places[PORT_PLACE_GAME].start;
#endif
	if (split > address)
		result = port_pages_in_reservation((void *)address, split - address, protection) == (void *)address;
	if (result && split < end)
	{
		pthread_mutex_lock(&port_twin_lock);
		if (!port_tail_in_twin)
			result = port_pages_in_reservation((void *)split, end - split, protection) == (void *)split;
		else if ((result = port_pages_protect((void *)split, end - split, PORT_HOST_READ_WRITE) == 0) != 0)
		{
			memset((void *)split, 0, end - split);
			if (protection != PORT_HOST_READ_WRITE)
				result = port_pages_protect((void *)split, end - split, protection) == 0;
		}
		pthread_mutex_unlock(&port_twin_lock);
		if (!result && split > address)
			port_pages_to_reservation((void *)address, split - address);
	}
	return result;
}

/* pages of the reservation given back to it, in each part (in the twin
   block they stay, without access, until the next commit) */
static int port_reservation_decommit(uintptr_t address, size_t length)
{
	uintptr_t end = address + length, split = port_tail_split(address, end);
	int result = 1;
#ifdef PORT_LOW_IMAGE
	/* The first page starts in the padding held for the game. */
	if (address == port_reserved_start)
		address = (uintptr_t)port_places[PORT_PLACE_GAME].start;
#endif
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
	char line[PORT_PLACE_LINE], holder[PORT_PLACE_HOLDER];
#ifdef _WIN32
	{
		/* a 32-bit Windows gives a program addresses below 0x80000000 */
		unsigned long highest = (unsigned long)port_host_highest_address();
		if (highest < high - 1)
		{
			snprintf(line, sizeof(line), "the game cannot run on this Windows: it needs a 64-bit one, and this is a "
				"32-bit one. (The game's memory, 0x%08lx to 0x%08lx, lies past the highest address this system gives the "
				"program, 0x%08lx.)", low, high, highest);
			port_place_say(line);
			port_places_end();
		}
	}
#endif
	port_host_place_holder((const void *)start, length, holder, sizeof(holder));
	snprintf(line, sizeof(line), "the game's memory (0x%08lx to 0x%08lx) could not be had: %s; the game "
		"cannot run without it. " PORT_PLACE_HELP, low, high, holder);
	port_place_say(line);
	port_places_end();
}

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
	if (result != wanted)
		port_physical_refused((uintptr_t)wanted, length); /* ends the program */
	/* the graphics memory's fixed place was asked for and could not be had,
	   which has been said: the game writes there soon (host_memory.h) */
	if (__atomic_load_n(&port_twin_lacking, __ATOMIC_ACQUIRE))
		port_places_end();
}

/* the host code's call for memory with a new user (host_memory.h), or
   NULL; set and read whole, so a change from another thread is seen
   either before or after */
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
	if (port_physical_protect(start, end - start, host_protection) != 0)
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
	/* memory in the reservation goes back to it, in place */
	if (length && (!port_in_reservation((uintptr_t)address, length) ||
		!port_reservation_decommit((uintptr_t)address, length)))
		port_pages_free(address, length);
	pthread_mutex_unlock(&port_physical_lock);
}

/* ---- one block seen at two addresses (host_memory.h) ---- */

/* the held place a view takes: its number, or -1 for a view elsewhere. On
   Windows a reservation goes whole, so the view starts where it does */
static int port_twin_place(uintptr_t base, size_t size)
{
	int i;
	for (i = PORT_PLACE_FIRST_VIEW; i < PORT_PLACES; i++)
	{
		uintptr_t start = (uintptr_t)port_places[i].start;
		if (port_places[i].held && !port_place_in_use[i] && base >= start && base + size <= start + port_places[i].length &&
			(PORT_HOST_UNIT == 0x1000u || base == start))
			return i;
	}
	return -1;
}

/* a place's reservation let go for a view (Windows; on Linux the view
   replaces it in one step), and taken back when the view is gone or did
   not come */
static void port_twin_place_open(int place)
{
#ifdef _WIN32
	if (place >= 0)
		port_pages_free(port_places[place].start, port_places[place].length);
#else
	(void)place;
#endif
}

static void port_twin_place_close(int place)
{
	if (place < 0)
		return;
	port_place_in_use[place] = 0;
#ifndef _WIN32
	/* over the view, or what is left of the reservation, in one step */
	port_places[place].held = port_pages_to_reservation(port_places[place].start, port_places[place].length);
#else
	port_places[place].held = port_pages_reserve(port_places[place].start, port_places[place].length);
	if (!port_places[place].held && place == PORT_PLACE_FIRST_VIEW && port_tail)
	{
		/* something took the addresses in the moment between (another
		   thread's mapping): the reservation ends at the boundary, and the
		   game's whole block then fails as with any host mapping in its
		   way (the README) */
		port_reserved_length = port_tail - port_reserved_start;
		port_tail = 0;
	}
#endif
}

/* A second view that has no place, once every start has been tried, is said
   once, with what sits there: the game writes there and cannot run
   (XPhysicalAlloc, the game's first call for its memory, ends it) */
static void port_twin_say_taken(uintptr_t from, uintptr_t to)
{
	char line[PORT_PLACE_LINE], holder[PORT_PLACE_HOLDER], starts[60] = "";
	if (__atomic_exchange_n(&port_twin_lacking, 1, __ATOMIC_ACQ_REL))
		return;
	port_host_place_holder((const void *)from, to - from, holder, sizeof(holder));
	if (port_again_count)
		snprintf(starts, sizeof(starts), ", after %d more start%s", port_again_count, port_again_count == 1 ? "" : "s");
	snprintf(line, sizeof(line), "the graphics memory's fixed place (0x%08lx to 0x%08lx) is taken: %s%s; the game "
		"cannot run without it. " PORT_PLACE_HELP,
		(unsigned long)from, (unsigned long)to, holder, starts);
	port_place_say(line);
}

int PORT_HOST_CALL port_host_map_twin(void *first, void *second, size_t length)
{
	uintptr_t a = (uintptr_t)first, b = (uintptr_t)second;
	uintptr_t lead = a & (PORT_HOST_UNIT - 1); /* below the first address, in its unit */
	size_t size = (size_t)((lead + length + 0xfffu) & ~(uintptr_t)0xfffu);
	int result, first_place, second_place, ours = 0, i;
	if (!first || length == 0 || (a & 0xfffu) || (b & 0xfffu) || size < length ||
		(second && ((b & (PORT_HOST_UNIT - 1)) != lead || (a < b + length && b < a + length))))
	{
		errno = EINVAL;
		return -1;
	}
	pthread_mutex_lock(&port_twin_lock);
	first_place = port_twin_place(a - lead, size);
	second_place = second ? port_twin_place(b - lead, size) : -1;
	for (i = 0; second && i < PORT_PLACES; i++)
		ours |= port_place_in_use[i] && b - lead < (uintptr_t)port_places[i].start + port_places[i].length &&
			(uintptr_t)port_places[i].start < b + length;
	if (first_place == PORT_PLACE_FIRST_VIEW && port_tail &&
		(a < port_reserved_start + port_reserved_length ||
		port_region_overlaps(port_tail, port_reserved_start + port_reserved_length - port_tail)))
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
		int error = errno;
		port_twin_place_close(first_place);
		port_twin_place_close(second_place);
		errno = error;
	}
	else
	{
		if (first_place >= 0)
			port_place_in_use[first_place] = 1;
		if (second_place >= 0)
			port_place_in_use[second_place] = 1;
		if (second)
			__atomic_store_n(&port_twin_lacking, 0, __ATOMIC_RELEASE);
		if (first_place == PORT_PLACE_FIRST_VIEW && port_tail)
		{
			/* the game's part of the block waits without access for its
			   XPhysicalAlloc, as the reservation did */
			port_tail_in_twin = 1;
			port_pages_protect((void *)port_tail, port_reserved_start + port_reserved_length - port_tail, PORT_HOST_NO_ACCESS);
		}
	}
	pthread_mutex_unlock(&port_twin_lock);
	/* a place the block itself has already is no fault */
	if (result == PORT_HOST_TWIN_TAKEN && second && !ours && second_place < 0)
		port_twin_say_taken(b - lead, b + length);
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
	uintptr_t a = (uintptr_t)first, b = (uintptr_t)second;
	uintptr_t lead = a & (PORT_HOST_UNIT - 1);
	size_t size = (size_t)((lead + length + 0xfffu) & ~(uintptr_t)0xfffu);
	int result, first_place, second_place;
	if (!first || length == 0 || (second && (b & (PORT_HOST_UNIT - 1)) != lead))
	{
		errno = EINVAL;
		return -1;
	}
	pthread_mutex_lock(&port_twin_lock);
	first_place = port_twin_place_of_view(a - lead);
	second_place = second ? port_twin_place_of_view(b - lead) : -1;
	if (first_place == PORT_PLACE_FIRST_VIEW && port_tail_in_twin &&
		port_region_overlaps(port_tail, port_reserved_start + port_reserved_length - port_tail))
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
	/* the places are held again */
	port_twin_place_close(first_place);
	port_twin_place_close(second_place);
	pthread_mutex_unlock(&port_twin_lock);
	return result;
}

/* ---- memory the host's own written code runs in (host_memory.h) ---- */

/* the blocks given and not yet freed: each one's start (0: a free place)
   and its length in whole pages, for the free, and the name it was given,
   for port_host_code_memory_name. Changed under port_code_lock; that call
   reads them without it, so a block's start is written last and cleared
   first. */
#define PORT_CODE_BLOCKS 32
#define PORT_CODE_NAME_SIZE 80
static struct port_region port_code_blocks[PORT_CODE_BLOCKS];
static unsigned char port_code_apart[PORT_CODE_BLOCKS]; /* never writable and runnable at once */
static char port_code_names[PORT_CODE_BLOCKS][PORT_CODE_NAME_SIZE];
static pthread_mutex_t port_code_lock = PTHREAD_MUTEX_INITIALIZER;

static void *port_code_block_new(size_t length, const char *name, int at_once)
{
	size_t size = port_page_round(length);
	void *result = NULL;
	int i, place = -1, error = 0;
	if (length == 0 || size < length)
	{
		errno = EINVAL;
		return NULL;
	}
	/* a place on the list first, held with the lock while the host maps:
	   the list never lacks a block the caller has */
	pthread_mutex_lock(&port_code_lock);
	for (i = 0; i < PORT_CODE_BLOCKS && place < 0; i++)
	{
		if (port_code_blocks[i].address == 0)
			place = i;
	}
	if (place < 0)
		error = ENOMEM;
	else if ((result = port_code_pages_new(size, name, at_once)) != NULL)
	{
		port_code_apart[place] = !at_once;
		for (i = 0; name && name[i] && i < PORT_CODE_NAME_SIZE - 1; i++)
			port_code_names[place][i] = name[i];
		port_code_names[place][name ? i : 0] = 0;
		__atomic_store_n(&port_code_blocks[place].size, size, __ATOMIC_RELAXED);
		__atomic_store_n(&port_code_blocks[place].address, (uintptr_t)result, __ATOMIC_RELEASE);
	}
	else
		error = errno; /* the host's own word */
	pthread_mutex_unlock(&port_code_lock);
	if (!result)
		errno = error;
	return result;
}

void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name)
{
	return port_code_block_new(length, name, 1);
}

void *PORT_HOST_CALL port_host_code_pages(size_t length, const char *name)
{
	return port_code_block_new(length, name, 0);
}

int PORT_HOST_CALL port_host_code_pages_run(void *at, size_t length, int run)
{
	uintptr_t first = (uintptr_t)at & ~(uintptr_t)0xfff, inside;
	int i, result = -1, error = EINVAL;
	pthread_mutex_lock(&port_code_lock);
	for (i = 0; length && i < PORT_CODE_BLOCKS; i++)
	{
		inside = (uintptr_t)at - port_code_blocks[i].address;
		if (port_code_blocks[i].address == 0 || inside >= port_code_blocks[i].size)
			continue;
		if (port_code_apart[i] && length <= port_code_blocks[i].size - inside)
		{
			result = port_code_pages_run((void *)first, port_page_round((uintptr_t)at + length - first), run);
			error = errno; /* the host's, should it refuse */
		}
		break;
	}
	pthread_mutex_unlock(&port_code_lock);
	if (result != 0)
		errno = error;
	return result;
}

int PORT_HOST_CALL port_host_code_memory_free(void *address)
{
	int i, result = -1, error = EINVAL; /* not a block's start, or freed already */
	pthread_mutex_lock(&port_code_lock);
	for (i = 0; i < PORT_CODE_BLOCKS; i++)
	{
		if (address && port_code_blocks[i].address == (uintptr_t)address)
		{
			__atomic_store_n(&port_code_blocks[i].address, 0, __ATOMIC_RELEASE);
			result = port_code_pages_free(address, port_code_blocks[i].size);
			error = errno; /* the host's, should it refuse */
			if (result != 0)
				__atomic_store_n(&port_code_blocks[i].address, (uintptr_t)address, __ATOMIC_RELEASE);
			break;
		}
	}
	pthread_mutex_unlock(&port_code_lock);
	if (result != 0)
		errno = error;
	return result;
}

const char *PORT_HOST_CALL port_host_code_memory_name(const void *address, size_t *offset)
{
	int i;
	for (i = 0; i < PORT_CODE_BLOCKS; i++)
	{
		uintptr_t start = __atomic_load_n(&port_code_blocks[i].address, __ATOMIC_ACQUIRE);
		if (start && (uintptr_t)address - start < __atomic_load_n(&port_code_blocks[i].size, __ATOMIC_RELAXED))
		{
			if (offset)
				*offset = (uintptr_t)address - start;
			return port_code_names[i];
		}
	}
	return NULL;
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
