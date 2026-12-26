/* The font cache keeps up to 511 characters in a 512-entry ring.
   font_render_cache_add_character (render_device.cpp) adds a character and takes off the oldest ones that
   are in its way. */
#ifndef GLYPHS_STORAGE_H
#define GLYPHS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "font_render_cache.h"

struct s_bitmap_view;

enum
{
    k_glyph_entry_count = 512,
    k_glyph_entry_mask = k_glyph_entry_count - 1,
    k_glyph_bitmap_size = 256,  /* pixels a side */
};

/* the ring entry and the column of the next character; pair is both in one value */
union s_font_render_cursor
{
    dword pair;
    struct { short next, x; } fields;
};

/* Cached entries run from oldest up to but excluding cursor.fields.next. One slot stays free so
   equal indices mean the ring is empty. The cursor's x and the row's y give the next position in
   the 256 by 256 bitmap. line_height includes one pixel of spacing below the tallest character. */
struct s_glyphs_storage
{
    byte active;
    byte unknown_1[0x1];
    short oldest;
    s_font_render_cursor cursor;
    short y;
    short line_height;
    s_bitmap_view * bitmap;
    s_font_render_entry entries[k_glyph_entry_count];
};

extern s_glyphs_storage g_glyphs_storage;
CHECK_OFFSET(s_glyphs_storage, active, 0x0);
CHECK_OFFSET(s_glyphs_storage, oldest, 0x2);
CHECK_OFFSET(s_glyphs_storage, cursor, 0x4);
CHECK_OFFSET(s_glyphs_storage, y, 0x8);
CHECK_OFFSET(s_glyphs_storage, line_height, 0xa);
CHECK_OFFSET(s_glyphs_storage, bitmap, 0xc);
CHECK_OFFSET(s_glyphs_storage, entries, 0x10);

CHECK_SIZE(s_glyphs_storage, 0x1010);

#endif
