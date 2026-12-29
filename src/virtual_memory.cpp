// @flags /O2 /Gr
/* Two allocators. One takes whole pages of memory from the system. The other gives no memory and serves pools that
   already have their storage. */

#include "base_definitions.h"
#include <stdarg.h>
#include <string.h>
#include <xtl.h>
#include "virtual_memory.h"
#include "game_engine_defaults.h"

// Allocates writable pages at an address chosen by VirtualAlloc. The allocator passes a byte count
// in the pointer-sized argument. Failure returns NULL.
// @retail 0x11ca20
void * __stdcall virtual_memory_allocate(void *size)
{
	void *memory = VirtualAlloc(NULL, (SIZE_T)size, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!memory)
	{
		GetLastError();
	}
	return memory;
}

// Releases memory that virtual_memory_allocate gave.
// @retail 0x11ca50
void __stdcall virtual_memory_free(void *address)
{
	if (!VirtualFree(address, 0, MEM_RELEASE))
	{
		GetLastError();
	}
}

// Ignores its argument and returns 0. It stands in callback tables where nothing is to be done.
// @retail 0x11ca70
long __stdcall callback_return_zero(long unused)
{
	return 0;
}

struct s_memory_callbacks
{
	long (__stdcall *null_allocate)(long);
	void (__stdcall *null_free)(dword);
	void *(__stdcall *allocate)(void *);
	void (__stdcall *free)(void *);
};

// The functions of two allocators, a pair each to allocate and to free, in the order of the virtual functions
// of c_data_allocator (data_array.h). The first pair gives no memory, the second gives pages from the system.
extern const s_memory_callbacks g_virtual_memory_callback_table =
{
	callback_return_zero,
	callback_ignore_argument,
	virtual_memory_allocate,
	virtual_memory_free,
};

// The two allocators. An object of c_data_allocator is no more than the address of its pair of functions.
const void *g_virtual_memory_allocator = (const void *)&g_virtual_memory_callback_table.allocate;
const void *g_null_memory_allocator = (const void *)&g_virtual_memory_callback_table;
