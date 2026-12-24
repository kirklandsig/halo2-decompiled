/* Page ranges tracked by the game allocator and the host code allocator. */
#ifndef PORT_MEMORY_PAGES_H
#define PORT_MEMORY_PAGES_H

struct port_region
{
	uintptr_t address;
	size_t size;
};

static inline size_t port_page_round(size_t size)
{
	size_t page = (size_t)sysconf(_SC_PAGESIZE);
	return (size + page - 1) & ~(page - 1);
}

#endif
