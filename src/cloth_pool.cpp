// @flags /O2 /Gr
/* The object widget system uses g_object_widget_type_table to manage up to eight cloths
   attached to objects and to look up their drawing materials. */

#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "cloth_pool.h"
#include "flexible_surface.h"
#include "record_pool.h"

struct s_cloth_tag_data
{
	byte unknown00[0xc];
	long value;
};

/* the start of a cloth (0x1258 bytes) */
struct s_cloth_element
{
	byte unknown00[4];
	long tag_index;
};

// Creates the pool of 8 cloths.
// @retail 0x116a10
void __stdcall cloths_initialize()
{
	g_cloths = data_new_inlined("cloth", 8, 0x1258, 0, g_game_state_allocator);
}

// Makes the cloth pool valid and empties it.
// @retail 0x116a50
void __stdcall cloths_activate()
{
	g_cloths->valid = 1;
	record_pool_release_all(g_cloths);
}

// @retail 0x116a70
void __stdcall cloths_deactivate()
{
	g_cloths->valid = 0;
}

// @retail 0x116a80
void __stdcall cloths_dispose()
{
	if (g_cloths)
	{
		data_dispose(g_cloths);
		g_cloths = 0;
	}
}

// Gives a cloth back to the pool.
// @retail 0x1169f0
void __stdcall cloth_delete(long index)
{
	record_pool_release(g_cloths, index);
}

// Returns the tag index of the material that a cloth is drawn with.
// @retail 0x116ac0
long __stdcall cloth_get_material(long index)
{
	s_cloth_element *element = (s_cloth_element *)(g_cloths->data + (index & 0xffff) * 0x1258);

	return ((s_cloth_tag_data *)g_tag_instances[element->tag_index & 0xffff].bytes)->value;
}

PRIVATE void __stdcall surface_callback_empty(long, long) {}
