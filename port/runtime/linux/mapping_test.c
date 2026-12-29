/* Test how memory_linux.h maps memory at fixed addresses on an older Linux
   kernel. Such a kernel takes the address for MAP_FIXED_NOREPLACE as a hint
   and can choose another, which the code must discard. Also check what the
   code does when a mapping fails. Run from the repository root with
   clang -Iport/platform port/runtime/linux/mapping_test.c -o build/mapping_test && build/mapping_test */
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/sysinfo.h>
#include <unistd.h>

#define WINAPI
#include "system_memory.h"
#include "../host_memory.h"

enum { PAGE_BYTES = 4096, SEARCH_ALIGNMENT = 0x10000 };
static void *first_address = (void *)SEARCH_ALIGNMENT;
static size_t expected_length = PAGE_BYTES;
static int discarded, failure;

/* Simulate a failed mapping or the address chosen by the kernel.
   After the caller discards a mapping, a retry gets the requested address. */
static void *map_page(void *wanted)
{
	if (failure)
	{
		errno = failure;
		return MAP_FAILED;
	}
	return discarded ? wanted : first_address;
}

static int discard_page(void *address, size_t length)
{
	assert(address == first_address && length == expected_length);
	discarded++;
	return 0;
}

#define mmap(address, ...) map_page(address)
#define munmap discard_page
#include "../memory_linux.h"

int main(void)
{
	uintptr_t top = PORT_VIRTUAL_END, last = top;
	void *wanted = (void *)PORT_VIRTUAL_START;
	void *found = port_pages_in(PAGE_BYTES, PROT_READ, PORT_VIRTUAL_START, top, &last);
	assert(found == (void *)last);
	assert(discarded == 1 && last == top - SEARCH_ALIGNMENT - PORT_VIRTUAL_STEP);

	discarded = 0;
	assert(!port_pages_reserve(wanted, PAGE_BYTES));
	assert(discarded == 1 && port_pages_reserve(wanted, PAGE_BYTES));

	discarded = 0;
	assert(!port_pages_new(wanted, PAGE_BYTES, PROT_READ) && errno == ENOMEM);
	assert(discarded == 1 && port_pages_new(wanted, PAGE_BYTES, PROT_READ) == wanted);

	discarded = 0;
	assert(port_twin_view(0, (uintptr_t)wanted, PAGE_BYTES, 0) == PORT_HOST_TWIN_TAKEN);
	assert(discarded == 1 && port_twin_view(0, (uintptr_t)wanted, PAGE_BYTES, 0) == 0);

	/* A failed call created no mapping. Preserve the error for the caller. */
	discarded = 0;
	failure = EACCES;
	assert(!port_pages_in(PAGE_BYTES, PROT_READ, PORT_VIRTUAL_START, top, &last));
	assert(!port_pages_reserve(wanted, PAGE_BYTES));
	assert(!port_pages_new(wanted, PAGE_BYTES, PROT_READ) && errno == EACCES);
	assert(port_twin_view(0, (uintptr_t)wanted, PAGE_BYTES, 0) == -1 && errno == EACCES);
	failure = EEXIST;
	assert(port_twin_view(0, (uintptr_t)wanted, PAGE_BYTES, 0) == PORT_HOST_TWIN_TAKEN);
	assert(!discarded);

#ifdef __aarch64__
	/* A game pointer can reach the last page below 4 GB, but no part of the next page. */
	failure = 0;
	first_address = (void *)((uintptr_t)UINT32_MAX + 1 - PAGE_BYTES);
	assert(port_pages_new(first_address, PAGE_BYTES, PROT_READ) == first_address);
	assert(!discarded);
	expected_length = 2 * PAGE_BYTES;
	assert(!port_pages_new(first_address, expected_length, PROT_READ) && errno == ENOMEM);
	assert(discarded == 1);
#endif
	return 0;
}
