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
#include "language.h"

enum
{
	_console_language_english = 1,
	_console_language_japanese = 2,
	_console_language_german = 3,
	_console_language_french = 4,
	_console_language_spanish = 5,
	_console_language_italian = 6,
	_console_language_korean = 7,
	_console_language_chinese = 8,
	_console_language_portuguese = 9
};

// Formats text into a buffer and always ends it with a zero. maximum_count includes the ending zero
// and must be at least one.
// @retail 0x11c9c0
char *string_format_bounded(char *buffer, long maximum_count, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, maximum_count - 1, format, arguments);
	buffer[maximum_count - 1] = 0;
	return buffer;
}

// Appends formatted text. The existing string, including its ending zero, must fit in maximum_count.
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

// Allocates writable pages at an address chosen by VirtualAlloc. The allocator passes a byte count
// in the pointer-sized argument.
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

// Turns the console's language setting into a value of e_language (language.h). Portuguese and unknown
// settings give English.
// @retail 0x11ca80
long language_from_console_setting(long console_language)
{
	switch (console_language)
	{
	case _console_language_english:
		return _language_english;
	case _console_language_japanese:
		return _language_japanese;
	case _console_language_german:
		return _language_german;
	case _console_language_french:
		return _language_french;
	case _console_language_spanish:
		return _language_spanish;
	case _console_language_italian:
		return _language_italian;
	case _console_language_korean:
		return _language_korean;
	case _console_language_chinese:
		return _language_chinese;
	case _console_language_portuguese:
		return _language_english;
	default:
		return _language_english;
	}
}
