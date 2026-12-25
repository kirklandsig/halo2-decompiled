// @flags /O1 /arch:SSE /Gr
/* Chooses the image of a hud bitmap widget, and plays and stops the warning sounds of the hud. */

#include "tag_groups.h"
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

// Gets the image a bitmap widget shows: its index in the bitmap tag, its size in pixels and its part of the
// texture. The layout size selects the sequence; the second image of a sequence, if it has one, is for the
// second hud style. The index is NONE when there is no image, and the other results then keep their values.
// @retail 0x22ae21
void new_hud_get_widget_bitmap(long local_player_index, s_new_hud_bitmap_widget const *widget,
	long *bitmap_index, long *width, long *height, box2f *bounds)
{
	long layout_size = new_hud_get_layout_size(widget->anchor);
	*bitmap_index = NONE;
	if (widget->shader_index != NONE && widget->bitmap_tag != NONE)
	{
		s_bitmap_tag const *tag = (s_bitmap_tag const *)g_tag_instances[widget->bitmap_tag & 0xffff].bytes;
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
			if (sequence->sprite_count > 0)
			{
				long index = 0;
				if (sequence->sprite_count > 1 && new_hud_is_alternate_style(local_player_index))
					index = 1;
				s_bitmap_sprite const *sprite = &sequence->sprites[index];
				s_bitmap_element const *bitmap = &tag->bitmaps[sprite->bitmap_index];
				*width = bitmap->width;
				*height = bitmap->height;
				*bitmap_index = sprite->bitmap_index;
				*bounds = sprite->bounds;
			}
			else if (sequence->bitmap_count > 0)
			{
				long index = 0;
				if (sequence->bitmap_count > 1 && new_hud_is_alternate_style(local_player_index))
					index = 1;
				s_bitmap_element const *bitmap = &tag->bitmaps[sequence->first_bitmap + index];
				*width = bitmap->width;
				*height = bitmap->height;
				*bitmap_index = sequence->first_bitmap + index;
				bounds->x0 = 0.0f;
				bounds->x1 = 1.0f;
				bounds->y0 = 0.0f;
				bounds->y1 = 1.0f;
			}
		}
		else if (sequence_index == 0 && tag->sequence_count == 0 && tag->bitmap_count > 0)
		{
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

struct s_interface_sound_reference
{
	dword group;
	long tag_index;
};

/* A warning sound for each hud style. trigger_flags are the bits of the hud's state that start it. */
struct s_interface_sound_entry
{
	s_interface_sound_reference sound;
	dword trigger_flags;
	real gain;
	s_interface_sound_reference alternate;
};

// Any matching flag starts the entry's sound for the player's HUD style. A simple sound plays once.
// When the flags clear, a looping sound gets a stop request. A simple one can finish on its own.
// Each entry has a sound index in `sounds` and a bit in `playing`, cleared together when an index exists.
// @retail 0x22beb5
void new_hud_apply_sound_flags(long local_player_index, dword state, s_interface_sound_block const *block,
	long *sounds, word *playing)
{
	for (short index = 0; index < block->count; index++)
	{
		s_interface_sound_entry const *entry = &block->entries[index];
		s_interface_sound_reference const *sound;
		if (new_hud_is_alternate_style(local_player_index))
			sound = &entry->alternate;
		else
			sound = &entry->sound;

		if (entry->trigger_flags & state)
		{
			switch (sound->group)
			{
			case _tag_code_sound:
				if (sounds[index] == NONE || !(*playing & (1 << index)))
				{
					if (sounds[index] != NONE)
						sound_playback_fade_out(sounds[index]);
					sounds[index] = sound_play_nonspatial(entry->gain, sound->tag_index);
				}
				break;
			case _tag_code_looping_sound:
				if (sounds[index] == NONE)
					sounds[index] = looping_sound_create(sound->tag_index, NONE, entry->gain);
				break;
			}
			*playing |= (word)(1 << index);
		}
		else if (sounds[index] != NONE)
		{
			if (sound->group == _tag_code_looping_sound)
				object_looping_sound_request_stop(sounds[index]);
			sounds[index] = NONE;
			*playing &= (word)~(1 << index);
		}
	}
}
