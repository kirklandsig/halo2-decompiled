// @flags /O2 /Gr
/* Menus and HUD messages use these fixed buffers for player names and other display text. */

#include "base_definitions.h"
#include <wchar.h>
#include "name_buffer.h"

struct s_name_buffer
{
	wchar_t name[256];
};

// A name can use up to 255 wide characters. The last slot always holds a terminator.
// @retail 0x8cc20
void name_buffer_set(s_name_buffer *buffer, const wchar_t *name)
{
	wcsncpy(buffer->name, name, 255);
	buffer->name[255] = 0;
}

struct s_name_list
{
	long count;
	s_name_buffer names[32];
};

// Empties all 32 strings and leaves the list count unchanged.
// @retail 0x8cc00
s_name_list *name_list_clear(s_name_list *list)
{
	for (long i = 0; i < 32; i++)
		list->names[i].name[0] = 0;
	return list;
}