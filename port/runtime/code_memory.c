/* port/runtime/code_memory.c: memory for the instructions that the port writes
   while the program runs (host_memory.h): blocks that may be written and run at
   once, and blocks whose pages are the one or the other. A list keeps each
   block's range and name, which a crash's report reads without the lock. */
#ifdef _WIN32
#include "host_windows.h"
#else
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <unistd.h>

/* the numbers of the call that names a mapping, for C library headers older than
   it */
#if !defined(PR_SET_VMA)
#define PR_SET_VMA 0x53564d41
#endif
#if !defined(PR_SET_VMA_ANON_NAME)
#define PR_SET_VMA_ANON_NAME 0
#endif

#endif

#include "host_memory.h"
#include "memory_pages.h"

#ifdef _WIN32
/* New pages. AT_ONCE: the program may write and run them (PAGE_EXECUTE_READWRITE),
   else only write them (PAGE_READWRITE). Windows has no names for pages */
static void *port_code_pages_new(size_t length, const char *name, int at_once)
{
	(void)name;
	return port_host_virtual_alloc(NULL, length, PORT_HOST_MEM_RESERVE | PORT_HOST_MEM_COMMIT, at_once ? 0x40 : 0x04);
}

/* makes pages runnable (PAGE_EXECUTE_READ) or writable (PAGE_READWRITE) */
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
/* Allocates private pages for generated code. The program may read and write them
   and, with AT_ONCE, run them too. The mapping works even if the kernel cannot
   name it in the process's map. */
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

/* makes pages runnable or writable */
static int port_code_pages_run(void *address, size_t length, int run)
{
	return mprotect(address, length, PROT_READ | (run ? PROT_EXEC : PROT_WRITE));
}

static int port_code_pages_free(void *address, size_t length)
{
	return munmap(address, length);
}

#endif

/* The blocks given and not yet freed: each one's start (0: a free place), its
   length in whole pages, and its name. They change under port_code_lock, but
   port_host_code_memory_name reads them without it. So a block's start is
   written last and cleared first. */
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
	/* The place on the list comes first and the lock is held while the host maps,
	   so that no block is given that the list lacks */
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
		port_code_names[place][i] = 0;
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
	int i, result = -1, error = EINVAL;
	pthread_mutex_lock(&port_code_lock);
	for (i = 0; length && i < PORT_CODE_BLOCKS; i++)
	{
		uintptr_t inside = (uintptr_t)at - port_code_blocks[i].address;
		if (port_code_blocks[i].address == 0 || inside >= port_code_blocks[i].size)
			continue;
		if (port_code_apart[i] && length <= port_code_blocks[i].size - inside)
		{
			/* Include both pages when a single instruction crosses a page boundary. */
			const uintptr_t mask = (uintptr_t)sysconf(_SC_PAGESIZE) - 1;
			const uintptr_t first = (uintptr_t)at & ~mask;
			const uintptr_t end = ((uintptr_t)at + length + mask) & ~mask;
			result = port_code_pages_run((void *)first, end - first, run);
#if defined(__aarch64__)
			if (!result && run)
				__builtin___clear_cache((char *)at, (char *)at + length);
#endif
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
			error = errno; /* the Windows free leaves errno alone */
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
