// @flags /O1 /Oi /arch:SSE /Gr
/* The widgets that a screen's definition describes besides its buttons and lists: bitmaps, models, emblems
   and groups of widgets laid out on a grid. Also builds the children of a group and fills them from an item,
   such as a player's name, colors, emblem and level icon. */

#include "base_definitions.h"
#include <string.h>
#include <stdlib.h>
#include "globals.h"
#include "screen_widgets.h"
#include "player_team_colors.h"

void ui_preload_bitmap_group(long tag_index);
c_ui_widget *widget_add_bitmap(c_ui_widget *parent, s_bitmap_block *definition);
void widget_text_apply_definition(c_label_widget_base *widget, short index, s_text_block const *definition);

c_widget_group *widget_add_grid_group(c_ui_widget *parent, s_widget_point *point, long index, s_widget_block_18 *definition);

/* tests of the bitmap and emblem widgets (settings_and_options_screens.cpp) */
struct s_picture_widget_view;
long bitmap_widget_is_progress_bar(s_picture_widget_view *widget);
bool bitmap_widget_is_outside_bounds(s_picture_widget_view *widget);
bool emblem_widget_is_outside_bounds(s_picture_widget_view *widget);

#if !GAME_BUILD // in the PC version, a field of the window manager (globals.h)
extern dword g_window_manager_time_ms;
#endif

#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

/* the part of one image of a bitmap tag read here */
struct s_bitmap_element
{
	byte unknown00[4];
	short width;
	short height;
	byte unknown08[0x74 - 8];
};

/* the part of a bitmap tag read here */
struct s_bitmap_group_view
{
	byte unknown00[0x44];
	long bitmap_count;
	s_bitmap_element *bitmaps;
};

// Makes a widget that shows a bitmap or, when the definition says so, a plain progress bar. A bar starts with
// no width. A bitmap takes its size from the tag's first image, even if the definition picks another one; y
// grows upward, so the bottom is the top less the height. The jumps, the small structs and the volatile are
// written this way to match the original's code.
// @retail 0x2b01eb
c_ui_image::c_ui_image(s_bitmap_block *definition) :
	c_ui_widget(8, 0),
	definition(definition),
	start_time(g_window_manager_time_ms),
	previous_frame_time(0)
{
	memset(&scroll_offset_x, 0, 2 * sizeof(real));
	scroll_offset_x = 0.0f;
	fill_fraction = 0.0f;
	sequence = 0;
	bitmap = 0;
	scroll_offset_y = 0.0f;
	s_bitmap_element *shown = 0;
	s_bitmap_group_view *volatile group = 0;
	s_widget_bounds bounds;

	animation_index = this->definition->animation_index - 1;
	ui_preload_bitmap_group(this->definition->tag_index);
	if (this->definition->tag_index != NONE)
	{
		s_bitmap_group_view *loaded_group = (s_bitmap_group_view *)g_tag_instances[this->definition->tag_index & 0xffff].bytes;
		bool have_group = loaded_group != NULL;
		group = loaded_group;
		if (have_group)
		{
			shown = &loaded_group->bitmaps[sequence];
		}
	}
	memset(&bounds, 0, sizeof(bounds));
	struct { short bottom; } edge;
	struct scale_test
	{
		static __forceinline bool enabled(s_picture_widget_view *widget)
		{ return (byte)bitmap_widget_is_progress_bar(widget) != 0; }
	};
	if (scale_test::enabled((s_picture_widget_view *)this))
	{
		bounds.right = this->definition->x;
		bounds.left = this->definition->x;
		bounds.top = this->definition->y;
		edge.bottom = this->definition->height;
		goto set_bottom;
	}
	else if (shown)
	{
		bounds.top = this->definition->y;
		bounds.left = this->definition->x;
		bounds.right = this->definition->x + shown->width;
		edge.bottom = this->definition->y - shown->height;
		goto set_bottom;
	}
	goto bounds_done;
set_bottom:
	bounds.bottom = edge.bottom;
bounds_done:
	sequence = 0;
	this->bounds = bounds;
	struct { s_bitmap_group_view *value; } checked_group = { group };
	if (checked_group.value && this->definition->sequence >= 0 && this->definition->sequence < checked_group.value->bitmap_count)
	{
		sequence = this->definition->sequence;
	}
	layer = definition->layer;
}

// Makes a widget that shows a model, with the bounds that its definition gives.
// @retail 0x2b0b5e
c_ui_model_view::c_ui_model_view(s_model_block *definition) :
	c_ui_widget(7, 0),
	definition(definition)
{
	animation_index = definition->animation_index - 1;
	bounds = definition->bounds;
	layer = definition->layer;
}

// Makes a widget that shows a player's emblem. The appearance is empty until emblem_widget_set_appearance.
// @retail 0x2b1111
c_emblem_widget::c_emblem_widget(s_widget_block_24 *definition) :
	c_ui_widget(9, 0),
	value84(NONE)
{
	this->definition = definition;
	memset(appearance, 0, sizeof(appearance));
	bounds = this->definition->bounds;
	animation_index = definition->animation_index;
	layer = definition->layer;
	if (this->definition->tag_index != NONE)
	{
		ui_preload_bitmap_group(this->definition->tag_index);
	}
}

// Makes the group for one cell of a grid. It has no children until place builds them.
// @retail 0x2afd97
c_widget_group::c_widget_group(long index, s_widget_block_18 *definition) :
	c_container_widget(10, 0),
	index(index),
	definition(definition)
{
}

/* Gets the box around the widget's children, without the bitmaps and emblems whose definitions leave them
   out. The test at the end is kept as the original has it: it clears only the top and left. With no child to
   measure, the differences wrap round to 1 as shorts, so the inverted starting box is returned. */
// @retail 0x2bafa4
void widget_get_child_bounds(c_ui_widget *widget, s_widget_bounds *bounds)
{
	c_ui_widget *child;

	bounds->left = 0x7fff;
	bounds->right = -0x8000;
	bounds->top = -0x8000;
	bounds->bottom = 0x7fff;
	for (child = widget->child; child; child = child->next)
	{
		bool hidden;

		if (child->type == 8)
		{
			hidden = bitmap_widget_is_outside_bounds((s_picture_widget_view *)child);
		}
		else if (child->type == 9)
		{
			hidden = emblem_widget_is_outside_bounds((s_picture_widget_view *)child);
		}
		else
		{
			hidden = false;
		}
		if (!hidden)
		{
			s_widget_bounds child_bounds;

			child->get_bounds(&child_bounds);
			if (child_bounds.left < bounds->left)
			{
				bounds->left = child_bounds.left;
			}
			if (child_bounds.right > bounds->right)
			{
				bounds->right = child_bounds.right;
			}
			if (child_bounds.top > bounds->top)
			{
				bounds->top = child_bounds.top;
			}
			if (child_bounds.bottom < bounds->bottom)
			{
				bounds->bottom = child_bounds.bottom;
			}
		}
	}
	if ((short)(bounds->right - bounds->left) < 0 || (short)(bounds->top - bounds->bottom) < 0)
	{
		memset(bounds, 0, 4);
	}
}

/* Adds an empty text to a group, for the parent's controller. Flag 0x10 gives it room for 32 characters. */
// @retail 0x2baeb1
c_label_widget_base *widget_group_add_text(c_ui_widget *parent, long index, s_text_block *definition)
{
	c_label_widget_base *text;

	if (definition->flags & 0x10)
	{
		text = new c_text_widget_32(parent->get_controller_index());
	}
	else
	{
		text = new c_long_label_widget(parent->get_controller_index());
	}
	if (text)
	{
		text->is_heap_allocated = true;
		parent->add_child(text);
		widget_text_apply_definition(text, (short)index, definition);
		text->widget_get_text_buffer()->set_text((word *)L"");
	}
	return text;
}

// Creates an emblem widget from its definition and adds it to the parent.
// @retail 0x2baf38
c_emblem_widget *widget_add_emblem(c_ui_widget *parent, s_widget_block_24 *definition)
{
	c_emblem_widget *widget = new c_emblem_widget(definition);

	if (widget)
	{
		widget->is_heap_allocated = true;
		parent->add_child(widget);
	}
	return widget;
}

long widget_item_record_text_pointer(s_widget_item *item);
long widget_item_get_text_id(s_widget_item *item);
long widget_item_get_team(s_widget_item *item);
bool widget_item_uses_default_colors(s_widget_item *item);
bool widget_item_shows_placeholder(s_widget_item *item);
long widget_item_get_range(s_widget_item *item);
long widget_item_get_color_icon_frame(s_widget_item *item);
void bitmap_widget_set_frame(s_picture_widget_view *widget, short index);
void emblem_widget_set_appearance(s_picture_widget_view *widget, short b, short a, void const *bounds);
hsv3f *red_green_blue_to_hue(color3f const *rgb, hsv3f *hsv);
color3f *hue_to_red_green_blue(hsv3f const *hsv, color3f *rgb);

/* Shows an item in the children of its group widget. Emblems take the item's appearance. Bitmaps and texts
   are known by the string ID of their role: 0x1400069a is the icon in the player's or team's color,
   0x0900069c the icon of the item's range, 0x0e00069b what only a placeholder item shows, and 0x0b000698 the
   item's text. A child whose part of the item is missing is hidden. */
// @retail 0x2afeae
void widget_group_apply_item(s_widget_item *item, c_ui_widget *widget)
{
	long tag_index = ((c_widget_group *)widget)->definition->tag_index;
	if (tag_index != NONE)
	{
		s_widget_group_definition *definition = (s_widget_group_definition *)g_tag_instances[tag_index & 0xffff].bytes;
		long team_index = widget_item_get_team(item);
		word *text_address = (word *)widget_item_record_text_pointer(item);
		s_player_appearance const *appearance = TEST_FIELD_BIT(item->has_appearance) ? (s_player_appearance const *)item->appearance : NULL;
		long text_id = widget_item_get_text_id(item);
		word *text = TEST_FIELD_BIT(item->has_inline_text) ? (word *)item->inline_text : NULL;
		byte shown = widget_item_shows_placeholder(item);
		long bitmap_index = widget_item_get_range(item);
		long frame_count = widget_item_get_color_icon_frame(item);
		color3f colors[4];

		if (appearance)
		{
			player_get_appearance_colors((short)team_index, widget_item_uses_default_colors(item), appearance, colors);
		}
		else
		{
			color3f *color = colors;
			long count = 4;
			do
			{
				*color = *(color3f const *)g_color_rgb_white;
				color++;
			} while (--count);
			if ((short)team_index != NONE)
			{
				colors[0] = team_get_color((short)team_index);
			}
		}

		for (widget = widget->child; widget; widget = widget->next)
		{
			switch (widget->type)
			{
			case 9:
				if (appearance)
					emblem_widget_set_appearance((s_picture_widget_view *)widget, (short)team_index, (short)bitmap_index, appearance);
				else
					widget->is_visible = false;
				break;

			case 8:
				if (widget->definition_index != NONE)
				{
					long id = *(long *)definition->bitmaps[widget->definition_index].role_string_id;
					switch (id)
					{
					case 0x1400069a:
						if (appearance || (short)team_index != NONE)
						{
							long frame = 0;
							if (frame_count > 1)
								frame = frame_count - 1;
							widget->color = colors[0];
							widget->is_visible = true;
							bitmap_widget_set_frame((s_picture_widget_view *)widget, (short)frame);
						}
						else
							widget->is_visible = false;
						break;
					case 0x0900069c:
						if ((short)bitmap_index != NONE)
						{
							bitmap_widget_set_frame((s_picture_widget_view *)widget, (short)bitmap_index);
							widget->is_visible = true;
						}
						else
							widget->is_visible = false;
						break;
					case 0x0e00069b:
						widget->is_visible = shown != 0;
						break;
					}
				}
				break;

			case 6:
				if (widget->definition_index != NONE)
				{
					long id = definition->texts[widget->definition_index].string_handle;
					switch (id)
					{
					case 0x0e00069b:
						widget->is_visible = shown != 0;
						break;
					case 0x0b000698:
					{
						if (text_id == NONE && !text && !text_address)
						{
							widget->is_visible = false;
							break;
						}
						if (text_id != NONE)
							((c_label_widget_base *)widget)->widget_text_set_from_screen(text_id);
						else if (text)
							widget->widget_get_text_buffer()->set_text(text);
						else
							widget->widget_get_text_buffer()->set_text((word *)text_address);

						/* an item without a color gives its text a pale shade of the player's or team's */
						color3f color;
						if (TEST_FIELD_BIT(item->has_color))
							color = item->color;
						else
						{
							hsv3f hsv;
							color = colors[0];
							red_green_blue_to_hue(&color, &hsv);
							hsv.saturation = 0.20833333f;
							hsv.value = 0.7916667f;
							hue_to_red_green_blue(&hsv, &color);
						}
						widget->color = color;
						widget->is_visible = true;
						break;
					}
					}
				}
				break;
			}
		}
	}
}

/* Creates the widgets of a group's definition as children of the widget, moved to the point. Bitmaps and
   emblems are also moved up by their height. The moved bounds of a grid's groups are worked out but not
   stored, as in the original; those groups place themselves. */
// @retail 0x2bacbc
void widget_group_build_children(c_ui_widget *widget, s_widget_group_definition *group, s_widget_point *point)
{
	long i;

	for (i = 0; i < group->bitmap_count; i++)
	{
		c_ui_widget *bitmap = widget_add_bitmap(widget, &group->bitmaps[i]);

		if (bitmap)
		{
			short height;

			s_widget_bounds bounds;
   bitmap->get_bounds(&bounds);
			height = (short)(bounds.bottom - bounds.top >= 0 ? bounds.bottom - bounds.top : bounds.top - bounds.bottom);
			bounds.top += height;
			bounds.bottom += height;
			bounds.top += point->y;
			bounds.left += point->x;
			bounds.right += point->x;
			bounds.bottom += point->y;
			bitmap->bounds = bounds;
			bitmap->definition_index = (short)i;
		}
	}
	for (i = 0; i < group->block_24_count; i++)
	{
		c_ui_widget *child = widget_add_emblem(widget, &group->blocks_24[i]);

		if (child)
		{
			short height;

			s_widget_bounds bounds;
   child->get_bounds(&bounds);
			height = (short)(bounds.bottom - bounds.top >= 0 ? bounds.bottom - bounds.top : bounds.top - bounds.bottom);
			bounds.top += height;
			bounds.bottom += height;
			bounds.top += point->y;
			bounds.left += point->x;
			bounds.right += point->x;
			bounds.bottom += point->y;
			child->bounds = bounds;
			child->definition_index = (short)i;
		}
	}
	for (i = 0; i < group->block_18_count; i++)
	{
		s_widget_block_18 *block = &group->blocks_18[i];
		long j;

		for (j = 0; j < block->count; j++)
		{
			c_ui_widget *child = widget_add_grid_group(widget, point, j, block);

			if (child)
			{
				s_widget_bounds child_bounds;
				short height;

				child->get_bounds(&child_bounds);
				height = (short)(child_bounds.bottom - child_bounds.top >= 0 ? child_bounds.bottom - child_bounds.top : child_bounds.top - child_bounds.bottom);
				child_bounds.top += height;
				child_bounds.bottom += height;
				child->definition_index = (short)i;
			}
		}
	}
	for (i = 0; i < group->text_count; i++)
	{
		c_label_widget_base *text = widget_group_add_text(widget, i, &group->texts[i]);

		if (text)
		{
			s_widget_bounds bounds;
   text->get_bounds(&bounds);
			bounds.top += point->y;
			bounds.left += point->x;
			bounds.right += point->x;
			bounds.bottom += point->y;
			text->bounds = bounds;
		}
	}
}

/* Builds the group's widgets in its cell of the grid and takes the bounds around them. The index counts the
   cells row by row (order 0) or column by column (order 1); an index past the grid builds nothing. A row or
   column count below 1 counts as 1. */
// @retail 0x2afdbc
void c_widget_group::place(s_widget_point *origin)
{
	if (definition->tag_index != NONE)
	{
		s_widget_group_definition *group = (s_widget_group_definition *)g_tag_instances[definition->tag_index & 0xffff].bytes;
		long columns;
		long rows;

		if (definition->rows > 1)
			rows = definition->rows;
		else
			rows = 1;
		if (definition->columns > 1)
			columns = definition->columns;
		else
			columns = 1;
		long column;
		long row;

		switch (definition->order)
		{
		case 0:
			row = index / columns;
			column = index % columns;
			break;
		case 1:
			column = index / rows;
			row = index % rows;
			break;
		default:
			__assume(0);
		}
		if (PIN(column, 0, columns - 1) == column && PIN(row, 0, rows - 1) == row)
		{
			s_widget_point point;
			s_widget_bounds group_bounds;

			point = *(s_widget_point *)((byte *)definition + 0xc);
			point.x += definition->x_step * (short)column + origin->x;
			point.y += definition->y_step * (short)row + origin->y;
			widget_group_build_children(this, group, &point);
			widget_get_child_bounds(this, &group_bounds);
			bounds = group_bounds;
		}
	}
}

// Creates the group for one cell of a grid, adds it to the parent and builds its widgets.
// @retail 0x2baf5d
c_widget_group *widget_add_grid_group(c_ui_widget *parent, s_widget_point *point, long index, s_widget_block_18 *definition)
{
	c_widget_group *widget = new c_widget_group(index, definition);

	if (widget)
	{
		widget->is_heap_allocated = true;
		parent->add_child(widget);
		widget->place(point);
	}
	return widget;
}
