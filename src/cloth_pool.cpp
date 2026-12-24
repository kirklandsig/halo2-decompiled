// @flags /O2 /Gr
#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

/* The callbacks of the table at 0x4674d8: a data array of 0x1258-byte
   elements (g_cloths) and its accessors. */

struct s_cloth_tag_data
{
	byte unknown00[0xc];
	long value;
};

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

// Marks the cloth pool as not valid.
// @retail 0x116a70
void __stdcall cloths_deactivate()
{
	g_cloths->valid = 0;
}

// Disposes of the cloth pool.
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

void __stdcall cloths_update(real elapsed);
long __stdcall cloth_new(long tag_index, long object_index);
void __stdcall cloth_draw_pass(long, long, long, long, long, long, void *);
void __stdcall cloth_draw_transparent_layers(void *submission);

/* empty ret-8 handler folded with retail 0x24dc50 (marked on c_game_engine::v2 in src/game_engine_defaults.cpp) */
PRIVATE void __stdcall surface_callback_empty(long, long) {}
