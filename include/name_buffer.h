/* Menus and HUD messages use these fixed buffers for player names and other display text. */

#ifndef NAME_BUFFER_H
#define NAME_BUFFER_H

#include <stddef.h>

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

// The message of the day can have a list of lines from which the menu picks one at random.
struct s_name_list
{
	long count;
	s_name_buffer names[k_name_list_capacity];
};

/* Copy the name into the buffer, truncating it to 255 wide characters if necessary.
   The last slot always holds a terminator. */
void __fastcall name_buffer_set(s_name_buffer *buffer, const wchar_t *name);

/* Clear the first character of all 32 strings, leave the count unchanged and return list.
   The message of the day uses this list to offer a random line. */
s_name_list *__fastcall name_list_clear(s_name_list *list);

#endif
