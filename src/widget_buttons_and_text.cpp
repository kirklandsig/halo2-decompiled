// @flags /O1 /arch:SSE /Gr
/* The push buttons and text labels of the menus. widget_button_apply_definition and
   widget_text_apply_definition set them up from the definition of their screen. The methods of
   c_menu_push_button draw a button, move the focus and react to a press, which starts at handle_event.
   The other functions change a label's text later. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "globals.h"
#include "bitmap_sequences.h"
#include "bitmap_pixels.h"
#include "packed_shader_alpha.h"
#include "render_view_records.h"
#include "slot_handler.h"

#include "widget_buttons_and_text.h"
#include "x87_round.h"
#include "text_layout.h"
#include "player_hud_markers.h"
#include "unicode_strings.h"
#include "ui_widgets.h"
#include "ui_drawing_and_resources.h"
#include "ui_definition_lookups.h"
#include "record_pool.h"
#include "widget_event_delegates.h"
#include "screen_widget_core.h"
#include "ui_definition.h"
#include "render_pass_states.h"

// With this value ui_draw_sprite samples no farther than the right and bottom edges of the image.
enum { k_button_sprite_clamped = 1 };
enum { k_widget_debug_number_font = 0 };

color4f const *g_color_argb_blue = &g_color_opaque_blue;

// Makes a button for entry button_index of the screen's first pane. widget_button_apply_definition fills it in.
// @retail 0x253c8b
c_menu_push_button::c_menu_push_button(short button_index, word user_flags) :
	c_ui_widget(_ui_widget_button, user_flags),
	navigation_block_flags(0),
	button_index(button_index)
{
}

// Detaches the button's handlers and children. Only children allocated on the heap are destroyed.
// The button's destructors have no code of their own.
// @retail 0x237623 deleting c_menu_push_button
// @retail 0x19b8b1 destructor c_menu_push_button

// Returns the button's own text.
// @retail 0x237607
c_ui_text_base *c_menu_push_button::widget_get_text_buffer()
{
	return &text;
}

// Shows a string of the screen's string list on the button; without a screen the text stays.
// The string loader takes the c_widget view of the screen.
// @retail 0x2541b2
void c_menu_push_button::widget_text_set_from_screen(long string_handle)
{
	c_ui_screen *screen = get_screen();

	if (screen)
	{
		s_string_buffer buffer;

		buffer.text[0] = 0;
		buffer.load((c_widget *)screen, string_handle);
		widget_get_text_buffer()->set_text(buffer.text);
	}
}

/* Sets up a label's string, bounds, color, font and animation from its definition. Text that appears one
   character at a time starts at the first character in the default label font. If the user interface
   globals are available, their typewriter_text_scale sets the scale. */
// @retail 0x253765
void widget_text_apply_definition(c_label_widget_base *widget, short definition_index, s_text_block const *definition)
{
	c_ui_screen *screen = widget->get_screen();
	s_string_buffer buffer;
	long justification;
	long font;

	widget->definition_index = definition_index;
	widget->animation_delay_time = definition->intro_delay;
	buffer.text[0] = 0;
	long text_flags = 0;
	dword flags = definition->flags;

	if (flags & k_text_block_align_left_flag)
	{
		justification = _text_justification_left;
	}
	else
	{
		justification = ((byte)flags & k_text_block_align_right_flag) ? _text_justification_right : _text_justification_center;
	}
	if (flags & k_text_block_pulses_flag)
	{
		text_flags = k_text_pulses_flag;
	}
	widget->animation_index = definition->animation_index - 1;
	widget->layer = definition->layer;
	font = (definition->flags & k_text_block_typed_out_flag) ? k_ui_default_label_font : definition->font;
	color3f color = definition->color.rgb;
	buffer.load((c_widget *)screen, definition->string_handle);
	widget->bounds = definition->bounds;
	widget->widget_get_text_buffer()->setup(buffer.text, font, &color, (short)text_flags, NONE, justification, NONE);
	if (definition->flags & k_text_block_typed_out_flag)
	{
		s_ui_globals_definition *globals = ui_definition_get();
		short typed_flags = widget->widget_get_text_buffer()->flags;

		typed_flags |= k_text_no_shadow_flag;
		widget->widget_get_text_buffer()->flags = typed_flags;
		if (globals)
		{
			real scale = globals->typewriter_text_scale;

			widget->widget_get_text_buffer()->scale = scale;
		}
		widget->widget_get_text_buffer()->cursor = 0;
	}

	// Missing characters are requested here and checked again when the text is drawn.
	text_string_is_ready(widget->widget_get_text_buffer()->widget_get_text_buffer(), font);
}

/* Sets the font, color, flags, animation and bounds of a text widget. Applying the style clears the text and copies
   an uninitialized layer to the widget, as in the original. The title and subtitle builders restore
   their text and set the layer afterwards. */
// @retail 0x2538a6
void widget_text_set_style(c_label_widget_base *widget, short animation_index, short font, short flags,
	color4f const *color, s_widget_bounds const *bounds)
{
	s_text_block definition;

	definition.intro_delay = 0;
	definition.flags = flags;
	definition.animation_index = animation_index;
	definition.color = *color;
	definition.string_handle = NONE;
	definition.font = font;
	definition.bounds = *bounds;
	widget_text_apply_definition(widget, NONE, &definition);
}

// Shows the subtitle with this number from the user interface globals. Without the globals the text stays.
// A number without a string clears it.
// @retail 0x253bc9
void widget_text_set_subtitle(c_long_label_widget *widget, long subtitle_type)
{
	if (ui_definition_get())
	{
		word buffer[k_ui_text_capacity];

		buffer[0] = 0;
		ui_definition_get_subtitle_text(subtitle_type, buffer);
		widget->widget_get_text_buffer()->set_text(buffer);
	}
}

/* Returns the button's definition from the screen's first pane, even when another pane is active, or NULL if
   the screen, the pane or the entry is missing. */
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

/* Draws the button: the bitmap of its definition, offset from its bounds, and then its text. While
   the display of widget numbers is on (e_debug_display), its index inside an outline takes the text's place. */
// @retail 0x253ea8
void c_menu_push_button::render(long screen_rect_address)
{
	short_rectangle2d const *screen = (short_rectangle2d const *)screen_rect_address;
	s_button_block *definition = widget_button_get_definition(this);
	real alpha = animation.scale;
	real depth = get_depth();
	byte debug = g_window_manager.debug_display_flags[_debug_display_widget_numbers];
	short x, y;
	ui_get_split_screen_offset(screen, &x, &y);
	short_rectangle2d rectangle;
	// The widget and text drawing interfaces use the same four shorts for pixel bounds.
	get_bounds((s_widget_bounds *)&rectangle);
	rectangle.left += x;
	rectangle.right += x;
	rectangle.top += y;
	rectangle.bottom += y;
	if (definition && definition->bitmap_tag_index != NONE)
	{
		short frame = (short)get_image_frame();
		s_bitmap_tag *bitmaps = g_tag_instances[definition->bitmap_tag_index & k_tag_index_mask].bitmap;
		s_bitmap_element *element = &bitmaps->bitmaps[frame];
		long opacity = real_to_long(alpha * k_shader_alpha_scale);
		s_float_rect from, to;
		real offset_x, offset_y;
		from.x0 = from.y0 = 0.0f;
		from.x1 = (real)element->width;
		from.y1 = (real)element->height;

		// The bitmap starts at the button's top left and keeps its own size. Positive offsets move it right and down.
		// Projection takes the same four coordinates as a floating-point rectangle.
		get_real_bounds((box2f *)&to);
		to.x0 += definition->bitmap_offset_x;
		to.y0 -= definition->bitmap_offset_y;
		to.y1 = to.y0 - element->height;
		to.x1 = to.x0 + element->width;
		offset_y = (real)y;
		offset_x = (real)x;
		to.x0 += offset_x;
		to.y0 += offset_y;
		to.x1 += offset_x;
		to.y1 += offset_y;
		ui_project_rectangle(&to, depth, screen);
		// The sprite interface takes the bitmap prefix. White leaves the bitmap colors unchanged.
		ui_draw_sprite((s_sprite_element *)element, &from, &to, ((dword)opacity << k_ui_alpha_shift) | k_pixel32_rgb_mask,
			k_button_sprite_clamped, _blend_mode_alpha);
	}
	if (debug)
	{
		c_user_interface_text_buffer_32 label;
		word buffer[16];
		unicode_string_snprintf(buffer, (long)NUMBEROF(buffer), (word const *)L"%d", definition_index);
		c_ui_text_base *label_text = &label;
		label_text->setup(buffer, k_widget_debug_number_font, g_color_rgb_blue, 0, NONE, _text_justification_left, NONE);
		widget_text_draw(label_text, &rectangle, &rectangle, depth, alpha, screen);
		ui_draw_rectangle_outline(&rectangle, depth, screen, g_color_argb_blue);
	}
	else
	{
		widget_text_draw(widget_get_text_buffer(), &rectangle, &rectangle, depth, alpha, screen);
	}
}

/* Sets the button up as its definition describes it, or with an empty white text if it has none. */
// @retail 0x253cff
void widget_button_apply_definition(c_menu_push_button *button)
{
	s_button_block *definition = widget_button_get_definition(button);
	color3f color;
	long text_flags = 0;
	word buffer[k_ui_text_capacity];
	long justification = _text_justification_center;
	long font = k_ui_default_label_font;

	buffer[0] = 0;
	color.red = 1.0f;
	color.green = 1.0f;
	color.blue = 1.0f;
	if (definition)
	{
		c_ui_screen *screen = button->get_screen();
		s_screen_pane *pane;

		dword flags = definition->flags;

		// Left alignment wins if both flags are set.
		if (flags & k_text_block_align_left_flag)
		{
			justification = _text_justification_left;
		}
		else
		{
			justification = ((byte)flags & k_text_block_align_right_flag) ? _text_justification_right : _text_justification_center;
		}
		if (definition->flags & k_text_block_pulses_flag)
		{
			text_flags = k_text_pulses_flag;
		}
		// The parent handles movement along each blocked axis.
		if (definition->navigation_block_flags & k_button_blocks_up_and_down_flag)
		{
			button->navigation_block_flags |= k_button_blocks_up_and_down_flag;
		}
		else
		{
			button->navigation_block_flags &= ~k_button_blocks_up_and_down_flag;
		}
		if (definition->navigation_block_flags & k_button_blocks_left_and_right_flag)
		{
			button->navigation_block_flags |= k_button_blocks_left_and_right_flag;
		}
		else
		{
			button->navigation_block_flags &= ~k_button_blocks_left_and_right_flag;
		}
		button->bounds = definition->bounds;
		button->animation_index = definition->animation_index - 1;
		button->layer = definition->layer;
		((c_widget *)screen)->screen_get_string(definition->string_handle, buffer);
		color = definition->color;
		font = definition->font;
		// The debug display uses the button's position in the first pane.
		pane = screen->get_first_pane();
		if (pane && button->button_index >= 0 && button->button_index < pane->button_count)
		{
			button->definition_index = button->button_index;
		}
	}
	button->text.setup(buffer, font, &color, (short)text_flags, NONE, justification, NONE);
}

/* Returns the intro delay, or zero if the button has no definition. */
// @retail 0x2540d3
long c_menu_push_button::get_intro_delay()
{
	s_button_block *definition = widget_button_get_definition(this);

	return definition ? definition->intro_delay : 0;
}

// Colors the text by focus and updates the button's children. While the button or a child has focus, the
// text uses the title color, defaulting to red. Otherwise it uses the button's own color, defaulting to white.
// @retail 0x253e24
void c_menu_push_button::update_tree()
{
	color3f color;

	if (has_focus_in_subtree())
	{
		s_ui_globals_definition *globals = ui_definition_get();

		if (globals)
		{
			color = globals->title_color.rgb;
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
	c_ui_widget::update_tree();
}

// Handles button presses and focus movement and returns true if the button or a parent handles the event.
// A or Start presses the button. Up and left move to the previous sibling that can take focus.
// Down and right move to the next. Movement wraps at either end.
// Blocked directions and other events go to the parent.
// @retail 0x2540e8
bool c_menu_push_button::handle_event(s_widget_event *event)
{
	long sound;

	if (event->type == _widget_event_button && (event->param == _gamepad_button_a || event->param == _gamepad_button_start))
	{
		delegate_broadcast_widget_activation(&handlers, (s_widget_event **)&event, (long *)&button_index);
		sound = _ui_sound_choose;
	}
	// Both axes follow the same order among siblings.
	else if (event->type == _widget_event_down)
	{
		if (navigation_block_flags & k_button_blocks_up_and_down_flag)
		{
			goto not_handled;
		}
		focus_next_sibling();
		sound = _ui_sound_move_focus;
	}
	else if (event->type == _widget_event_up)
	{
		if (navigation_block_flags & k_button_blocks_up_and_down_flag)
		{
			goto not_handled;
		}
		focus_previous_sibling();
		sound = _ui_sound_move_focus;
	}
	else if (event->type == _widget_event_right)
	{
		if (navigation_block_flags & k_button_blocks_left_and_right_flag)
		{
			goto not_handled;
		}
		focus_next_sibling();
		sound = _ui_sound_move_focus;
	}
	else if (event->type == _widget_event_left)
	{
		if (navigation_block_flags & k_button_blocks_left_and_right_flag)
		{
			goto not_handled;
		}
		focus_previous_sibling();
		ui_play_sound(_ui_sound_move_focus);
		return true;
	}
	else
	{
	not_handled:
		return c_ui_widget::handle_event(event);
	}
	ui_play_sound(sound);
	return true;
}

// Returns the index of the bitmap to draw: the second, if there is one, while the button or a child has focus,
// and otherwise the first.
// @retail 0x254173
long c_menu_push_button::get_image_frame()
{
	s_button_block *definition = widget_button_get_definition(this);

	if (definition && definition->bitmap_tag_index != NONE)
	{
		s_bitmap_tag *bitmaps = g_tag_instances[definition->bitmap_tag_index & k_tag_index_mask].bitmap;
		long count = bitmaps->bitmap_count;

		if (has_focus_in_subtree() && count > 1)
		{
			return 1;
		}
	}
	return 0;
}

/* Sets the widget's text when the font cache has the characters ready. Until then the old text stays.
   If the font itself is unavailable, the readiness check succeeds without checking the glyph cache. */
// @retail 0x253af2
void widget_text_set_cached_string(c_ui_widget *widget, word *string)
{
	if (text_string_is_ready(string, widget->widget_get_text_buffer()->font))
	{
		widget->widget_get_text_buffer()->set_text(string);
	}
}

/* Returns the text's definition from the current pane, or NULL if the pane or the entry is missing. Buttons
   always use the first pane. */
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

/* Sets the label's text from the string handle in the selected entry of the screen's value block.
   A missing entry or a handle of NONE leaves the label unchanged. */
// @retail 0x253c3a
void widget_text_show_block_string(long block_index, long string_index, c_label_widget_base *widget)
{
	c_ui_screen *screen = widget->get_screen();

	if (screen)
	{
		s_screen_definition *definition = screen_get_definition(screen);

		if (definition && block_index >= 0 && block_index < definition->value_block_count)
		{
			s_screen_value_block *block = &definition->value_blocks[block_index];

			if (block && string_index >= 0 && string_index < block->count)
			{
				long *value = &block->values[string_index];

				if (value)
				{
					widget->widget_text_set_from_screen(*value);
				}
			}
		}
	}
}
