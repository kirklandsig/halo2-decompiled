/* port/macos/graphics/vertex_pages.h: the pages for the ARM64 vertex programs on a Mac. Included by
   port/graphics/graphics_program_code.c, which has port/runtime/host_memory.h's calls elsewhere. */
#include <libkern/OSCacheControl.h>
#include <sys/mman.h>
#include <unistd.h>

/* ---- the memory: written, then made runnable, never both at once ---- */

static void *port_row_code_pages(size_t length)
{
	void *at = mmap(NULL, length, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	return at == MAP_FAILED ? NULL : at;
}

static int port_row_code_pages_run(void *at, size_t length, int run)
{
	uintptr_t const page = (uintptr_t)getpagesize();
	uintptr_t const first = (uintptr_t)at & ~(page - 1), end = ((uintptr_t)at + length + page - 1) & ~(page - 1);
	if (mprotect((void *)first, end - first, run ? PROT_READ | PROT_EXEC : PROT_READ | PROT_WRITE))
		return -1;
	if (run)
		sys_icache_invalidate(at, length);
	return 0;
}
