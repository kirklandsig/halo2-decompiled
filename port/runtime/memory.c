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
     unknown_01e930.cpp); write-combining has no host meaning.
   - GlobalMemoryStatus: the game reads only the free physical memory
     (+0xc) to size Bink's buffers (bink_update_memory_available).
   - XMemAllocDefault and XMemFreeDefault: the default case of the game's
     XMemAlloc and XMemFree (unknown_012280.cpp, function_12c090); bit 30
     of the attributes asks for zero-filled memory. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows, and its pages */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/sysinfo.h>
#include <unistd.h>
#endif

#include "runtime.h"

#if !defined(_WIN32) && !defined(MAP_FIXED_NOREPLACE)
#define MAP_FIXED_NOREPLACE 0x100000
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

__attribute__((constructor(101))) static void port_physical_reserve(void)
{
	void *start = (void *)(uintptr_t)(PORT_PHYSICAL_BASE | PORT_PHYSICAL_START);
	size_t length = PORT_PHYSICAL_END - PORT_PHYSICAL_START;
	if (port_pages_reserve(start, length))
	{
		port_reserved_start = (uintptr_t)start;
		port_reserved_length = length;
	}
}

/* whether a range lies inside the start-up reservation */
static int port_in_reservation(uintptr_t address, size_t length)
{
	return port_reserved_length && address >= port_reserved_start &&
		address + length <= port_reserved_start + port_reserved_length;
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
		result = port_pages_in_reservation(wanted, length, host_protection);
	else
		result = port_pages_new(wanted, length, host_protection);
	if (result != wanted)
	{
		/* the game uses these addresses whatever happens here: the host
		   could not give them (see the README) */
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return;
	}
	port_region_add(result, length);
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
	if (port_pages_protect((void *)start, end - start, host_protection) != 0)
		port_set_error(PORT_ERROR_HOST(errno));
}

PORT_EXPORT(MmFreeContiguousMemory, "_MmFreeContiguousMemory@4");
void WINAPI port_MmFreeContiguousMemory(PVOID address)
{
	size_t length = port_region_remove(address);
	if (!length)
		return;
	/* memory in the reservation goes back to it, in place */
	if (!port_in_reservation((uintptr_t)address, length) || !port_pages_to_reservation(address, length))
		port_pages_free(address, length);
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
