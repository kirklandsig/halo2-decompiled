// @flags /O1 /Oi /arch:SSE /Gr
/* Builds the bitmaps, labels, emblems and nested grids of the widget groups that a screen's definition describes.
   A widget is one element of a menu, and a group is what one cell of a grid or one row of a list holds.
   The constructors of images, emblems and model views are here too. Screens also use images and emblems outside
   of groups. A group has no model views.
   Start at c_widget_group::place near the end to see how a group is built in its cell.
   widget_group_apply_item fills it with such things as a player's name, colors, emblem and level icon. */

#include "bitmap_sequences.h"
#include "base_definitions.h"
#include <string.h>
#include <stdlib.h>
#include "globals.h"
#include "screen_widgets.h"
#include "player_team_colors.h"
#include "widget_groups.h"
#include "ui_drawing_and_resources.h"
#include "screen_widget_builder.h"
#include "widget_buttons_and_text.h"
#include "settings_and_options_screens.h"
#include "record_pool.h"
#include "color_conversion.h"
#include "value_limits.h"
#include "window_manager_variables.h"

c_widget_group *widget_add_grid_group(c_ui_widget *parent, short_point2d *point, long index,
	s_widget_grid_block *definition);

/* Which part of an item a bitmap or a text of a group shows. The values are string ids. The group's definition
   keeps them in s_bitmap_block::role and s_text_block::string_handle. */
enum e_widget_role
{
	_widget_role_item_text = 0x0b000698,
	_widget_role_placeholder = 0x0e00069b,	/* shows only while the item stands for a new or empty entry */
	_widget_role_color_icon = 0x1400069a,
	_widget_role_range_icon = 0x0900069c	/* such as the icon of a player's level */
};

/* A text without a color of its own takes the hue of the item's first color, as pale and bright as this. */
#define k_item_text_saturation 0.20833333f
#define k_item_text_brightness 0.7916667f

// The bounds search starts with both axes inverted at the limits of a signed pixel coordinate.
enum { k_widget_coordinate_min = -0x8000, k_widget_coordinate_max = 0x7fff };

// Makes a bitmap or progress bar widget from its definition. A bar starts with zero width and a bitmap
// with the first image's size. update_tree sizes the bitmap to the selected frame.
// The jumps, small structs and volatile pointer match the original's code.
// @retail 0x2b01eb
c_ui_image::c_ui_image(s_bitmap_block *definition) :
	c_ui_widget(_ui_widget_image, 0),
	definition(definition),
	start_time(g_window_manager_time_ms),
	previous_frame_time(0)
{
	memset(&scroll_offset_x, 0, 2 * sizeof(real));
	scroll_offset_x = 0.0f;
	fill_fraction = 0.0f;
	frame_index = 0;
	bitmap = 0;
	scroll_offset_y = 0.0f;
	s_bitmap_element *first_bitmap = 0;
	s_bitmap_tag *volatile group = 0;
	s_widget_bounds bounds;

	animation_index = this->definition->animation_index - 1;
	ui_preload_bitmap_group(this->definition->tag_index);
	if (this->definition->tag_index != NONE)
	{
		s_bitmap_tag *loaded_group = g_tag_instances[this->definition->tag_index & k_tag_index_mask].bitmap;
		bool have_group = loaded_group != NULL;
		group = loaded_group;
		if (have_group)
		{
			first_bitmap = &loaded_group->bitmaps[frame_index];
		}
	}
	memset(&bounds, 0, sizeof(bounds));
	struct { short bottom; } edge;
	struct progress_bar_test
	{
		static __forceinline bool enabled(c_ui_image *widget)
		{ return (byte)bitmap_widget_is_progress_bar(widget) != 0; }
	};
	// Only a progress bar has a height without a bitmap.
	if (progress_bar_test::enabled(this))
	{
		bounds.right = this->definition->x;
		bounds.left = this->definition->x;
		bounds.top = this->definition->y;
		edge.bottom = this->definition->progress_bottom;
		goto set_bottom;
	}
	else if (first_bitmap)
	{
		bounds.top = this->definition->y;
		bounds.left = this->definition->x;
		bounds.right = this->definition->x + first_bitmap->width;
		edge.bottom = this->definition->y - first_bitmap->height;
		goto set_bottom;
	}
	goto bounds_done;
set_bottom:
	bounds.bottom = edge.bottom;
bounds_done:
	frame_index = 0;
	this->bounds = bounds;
	// A missing frame leaves the first image selected.
	struct { s_bitmap_tag *value; } checked_group = { group };
	if (checked_group.value && this->definition->frame_index >= 0 &&
		this->definition->frame_index < checked_group.value->bitmap_count)
	{
		frame_index = this->definition->frame_index;
	}
	layer = definition->layer;
}

// Makes a widget that shows a model in the bounds of its definition.
// @retail 0x2b0b5e
c_ui_model_view::c_ui_model_view(s_model_block *definition) :
	c_ui_widget(_ui_widget_model, 0),
	definition(definition)
{
	animation_index = definition->animation_index - 1;
	bounds = definition->bounds;
	layer = definition->layer;
}

// Makes a widget that shows a player's emblem. The appearance is empty until emblem_widget_set_appearance.
// @retail 0x2b1111
c_emblem_widget::c_emblem_widget(s_emblem_block *definition) :
	c_ui_widget(_ui_widget_emblem, 0),
	team_index(NONE)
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
c_widget_group::c_widget_group(long index, s_widget_grid_block *definition) :
	c_container_widget(_ui_widget_group, 0),
	index(index),
	definition(definition)
{
}

/* Gets the box around the widget's children, even invisible ones, except for bitmaps and emblems excluded
   by their definitions. A negative width or height as a short clears only top and left. With no child to
   measure, both differences wrap to 1, leaving the inverted starting box intact. */
// @retail 0x2bafa4
void widget_get_child_bounds(c_ui_widget *widget, s_widget_bounds *bounds)
{
	c_ui_widget *child;

	bounds->left = k_widget_coordinate_max;
	bounds->right = k_widget_coordinate_min;
	bounds->top = k_widget_coordinate_min;
	bounds->bottom = k_widget_coordinate_max;
	for (child = widget->child; child; child = child->next)
	{
		bool excluded_from_bounds;

		if (child->type == _ui_widget_image)
		{
			excluded_from_bounds = bitmap_widget_is_excluded_from_bounds((c_ui_image *)child);
		}
		else if (child->type == _ui_widget_emblem)
		{
			excluded_from_bounds = emblem_widget_is_excluded_from_bounds((c_emblem_widget *)child);
		}
		else
		{
			excluded_from_bounds = false;
		}
		// Menu coordinates increase upwards, so the largest top value wins.
		if (!excluded_from_bounds)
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
		memset(bounds, 0, (long)offsetof(s_widget_bounds, bottom));
	}
}

/* Adds an empty text to a group, for the parent's controller, and returns it, or NULL without memory. In a group
   the definition's string handle can be an e_widget_role, so the string that it loads is cleared again. A flag
   of the definition limits the text's room to 32 characters including the terminator. */
// @retail 0x2baeb1
c_label_widget_base *widget_group_add_text(c_ui_widget *parent, long index, s_text_block *definition)
{
	c_label_widget_base *text;

	if (definition->flags & k_text_block_short_buffer_flag)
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
		text->widget_get_text()->set_text((word *)L"");
	}
	return text;
}

// Creates an emblem widget from its definition, adds it to the parent and returns it, or NULL without memory.
// @retail 0x2baf38
c_emblem_widget *widget_add_emblem(c_ui_widget *parent, s_emblem_block *definition)
{
	c_emblem_widget *widget = new c_emblem_widget(definition);

	if (widget)
	{
		widget->is_heap_allocated = true;
		parent->add_child(widget);
	}
	return widget;
}

/* Shows an item, such as a player, in the widgets of a group. The flags of the s_widget_item tell which of its fields
   are set. The item's appearance supplies the emblem. The other bitmaps and the texts have an e_widget_role, which
   selects what they show. Missing appearance hides the emblem. The color icon needs an appearance or a team.
   The range icon needs a range. An item text is hidden only if it has no text source. An empty string still
   counts as a source. A group without a tag stays unchanged. */
// @retail 0x2afeae
void widget_group_apply_item(s_widget_item *item, c_ui_widget *widget)
{
	long tag_index = ((c_widget_group *)widget)->definition->tag_index;
	if (tag_index != NONE)
	{
		s_widget_group_definition *definition = (s_widget_group_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		long team_index = widget_item_get_team(item);
		word *stored_text = (word *)widget_item_record_text_pointer(item);
		// The item stores the appearance as words and the inline string as bytes.
		s_player_appearance const *appearance = TEST_FIELD_BIT(item->has_appearance) ?
			(s_player_appearance const *)item->appearance : NULL;
		long text_id = widget_item_get_text_id(item);
		word *inline_text = TEST_FIELD_BIT(item->has_inline_text) ? item->inline_text : NULL;
		byte shows_placeholder = widget_item_shows_placeholder(item);
		long range_index = widget_item_get_range(item);
		long color_icon_frame = widget_item_get_color_icon_frame(item);
		color3f colors[k_appearance_color_count];

		/* The colors for the icons and the text. With an appearance, default colors take precedence over the
		   team color. Without one, all are white except the first, which takes the team color if there is one. */
		if (appearance)
		{
			player_get_appearance_colors((short)team_index, widget_item_uses_default_colors(item), appearance, colors);
		}
		else
		{
			color3f *color = colors;
			long count = k_appearance_color_count;
			do
			{
				*color = *(color3f const *)g_color_rgb_white;
				color++;
			}
			while (--count);
			if ((short)team_index != NONE)
			{
				colors[0] = team_get_color((short)team_index);
			}
		}

		for (widget = widget->child; widget; widget = widget->next)
		{
			switch (widget->type)
			{
			case _ui_widget_emblem:
				if (appearance)
				{
					emblem_widget_set_appearance((c_emblem_widget *)widget, (short)team_index, (short)range_index,
						appearance);
				}
				else
				{
					widget->is_visible = false;
				}
				break;

			case _ui_widget_image:
				if (widget->definition_index != NONE)
				{
					long role = definition->bitmaps[widget->definition_index].role;
					switch (role)
					{
					case _widget_role_color_icon:
						if (appearance || (short)team_index != NONE)
						{
							// Color icon frames start at 1. A missing frame also selects bitmap 0.
							long frame = 0;
							if (color_icon_frame > 1)
							{
								frame = color_icon_frame - 1;
							}
							widget->color = colors[0];
							widget->is_visible = true;
							bitmap_widget_set_frame((c_ui_image *)widget, (short)frame);
						}
						else
						{
							widget->is_visible = false;
						}
						break;
					case _widget_role_range_icon:
						if ((short)range_index != NONE)
						{
							bitmap_widget_set_frame((c_ui_image *)widget, (short)range_index);
							widget->is_visible = true;
						}
						else
						{
							widget->is_visible = false;
						}
						break;
					case _widget_role_placeholder:
						widget->is_visible = shows_placeholder != 0;
						break;
					}
				}
				break;

			case _ui_widget_label:
				if (widget->definition_index != NONE)
				{
					long role = definition->texts[widget->definition_index].string_handle;
					switch (role)
					{
					case _widget_role_placeholder:
						widget->is_visible = shows_placeholder != 0;
						break;
					case _widget_role_item_text:
						{
							if (text_id == NONE && !inline_text && !stored_text)
							{
								widget->is_visible = false;
								break;
							}
							/* Try the screen string first, then inline text, then the stored pointer. */
							if (text_id != NONE)
							{
								((c_label_widget_base *)widget)->widget_text_set_from_screen(text_id);
							}
							else if (inline_text)
							{
								widget->widget_get_text()->set_text(inline_text);
							}
							else
							{
								widget->widget_get_text()->set_text(stored_text);
							}

							/* Without an explicit text color, only the hue comes from the first color. */
							color3f color;
							if (TEST_FIELD_BIT(item->has_color))
							{
								color = item->color;
							}
							else
							{
								hsv3f hsv;
								color = colors[0];
								red_green_blue_to_hue(&color, &hsv);
								hsv.saturation = k_item_text_saturation;
								hsv.value = k_item_text_brightness;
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

/* Builds the group's children and positions them relative to the given point. Bitmaps and emblems also
   move up by their height. Nested groups place themselves. The extra height adjustment for them affects
   only a local copy of their bounds. */
// @retail 0x2bacbc
void widget_group_build_children(c_ui_widget *widget, s_widget_group_definition *group, short_point2d *point)
{
	long i;

	/* the bitmaps */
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
	/* the emblems */
	for (i = 0; i < group->emblem_count; i++)
	{
		c_ui_widget *child = widget_add_emblem(widget, &group->emblems[i]);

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
	/* the groups in a grid */
	for (i = 0; i < group->widget_grid_count; i++)
	{
		s_widget_grid_block *block = &group->widget_grids[i];
		long j;

		for (j = 0; j < block->count; j++)
		{
			c_ui_widget *child = widget_add_grid_group(widget, point, j, block);

			if (child)
			{
				s_widget_bounds child_bounds;
				short height;

				child->get_bounds(&child_bounds);
				height = (short)(child_bounds.bottom - child_bounds.top >= 0 ? child_bounds.bottom - child_bounds.top :
					child_bounds.top - child_bounds.bottom);
				child_bounds.top += height;
				child_bounds.bottom += height;
				child->definition_index = (short)i;
			}
		}
	}
	/* the texts */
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
   cells row by row or column by column; an index past the grid builds nothing. A row or
   column count below 1 counts as 1. */
// @retail 0x2afdbc
void c_widget_group::place(short_point2d *origin)
{
	if (definition->tag_index != NONE)
	{
		s_widget_group_definition *group =
			(s_widget_group_definition *)g_tag_instances[definition->tag_index & k_tag_index_mask].bytes;
		long columns;
		long rows;

		if (definition->rows > 1)
		{
			rows = definition->rows;
		}
		else
		{
			rows = 1;
		}
		if (definition->columns > 1)
		{
			columns = definition->columns;
		}
		else
		{
			columns = 1;
		}
		long column;
		long row;

		// The grid order decides which coordinate changes fastest.
		switch (definition->order)
		{
		case _widget_grid_by_rows:
			row = index / columns;
			column = index % columns;
			break;
		case _widget_grid_by_columns:
			column = index / rows;
			row = index % rows;
			break;
		default:
			__assume(0);
		}
		if (PIN(column, 0, columns - 1) == column && PIN(row, 0, rows - 1) == row)
		{
			short_point2d point;
			s_widget_bounds group_bounds;

			// The grid starts at an offset from its parent's origin. Copying definition->x and
			// definition->y together as a point preserves the original load.
			point = *(short_point2d *)&definition->x;
			point.x += definition->x_step * (short)column + origin->x;
			point.y += definition->y_step * (short)row + origin->y;
			widget_group_build_children(this, group, &point);
			widget_get_child_bounds(this, &group_bounds);
			bounds = group_bounds;
		}
	}
}

// Creates the group for one cell of a grid, adds it to the parent and builds its widgets. Returns the group,
// or NULL without memory.
// @retail 0x2baf5d
c_widget_group *widget_add_grid_group(c_ui_widget *parent, short_point2d *point, long index,
	s_widget_grid_block *definition)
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
