/* What memory.c (the game's memory) and code_memory.c (memory for instructions
   written at run time) share. port_region is an entry on their lists of blocks;
   address 0 marks a free entry. port_page_round rounds a size up to whole pages
   of the host. It gives 0 for a size of 0 and for one too large to round up. */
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
