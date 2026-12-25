/* Menus and HUD messages use these fixed buffers for player names and other display text. */

#ifndef NAME_BUFFER_H
#define NAME_BUFFER_H

#include <stddef.h>

struct s_name_buffer;
struct s_name_list;

/* A name can use up to 255 wide characters. The last slot always holds a terminator. */
void __fastcall name_buffer_set(s_name_buffer *buffer, const wchar_t *name);

/* Empties all 32 strings and leaves the list count unchanged. */
s_name_list *__fastcall name_list_clear(s_name_list *list);

#endif
