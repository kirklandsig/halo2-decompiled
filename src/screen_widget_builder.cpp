// @flags /O1 /Oi /arch:SSE /Gr
/* SCREEN_WIDGET_BUILDER.CPP: building a screen from its definition:
   its title and subtitle, its panes (their buttons, list, texts, bitmaps,
   models and widget groups) and the widgets of its widget set */

#include "base_definitions.h"
#include <string.h>
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "online_y_menu.h"

s_screen_definition *screen_get_definition(c_ui_screen *screen);
void name_buffer_set(struct s_name_buffer *buffer, const wchar_t *name);
void widget_text_apply_definition(c_label_widget_base *widget, short index, s_text_block const *definition);
void widget_text_set_style(c_label_widget_base *widget, short value04, short font, short flags, color4f const *color, s_widget_bounds const *bounds);
void widget_text_set_subtitle(c_long_label_widget *widget, long subtitle_type);
void widget_button_apply_definition(c_menu_push_button *button);
void list_layout_items(c_ui_item_list *list, bool remove_extra);
c_emblem_widget *widget_add_emblem(c_ui_widget *parent, s_widget_block_24 *definition);

/* ---- the widgets a pane holds ---- */

// Creates a text widget with a short or long buffer, attaches it to the screen and applies its definition.
// @retail 0x22f9bf
c_label_widget_base *screen_add_text_widget(c_ui_screen *screen, long index, s_text_block *definition)
{
	c_label_widget_base *text;

	if (definition->flags & 0x10)
	{
		text = new c_text_widget_32(screen->user_flags);
	}
	else
	{
		text = new c_long_label_widget(screen->user_flags);
	}
	if (text)
	{
		text->m6c = true;
		screen->add_child(text);
		widget_text_apply_definition(text, (short)index, definition);
	}
	return text;
}

// Creates a bitmap widget from its definition and attaches it to the parent.
// @retail 0x22fa30
c_ui_widget *widget_add_bitmap(c_ui_widget *parent, s_bitmap_block *definition)
{
	c_ui_image *bitmap = new c_ui_image(definition);

	if (bitmap)
	{
		bitmap->m6c = true;
		parent->add_child(bitmap);
	}
	return bitmap;
}

// Creates a model widget from its definition and attaches it to the parent.
// @retail 0x22fa5b
c_ui_widget *widget_add_model(c_ui_widget *parent, s_model_block *definition)
{
	c_ui_model_view *model = new c_ui_model_view(definition);

	if (model)
	{
		model->m6c = true;
		parent->add_child(model);
	}
	return model;
}

// Creates a group on the screen and positions its widgets in the grid cell for the given index.
// @retail 0x22fa7d
c_widget_group *screen_add_widget_group(c_ui_screen *screen, long index, s_widget_block_18 *definition)
{
	c_widget_group *widget = new c_widget_group(index, definition);

	if (widget)
	{
		s_widget_point origin;

		widget->m6c = true;
		screen->add_child(widget);
		memset(&origin, 0, sizeof(origin));
		widget->place(&origin);
	}
	return widget;
}

/* removes and deletes the screen's own widgets (not its title and
   subtitle), before its pane is built again */
// @retail 0x22fba9
void screen_remove_pane_widgets(c_ui_screen *screen)
{
	c_ui_widget *widget = screen->child;

	while (widget)
	{
		c_ui_widget *next_widget = widget->next;

		if (widget->type > 1 && widget->type > 5 &&
			(widget->type != 6 || widget != &screen->title && widget != &screen->subtitle))
		{
			screen->remove_child(widget);
			widget->v2();
			if (widget->m6c)
			{
				widget->~c_ui_widget();
				user_interface_memory_pool_return_block(widget);
			}
		}
		widget = next_widget;
	}
}

/* the widgets of the current pane: bitmaps, groups, texts and models */
// @retail 0x22fc08
void __stdcall screen_build_pane_widgets(c_ui_screen *screen)
{
	s_screen_pane *pane = screen->get_current_pane();

	if (pane)
	{
		long i = 0;
		bool animating = widget_is_transitioning((c_widget *)screen);

		for (; i < pane->bitmap_count; i++)
		{
			c_ui_widget *bitmap = widget_add_bitmap(screen, &pane->bitmaps[i]);

			if (bitmap)
			{
				if (animating)
				{
					bitmap->start_animation(screen->animation.type);
				}
				bitmap->value0a = (short)i;
			}
		}
		for (i = 0; i < pane->block_24_count; i++)
		{
			c_ui_widget *widget = widget_add_emblem(screen, &pane->blocks_24[i]);

			if (widget)
			{
				if (animating)
				{
					widget->start_animation(screen->animation.type);
				}
				widget->value0a = (short)i;
			}
		}
		for (i = 0; i < pane->block_18_count; i++)
		{
			s_widget_block_18 *block = &pane->blocks_18[i];
			long j;

			for (j = 0; j < block->count; j++)
			{
				c_ui_widget *widget = screen_add_widget_group(screen, j, block);

				if (widget)
				{
					if (animating)
					{
						widget->start_animation(screen->animation.type);
					}
					widget->value0a = (short)i;
				}
			}
		}
		for (i = 0; i < pane->text_count; i++)
		{
			c_ui_widget *text = screen_add_text_widget(screen, i, &pane->texts[i]);

			if (text && animating)
			{
				text->start_animation(screen->animation.type);
			}
		}
		for (i = 0; i < pane->model_count; i++)
		{
			c_ui_widget *model = widget_add_model(screen, &pane->models[i]);

			if (model)
			{
				if (animating)
				{
					model->start_animation(screen->animation.type);
				}
				model->value0a = (short)i;
			}
		}
	}
}

/* the models and bitmaps of a widget set of the user interface globals */
// @retail 0x22facd
void screen_add_widget_set(c_ui_screen *screen, short set_index)
{
	bool animating = widget_is_transitioning((c_widget *)screen);

	if (set_index >= 0 && set_index < 0x20)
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
					bitmap->value0a = (short)-i;
				}
			}
		}
	}
}

/* ---- the panes ---- */

/* builds the screen's current pane: its buttons or its list, then the rest
   of its widgets */
// @retail 0x22f6ca
void screen_build_current_pane(c_ui_screen *screen, s_screen_layout *layout, bool rebuild)
{
	if (rebuild || (screen->value5f0 >= 0 && screen->value5f0 < layout->count))
	{
		long i;
		s_screen_definition *definition = screen_get_definition(screen);
		s_screen_pane *pane = screen->get_current_pane();

		if (definition && pane)
		{
			screen->value68 = pane->value02 - 1;
			if (rebuild)
			{
				for (i = 0; i < pane->button_count; i++)
				{
					c_ui_widget *button = layout->lists[screen->value5f0].widget[i];

					if (!button)
					{
						break;
					}
					screen->add_child(button);
					widget_button_apply_definition((c_menu_push_button *)layout->lists[screen->value5f0].widget[i]);
				}
				if (pane->list_count > 0)
				{
					screen->add_child(layout->lists[screen->value5f0].list);
					list_layout_items(layout->lists[screen->value5f0].list, rebuild);
					goto configure_list;
				}
			}
			else if (layout->lists[screen->value5f0].type > 0)
			{
				long count = layout->lists[screen->value5f0].type;

				if (pane->button_count <= count)
				{
					count = pane->button_count;
				}
				for (i = 0; i < count; i++)
				{
					screen->add_child(layout->lists[screen->value5f0].widget[i]);
					widget_button_apply_definition((c_menu_push_button *)layout->lists[screen->value5f0].widget[i]);
				}
			}
			else if (layout->lists[screen->value5f0].list)
			{
				screen->add_child(layout->lists[screen->value5f0].list);
				list_layout_items(layout->lists[screen->value5f0].list, false);
configure_list:
				if (definition->flag1)
				{
					layout->lists[screen->value5f0].list->notify_screen = true;
					s_list_head *head = &layout->lists[screen->value5f0].list->head80;
					s_list_head *const *head_reference = &head;
					delegate_register(*head_reference, (c_list_item_delegate *)&screen->delegate);
				}
			}
			screen_build_pane_widgets(screen);
		}
	}
}

/* the title: its text and size come from the definition */
// @retail 0x22fda6
void __stdcall screen_initialize_title(c_ui_screen *screen)
{
	s_ui_globals_definition *globals = ui_definition_get();
	s_screen_definition *definition = screen_get_definition(screen);
	word name[0x100];
	short pane_value;
	color4f color;
	long font;
	s_widget_bounds bounds;

	name[0] = 0;
	pane_value = screen->get_first_pane_value();
	color.alpha = 1.0f;
	color.red = 0.7f;
	color.green = 0.7f;
	color.blue = 0.7f;
	font = 1;
	if (definition ? (bool)(definition->no_title == 0) : true)
	{
		bounds.left = -100;
		bounds.right = 100;
		bounds.top = 100;
		bounds.bottom = 80;
		screen->add_child(&screen->title);
		if (globals)
		{
			color = globals->title_color;
			if (definition)
			{
				if (definition->flags & 1)
				{
					font = globals->title_fonts[3];
					bounds = globals->title_bounds[3].title;
				}
				else if (definition->flags & 8)
				{
					font = globals->title_fonts[2];
					bounds = globals->title_bounds[2].title;
				}
				else if (definition->flags & 0x10)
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
				name_buffer_set((s_name_buffer *)name, (const wchar_t *)screen->title.widget_get_text_buffer()->widget_get_text_buffer());
			}
		}
		widget_text_set_style(&screen->title, pane_value, (short)font, 1, &color, &bounds);
		c_ui_text_base *text = screen->title.widget_get_text_buffer();
		c_ui_text_base *const *text_reference = &text;
		(*text_reference)->value14 |= 2;
		screen->title.widget_get_text_buffer()->set_text(name);
		screen->title.value6a = 0x7fff;
	}
}

/* the subtitle: the user's gamertag */
// @retail 0x22ff53
void __stdcall screen_initialize_subtitle(c_ui_screen *screen)
{
	s_ui_globals_definition *globals = ui_definition_get();
	s_screen_definition *definition = screen_get_definition(screen);
	short pane_value = screen->get_first_pane_value();
	word name[0x100];
	color4f color;
	s_widget_bounds bounds;

	name[0] = 0;
	color.alpha = 1.0f;
	color.red = 0.7f;
	color.green = 0.7f;
	color.blue = 0.7f;
	wcsncpy((wchar_t *)name, L"", 0xff);
	name[0xff] = 0;
	bounds.left = -100;
	bounds.right = 100;
	bounds.top = -100;
	bounds.bottom = -120;
	screen->add_child(&screen->subtitle);
	if (globals)
	{
		color = globals->title_color;
		if (definition)
		{
			long subtitle_type = definition->value06;
			color = definition->subtitle_color;
			if (definition->flags & 1)
			{
				bounds = globals->title_bounds[3].subtitle;
			}
			else if (definition->flags & 8)
			{
				bounds = globals->title_bounds[2].subtitle;
			}
			else if (definition->flags & 0x10)
			{
				bounds = globals->title_bounds[1].subtitle;
			}
			else
			{
				bounds = globals->title_bounds[0].subtitle;
			}
			widget_text_set_subtitle(&screen->subtitle, subtitle_type);
			name_buffer_set((s_name_buffer *)name, (const wchar_t *)screen->subtitle.widget_get_text_buffer()->widget_get_text_buffer());
		}
	}
	widget_text_set_style(&screen->subtitle, pane_value, 1, 2, &color, &bounds);
	screen->subtitle.widget_get_text_buffer()->set_text(name);
	screen->subtitle.value6a = 0x7fff;
}

/* builds the screen from its definition: its title and subtitle, its panes
   (each pane a child of the layout's container when there are several) and
   its widget set */
// @retail 0x22f8df
void c_ui_screen::build(s_screen_layout *layout)
{
	s_screen_definition *definition = screen_get_definition(this);

	screen_initialize_title(this);
	screen_initialize_subtitle(this);
	if (definition)
	{
		bool rebuild = layout->count == NONE;

		value5f4 = TEST_FIELD_BIT(definition->flag5);
		if (definition->pane_count > 0)
		{
			s_screen_pane *first_pane = definition->panes;

			if (definition->pane_count > 1 && layout->container)
			{
				c_ui_screen *pane = (c_ui_screen *)layout->container->child;
				short i;

				value5f0 = 0;
				value68 = first_pane->value02 - 1;
				add_child(layout->container);
				for (i = 0; i < definition->pane_count; i++)
				{
					pane->value5f0 = i;
					screen_build_current_pane(pane, layout, rebuild);
					pane = (c_ui_screen *)pane->next;
				}
			}
			else if (definition->pane_count == 1 || definition->flag1)
			{
				value5f0 = 0;
				screen_build_current_pane(this, layout, rebuild);
			}
			screen_add_widget_set(this, definition->widget_set - 1);
		}
	}
}
