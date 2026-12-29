/* port/link/member_tables.cpp: two of the game's allocators, made anew for a link
   whose compiler calls a member function otherwise than Microsoft's does.

   The game makes the two by hand: a global that points at a table of plain
   standard calls, which the game then uses as an object of c_data_allocator. That
   works with Microsoft's member call, where the object goes in a register and the
   function takes its arguments off the stack. GCC and clang's linux target pass
   the object as the first argument on the stack, and the caller takes all of them
   off. There a standard call would read the object as its first argument and take
   off 4 bytes too many.

   So for such a link this file has the two globals again, with the same names and
   types. Each points at a table of functions that take the member call as that
   compiler makes it and pass it on through the game's own table.

   port/link.py defines PORT_LINK_MEMBER_TABLES in such a link; otherwise the file
   is empty. It builds the file as a game file, and lists what was replaced in
   replaced.tsv. */

#ifdef PORT_LINK_MEMBER_TABLES

#include "data_array.h"

/* The mark of an object that takes the place of the game's: a constant with this
   name. port/link.py reads the marks and makes the game's definition a weak one in
   the link's copy of its object, so every use, the game file's own too, comes to
   the object here. */
#define PORT_LINK_REPLACES(name) \
	extern "C" { extern const char port_link_replaces_##name; const char port_link_replaces_##name = 1; }

/* The game's table, declared as src/memory/virtual_memory.cpp declares
   it: two pairs of functions, each in the order of c_data_allocator's (allocate,
   deallocate, include/base/data_array.h). The first pair, null_allocate and null_free, gives
   no memory and is g_null_memory_allocator's; the second gives whole pages and is
   g_virtual_memory_allocator's. */
struct s_memory_callbacks
{
	long (__stdcall *null_allocate)(long);
	void (__stdcall *null_free)(dword);
	void *(__stdcall *allocate)(void *);
	void (__stdcall *free)(void *);
};

extern const s_memory_callbacks g_virtual_memory_callback_table;

/* the two members the functions below stand for: with other parameters in the
   game's class this file does not compile */
typedef char port_link_check_allocate[
	sizeof(static_cast<void *(c_data_allocator::*)(long)>(&c_data_allocator::allocate)) ? 1 : -1];
typedef char port_link_check_deallocate[
	sizeof(static_cast<void (c_data_allocator::*)(void *)>(&c_data_allocator::deallocate)) ? 1 : -1];

/* the allocator of whole pages */
static void * __cdecl port_link_pages_allocate(c_data_allocator *object, long size)
{
	(void)object;
	return g_virtual_memory_callback_table.allocate((void *)size);
}

static void __cdecl port_link_pages_deallocate(c_data_allocator *object, void *block)
{
	(void)object;
	g_virtual_memory_callback_table.free(block);
}

static const void *const port_link_pages_table[2] =
{
	(const void *)port_link_pages_allocate,
	(const void *)port_link_pages_deallocate,
};

PORT_LINK_REPLACES(g_virtual_memory_allocator)
const void *g_virtual_memory_allocator = (const void *)port_link_pages_table;

/* the allocator that gives no memory */
static void * __cdecl port_link_null_allocate(c_data_allocator *object, long size)
{
	(void)object;
	return (void *)g_virtual_memory_callback_table.null_allocate(size);
}

static void __cdecl port_link_null_deallocate(c_data_allocator *object, void *block)
{
	(void)object;
	g_virtual_memory_callback_table.null_free((dword)block);
}

static const void *const port_link_null_table[2] =
{
	(const void *)port_link_null_allocate,
	(const void *)port_link_null_deallocate,
};

PORT_LINK_REPLACES(g_null_memory_allocator)
const void *g_null_memory_allocator = (const void *)port_link_null_table;

#endif
