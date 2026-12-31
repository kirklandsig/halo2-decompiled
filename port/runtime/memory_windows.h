/* port/runtime/memory_windows.h: the host's pages on Windows, for memory.c
   alone, which says what each function here has to do. Windows takes and
   gives back a whole allocation at a time, and each begins at a 64 KB
   boundary. */
#ifndef PORT_MEMORY_WINDOWS_H
#define PORT_MEMORY_WINDOWS_H

/* a new allocation, and a view of shared memory, start on a 64 KB
   boundary on Windows; protections for the twin block's pages */
#define PORT_HOST_UNIT PORT_HOST_SHARED_UNIT
#define PORT_HOST_READ_WRITE PAGE_READWRITE
#define PORT_HOST_NO_ACCESS 0x01  /* PAGE_NOACCESS */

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
	void *result = port_host_virtual_alloc(address, length, PORT_HOST_MEM_RESERVE, PORT_HOST_NO_ACCESS);
	if (!result)
		return 0;
	if ((uintptr_t)result <= (uintptr_t)address && (uintptr_t)address - (uintptr_t)result < PORT_HOST_SHARED_UNIT)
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

/* A 32-bit Windows can give the game only the lower half of the address space. */
static int port_twin_out_of_range(uintptr_t from, uintptr_t to, char *line, size_t size)
{
	if (port_host_highest_address() >= to - 1)
		return 0;
	snprintf(line, size, "the game cannot run on this Windows: it needs a 64-bit one, and this is a "
		"32-bit one. (The graphics memory, 0x%08lx to 0x%08lx, lies past the highest address this system gives the "
		"program, 0x%08lx.)", (unsigned long)from, (unsigned long)to, (unsigned long)port_host_highest_address());
	return 1;
}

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
	(void)held; /* the caller tries to reserve the place again after unmapping */
	return port_host_shared_unmap((void *)address);
}

#endif
