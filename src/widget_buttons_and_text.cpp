// @flags /O1 /arch:SSE /Gr
/* The push button of the menus (widget type 3): how it is drawn, takes the focus and reacts to a press. Also
   the functions that set up text and button widgets from the definition of their screen. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "globals.h"
#include "render_view_records.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);

bool text_string_is_ready(word const *text, long font);
extern color3f *g_color_rgb_blue;
color4f const *g_color_argb_blue = &g_color_opaque_blue;
void unicode_string_snprintf(word *buffer, long maximum_count, word const *format, ...);
void widget_text_draw(c_ui_text_base *text, short_rectangle2d const *bounds,
    short_rectangle2d const *clip, real depth, real alpha, short_rectangle2d const *screen);
void ui_draw_rectangle_outline(short_rectangle2d const *rectangle, real depth,
    short_rectangle2d const *screen, color4f const *color);

/* the number of bitmaps in a bitmap tag */
struct s_button_bitmap_group
{
	byte unknown00[0x44];
	long bitmap_count;
};
void ui_definition_get_subtitle_text(long type, word *buffer);

// @retail 0x253c8b
c_menu_push_button::c_menu_push_button(short valuef8, word user_flags) :
	c_ui_widget(3, user_flags),
	navigation_block_flags(0),
	button_index(valuef8)
{
}

// The destructors of the button have no code of their own.
// @retail 0x237623 deleting c_menu_push_button
// @retail 0x19b8b1 destructor c_menu_push_button

// @retail 0x237607
c_ui_text_base *c_menu_push_button::widget_get_text_buffer()
{
	return &text;
}

// Shows a string of the screen's string list on the button; without a screen the text stays.
// @retail 0x2541b2
void c_menu_push_button::widget_text_set_from_screen(long string_handle)
{
	c_ui_screen *screen = get_screen();

	if (screen)
	{
		struct s_string_buffer
		{
			word text[0x100];
			void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
		} buffer;

		buffer.text[0] = 0;
		buffer.load((c_widget *)screen, string_handle);
		widget_get_text_buffer()->set_text(buffer.text);
	}
}

/* ---- the texts a screen's definition describes ---- */

/* Sets a text widget up from a text of the screen's definition: string, colour, font, bounds and layer. An
   editable text (flag 3) gets a cursor at its start, font 1 and the interface's typewriter_text_scale. */
// @retail 0x253765
void widget_text_apply_definition(c_label_widget_base *widget, short index, s_text_block const *definition)
{
	c_ui_screen *screen = widget->get_screen();
	struct s_string_buffer
	{
		word text[0x100];
		void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
	} buffer;
	long justification;
	long font;

	widget->definition_index = index;
	widget->animation_delay_time = definition->intro_delay;
	buffer.text[0] = 0;
	long value14 = 0;
	dword flags = definition->flags;

	if (flags & 1)
	{
		justification = 0;
	}
	else
	{
		justification = ((byte)flags & 2) ? 1 : 2;
	}
	if (flags & 4)
	{
		value14 = 1;
	}
	widget->animation_index = definition->animation_index - 1;
	widget->layer = definition->layer;
	font = (definition->flags & 8) ? 1 : definition->font;
	color3f color = definition->color;
	buffer.load((c_widget *)screen, definition->string_handle);
	widget->bounds = definition->bounds;
	widget->widget_get_text_buffer()->setup(buffer.text, font, &color, (short)value14, NONE, justification, NONE);
	if (definition->flags & 8)
	{
		s_ui_globals_definition *globals = ui_definition_get();
		short text_flags = widget->widget_get_text_buffer()->flags;

		text_flags |= 4;
		widget->widget_get_text_buffer()->flags = text_flags;
		if (globals)
		{
			real value = globals->typewriter_text_scale;

			widget->widget_get_text_buffer()->scale = value;
		}
		widget->widget_get_text_buffer()->cursor = 0;
	}
	text_string_is_ready(widget->widget_get_text_buffer()->widget_get_text_buffer(), font);
}

/* Sets the look and the bounds of a text widget, without a string. value04 is the animation index. The layer
   is left unset, so the widget gets a chance value, as in the original. */
// @retail 0x2538a6
void widget_text_set_style(c_label_widget_base *widget, short value04, short font, short flags, color4f const *color, s_widget_bounds const *bounds)
{
	s_text_block definition;

	definition.intro_delay = 0;
	definition.flags = flags;
	definition.animation_index = value04;
	*(color4f *)&definition.alpha = *color;
	definition.string_handle = NONE;
	definition.font = font;
	definition.bounds = *bounds;
	widget_text_apply_definition(widget, NONE, &definition);
}

/* shows the interface's text for a type of subtitle */
// @retail 0x253bc9
void widget_text_set_subtitle(c_long_label_widget *widget, long subtitle_type)
{
	if (ui_definition_get())
	{
		word buffer[0x100];

		buffer[0] = 0;
		ui_definition_get_subtitle_text(subtitle_type, buffer);
		widget->widget_get_text_buffer()->set_text(buffer);
	}
}

/* the button's definition in the first pane of its screen, or 0 */
// @retail 0x253cc8
s_button_block *widget_button_get_definition(c_menu_push_button *button)
{
	s_button_block *result = 0;
	c_ui_screen *screen = button->get_screen();

	if (screen)
	{
		s_screen_pane *pane = screen->get_first_pane();

		if (pane && button->button_index >= 0 && button->button_index < pane->button_count)
		{
			result = &pane->buttons[button->button_index];
		}
	}
	return result;
}

/* Draws the button: the sprite of its definition, offset from its bounds, and then its text. While
   debug_display_flags[2] of g_window_manager is set, its index inside an outline takes the text's place. */
// @retail 0x253ea8
void c_menu_push_button::v4(long screen_rect_address)
{
    short_rectangle2d const *screen = (short_rectangle2d const *)screen_rect_address;
    s_button_block *definition = widget_button_get_definition(this);
    real alpha = animation.scale;
    real depth = get_depth();
    byte debug = g_window_manager.debug_display_flags[2];
    short x, y;
    ui_get_split_screen_offset(screen, &x, &y);
    short_rectangle2d rectangle;
    get_bounds((s_widget_bounds *)&rectangle);
    rectangle.left += x;
    rectangle.right += x;
    rectangle.top += y;
    rectangle.bottom += y;
    if (definition && definition->bitmap_tag_index != NONE)
    {
        short frame = (short)v17();
        byte *tag = g_tag_instances[definition->bitmap_tag_index & 0xffff].bytes;
        s_sprite_element *element = (s_sprite_element *)(*(byte **)(tag + 0x48) + frame * 0x74);
        long opacity = real_to_long(alpha * 255.0f);
        s_float_rect from, to;
        real offset_x, offset_y;
        from.x0 = from.y0 = 0.0f;
        from.x1 = (real)element->width;
        from.y1 = (real)element->height;
        get_real_bounds((box2f *)&to);
        to.x0 += *(short *)definition->bitmap_offset;
        to.y0 -= *(short *)(definition->bitmap_offset + 2);
        to.y1 = to.y0 - element->height;
        to.x1 = to.x0 + element->width;
        offset_y = (real)y;
        offset_x = (real)x;
        to.x0 += offset_x;
        to.y0 += offset_y;
        to.x1 += offset_x;
        to.y1 += offset_y;
        ui_project_rectangle(&to, depth, screen);
        ui_draw_sprite(element, &from, &to, ((dword)opacity << 24) | 0xffffff, 1, 0);
    }
    if (debug)
    {
        c_user_interface_text_buffer_32 label;
        word buffer[16];
        unicode_string_snprintf(buffer, 16, (word const *)L"%d", definition_index);
        c_ui_text_base *label_text = &label;
        label_text->setup(buffer, 0, g_color_rgb_blue, 0, NONE, 0, NONE);
        widget_text_draw(label_text, &rectangle, &rectangle, depth, alpha, screen);
        ui_draw_rectangle_outline(&rectangle, depth, screen, g_color_argb_blue);
    }
    else
        widget_text_draw(widget_get_text_buffer(), &rectangle, &rectangle, depth, alpha, screen);
}

/* Sets the button up as its definition describes it, or with an empty white text if it has none. Bits 0 and 1
   of text_flags each keep one pair of directions from moving the focus off the button. */
// @retail 0x253cff
void widget_button_apply_definition(c_menu_push_button *button)
{
	s_button_block *definition = widget_button_get_definition(button);
	color3f color;
	long value14 = 0;
	word buffer[0x100];
	long justification = 2;
	long font = 1;

	buffer[0] = 0;
	color.red = 1.0f;
	color.green = 1.0f;
	color.blue = 1.0f;
	if (definition)
	{
		c_ui_screen *screen = button->get_screen();
		s_screen_pane *pane;

		dword flags = definition->flags;

		if (flags & 1)
		{
			justification = 0;
		}
		else
		{
			justification = ((byte)flags & 2) ? 1 : 2;
		}
		if (definition->flags & 4)
		{
			value14 = 1;
		}
		if (definition->text_flags & 1)
		{
			button->navigation_block_flags |= 1;
		}
		else
		{
			button->navigation_block_flags &= ~1;
		}
		if (definition->text_flags & 2)
		{
			button->navigation_block_flags |= 2;
		}
		else
		{
			button->navigation_block_flags &= ~2;
		}
		button->bounds = definition->bounds;
		button->animation_index = definition->animation_index - 1;
		button->layer = definition->layer;
		((c_widget *)screen)->screen_get_string(definition->string_handle, buffer);
		color = definition->color;
		font = definition->font;
		pane = screen->get_first_pane();
		if (pane && button->button_index >= 0 && button->button_index < pane->button_count)
		{
			button->definition_index = button->button_index;
		}
	}
	button->text.setup(buffer, font, &color, (short)value14, NONE, justification, NONE);
}

/* the intro delay of the button's definition */
// @retail 0x2540d3
long c_menu_push_button::v6()
{
	s_button_block *definition = widget_button_get_definition(this);

	return definition ? definition->intro_delay : 0;
}

void delegate_broadcast_widget_activation(void *list, s_event **event, long *key);
void ui_play_sound(long sound);

// Colours the text, in the title colour of the interface while the button has the focus and else as its
// definition says, and updates the button.
// @retail 0x253e24
void c_menu_push_button::v3()
{
	color3f color;

	if (is_in_window())
	{
		s_ui_globals_definition *globals = ui_definition_get();

		if (globals)
		{
			color = *(color3f const *)&globals->title_color.red;
		}
		else
		{
			color.red = 1.0f;
			color.blue = 0.0f;
			color.green = 0.0f;
		}
	}
	else
	{
		s_button_block *definition = widget_button_get_definition(this);

		if (definition)
		{
			color = definition->color;
		}
		else
		{
			color.red = 1.0f;
			color.blue = 1.0f;
			color.green = 1.0f;
		}
	}
	widget_get_text_buffer()->color = color;
	c_ui_widget::v3();
}

// Handles an input event. A press of button 0 or 12 calls the button's handlers. The directions 1 and 2 move
// the focus to the previous widget and 3 and 4 to the next, unless navigation_block_flags stops them: bit 0
// for 1 and 3, bit 1 for 2 and 4. Every other event goes to the parent.
// @retail 0x2540e8
bool c_menu_push_button::v10(s_widget_event *event)
{
	long sound;

	if (event->type == 5 && (event->param == 0 || event->param == 12))
	{
		delegate_broadcast_widget_activation(&handlers, (s_event **)&event, (long *)&button_index);
		sound = 1;
	}
	else if (event->type == 3)
	{
		if (navigation_block_flags & 1)
		{
			goto not_handled;
		}
		v8();
		sound = 0;
	}
	else if (event->type == 1)
	{
		if (navigation_block_flags & 1)
		{
			goto not_handled;
		}
		v9();
		sound = 0;
	}
	else if (event->type == 4)
	{
		if (navigation_block_flags & 2)
		{
			goto not_handled;
		}
		v8();
		sound = 0;
	}
	else if (event->type == 2)
	{
		if (navigation_block_flags & 2)
		{
			goto not_handled;
		}
		v9();
		ui_play_sound(0);
		return true;
	}
	else
	{
	not_handled:
		return c_ui_widget::v10(event);
	}
	ui_play_sound(sound);
	return true;
}

// Gets the bitmap to draw: the second, if there is one, while the button has the focus, and else the first.
// @retail 0x254173
long c_menu_push_button::v17()
{
	s_button_block *definition = widget_button_get_definition(this);

	if (definition && definition->bitmap_tag_index != NONE)
	{
		s_button_bitmap_group *bitmaps = (s_button_bitmap_group *)g_tag_instances[definition->bitmap_tag_index & 0xffff].bytes;
		long count = bitmaps->bitmap_count;

		if (is_in_window() && count > 1)
		{
			return 1;
		}
	}
	return 0;
}

/* sets the text if the font cache has all its characters; until then the old text stays */
// @retail 0x253af2
void widget_text_set_cached_string(c_ui_widget *widget, word *string)
{
	if (text_string_is_ready(string, widget->widget_get_text_buffer()->font))
	{
		widget->widget_get_text_buffer()->set_text(string);
	}
}

/* the text's definition in the current pane of its screen, or 0 */
// @retail 0x253c06
s_text_block *widget_text_get_definition(c_ui_widget *text)
{
	c_ui_screen *screen = text->get_screen();
	s_text_block *result = 0;

	if (screen)
	{
		s_screen_pane *pane = screen->get_current_pane();

		if (pane && text->definition_index >= 0 && text->definition_index < pane->text_count)
		{
			result = &pane->texts[text->definition_index];
		}
	}
	return result;
}

s_screen_definition *screen_get_definition(c_ui_screen *screen);

/* shows one of the strings that a value block of the screen's definition lists */
// @retail 0x253c3a
void widget_text_show_block_string(long block_index, long index, c_label_widget_base *widget)
{
	c_ui_screen *screen = widget->get_screen();

	if (screen)
	{
		s_screen_definition *definition = screen_get_definition(screen);

		if (definition && block_index >= 0 && block_index < definition->value_block_count)
		{
			s_screen_value_block *block = &definition->value_blocks[block_index];

			if (block && index >= 0 && index < block->count)
			{
				long *value = &block->values[index];

				if (value)
				{
					widget->widget_text_set_from_screen(*value);
				}
			}
		}
	}
}
