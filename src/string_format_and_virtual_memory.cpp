// @flags /O2 /Gr
/* STRING_FORMAT_AND_VIRTUAL_MEMORY.CPP: bounded text formatting, virtual memory wrappers */

#include "base_definitions.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <xtl.h>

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

// Appends formatted text to the string in a buffer of the given size.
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

// Allocates zeroed pages of read and write memory of the given size.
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

// Releases memory that was allocated as pages.
// @retail 0x11ca50
void __stdcall virtual_memory_free(void *address)
{
	if (!VirtualFree(address, 0, MEM_RELEASE))
	{
		GetLastError();
	}
}

// Ignores its argument and returns 0; stands in callback tables where nothing is to be done.
// @retail 0x11ca70
long __stdcall callback_return_zero(long unused)
{
	return 0;
}

void __stdcall callback_ignore_argument(dword value);

struct s_memory_callbacks
{
	long (__stdcall *function0)(long);
	void (__stdcall *function1)(dword);
	void *(__stdcall *allocate)(void *);
	void (__stdcall *free)(void *);
};

// retail .rdata g_virtual_memory_callback_table
extern const s_memory_callbacks g_virtual_memory_callback_table =
{
	callback_return_zero,
	callback_ignore_argument,
	virtual_memory_allocate,
	virtual_memory_free,
};

const void *g_virtual_memory_allocator = (const void *)&g_virtual_memory_callback_table.allocate;
const void *g_null_memory_allocator = (const void *)&g_virtual_memory_callback_table;

// Turns the console's language setting into the game's own language number, English by default.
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
