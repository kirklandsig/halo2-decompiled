/* The font cache keeps up to 511 characters in a 512-entry ring.
   font_render_cache_add_character (render_device.cpp) adds a character and takes off the oldest ones that
   are in its way. */
#ifndef GLYPHS_STORAGE_H
#define GLYPHS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "font_render_cache.h"

struct s_bitmap_view;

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
    s_font_render_entry entries[512];
};

extern s_glyphs_storage g_glyphs_storage;
typedef char assert_glyphs_offset_0[(offsetof(s_glyphs_storage, active) == 0x0) ? 1 : -1];
typedef char assert_glyphs_offset_2[(offsetof(s_glyphs_storage, oldest) == 0x2) ? 1 : -1];
typedef char assert_glyphs_offset_4[(offsetof(s_glyphs_storage, cursor) == 0x4) ? 1 : -1];
typedef char assert_glyphs_offset_8[(offsetof(s_glyphs_storage, y) == 0x8) ? 1 : -1];
typedef char assert_glyphs_offset_a[(offsetof(s_glyphs_storage, line_height) == 0xa) ? 1 : -1];
typedef char assert_glyphs_offset_c[(offsetof(s_glyphs_storage, bitmap) == 0xc) ? 1 : -1];
typedef char assert_glyphs_offset_10[(offsetof(s_glyphs_storage, entries) == 0x10) ? 1 : -1];

typedef char assert_glyphs_size[(sizeof(s_glyphs_storage) == 0x1010) ? 1 : -1];

#endif
