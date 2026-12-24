// @flags /O2 /Ob1 /Gr
/* Turns the shadow of an object off and on. */

#include "base_definitions.h"
#include "globals.h"
#include "object_memory_and_update.h"

/* The parts of an object read here. */
struct s_object_shadow_flag_view
{
	long definition_index;
	dword flags;
};

struct s_object_shadow_flag_header
{
	byte unknown00[8];
	s_object_shadow_flag_view *object;
};

struct s_object_definition_shadow_view
{
	byte unknown00[2];
	byte flags;
};

/* Sets or clears flag 16 of an object, which turns its shadow off. The flag cannot be cleared on an object
   whose definition has flag 0, so such an object never casts a shadow. */
// @retail 0xb9d70
void object_set_shadow_disabled(long object_index, bool flag)
{
	s_object_shadow_flag_view *object = ((s_object_shadow_flag_header *)g_object_headers->data)[object_index & 0xffff].object;
	if (flag)
		object->flags = object->flags | 0x10000;
	else if ((((s_object_definition_shadow_view *)g_tag_instances[object->definition_index & 0xffff].bytes)->flags & 1))
		object->flags = object->flags | 0x10000;
	else
		object->flags = object->flags & ~0x10000;
}
