/* Tests XPhysicalProtect when the game's read-only range begins and ends inside host pages.
   The callback must report every page the range touches, while neighboring bytes stay writable. */
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>
#include "../../runtime/runtime.h"
#include "../../runtime/host_memory.h"

void port_linux_places(char **argv, char *holder) {}
static void *reported;
static size_t length;

static void changed(void *start, size_t size, unsigned long protection)
{
	reported = start;
	length = size;
}

int main(void)
{
	enum
	{
		host_page_size = 16384,
		range_offset = 4096,
		range_length = 2 * host_page_size,
		mapping_size = 3 * host_page_size
	};
	assert(sysconf(_SC_PAGESIZE) == host_page_size);
	volatile char *base = mmap(NULL, mapping_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	assert(base != MAP_FAILED);
	port_host_physical_protect_call(changed);
	XPhysicalProtect((void *)(base + range_offset), range_length, PAGE_READONLY);
	assert(reported == base && length == mapping_size);
	base[range_offset - 1] = 1;
	base[range_offset + range_length] = 2;
	XPhysicalProtect((void *)(base + range_offset), range_length, PAGE_READWRITE);
	base[host_page_size] = 3;
	puts("PASS writable neighbours on 16 KB pages");
	return 0;
}
