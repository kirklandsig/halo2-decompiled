// @flags /O1 /arch:SSE /Gr
// Requests the image of a HUD bitmap widget and tells whether it is loaded. The HUD asks this before it draws
// a new status, a snapshot of the player's unit, weapons and score. While images or characters load,
// the HUD draws the last fully loaded status.

#include "hud_widgets.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitmap_texture_fetch.h"
#include "bitmap_sequences.h"
#include "new_hud_bitmap_loading.h"
#include "new_hud_bitmap_and_sound.h"

// Returns true if the HUD bitmap widget needs no texture or its requested texture is available.
// Requests the image for the current layout size and player style.
// A missing image needs no texture. Only an unavailable requested texture returns false.
// @retail 0x22af8d
bool new_hud_bitmap_is_ready(long local_player_index,
	byte const *unused_status, s_new_hud_bitmap_widget const *widget)
{
	// The original keeps this parameter on the stack. Taking its address preserves that slot.
	byte const *const *status_reference = &unused_status;
	(void)*status_reference;
	bool result = true;
	if (widget->shader_index != NONE && widget->bitmap_tag != NONE)
	{
		long width;
		long height;
		box2f bounds;
		// Reuse the local player index for the selected bitmap.
		new_hud_get_widget_bitmap(local_player_index, widget, &local_player_index,
			&width, &height, &bounds);
		if (local_player_index != NONE)
		{
			s_bitmap_tag *tag = g_tag_instances[widget->bitmap_tag & k_tag_index_mask].bitmap;
			// The texture cache calls the same image record s_bitmap_data.
			if (!bitmap_predict_texture((s_bitmap_data *)&tag->bitmaps[local_player_index]))
				result = false;
		}
	}
	return result;
}
