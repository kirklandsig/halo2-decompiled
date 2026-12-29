// @flags /O1 /Oi /arch:SSE /Gr
/* The screen builder combines the buttons and lists in a layout, which the screen's code supplies, with the text
   and artwork in a screen definition from the interface tags. A definition divides the screen into panes. On
   screens with dynamic panes, moving through a list changes the pane on display. Start at c_ui_screen::build,
   at the end. */

#include "base_definitions.h"
#include <string.h>
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "localized_string_tables.h"
#include "screen_widget_builder.h"
#include "screen_widget_core.h"
#include "name_buffer.h"
#include "widget_buttons_and_text.h"
#include "list_widget_navigation.h"
#include "widget_groups.h"
#include "ui_heap_release_block.h"
#include "ui_widgets.h"
#include "ui_definition.h"

enum
{
	k_maximum_widget_sets = 32,
	k_front_layer = 0x7fff,
	k_screen_label_half_width = 100,
	k_default_title_top = 100,
	k_default_title_bottom = 80,
	k_default_subtitle_top = -100,
	k_default_subtitle_bottom = -120
};

#define k_screen_label_gray 0.7f

// Adds a label to the screen, applies its text definition and returns it, or NULL if the menus' heap is full.
// The definition selects a short or long text buffer.
// @retail 0x22f9bf
c_label_widget_base *screen_add_text_widget(c_ui_screen *screen, long definition_index, s_text_block *definition)
{
	c_label_widget_base *text;

	if (definition->flags & k_text_block_short_buffer_flag)
	{
		text = new c_text_widget_32(screen->user_flags);
	}
	else
	{
		text = new c_long_label_widget(screen->user_flags);
	}
	if (text)
	{
		text->is_heap_allocated = true;
		screen->add_child(text);
		widget_text_apply_definition(text, (short)definition_index, definition);
	}
	return text;
}

// Adds an image to a screen or group from its definition and returns it, or NULL if the menus' heap is full.
// @retail 0x22fa30
c_ui_widget *widget_add_bitmap(c_ui_widget *parent, s_bitmap_block *definition)
{
	c_ui_image *bitmap = new c_ui_image(definition);

	if (bitmap)
	{
		bitmap->is_heap_allocated = true;
		parent->add_child(bitmap);
	}
	return bitmap;
}

// Adds a view of 3D models to a screen from its definition and returns it, or NULL if the menus' heap is full.
// @retail 0x22fa5b
c_ui_widget *widget_add_model(c_ui_widget *parent, s_model_block *definition)
{
	c_ui_model_view *model = new c_ui_model_view(definition);

	if (model)
	{
		model->is_heap_allocated = true;
		parent->add_child(model);
	}
	return model;
}

// Adds one cell of a grid of widget groups to the screen and returns it, or NULL if the menus' heap is full.
// All cells share the grid's definition, and cell_index selects the place in the grid.
// @retail 0x22fa7d
c_widget_group *screen_add_widget_group(c_ui_screen *screen, long cell_index, s_widget_grid_block *definition)
{
	c_widget_group *widget = new c_widget_group(cell_index, definition);

	if (widget)
	{
		short_point2d origin;

		widget->is_heap_allocated = true;
		screen->add_child(widget);
		memset(&origin, 0, sizeof(origin));
		widget->place(&origin);
	}
	return widget;
}

// Removes the old pane's widgets and shared images and models, keeping the controls, tab bar, title and subtitle.
// Only removed widgets allocated on the heap are destroyed.
// @retail 0x22fba9
void screen_remove_pane_widgets(c_ui_screen *screen)
{
	c_ui_widget *widget = screen->child;

	while (widget)
	{
		c_ui_widget *next_widget = widget->next;

		/* The two lower bounds on the widget type match the original's code. The tab bar is the last widget type that
		   can take focus. */
		if (widget->type > _ui_widget_list && widget->type > _ui_widget_tab_bar &&
			(widget->type != _ui_widget_label || widget != &screen->title && widget != &screen->subtitle))
		{
			screen->remove_child(widget);
			widget->dispose();
			if (widget->is_heap_allocated)
			{
				widget->~c_ui_widget();
				user_interface_memory_pool_return_block(widget);
			}
		}
		widget = next_widget;
	}
}

// Adds the current pane's images, emblems, groups, labels and models.
// Widgets added mid-transition follow the screen as it opens or closes.
// @retail 0x22fc08
void __stdcall screen_build_pane_widgets(c_ui_screen *screen)
{
	s_screen_pane *pane = screen->get_current_pane();

	if (pane)
	{
		long definition_index = 0;
		bool animating = widget_is_transitioning((c_widget *)screen);

		// Each image and emblem stores the index of its definition in the pane.
		for (; definition_index < pane->bitmap_count; definition_index++)
		{
			c_ui_widget *bitmap = widget_add_bitmap(screen, &pane->bitmaps[definition_index]);

			if (bitmap)
			{
				if (animating)
				{
					bitmap->start_animation(screen->animation.type);
				}
				bitmap->definition_index = (short)definition_index;
			}
		}
		for (definition_index = 0; definition_index < pane->emblem_count; definition_index++)
		{
			c_ui_widget *emblem = widget_add_emblem(screen, &pane->emblems[definition_index]);

			if (emblem)
			{
				if (animating)
				{
					emblem->start_animation(screen->animation.type);
				}
				emblem->definition_index = (short)definition_index;
			}
		}

		// Each cell gets its own group. All cells keep the same grid definition index.
		for (definition_index = 0; definition_index < pane->widget_grid_count; definition_index++)
		{
			s_widget_grid_block *grid = &pane->widget_grids[definition_index];
			long cell_number;

			for (cell_number = 0; cell_number < grid->count; cell_number++)
			{
				c_ui_widget *group = screen_add_widget_group(screen, cell_number, grid);

				if (group)
				{
					if (animating)
					{
						group->start_animation(screen->animation.type);
					}
					group->definition_index = (short)definition_index;
				}
			}
		}

		// Text setup assigns the definition index when it applies the style.
		for (definition_index = 0; definition_index < pane->text_count; definition_index++)
		{
			c_ui_widget *text = screen_add_text_widget(screen, definition_index, &pane->texts[definition_index]);

			if (text && animating)
			{
				text->start_animation(screen->animation.type);
			}
		}

		// Models take their indices from a separate table in the pane.
		for (definition_index = 0; definition_index < pane->model_count; definition_index++)
		{
			c_ui_widget *model = widget_add_model(screen, &pane->models[definition_index]);

			if (model)
			{
				if (animating)
				{
					model->start_animation(screen->animation.type);
				}
				model->definition_index = (short)definition_index;
			}
		}
	}
}

/* Adds the models and bitmaps of a set that several screens share, from the interface globals. Bitmaps in a set take
   indices 0, -1, -2 and so on, while bitmaps in a pane count up from zero. */
// @retail 0x22facd
void screen_add_widget_set(c_ui_screen *screen, short set_index)
{
	bool animating = widget_is_transitioning((c_widget *)screen);

	if (set_index >= 0 && set_index < k_maximum_widget_sets)
	{
		s_ui_globals_definition *globals = ui_definition_get();

		if (globals && set_index < globals->widget_set_count)
		{
			s_widget_set *set = &globals->widget_sets[set_index];
			long i;

			for (i = 0; i < set->model_count; i++)
			{
				c_ui_widget *model = widget_add_model(screen, &set->models[i]);

				if (model && animating)
				{
					model->start_animation(screen->animation.type);
				}
			}
			for (i = 0; i < set->bitmap_count; i++)
			{
				c_ui_widget *bitmap = widget_add_bitmap(screen, &set->bitmaps[i]);

				if (bitmap)
				{
					if (animating)
					{
						bitmap->start_animation(screen->animation.type);
					}
					bitmap->definition_index = (short)-i;
				}
			}
		}
	}
}

// Attaches the buttons or list of the current pane to the screen, then adds the pane's artwork and text.
// Normally the layout says which controls the pane has, buttons or a list. With uses_definition_counts, which stands
// for a layout count of NONE, the pane's definition supplies the counts and can ask for both. No screen in the game
// sets that count.
// @retail 0x22f6ca
void screen_build_current_pane(c_ui_screen *screen, s_screen_layout *layout, bool uses_definition_counts)
{
	if (uses_definition_counts || (screen->current_pane_index >= 0 && screen->current_pane_index < layout->count))
	{
		long i;
		s_screen_definition *definition = screen_get_definition(screen);
		s_screen_pane *pane = screen->get_current_pane();

		if (definition && pane)
		{
			/* Animation numbers in the definition start at one. Zero selects no animation. */
			screen->animation_index = pane->animation_index - 1;

			// With the definition's counts, the first missing button ends the loop and extra list rows are dropped.
			if (uses_definition_counts)
			{
				for (i = 0; i < pane->button_count; i++)
				{
					c_ui_widget *button = layout->panes[screen->current_pane_index].buttons[i];

					if (!button)
					{
						break;
					}
					screen->add_child(button);
					widget_button_apply_definition(
						(c_menu_push_button *)layout->panes[screen->current_pane_index].buttons[i]);
				}
				if (pane->list_count > 0)
				{
					screen->add_child(layout->panes[screen->current_pane_index].list);
					list_layout_items(layout->panes[screen->current_pane_index].list, uses_definition_counts);
					// The jump shares the end of the branch for a list below.
					goto configure_list;
				}
			}
			else if (layout->panes[screen->current_pane_index].button_count > 0)
			{
				// The smaller of the layout and current pane counts limits how many buttons to attach.
				// widget_button_apply_definition looks up each button in the first pane.
				long button_count = layout->panes[screen->current_pane_index].button_count;

				if (pane->button_count <= button_count)
				{
					button_count = pane->button_count;
				}
				for (i = 0; i < button_count; i++)
				{
					screen->add_child(layout->panes[screen->current_pane_index].buttons[i]);
					widget_button_apply_definition(
						(c_menu_push_button *)layout->panes[screen->current_pane_index].buttons[i]);
				}
			}
			else if (layout->panes[screen->current_pane_index].list)
			{
				screen->add_child(layout->panes[screen->current_pane_index].list);
				list_layout_items(layout->panes[screen->current_pane_index].list, false);

configure_list:
				/* On a screen with dynamic panes, the list chooses the pane. Moving the focus calls select_pane through
				   the screen's delegate. With notify_screen set, assign_items also calls select_pane directly
				   if the screen exists and the focused row has a record.
				   select_pane adds the low 16 bits of the focused record's index to first_pane_index. */
				if (definition->has_dynamic_panes)
				{
					layout->panes[screen->current_pane_index].list->notify_screen = true;
					s_list_head *head = &layout->panes[screen->current_pane_index].list->focus_handlers;
					/* The extra pointer matches the original's code. The cast lets the screen's delegate, whose invoke
					   has the same place in its table, stand among the list's handlers. */
					s_list_head *const *head_reference = &head;
					delegate_register(*head_reference, (c_list_item_delegate *)&screen->delegate);
				}
			}

			// Add the artwork and text after the controls.
			screen_build_pane_widgets(screen);
		}
	}
}

// Adds the title from the screen's string list unless the screen hides it.
// The title appears in uppercase on the front layer.
// @retail 0x22fda6
void __stdcall screen_initialize_title(c_ui_screen *screen)
{
	s_ui_globals_definition *globals = ui_definition_get();
	s_screen_definition *definition = screen_get_definition(screen);
	s_name_buffer title_text;
	short animation_index;
	color4f color;
	long font;
	s_widget_bounds bounds;

	title_text.name[0] = 0;
	animation_index = screen->get_first_pane_animation_index();
	color.alpha = 1.0f;
	color.red = k_screen_label_gray;
	color.green = k_screen_label_gray;
	color.blue = k_screen_label_gray;
	font = k_ui_default_label_font;

	if (definition ? (bool)(definition->no_title == 0) : true)
	{
		bounds.left = -k_screen_label_half_width;
		bounds.right = k_screen_label_half_width;
		bounds.top = k_default_title_top;
		bounds.bottom = k_default_title_bottom;
		screen->add_child(&screen->title);

		// The first matching flag selects both the title font and its rectangle.
		if (globals)
		{
			color = globals->title_color;
			if (definition)
			{
				if (definition->flags & k_screen_title_set_3_flag)
				{
					font = globals->title_fonts[3];
					bounds = globals->title_bounds[3].title;
				}
				else if (definition->flags & k_screen_title_set_2_flag)
				{
					font = globals->title_fonts[2];
					bounds = globals->title_bounds[2].title;
				}
				else if (definition->flags & k_screen_title_set_1_flag)
				{
					font = globals->title_fonts[1];
					bounds = globals->title_bounds[1].title;
				}
				else
				{
					font = globals->title_fonts[0];
					bounds = globals->title_bounds[0].title;
				}
				screen->title.widget_text_set_from_screen(definition->title_string_id);
				name_buffer_set(&title_text,
					(const wchar_t *)screen->title.widget_get_text()->get_characters());
			}
		}

		// Applying a style clears the text. Restore it after setting the case.
		widget_text_set_style(&screen->title, animation_index, (short)font,
			k_text_block_align_left_flag, &color, &bounds);
		c_ui_text_base *text = screen->title.widget_get_text();
		/* The extra pointer matches the original's code. */
		c_ui_text_base *const *text_reference = &text;
		(*text_reference)->flags |= k_text_upper_case_flag;
		screen->title.widget_get_text()->set_text(title_text.name);
		screen->title.layer = k_front_layer;
	}
}

// Adds the localized subtitle selected by the screen definition and applies the screen's subtitle color.
// The title flags select the subtitle's own rectangle. Its font stays at the default.
// @retail 0x22ff53
void __stdcall screen_initialize_subtitle(c_ui_screen *screen)
{
	s_ui_globals_definition *globals = ui_definition_get();
	s_screen_definition *definition = screen_get_definition(screen);
	short animation_index = screen->get_first_pane_animation_index();
	s_name_buffer subtitle_text;
	color4f color;
	s_widget_bounds bounds;

	subtitle_text.name[0] = 0;
	color.alpha = 1.0f;
	color.red = k_screen_label_gray;
	color.green = k_screen_label_gray;
	color.blue = k_screen_label_gray;
	// The entire subtitle buffer is cleared even for an empty string to match the original's code.
	wcsncpy(subtitle_text.name, L"", k_name_buffer_maximum_characters);
	subtitle_text.name[k_name_buffer_maximum_characters] = 0;
	bounds.left = -k_screen_label_half_width;
	bounds.right = k_screen_label_half_width;
	bounds.top = k_default_subtitle_top;
	bounds.bottom = k_default_subtitle_bottom;
	screen->add_child(&screen->subtitle);

	if (globals)
	{
		color = globals->title_color;
		if (definition)
		{
			long subtitle_type = definition->subtitle_type;
			color = definition->subtitle_color;
			if (definition->flags & k_screen_title_set_3_flag)
			{
				bounds = globals->title_bounds[3].subtitle;
			}
			else if (definition->flags & k_screen_title_set_2_flag)
			{
				bounds = globals->title_bounds[2].subtitle;
			}
			else if (definition->flags & k_screen_title_set_1_flag)
			{
				bounds = globals->title_bounds[1].subtitle;
			}
			else
			{
				bounds = globals->title_bounds[0].subtitle;
			}
			widget_text_set_subtitle(&screen->subtitle, subtitle_type);
			name_buffer_set(&subtitle_text,
				(const wchar_t *)screen->subtitle.widget_get_text()->get_characters());
		}
	}

	// Styling clears the localized subtitle too.
	widget_text_set_style(&screen->subtitle, animation_index, k_ui_default_label_font,
		k_text_block_align_right_flag, &color, &bounds);
	screen->subtitle.widget_get_text()->set_text(subtitle_text.name);
	screen->subtitle.layer = k_front_layer;
}

/* Builds the screen: the title and subtitle, then the panes, then the widgets that several screens share.
   For multiple panes, the layout's container supplies a child screen for each pane in order.
   Without a container, a screen with dynamic panes starts on pane zero and lets its list choose
   which pane to show next. */
// @retail 0x22f8df
void c_ui_screen::build(s_screen_layout *layout)
{
	s_screen_definition *definition = screen_get_definition(this);

	screen_initialize_title(this);
	screen_initialize_subtitle(this);
	if (definition)
	{
		/* A count of NONE tells the builder to use the pane definitions for the control counts. */
		bool uses_definition_counts = layout->count == NONE;

		ignores_underlying_windows = TEST_FIELD_BIT(definition->ignores_underlying_windows);
		if (definition->pane_count > 0)
		{
			s_screen_pane *first_pane = definition->panes;

			if (definition->pane_count > 1 && layout->container)
			{
				c_ui_screen *pane = (c_ui_screen *)layout->container->child;
				short pane_index;

				current_pane_index = 0;
				animation_index = first_pane->animation_index - 1;
				add_child(layout->container);
				for (pane_index = 0; pane_index < definition->pane_count; pane_index++)
				{
					pane->current_pane_index = pane_index;
					screen_build_current_pane(pane, layout, uses_definition_counts);
					pane = (c_ui_screen *)pane->next;
				}
			}
			else if (definition->pane_count == 1 || definition->has_dynamic_panes)
			{
				current_pane_index = 0;
				screen_build_current_pane(this, layout, uses_definition_counts);
			}
			/* The definition numbers shared widget sets from one and uses zero for no set. */
			screen_add_widget_set(this, definition->widget_set - 1);
		}
	}
}
