// @flags /O2 /Gr
/* Manages the pool of up to eight cloths attached to objects and looks up their drawing materials.
   Object widgets are attachments such as antennas, cloth and liquids. The widget table in
   object_widgets.cpp (g_object_widget_type_table) calls these functions. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "cloth_pool.h"
#include "layout_checks.h"
#include "record_pool.h"

enum
{
	k_maximum_cloth_count = 8
};

// The cloth tag names the material. cloth_draw_pass uses the default material for NONE.
struct s_cloth_tag_data
{
	byte unknown00[0xc];
	long material_index;
};

// Only the tag index of the full s_surface_record in flexible_surface.cpp is needed here.
struct s_cloth_element
{
	byte unknown00[4];
	long tag_index;
	byte unknown08[0x1258 - 8];
};

CHECK_OFFSET(s_cloth_tag_data, material_index, 0xc);
CHECK_OFFSET(s_cloth_element, tag_index, 4);
CHECK_SIZE(s_cloth_element, 0x1258);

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

// Returns the cloth's material tag index, or NONE for the default material.
// @retail 0x116ac0
long __stdcall cloth_get_material(long cloth_index)
{
	s_cloth_element *element = (s_cloth_element *)(g_cloths->data + (cloth_index & k_record_pool_index_mask) * (long)sizeof(s_cloth_element));

	return ((s_cloth_tag_data *)g_tag_instances[element->tag_index & k_tag_index_mask].bytes)->material_index;
}

// Does nothing, and nothing calls it. The widget table uses widget_null_callback in object_widgets.cpp.
PRIVATE void __stdcall surface_callback_empty(long, long)
{
}
