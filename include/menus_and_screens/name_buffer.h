/* A name buffer is a fixed text buffer of 256 wide characters. Menus and HUD messages use it for player names and
   other display text. The message of the day also uses it, for its text and for a list of 32 further lines. */

#ifndef NAME_BUFFER_H
#define NAME_BUFFER_H

#include <stddef.h>

enum
{
	k_name_buffer_length = 256,
	k_name_buffer_maximum_characters = k_name_buffer_length - 1,
	k_daily_message_line_capacity = 32
};

struct s_name_buffer
{
	wchar_t name[k_name_buffer_length];
};

/* The lines that come with the message of the day. The matchmaking screen shows one of them at random. */
struct s_daily_message_line_list
{
	long count;  /* lines in use */
	s_name_buffer lines[k_daily_message_line_capacity];
};

/* Copy the name into the buffer, truncating it to 255 wide characters if necessary.
   The last slot always holds a terminator. */
void __fastcall name_buffer_set(s_name_buffer *buffer, const wchar_t *name);

/* Empties all 32 lines by setting only the first wide character of each to zero.
   Returns the same list. The count stays as it was. */
s_daily_message_line_list *__fastcall daily_message_line_list_clear(s_daily_message_line_list *list);

#endif
