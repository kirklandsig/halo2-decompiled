// @flags /O1 /arch:SSE /Gr
// Chooses the images of HUD bitmap widgets and starts and stops HUD warning sounds.
// Both can vary with the player's HUD style.

#include "tag_groups.h"
#include "tag_links.h"
#include "hud_widgets.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitmap_sequences.h"
#include "new_hud_bitmap_and_sound.h"
#include "new_hud_state_and_layouts.h"
#include "new_hud_player_style.h"
#include "sound_playback.h"
#include "sound_play_requests.h"
#include "object_looping_sound_playback.h"

// Gets a bitmap widget's image index, bitmap size in pixels and texture bounds. The layout size selects
// the sequence and the alternate HUD style uses its second image if available.
// If there is no image, only the bitmap index changes to NONE.
// @retail 0x22ae21
void new_hud_get_widget_bitmap(long local_player_index, s_new_hud_bitmap_widget const *widget,
	long *bitmap_index, long *width, long *height, box2f *bounds)
{
	long layout_size = new_hud_get_layout_size(widget->anchor);
	*bitmap_index = NONE;
	if (widget->shader_index != NONE && widget->bitmap_tag != NONE)
	{
		s_bitmap_tag const *tag = (s_bitmap_tag const *)g_tag_instances[widget->bitmap_tag & k_tag_index_mask].bytes;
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

		if (sequence_index >= 0 && sequence_index < tag->sequence_count)
		{
			s_bitmap_sequence const *sequence = &tag->sequences[sequence_index];
			// A sprite supplies its own texture bounds. A plain bitmap fills the texture.
			if (sequence->sprite_count > 0)
			{
				long image_index = 0;
				if (sequence->sprite_count > 1 && new_hud_is_alternate_style(local_player_index))
					image_index = 1;
				s_bitmap_sprite const *sprite = &sequence->sprites[image_index];
				s_bitmap_element const *bitmap = &tag->bitmaps[sprite->bitmap_index];
				*width = bitmap->width;
				*height = bitmap->height;
				*bitmap_index = sprite->bitmap_index;
				*bounds = sprite->bounds;
			}
			else if (sequence->bitmap_count > 0)
			{
				long image_index = 0;
				if (sequence->bitmap_count > 1 && new_hud_is_alternate_style(local_player_index))
					image_index = 1;
				s_bitmap_element const *bitmap = &tag->bitmaps[sequence->first_bitmap + image_index];
				*width = bitmap->width;
				*height = bitmap->height;
				*bitmap_index = sequence->first_bitmap + image_index;
				bounds->x0 = 0.0f;
				bounds->x1 = 1.0f;
				bounds->y0 = 0.0f;
				bounds->y1 = 1.0f;
			}
		}
		else if (sequence_index == 0 && tag->sequence_count == 0 && tag->bitmap_count > 0)
		{
			// A tag without sequences can still supply the first bitmap.
			s_bitmap_element const *bitmap = tag->bitmaps;
			*width = bitmap->width;
			*height = bitmap->height;
			*bitmap_index = 0;
			bounds->x0 = 0.0f;
			bounds->x1 = 1.0f;
			bounds->y0 = 0.0f;
			bounds->y1 = 1.0f;
		}
	}
}

// A warning sound of the HUD globals tag. The alternate HUD style plays alternate, the other style plays sound.
// Any active flag in trigger_flags requests playback. The flags are the e_hud_warning_sound_flags of
// new_hud_state_and_layouts.cpp. Both HUD styles use the same triggers and playback scale.
struct s_interface_sound_entry
{
	s_tag_reference sound;
	dword trigger_flags;
	real scale;
	s_tag_reference alternate;
};

CHECK_SIZE(s_interface_sound_entry, 0x18);

// Starts and stops the warning sounds of the player's HUD style according to the active flags. sounds keeps the index
// of the sound that each entry plays, or NONE, and playing keeps a bit for each entry.
// When the flags clear, a looping sound gets a stop request. A simple one can finish on its own.
// A trigger sets the playing bit even if no sound starts. Clearing it requires a sound index.
// @retail 0x22beb5
void new_hud_apply_sound_flags(long local_player_index, dword active_flags, s_interface_sound_block const *block,
	long *sounds, word *playing)
{
	for (short index = 0; index < block->count; index++)
	{
		s_interface_sound_entry const *entry = &block->entries[index];
		s_tag_reference const *sound;
		if (new_hud_is_alternate_style(local_player_index))
			sound = &entry->alternate;
		else
			sound = &entry->sound;

		if (entry->trigger_flags & active_flags)
		{
			switch (sound->group_tag)
			{
			case _tag_code_sound:
				if (sounds[index] == NONE || !(*playing & (1 << index)))
				{
					if (sounds[index] != NONE)
						sound_playback_fade_out(sounds[index]);
					sounds[index] = sound_play_nonspatial(entry->scale, sound->tag_index);
				}
				break;
			case _tag_code_looping_sound:
				if (sounds[index] == NONE)
					sounds[index] = looping_sound_create(sound->tag_index, NONE, entry->scale);
				break;
			}
			*playing |= (word)(1 << index);
		}
		else if (sounds[index] != NONE)
		{
			if (sound->group_tag == _tag_code_looping_sound)
				object_looping_sound_request_stop(sounds[index]);
			sounds[index] = NONE;
			*playing &= (word)~(1 << index);
		}
	}
}
