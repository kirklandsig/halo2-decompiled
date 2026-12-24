// @flags /O2 /Gr
/* NAME_BUFFER.CPP: a name string setter */

#include "base_definitions.h"
#include <wchar.h>

struct s_name_buffer
{
	wchar_t name[256];
};

// Copies a wide string into a buffer of 256 characters and always ends it with a zero.
// @retail 0x8cc20
void name_buffer_set(s_name_buffer *buffer, const wchar_t *name)
{
	wcsncpy(buffer->name, name, 255);
	buffer->name[255] = 0;
}

/* the 32 names of a list, each a s_name_buffer, after a count */
struct s_name_list
{
	long count;
	s_name_buffer names[32];
};

// @retail 0x8cc00
s_name_list *name_list_clear(s_name_list *list)
{
	for (long i = 0; i < 32; i++)
		list->names[i].name[0] = 0;
	return list;
}