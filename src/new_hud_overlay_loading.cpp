// @flags /O1 /arch:SSE /Gr
/* Asks for the texture of a hud overlay widget before it is drawn. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitmap_texture_fetch.h"
#include "new_hud_overlay_loading.h"
#include "new_hud_state_and_layouts.h"
#include "new_hud_player_style.h"

struct s_new_hud_overlay_resources
{
    byte unknown00[0x1c];
    word mode;
    byte unknown1e[6];
    long bitmap_tag;
    byte unknown28[4];
    long reference0;
    byte unknown30[4];
    long reference1;
    byte unknown38[4];
    long reference2;
    char sequences[3];
};

struct s_new_hud_overlay_sprite
{
    short bitmap_index;
    byte unknown02[0x1e];
};

struct s_new_hud_overlay_sequence
{
    byte unknown00[0x20];
    short first_bitmap;
    short bitmap_count;
    byte unknown24[0x10];
    long sprite_count;
    s_new_hud_overlay_sprite *sprites;
};

struct s_new_hud_overlay_sequences
{
    long count;
    s_new_hud_overlay_sequence *elements;
};

struct s_new_hud_overlay_bitmap
{
    byte unknown00[0x3c];
    s_new_hud_overlay_sequences sequences;
    long bitmap_count;
    byte *bitmaps;
};

/* Requests the overlay texture for the current layout size and player style. Returns false only
   when the requested texture is unavailable. A missing effect or image leaves the widget ready. */
// @retail 0x22b7dd
bool new_hud_overlay_is_ready(byte const *widget_bytes, long local_player_index)
{
    s_new_hud_overlay_resources const *widget = (s_new_hud_overlay_resources const *)widget_bytes;
    long mode = new_hud_get_layout_size(widget->mode);
    bool result = true;
    long reference;
    switch (mode)
    {
    case 0:
        reference = widget->reference0;
        break;
    case 1:
        reference = widget->reference1;
        break;
    case 2:
        reference = widget->reference2;
        break;
    default:
        goto done;
    }
    if (reference != NONE && widget->bitmap_tag != NONE)
    {
        s_new_hud_overlay_bitmap *tag = (s_new_hud_overlay_bitmap *)g_tag_instances[widget->bitmap_tag & 0xffff].bytes;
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
        if (sequence_index >= 0)
        {
            s_new_hud_overlay_sequences const *sequences = &tag->sequences;
            if (sequence_index < sequences->count)
            {
                s_new_hud_overlay_sequence *sequence = &sequences->elements[sequence_index];
                if (sequence->sprite_count > 0)
                {
                    long index = 0;
                    if (sequence->sprite_count > 1 && new_hud_is_alternate_style(local_player_index))
                        index++;
                    byte *bitmap = tag->bitmaps + sequence->sprites[index].bitmap_index * 0x74;
                    if (!bitmap_predict_texture((s_bitmap_data *)bitmap))
                        result = false;
                }
                else if (sequence->bitmap_count > 0)
                {
                    long index = 0;
                    if (sequence->bitmap_count > 1 && new_hud_is_alternate_style(local_player_index))
                        index++;
                    byte *bitmap = tag->bitmaps + (sequence->first_bitmap + index) * 0x74;
                    if (!bitmap_predict_texture((s_bitmap_data *)bitmap))
                        result = false;
                }
            }
            else if (sequence_index == 0 && tag->sequences.count == 0 && tag->bitmap_count > 0)
            {
                if (!bitmap_predict_texture((s_bitmap_data *)tag->bitmaps))
                    result = false;
            }
        }
    }
done:
    return result;
}
