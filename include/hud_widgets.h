#ifndef HUD_WIDGETS_H
#define HUD_WIDGETS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_widget_transform;

struct s_widget_transform_block
{
	long count;
	s_widget_transform *address;
};
CHECK_SIZE(s_widget_transform_block, 0x8);
CHECK_OFFSET(s_widget_transform_block, count, 0x0);
CHECK_OFFSET(s_widget_transform_block, address, 0x4);

struct s_condition_masks
{
	word required[4];
	word excluded[4];
	byte minimum_value;
	byte minimum_a;
	byte minimum_b;
	byte unknown13[0x1];
};
CHECK_SIZE(s_condition_masks, 0x14);
CHECK_OFFSET(s_condition_masks, required, 0x0);
CHECK_OFFSET(s_condition_masks, excluded, 0x8);
CHECK_OFFSET(s_condition_masks, minimum_value, 0x10);
CHECK_OFFSET(s_condition_masks, minimum_a, 0x11);
CHECK_OFFSET(s_condition_masks, minimum_b, 0x12);

struct s_hud_widget
{
	byte unknown00[0x4];
	byte selectors[4];
	s_condition_masks conditions;
	word mode;
	word flags;
};
CHECK_SIZE(s_hud_widget, 0x20);
CHECK_OFFSET(s_hud_widget, selectors, 0x4);
CHECK_OFFSET(s_hud_widget, conditions, 0x8);
CHECK_OFFSET(s_hud_widget, mode, 0x1c);
CHECK_OFFSET(s_hud_widget, flags, 0x1e);

struct s_new_hud_bitmap_widget : s_hud_widget
{
	byte unknown20[0x4];
	long bitmap_tag;
	byte unknown28[0x4];
	long shader_index;
	char sequences[3];
	byte unknown33[0x1];
	short full_x;
	short full_y;
	short half_x;
	short half_y;
	short quarter_x;
	short quarter_y;
	point2f full_anchor;
	point2f half_anchor;
	point2f quarter_anchor;
	s_widget_transform_block transform;
	word color_source;
	byte unknown62[0x2];
};
CHECK_SIZE(s_new_hud_bitmap_widget, 0x64);
CHECK_OFFSET(s_new_hud_bitmap_widget, bitmap_tag, 0x24);
CHECK_OFFSET(s_new_hud_bitmap_widget, shader_index, 0x2c);
CHECK_OFFSET(s_new_hud_bitmap_widget, sequences, 0x30);
CHECK_OFFSET(s_new_hud_bitmap_widget, full_x, 0x34);
CHECK_OFFSET(s_new_hud_bitmap_widget, half_x, 0x38);
CHECK_OFFSET(s_new_hud_bitmap_widget, quarter_x, 0x3c);
CHECK_OFFSET(s_new_hud_bitmap_widget, full_anchor, 0x40);
CHECK_OFFSET(s_new_hud_bitmap_widget, half_anchor, 0x48);
CHECK_OFFSET(s_new_hud_bitmap_widget, quarter_anchor, 0x50);
CHECK_OFFSET(s_new_hud_bitmap_widget, transform, 0x58);
CHECK_OFFSET(s_new_hud_bitmap_widget, color_source, 0x60);

struct s_text_widget : s_hud_widget
{
	byte unknown20[0x4];
	long shader_tag_index;
	long text;
	word alignment;
	byte unknown2e[0x2];
	char fonts[3];
	byte unknown33[0xd];
	short full_x;
	short full_y;
	short half_x;
	short half_y;
	short quarter_x;
	short quarter_y;
	s_widget_transform_block transform;
};
CHECK_SIZE(s_text_widget, 0x54);
CHECK_OFFSET(s_text_widget, shader_tag_index, 0x24);
CHECK_OFFSET(s_text_widget, text, 0x28);
CHECK_OFFSET(s_text_widget, alignment, 0x2c);
CHECK_OFFSET(s_text_widget, fonts, 0x30);
CHECK_OFFSET(s_text_widget, full_x, 0x40);
CHECK_OFFSET(s_text_widget, half_x, 0x44);
CHECK_OFFSET(s_text_widget, quarter_x, 0x48);
CHECK_OFFSET(s_text_widget, transform, 0x4c);

#endif
