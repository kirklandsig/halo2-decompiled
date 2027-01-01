/* port/runtime/memory_linux.h implements the Linux page operations
   that memory.c describes. A mapping can start at any page and replace
   part of another mapping in one step. Start with port_pages_new for the
   game's pages and port_twin_map_views for the two views of graphics memory.
   linux/mapping_test.c also includes this header to test how older kernels
   handle fixed addresses. */
#ifndef PORT_MEMORY_LINUX_H
#define PORT_MEMORY_LINUX_H

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

/* Return 1 if we discarded a mapping at the wrong address. Older kernels
   treat the address for MAP_FIXED_NOREPLACE as a hint. */
static int port_unmap_misplaced(void *result, void *wanted, size_t length)
{
	if (result == MAP_FAILED || result == wanted)
		return 0;
	munmap(result, length);
	return 1;
}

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

/* port_pages_in searches down from LAST for free pages between BOTTOM
   and TOP. It returns their address and updates LAST on success, or
   returns NULL on failure. Each address is a multiple of 64 KB as on
   the console. An occupied address moves the search down 1 MB, or
   64 KB in an app. At the bottom it tries once more from the top so
   freed addresses come back into use.

   With an address, port_pages_new maps exactly there or returns NULL
   with errno set. When the caller supplies no address, it first searches
   below 0x80000000. If that fails, an app gives up, standalone ARM64
   searches a higher range and other builds let the host choose. */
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
	if (length <= top - bottom)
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
				if (port_unmap_misplaced(result, (void *)at, length))
					continue;
				if (errno != EEXIST)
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

static void *port_pages_map(void *address, size_t length, int protection)
{
	void *result = mmap(address, length, protection, MAP_PRIVATE | MAP_ANONYMOUS |
		(address ? MAP_FIXED_NOREPLACE : 0), -1, 0);
	if (result == MAP_FAILED)
		return NULL;
	if (address && port_unmap_misplaced(result, address, length))
	{
		errno = ENOMEM;
		return NULL;
	}
#ifdef __aarch64__
	/* Even the last byte must fit in a game pointer. */
	if ((uintptr_t)result > UINT32_MAX || length - 1 > UINT32_MAX - (uintptr_t)result)
	{
		munmap(result, length);
		errno = ENOMEM;
		return NULL;
	}
#endif
	return result;
}

/* What to do if the low search fails. */
#ifdef PORT_APP
static void *port_pages_above_low(size_t length, int protection)
{
	port_app_no_room("virtual pages below 2 GB");
	errno = ENOMEM;
	return NULL;
}
#elif defined(__aarch64__)
/* A free choice by the kernel would usually be above 4 GB. Leave
   the fixed places to their owners on either side. */
static void *port_pages_above_low(size_t length, int protection)
{
	static uintptr_t high = 0xf0000000u;
	return port_pages_in(length, protection, 0x84000000u, 0xf0000000u, &high);
}
#else
static void *port_pages_above_low(size_t length, int protection)
{
	return port_pages_map(NULL, length, protection);
}
#endif

static void *port_pages_new(void *address, size_t length, int protection)
{
	void *result;
	if (address)
		return port_pages_map(address, length, protection);
	result = port_pages_low(length, protection);
	return result ? result : port_pages_above_low(length, protection);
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
	port_unmap_misplaced(result, address, length);
	return 0;
}

/* Creates a file of this size that lies in memory alone, and returns its descriptor, or -1 with errno set.
   Mappings of the file keep the memory, so close the descriptor when they are made. */
static int port_create_memory_file(const char *name, size_t size)
{
	int fd = memfd_create(name, MFD_CLOEXEC);
	if (fd >= 0 && ftruncate(fd, (off_t)size) != 0)
	{
		int error = errno;
		close(fd);
		errno = error;
		return -1;
	}
	return fd;
}

/* port_map_reserved_pages maps new pages over a part of a reservation in one
   step (MAP_FIXED), so no other mapping can come between. It returns the address
   or MAP_FAILED, including when the app cannot create the file. */
#ifdef PORT_APP
/* On a phone the addresses can be on loan from the Java heap, whose runtime tells the system from time to time to
   drop the pages of its free parts (MADV_DONTNEED). That would empty private pages. A file in memory keeps them. */
static void *port_map_reserved_pages(void *address, size_t length, int protection)
{
	int fd = port_create_memory_file("halo2-port-memory", length);
	if (fd < 0)
		return MAP_FAILED;
	void *result = mmap(address, length, protection, MAP_SHARED | MAP_FIXED, fd, 0);
	close(fd);
	return result;
}
#else
static void *port_map_reserved_pages(void *address, size_t length, int protection)
{
	return mmap(address, length, protection, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
}
#endif

static void *port_pages_in_reservation(void *address, size_t length, int protection)
{
	void *result = port_map_reserved_pages(address, length, protection);
	return result == MAP_FAILED ? NULL : result;
}

static int port_pages_to_reservation(void *address, size_t length)
{
	return port_reserve(address, length, MAP_FIXED) == address;
}

/* a new mapping starts on a page boundary; protections for the twin
   block's pages */
#ifdef PORT_LOW_IMAGE
/* The two views start 4 KB into a 16 KB unit, even on a 4 KB kernel.
   The game's last 4 KB share the first view's unit. */
#define PORT_HOST_UNIT 0x4000u
#else
#define PORT_HOST_UNIT 0x1000u
#endif
#define PORT_HOST_READ_WRITE (PROT_READ | PROT_WRITE)
#define PORT_HOST_NO_ACCESS PROT_NONE

static int port_pages_protect(void *start, size_t length, int protection)
{
#ifdef PORT_LOW_IMAGE
	/* On a 16 KB kernel the game's last 4 KB can share a page with
	   graphics memory. Leave that page alone for any request starting
	   there that fits in one page, even before the views are mapped. */
	const uintptr_t tail = (PORT_PHYSICAL_BASE | PORT_PHYSICAL_END) & ~(uintptr_t)(PORT_HOST_UNIT - 1);
	if ((uintptr_t)start == tail && sysconf(_SC_PAGESIZE) == PORT_HOST_UNIT && length <= PORT_HOST_UNIT)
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

/* Only Windows has a separate diagnostic for graphics addresses
   beyond the system's limit for a 32-bit program. */
static int port_twin_out_of_range(uintptr_t from, uintptr_t to, char *line, size_t size)
{
	(void)from;
	(void)to;
	(void)line;
	(void)size;
	return 0;
}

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
	return port_unmap_misplaced(result, wanted, size) ? PORT_HOST_TWIN_TAKEN : 0;
}

/* Unmaps a view outside a held place and returns 0 on success or -1 on failure.
   In a held place, returns 0 and leaves the view mapped so that
   port_twin_place_close can replace it with the reservation in one step. */
static int port_twin_unmap_view(uintptr_t address, size_t size, int held)
{
	return held ? 0 : munmap((void *)address, size);
}

/* the twin block: an in-memory file mapped at each address; 0,
   PORT_HOST_TWIN_TAKEN or -1 */
static int port_twin_map_views(uintptr_t first, uintptr_t second, size_t size, int first_held, int second_held)
{
	int fd = port_create_memory_file("halo2-port-twin", size), result;
	if (fd < 0)
		return -1;
	result = port_twin_view(fd, first, size, first_held);
	if (result == 0 && second)
	{
		result = port_twin_view(fd, second, size, second_held);
		if (result != 0)
			port_twin_unmap_view(first, size, first_held);
	}
	close(fd);
	return result;
}

#endif
