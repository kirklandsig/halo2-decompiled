// @flags /O1 /arch:SSE /Gr
/* Asks for the texture of a hud bitmap widget before it is drawn. */

#include "hud_widgets.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitmap_texture_fetch.h"
#include "bitmap_sequences.h"
#include "new_hud_bitmap_loading.h"
#include "new_hud_bitmap_and_sound.h"

// Requests the texture a bitmap widget shows in the current layout size and player style; false only when
// that texture is not loaded yet. `index` comes in as the local player and is used again for the bitmap.
// @retail 0x22af8d
bool new_hud_bitmap_is_ready(long index, byte const *unused, s_new_hud_bitmap_widget const *widget)
{
	// The original keeps this parameter on the stack; taking the address does that here.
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
			if (!bitmap_predict_texture((s_bitmap_data *)&((s_bitmap_tag *)tag)->bitmaps[index]))
				result = false;
		}
	}
	return result;
}
