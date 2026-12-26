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
	assert(sysconf(_SC_PAGESIZE) == 16384);
	volatile char *base = mmap(NULL, 49152, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	assert(base != MAP_FAILED);
	port_host_physical_protect_call(changed);
	XPhysicalProtect((void *)(base + 4096), 32768, PAGE_READONLY);
	assert(reported == base && length == 49152);
	base[4095] = 1;
	base[36864] = 2;
	XPhysicalProtect((void *)(base + 4096), 32768, PAGE_READWRITE);
	base[16384] = 3;
	puts("PASS writable neighbours on 16 KB pages");
	return 0;
}
