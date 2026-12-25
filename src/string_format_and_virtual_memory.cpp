// @flags /O2 /Gr
/* Formats text into buffers of limited size, gives the allocators whole pages of memory from the system, and
   turns the console's language setting into the game's own language number. */

#include "base_definitions.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <xtl.h>
#include "string_format_and_virtual_memory.h"
#include "game_engine_defaults.h"

// Formats text into a buffer of the given size and always ends it with a zero.
// @retail 0x11c9c0
char *string_format_bounded(char *buffer, long maximum_count, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, maximum_count - 1, format, arguments);
	buffer[maximum_count - 1] = 0;
	return buffer;
}

// Appends formatted text to the string in a buffer. maximum_count is the size of the whole buffer.
// @retail 0x11c9e0
char *string_append_formatted(char *buffer, long maximum_count, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	long length = (long)strlen(buffer);
	long remaining = maximum_count - length;
	char *end = buffer + length;
	_vsnprintf(end, remaining - 1, format, arguments);
	end[remaining - 1] = 0;
	return buffer;
}

// Allocates pages for reading and writing, or returns NULL. The argument is the size in bytes, not an
// address. On failure it reads and discards the error code.
// @retail 0x11ca20
void * __stdcall virtual_memory_allocate(void *address)
{
	void *memory = VirtualAlloc(NULL, (SIZE_T)address, 0x101000, PAGE_READWRITE);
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
	long (__stdcall *function0)(long);
	void (__stdcall *function1)(dword);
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

// Turns the console's language setting into a value of e_language (language.h). Setting 9, Portuguese, and
// unknown settings give English.
// @retail 0x11ca80
long language_from_console_setting(long value)
{
	switch (value)
	{
		case 1: return 0;
		case 2: return 1;
		case 3: return 2;
		case 4: return 3;
		case 5: return 4;
		case 6: return 5;
		case 7: return 6;
		case 8: return 7;
		case 9: return 0;
		default: return 0;
	}
}
