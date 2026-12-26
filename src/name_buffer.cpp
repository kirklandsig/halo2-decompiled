// @flags /O2 /Gr
/* Menus and HUD messages use these fixed buffers for player names and other display text. */

#include <wchar.h>
#include "name_buffer.h"

enum
{
	k_name_buffer_length = 256,
	k_name_buffer_maximum_characters = k_name_buffer_length - 1,
	k_name_list_capacity = 32
};

struct s_name_buffer
{
	wchar_t name[k_name_buffer_length];
};

// A name can use up to 255 wide characters. The last slot always holds a terminator.
// @retail 0x8cc20
void name_buffer_set(s_name_buffer *buffer, const wchar_t *name)
{
	wcsncpy(buffer->name, name, k_name_buffer_maximum_characters);
	buffer->name[k_name_buffer_maximum_characters] = 0;
}

// The message of the day can have a list of lines from which the menu picks one at random.
struct s_name_list
{
	long count;
	s_name_buffer names[k_name_list_capacity];
};

// Empties all 32 strings and leaves the list count unchanged.
// @retail 0x8cc00
s_name_list *name_list_clear(s_name_list *list)
{
	for (long i = 0; i < k_name_list_capacity; i++)
		list->names[i].name[0] = 0;
	return list;
}
