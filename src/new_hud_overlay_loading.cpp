// @flags /O1 /arch:SSE /Gr
/* Asks for the texture of a HUD overlay widget before it is drawn. An overlay is an effect over the
   player's whole view, with an image of its own. */

#include "hud_widgets.h"
#include "bitmap_sequences.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitmap_texture_fetch.h"
#include "new_hud_overlay_loading.h"
#include "new_hud_state_and_layouts.h"
#include "new_hud_player_style.h"

/* The sequence count and the pointer to the sequence array inside s_bitmap_tag. A sequence is a numbered
   group of the tag's images. */
struct s_bitmap_sequence_block
{
	long sequence_count;
	s_bitmap_sequence *sequences;
};

/* Returns true if the overlay needs no texture or its requested texture is available.
   Requests the texture for the current layout size and player style.
   A missing effect or image leaves the widget ready. Only an unavailable requested texture returns false. */
// @retail 0x22b7dd
bool new_hud_overlay_is_ready(s_new_hud_overlay_widget const *widget, long local_player_index)
{
	long layout_size = new_hud_get_layout_size(widget->anchor);
	bool result = true;
	long effect_index;
	// Each screen size can use a different overlay effect.
	switch (layout_size)
	{
	case _hud_layout_full_screen:
		effect_index = widget->full_screen_effect_index;
		break;
	case _hud_layout_half_screen:
		effect_index = widget->half_screen_effect_index;
		break;
	case _hud_layout_quarter_screen:
		effect_index = widget->quarter_screen_effect_index;
		break;
	default:
		goto done;
	}
	if (effect_index != NONE && widget->bitmap_tag_index != NONE)
	{
		s_bitmap_tag *tag =
			g_tag_instances[widget->bitmap_tag_index & k_tag_index_mask].bitmap;
		long sequence_index = 0;
		switch (layout_size)
		{
		case _hud_layout_full_screen:
			sequence_index = widget->sequences[_hud_layout_full_screen];
			break;
		case _hud_layout_half_screen:
			sequence_index = widget->sequences[_hud_layout_half_screen];
			break;
		case _hud_layout_quarter_screen:
			sequence_index = widget->sequences[_hud_layout_quarter_screen];
			break;
		}
		if (sequence_index >= 0)
		{
			// The pointer to the middle of the tag stands to match the original's code.
			s_bitmap_sequence_block const *sequence_block = (s_bitmap_sequence_block const *)&tag->sequence_count;
			if (sequence_index < sequence_block->sequence_count)
			{
				s_bitmap_sequence *sequence = &sequence_block->sequences[sequence_index];
				// The texture cache reads each s_bitmap_element as s_bitmap_data.
				// A sequence holds sprites, which are parts of images, or whole images.
				// The alternate HUD style uses the second one when available.
				if (sequence->sprite_count > 0)
				{
					long index = 0;
					if (sequence->sprite_count > 1 && new_hud_is_alternate_style(local_player_index))
						index++;
					s_bitmap_element *bitmap =
						&tag->bitmaps[sequence->sprites[index].bitmap_index];
					if (!bitmap_predict_texture((s_bitmap_data *)bitmap))
						result = false;
				}
				else if (sequence->bitmap_count > 0)
				{
					long index = 0;
					if (sequence->bitmap_count > 1 && new_hud_is_alternate_style(local_player_index))
						index++;
					// The byte calculation stands to match the original's code.
					byte *bitmap = (byte *)tag->bitmaps + (sequence->first_bitmap + index) * sizeof(s_bitmap_element);
					if (!bitmap_predict_texture((s_bitmap_data *)bitmap))
						result = false;
				}
			}
			// Without sequences, sequence zero means the first bitmap.
			else if (sequence_index == 0 && tag->sequence_count == 0 && tag->bitmap_count > 0)
			{
				if (!bitmap_predict_texture((s_bitmap_data *)tag->bitmaps))
					result = false;
			}
		}
	}
done:
	return result;
}
