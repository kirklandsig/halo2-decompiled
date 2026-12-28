// @flags /O2 /Gr
/* Fills and clears fixed text buffers. Menus and HUD messages use them for player names and other display text.
   The list of lines that comes with the message of the day is made of such buffers too. */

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

// Empties all 32 lines of the message of the day and returns the same list. The count stays as it was.
// @retail 0x8cc00
s_daily_message_line_list *daily_message_line_list_clear(s_daily_message_line_list *list)
{
	for (long i = 0; i < k_daily_message_line_capacity; i++)
		list->lines[i].name[0] = 0;
	return list;
}
