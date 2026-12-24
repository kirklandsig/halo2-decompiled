// @flags /O1 /arch:SSE /Gr
/* Chooses the image of a hud bitmap widget, and plays and stops the warning sounds of the hud. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitmap_sequences.h"

long new_hud_get_layout_size(long mode);
bool new_hud_is_alternate_style(long local_player_index);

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

// Gets the image a bitmap widget shows: its index in the bitmap tag, its size in pixels and its part of the
// texture. The layout size selects the sequence; the second image of a sequence, if it has one, is for the
// second hud style. The index is NONE when there is no image, and the other results then keep their values.
// @retail 0x22ae21
void new_hud_get_widget_bitmap(long local_player_index, s_new_hud_bitmap_widget const *widget,
	long *bitmap_index, long *width, long *height, box2f *bounds)
{
	long mode = new_hud_get_layout_size(widget->mode);
	*bitmap_index = NONE;
	if (widget->shader_index != NONE && widget->bitmap_tag != NONE)
	{
		s_bitmap_sequence_tag_view const *tag = (s_bitmap_sequence_tag_view const *)g_tag_instances[widget->bitmap_tag & 0xffff].bytes;
		long sequence_index = 0;
		switch (mode)
		{
		case 0:
			sequence_index = widget->sequences[0];
			break;
		case 1:
			sequence_index = widget->sequences[1];
			break;
		case 2:
			sequence_index = widget->sequences[2];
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
				s_bitmap_dimensions const *bitmap = &tag->bitmaps[sprite->bitmap_index];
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
				s_bitmap_dimensions const *bitmap = &tag->bitmaps[sequence->first_bitmap + index];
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
			s_bitmap_dimensions const *bitmap = tag->bitmaps;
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

void sound_playback_fade_out(long sound_index);
long sound_play_nonspatial(real scale, long tag_index);
long looping_sound_create(long tag_index, long object_index, real value);
word *object_looping_sound_request_stop(long datum_index);

struct s_interface_sound_reference
{
	dword group;
	long tag_index;
};

struct s_interface_sound_entry
{
	s_interface_sound_reference sound;
	dword flags;
	real scale;
	s_interface_sound_reference alternate;
};

struct s_interface_sound_block
{
	long count;
	s_interface_sound_entry const *entries;
};

// Any matching flag starts the entry's sound for the player's HUD style. A 'snd!' sound plays once.
// When the flags clear, a 'lsnd' loop gets a stop request. A one-shot can finish on its own.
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

		if (entry->flags & state)
		{
			switch (sound->group)
			{
			case 0x736e6421:
				if (sounds[index] == NONE || !(*playing & (1 << index)))
				{
					if (sounds[index] != NONE)
						sound_playback_fade_out(sounds[index]);
					sounds[index] = sound_play_nonspatial(entry->scale, sound->tag_index);
				}
				break;
			case 0x6c736e64:
				if (sounds[index] == NONE)
					sounds[index] = looping_sound_create(sound->tag_index, NONE, entry->scale);
				break;
			}
			*playing |= (word)(1 << index);
		}
		else if (sounds[index] != NONE)
		{
			if (sound->group == 0x6c736e64)
				object_looping_sound_request_stop(sounds[index]);
			sounds[index] = NONE;
			*playing &= (word)~(1 << index);
		}
	}
}
