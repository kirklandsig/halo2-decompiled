/* port/runtime/memory.c: virtual memory (VirtualAlloc, VirtualFree), the
   console's physical memory (XPhysicalAlloc, XPhysicalProtect,
   MmFreeContiguousMemory), the memory status, and the default heap behind
   the game's own XMemAlloc and XMemFree, on mmap, mprotect and the host's
   allocator (on Windows: VirtualAllocEx and the rest, host_windows.h).

   What the callers rely on:
   - VirtualAlloc returns committed, zero-filled, page-aligned memory or
     NULL (the game tests NULL and logs GetLastError); the game passes no
     address, MEM_COMMIT alone (unknown_01cf50.cpp's pool) or with
     MEM_TOP_DOWN, and PAGE_READWRITE. VirtualFree(address, 0, MEM_RELEASE)
     frees a whole allocation and returns nonzero (the game tests it).
   - The game keeps its own memory map of the console's physical memory
     (function_12b400): XPhysicalAlloc(0x3145000 - 0x61000, 0x61000, 0,
     PAGE_READWRITE) once at startup, after which it uses physical address
     a at the address a | 0x80000000 (physical_memory_malloc_low,
     unknown_122870.cpp), so the port maps the block at
     0x80000000 | 0x61000 = 0x80061000. MmFreeContiguousMemory(0x80061000)
     frees it (unknown_01cf50.cpp). Nothing else may take those addresses
     before the game asks for them (its own large VirtualAllocs, the host's
     allocator, a graphics driver's mappings), so the runtime reserves the
     range when the program starts (no access, no memory behind it), maps
     the block over the reservation, and reserves the range again when the
     block is freed.
   - XPhysicalProtect changes the protection of part of that memory:
     PAGE_READONLY, PAGE_READWRITE, and PAGE_READWRITE | PAGE_WRITECOMBINE
     for memory the graphics device reads (game_state_lifecycle.cpp,
     unknown_01e930.cpp); write-combining has no host meaning. The game
     calls it right after it hands memory to a new user, so once the
     protection has changed the runtime passes the range on to host code
     that keeps copies of the game's memory, through the call that code
     gave (port_host_physical_protect_call, host_memory.h).
   - GlobalMemoryStatus: the game reads only the free physical memory
     (+0xc) to size Bink's buffers (bink_update_memory_available).
   - XMemAllocDefault and XMemFreeDefault: the default case of the game's
     XMemAlloc and XMemFree (unknown_012280.cpp, function_12c090); bit 30
     of the attributes asks for zero-filled memory.

   Also, for the port's host code, one block seen at two fixed addresses
   (host_memory.h: the graphics memory above the game's own, which the
   game reads at 0x80000000 | p and 0xf0000000 | p): an in-memory file
   mapped twice on Linux, a section with two views on Windows. It lives
   here because on Windows its first 64 KB unit is shared with the end of
   the physical memory's reservation (below).

   And memory the port's host code writes instructions into and runs
   (host_memory.h, port_host_code_memory): readable, writable and runnable
   pages from mmap on Linux and from VirtualAllocEx on Windows. */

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
#include <sys/prctl.h>
#include <sys/sysinfo.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_memory.h"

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

/* the console's physical memory is seen at a | 0x80000000 (function_12b400,
   physical_memory_malloc_low) */
#define PORT_PHYSICAL_BASE 0x80000000u
/* the game's physical memory runs from 0x61000 to 0x3145000
   (function_12b400) */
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

/* removes an allocation that starts at an address; its size, or 0 */
static size_t port_region_remove(void *address)
{
	int i;
	size_t size = 0;
	pthread_mutex_lock(&port_region_lock);
	for (i = 0; i < PORT_REGION_COUNT; i++)
	{
		if (port_regions[i].address == (uintptr_t)address && address)
		{
			size = port_regions[i].size;
			port_regions[i].address = 0;
			port_regions[i].size = 0;
			break;
		}
	}
	pthread_mutex_unlock(&port_region_lock);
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

static void port_pages_free(void *address, size_t length)
{
	(void)length; /* Windows releases a whole allocation from its start */
	port_host_virtual_free(address, 0, PORT_HOST_MEM_RELEASE);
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
static int port_twin_map_views(uintptr_t first, uintptr_t second, size_t size)
{
	void *block = port_host_shared_new(size);
	int result = 0;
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

static int port_twin_unmap_views(uintptr_t first, uintptr_t second, size_t size)
{
	int result = port_host_shared_unmap((void *)first);
	(void)size; /* a view goes whole */
	if (second && port_host_shared_unmap((void *)second) != 0)
		result = -1;
	return result;
}

/* pages the program may read, write and run (PAGE_EXECUTE_READWRITE), an
   allocation of their own; Windows has no name for them */
static void *port_code_pages_new(size_t length, const char *name)
{
	(void)name;
	return port_host_virtual_alloc(NULL, length, PORT_HOST_MEM_RESERVE | PORT_HOST_MEM_COMMIT,
		0x40 /* PAGE_EXECUTE_READWRITE */);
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

static void *port_pages_new(void *address, size_t length, int protection)
{
	void *result = mmap(address, length, protection, MAP_PRIVATE | MAP_ANONYMOUS | (address ? MAP_FIXED_NOREPLACE : 0), -1, 0);
	if (result == MAP_FAILED)
		return NULL;
	if (address && result != address)
	{
		/* a kernel without MAP_FIXED_NOREPLACE put it elsewhere */
		munmap(result, length);
		errno = ENOMEM;
		return NULL;
	}
	return result;
}

static void port_pages_free(void *address, size_t length)
{
	munmap(address, length);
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
#define PORT_HOST_UNIT 0x1000u
#define PORT_HOST_READ_WRITE (PROT_READ | PROT_WRITE)
#define PORT_HOST_NO_ACCESS PROT_NONE

/* one view of the twin block's file at an address: 0,
   PORT_HOST_TWIN_TAKEN when something sits in the range, or -1 */
static int port_twin_view(int fd, uintptr_t address, size_t size)
{
	void *wanted = (void *)address;
	void *result = mmap(wanted, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, fd, 0);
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

/* the twin block: an in-memory file mapped at each address; 0,
   PORT_HOST_TWIN_TAKEN or -1 */
static int port_twin_map_views(uintptr_t first, uintptr_t second, size_t size)
{
	int fd = memfd_create("halo2-port-twin", MFD_CLOEXEC), result;
	if (fd < 0)
		return -1;
	if (ftruncate(fd, (off_t)size) != 0)
		result = -1;
	else
	{
		result = port_twin_view(fd, first, size);
		if (result == 0 && second)
		{
			result = port_twin_view(fd, second, size);
			if (result != 0)
				munmap((void *)first, size);
		}
	}
	close(fd); /* the views keep the memory */
	return result;
}

static int port_twin_unmap_views(uintptr_t first, uintptr_t second, size_t size)
{
	int result = munmap((void *)first, size);
	if (second && munmap((void *)second, size) != 0)
		result = -1;
	return result;
}

/* pages the program may read, write and run, a private mapping of their
   own, with the name in the process's map where the kernel keeps names
   for such mappings (it copies the name; a kernel without them, or a
   name it does not take, leaves the mapping unnamed) */
static void *port_code_pages_new(size_t length, const char *name)
{
	void *result = mmap(NULL, length, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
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
	size_t length;
	if (free_type != MEM_RELEASE || size != 0)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	length = port_region_remove(address);
	if (length == 0)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	port_pages_free(address, length);
	return TRUE;
}

/* ---- physical memory ---- */

/* the reservation of the game's physical memory, made at start-up (before
   the game's own static constructors and main): its range, or 0 when the
   host had something there already */
static uintptr_t port_reserved_start;
static size_t port_reserved_length;

/* The reservation's tail. A new allocation starts on a unit boundary (64 KB
   on Windows, a page on Linux), and the game's range ends inside a 64 KB
   unit (0x83145000), whose rest the graphics memory's first view takes
   (host_memory.h). Windows gives a unit to one allocation only, so there
   the reservation is made in two parts, split at the last boundary
   (0x83140000): port_tail is that boundary (0 when the range ends on a
   boundary, as on Linux), and the part above it is either a reservation
   of its own or, once port_host_map_twin has taken it over, the first
   bytes of the twin block (port_tail_in_twin). Under port_twin_lock. */
static uintptr_t port_tail;
static int port_tail_in_twin;
static pthread_mutex_t port_twin_lock = PTHREAD_MUTEX_INITIALIZER;

__attribute__((constructor(101))) static void port_physical_reserve(void)
{
	uintptr_t start = PORT_PHYSICAL_BASE | PORT_PHYSICAL_START;
	uintptr_t end = PORT_PHYSICAL_BASE | PORT_PHYSICAL_END;
	uintptr_t tail = end & ~(uintptr_t)(PORT_HOST_UNIT - 1);
	if (tail <= start || tail == end)
		tail = 0;
	if (!port_pages_reserve((void *)start, (tail ? tail : end) - start))
		return;
	if (tail && !port_pages_reserve((void *)tail, end - tail))
	{
		/* all or nothing: XPhysicalAlloc then maps the block where it can */
		port_pages_free((void *)start, tail - start);
		return;
	}
	port_reserved_start = start;
	port_reserved_length = end - start;
	port_tail = tail;
}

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

/* says, once, that the game's memory could not be had: the game takes no
   answer from XPhysicalAlloc and writes to the addresses next, so the
   crash that follows would say nothing of the cause */
static void port_physical_refused(uintptr_t start, size_t length)
{
	static int said;
	unsigned long low = (unsigned long)start, high = (unsigned long)(start + length);
	if (__atomic_exchange_n(&said, 1, __ATOMIC_SEQ_CST))
		return;
#ifdef _WIN32
	{
		/* a 32-bit Windows gives a program addresses below 0x80000000 */
		unsigned long highest = (unsigned long)port_host_highest_address();
		if (highest < high - 1)
		{
			fprintf(stderr, "port runtime: the game's memory (0x%08lx to 0x%08lx) lies past the highest address "
				"this system gives the program (0x%08lx): the game needs a 64-bit Windows\n", low, high, highest);
			return;
		}
	}
#endif
	fprintf(stderr, "port runtime: the game's memory (0x%08lx to 0x%08lx) could not be had: another mapping of the "
		"program is there; the game cannot run\n", low, high);
}

PORT_EXPORT(XPhysicalAlloc, "_XPhysicalAlloc@16");
void WINAPI port_XPhysicalAlloc(SIZE_T size, DWORD address, DWORD alignment, DWORD protection)
{
	int host_protection = port_protection(protection);
	size_t length = port_page_round(size);
	void *wanted = (void *)(uintptr_t)(PORT_PHYSICAL_BASE | address);
	void *result;
	(void)alignment; /* the game passes 0 */
	if (host_protection < 0 || size == 0 || port_region_overlaps((uintptr_t)wanted, length))
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return;
	}
	/* inside the reservation the block takes its place there, so no other
	   mapping can come between */
	if (port_in_reservation((uintptr_t)wanted, length))
		result = port_reservation_commit((uintptr_t)wanted, length, host_protection) ? wanted : NULL;
	else
		result = port_pages_new(wanted, length, host_protection);
	if (result != wanted)
	{
		/* the game uses these addresses whatever happens here: the host
		   could not give them (see the README) */
		port_physical_refused((uintptr_t)wanted, length);
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return;
	}
	port_region_add(result, length);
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
	size_t length = port_region_remove(address);
	if (!length)
		return;
	/* memory in the reservation goes back to it, in place */
	if (!port_in_reservation((uintptr_t)address, length) || !port_reservation_decommit((uintptr_t)address, length))
		port_pages_free(address, length);
}

/* ---- one block seen at two addresses (host_memory.h) ---- */

/* whether the twin block, starting at base (a unit boundary), would cover
   the reservation's tail: it takes the tail over when it starts at the
   tail's boundary and its view begins at or above the reservation's end */
static int port_twin_on_tail(uintptr_t base, uintptr_t first)
{
	return port_tail && base == port_tail && first >= port_reserved_start + port_reserved_length;
}

int PORT_HOST_CALL port_host_map_twin(void *first, void *second, size_t length)
{
	uintptr_t a = (uintptr_t)first, b = (uintptr_t)second;
	uintptr_t lead = a & (PORT_HOST_UNIT - 1); /* below the first address, in its unit */
	size_t size = (size_t)((lead + length + 0xfffu) & ~(uintptr_t)0xfffu);
	int result, on_tail;
	if (!first || length == 0 || (a & 0xfffu) || (b & 0xfffu) || size < length ||
		(second && ((b & (PORT_HOST_UNIT - 1)) != lead || (a < b + length && b < a + length))))
	{
		errno = EINVAL;
		return -1;
	}
	pthread_mutex_lock(&port_twin_lock);
	on_tail = !port_tail_in_twin && port_twin_on_tail(a - lead, a);
	if (on_tail)
	{
		/* the game's memory there is in use: it cannot move */
		if (port_region_overlaps(port_tail, port_reserved_start + port_reserved_length - port_tail))
		{
			pthread_mutex_unlock(&port_twin_lock);
			return PORT_HOST_TWIN_TAKEN;
		}
		port_pages_free((void *)port_tail, port_reserved_start + port_reserved_length - port_tail);
	}
	result = port_twin_map_views(a - lead, second ? b - lead : 0, size);
	if (on_tail)
	{
		size_t tail_length = port_reserved_start + port_reserved_length - port_tail;
		if (result == 0)
		{
			/* the game's part of the block waits without access for its
			   XPhysicalAlloc, as the reservation did */
			port_tail_in_twin = 1;
			port_pages_protect((void *)port_tail, tail_length, PORT_HOST_NO_ACCESS);
		}
		else if (!port_pages_reserve((void *)port_tail, tail_length))
		{
			/* something took the tail's addresses in the moment between
			   (another thread's mapping): the reservation ends at the
			   boundary, and the game's whole block then fails as with any
			   host mapping in its way (the README) */
			port_reserved_length = port_tail - port_reserved_start;
			port_tail = 0;
		}
	}
	pthread_mutex_unlock(&port_twin_lock);
	return result;
}

int PORT_HOST_CALL port_host_unmap_twin(void *first, void *second, size_t length)
{
	uintptr_t a = (uintptr_t)first, b = (uintptr_t)second;
	uintptr_t lead = a & (PORT_HOST_UNIT - 1);
	size_t size = (size_t)((lead + length + 0xfffu) & ~(uintptr_t)0xfffu);
	int result, on_tail;
	if (!first || length == 0 || (second && (b & (PORT_HOST_UNIT - 1)) != lead))
	{
		errno = EINVAL;
		return -1;
	}
	pthread_mutex_lock(&port_twin_lock);
	on_tail = port_tail_in_twin && port_twin_on_tail(a - lead, a);
	if (on_tail && port_region_overlaps(port_tail, port_reserved_start + port_reserved_length - port_tail))
	{
		pthread_mutex_unlock(&port_twin_lock);
		errno = EBUSY;
		return -1;
	}
	result = port_twin_unmap_views(a - lead, second ? b - lead : 0, size);
	if (on_tail)
	{
		/* the tail is a reservation of its own again */
		port_tail_in_twin = 0;
		if (!port_pages_reserve((void *)port_tail, port_reserved_start + port_reserved_length - port_tail))
		{
			port_reserved_length = port_tail - port_reserved_start;
			port_tail = 0;
		}
	}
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
static char port_code_names[PORT_CODE_BLOCKS][PORT_CODE_NAME_SIZE];
static pthread_mutex_t port_code_lock = PTHREAD_MUTEX_INITIALIZER;

void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name)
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
	else if ((result = port_code_pages_new(size, name)) != NULL)
	{
		for (i = 0; name && name[i] && i < PORT_CODE_NAME_SIZE - 1; i++)
			port_code_names[place][i] = name[i];
		port_code_names[place][name ? i : 0] = 0;
		port_code_blocks[place].size = size;
		__atomic_store_n(&port_code_blocks[place].address, (uintptr_t)result, __ATOMIC_RELEASE);
	}
	else
		error = errno; /* the host's own word */
	pthread_mutex_unlock(&port_code_lock);
	if (!result)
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
			port_code_blocks[i].size = 0;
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
		if (start && (uintptr_t)address - start < port_code_blocks[i].size)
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
   align to 16, function_12c040) */
#define PORT_HEAP_ALIGNMENT 16
#define PORT_ZERO_INITIALIZE 0x40000000u /* function_12c090 tests it */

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
