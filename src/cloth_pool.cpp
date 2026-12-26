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

enum
{
	k_maximum_cloth_count = 8
};

/* the start of a cloth tag; value is the material tag index */
struct s_cloth_tag_data
{
	byte unknown00[0xc];
	long value;
};

/* a cloth record in g_cloths */
struct s_cloth_element
{
	byte unknown00[4];
	long tag_index;
	byte unknown08[0x1258 - 8];
};

// Creates the pool of cloths in the game state.
// @retail 0x116a10
void __stdcall cloths_initialize()
{
	g_cloths = data_new_inlined("cloth", k_maximum_cloth_count, sizeof(s_cloth_element), 0, g_game_state_allocator);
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
		g_cloths = NULL;
	}
}

// Gives a cloth back to the pool.
// @retail 0x1169f0
void __stdcall cloth_delete(long cloth_index)
{
	record_pool_release(g_cloths, cloth_index);
}

// Returns the tag index of the material that a cloth is drawn with.
// @retail 0x116ac0
long __stdcall cloth_get_material(long cloth_index)
{
	s_cloth_element *element = (s_cloth_element *)(g_cloths->data + (cloth_index & 0xffff) * (long)sizeof(s_cloth_element));

	return ((s_cloth_tag_data *)g_tag_instances[element->tag_index & 0xffff].bytes)->value;
}

PRIVATE void __stdcall surface_callback_empty(long, long)
{
}
