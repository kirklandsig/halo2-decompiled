// @flags /O2 /Gr
/* Menus and HUD messages use these fixed buffers for player names and other display text. */

#include <wchar.h>
#include "name_buffer.h"

// Copy the name into the buffer, truncating it to 255 wide characters if necessary.
// The last slot always holds a terminator.
// @retail 0x8cc20
void name_buffer_set(s_name_buffer *buffer, const wchar_t *name)
{
	wcsncpy(buffer->name, name, k_name_buffer_maximum_characters);
	buffer->name[k_name_buffer_maximum_characters] = 0;
}

// Empties all 32 strings, leaves the count unchanged and returns the same list.
// @retail 0x8cc00
s_name_list *name_list_clear(s_name_list *list)
{
	for (long i = 0; i < k_name_list_capacity; i++)
		list->names[i].name[0] = 0;
	return list;
}
