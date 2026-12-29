// @flags /O2 /GL-
// All worlds of the physics library share a type descriptor. Its callbacks build a world from
// settings, read and apply those settings, and collect references to objects in the world.
#include "descriptor_callbacks.h"
#include "physlib_world.h"
#include "physlib_world_settings.h"
#include "physlib_object_base.h"

extern descriptor_callback const g_physlib_world_callback_table[k_physlib_descriptor_callback_count];

static char const world_class_name[] = "hkWorld";

struct s_physlib_world_class
{
	c_physlib_type_descriptor fields;
};

// The type descriptor of the world, a child of the base type. A description of a world is an s_physlib_world_settings.
// The four zeros stand for the lists of declared items and members, each with its count. This descriptor declares
// none.
s_physlib_world_class g_physlib_world_type = {
	c_physlib_type_descriptor((long)world_class_name, (long)&g_physlib_base_type_descriptor,
		g_physlib_world_callback_table, (long)sizeof(s_physlib_world_settings), 0, 0, 0, 0)
};

// Returns the shared descriptor for this world.
// @retail 0x3111c0
void *c_physlib_world::get_type_descriptor()
{
	return &g_physlib_world_type;
}
