// @flags /O1 /arch:SSE /Gr
/* Asks for the texture of a hud bitmap widget before it is drawn. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitmap_texture_fetch.h"

struct s_new_hud_bitmap_widget
{
	byte unknown00[0x1c];
	word mode;
	byte unknown1e[6];
	long bitmap_tag;
	byte unknown28[4];
	long shader_index;
	char sequences[3];
};

void new_hud_get_widget_bitmap(long local_player_index, s_new_hud_bitmap_widget const *widget,
	long *bitmap_index, long *width, long *height, box2f *bounds);

// Requests the texture a bitmap widget shows in the current layout size and player style; false only when
// that texture is not loaded yet. `index` comes in as the local player and is used again for the bitmap.
// @retail 0x22af8d
bool new_hud_bitmap_is_ready(long index, byte const *unused, s_new_hud_bitmap_widget const *widget)
{
	// Written this way to match the original's code: the reference keeps the unused parameter on the stack.
	byte const *const *unused_reference = &unused;
	(void)*unused_reference;
	bool result = true;
	if (widget->shader_index != NONE && widget->bitmap_tag != NONE)
	{
		long width;
		long height;
		box2f bounds;
		new_hud_get_widget_bitmap(index, widget, &index, &width, &height, &bounds);
		if (index != NONE)
		{
			byte *tag = g_tag_instances[widget->bitmap_tag & 0xffff].bytes;
			if (!bitmap_predict_texture((s_bitmap_data *)(*(byte **)(tag + 0x48) + index * 0x74)))
				result = false;
		}
	}
	return result;
}
