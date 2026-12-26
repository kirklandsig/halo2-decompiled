/* Menus and HUD messages use these fixed buffers for player names and other display text. */

#ifndef NAME_BUFFER_H
#define NAME_BUFFER_H

#include <stddef.h>

struct s_name_buffer;
struct s_name_list;

/* A name can use up to 255 wide characters. The last slot always holds a terminator. */
void __fastcall name_buffer_set(s_name_buffer *buffer, const wchar_t *name);

/* The message of the day uses this list to offer a random line. Clear the first character of all
   32 strings, leave the count unchanged and return list. */
s_name_list *__fastcall name_list_clear(s_name_list *list);

#endif
