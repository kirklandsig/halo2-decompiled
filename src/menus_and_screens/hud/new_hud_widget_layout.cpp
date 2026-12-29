// @flags /O1 /arch:SSE /Gr
/* Prepares HUD widgets for drawing: the text of a text widget and its font, and the rotation, offset and
   scale that a widget's functions give it. */

#include "hud_status.h"
#include "hud_widgets.h"
#include "base_definitions.h"
#include "tag_data.h"
#include "interface_draw_inputs.h"
#include "real_math_types.h"
#include "vector2f_products.h"
#include "globals.h"
#include "player_datum.h"
#include <math.h>
#include "layout_checks.h"
#include "new_hud_widget_layout.h"
#include "new_hud_state_and_layouts.h"
#include "user_interface_hud_functions.h"
#include "unicode_string_format.h"
#include "record_pool.h"
#include "user_interface_text_parser.h"
#include "text_layout.h"
#include "tag_function.h"

/* The two fonts that a text widget can select, as slots of g_font_index_table. text_set_style takes the same
   numbers. First and second are the order in which the widget's tag numbers them. Slot 6 is also the font of the
   HUD's messages outside split screen (k_hud_message_font in hud_message_display.cpp). */
enum
{
	k_hud_first_font = 6,
	k_hud_second_font = 8,

	/* how a text widget's tag names them */
	_hud_font_selector_first = 0,
	_hud_font_selector_second = 1,

	/* the largest numbers that a widget of two or three digits shows */
	k_hud_two_digit_limit = 99,
	k_hud_three_digit_limit = 999
};

// Gives the font for a selector of a text widget, or NONE for a selector that is not known.
// @retail 0x22a85b
long new_hud_font_from_selector(char selector)
{
	long result = NONE;

	switch (selector)
	{
	case _hud_font_selector_first:
		result = k_hud_first_font;
		break;
	case _hud_font_selector_second:
		result = k_hud_second_font;
		break;
	}
	return result;
}

// Writes what a text widget shows and gives the font for the current layout size. The widget's flags choose a
// number or the name of a player heard over voice chat. Without either flag it shows a HUD message.
// For a number, widget->text names the value to read. Numbers can be clamped and padded to two or three digits.
// The name is that of status->recent_talker. hud_player_status_build gets it from voice_get_recent_talker, which
// selects the shortest qualifying run of speech still audible to this player.
// @retail 0x22a871
void new_hud_prepare_widget_text(s_text_widget const *widget, s_hud_player_status const *status,
	color4f const *widget_inputs, word *text, long *font)
{
	if (widget->text && widget->shader_tag_index != NONE)
	{
		long layout_size = new_hud_get_layout_size(widget->anchor);
		// HUD functions read these four numbers by name through the shared draw inputs.
		g_interface_draw_inputs.packed_widget_inputs = *widget_inputs;
		if (widget->flags & k_hud_text_shows_number_flag)
		{
			long value = (long)new_hud_function_evaluate(NONE, widget->text);
			// Leading zeros fill any spare digits.
			if (widget->flags & k_hud_text_two_digits_flag)
			{
				value = value < 0 ? 0 : value > k_hud_two_digit_limit ? k_hud_two_digit_limit : value;
				if (value < 10)
				{
					unicode_string_format(text, (word const *)L"0%d", value);
				}
				else
				{
					unicode_string_format(text, (word const *)L"%d", value);
				}
			}
			else if (widget->flags & k_hud_text_three_digits_flag)
			{
				value = value < 0 ? 0 : value > k_hud_three_digit_limit ? k_hud_three_digit_limit : value;
				if (value < 10)
				{
					unicode_string_format(text, (word const *)L"00%d", value);
				}
				else if (value < 100)
				{
					unicode_string_format(text, (word const *)L"0%d", value);
				}
				else
				{
					unicode_string_format(text, (word const *)L"%d", value);
				}
			}
			else
			{
				unicode_string_format(text, (word const *)L"%d", value);
			}
		}
		else if (widget->flags & k_hud_text_shows_talker_flag)
		{
			// The name disappears when the talker's player record is gone.
			long player_index = status->recent_talker;
			if (status->has_talker_bool && player_index != NONE)
			{
				byte *player = record_pool_lookup(g_player_records, player_index);
				if (player)
				{
					unicode_string_format(text, (word const *)L"%s", ((s_player_datum const *)player)->name);
				}
				else
				{
					unicode_string_format(text, (word const *)L"");
				}
			}
			else
			{
				unicode_string_format(text, (word const *)L"");
			}
		}
		else
		{
			// The HUD fills in placeholders in the message.
			hud_get_message_text(widget->text, text);
			parse_text(text);
		}
		*font = NONE;
		switch (layout_size)
		{
		case _hud_layout_full_screen:
			*font = new_hud_font_from_selector(widget->fonts[_hud_layout_full_screen]);
			break;
		case _hud_layout_half_screen:
			*font = new_hud_font_from_selector(widget->fonts[_hud_layout_half_screen]);
			break;
		case _hud_layout_quarter_screen:
			*font = new_hud_font_from_selector(widget->fonts[_hud_layout_quarter_screen]);
			break;
		}
	}
}

// Requests the characters of a text widget and reports whether all are ready. It asks for them in the font
// that is set at the time, not in the one selected for the widget. An unavailable font gives true.
// @retail 0x22a9bc
bool new_hud_text_is_ready(s_text_widget const *widget, long unused_user_index,
	s_hud_player_status const *status, color4f const *widget_inputs)
{
	/* The original keeps this parameter on the stack; taking the address does that here. */
	long const *unused_reference = &unused_user_index;
	(void)unused_reference;
	bool result = true;
	if (widget->text && widget->shader_tag_index != NONE)
	{
		word text[k_hud_message_text_length];
		long font;
		text[0] = 0;
		new_hud_prepare_widget_text(widget, status, widget_inputs, text, &font);
		if (!text_string_is_ready(text, g_text_draw_state.font))
			result = false;
	}
	return result;
}

/* One step of a transform. name selects the HUD value that goes into the curve in function. */
struct s_widget_transform_function
{
	long name;
	byte unknown04[8];
	s_tag_data function;
};

/* The functions that move a widget. */
struct s_widget_transform
{
	dword flags; /* e_hud_transform_flags: which of the functions apply */
	s_widget_transform_function scale_x;
	s_widget_transform_function scale_y;
	s_widget_transform_function rotation;
	s_widget_transform_function offset_x;
	s_widget_transform_function offset_y;
};

CHECK_SIZE(s_widget_transform_function, 0x14);
CHECK_OFFSET(s_widget_transform, rotation, 0x2c);

/* Evaluates one function of a transform: an angle in radians, a distance in pixels or a scale.
   The 1.0f selects the second range of a curve that has two. */
static __forceinline real widget_transform_value(s_widget_transform_function const *transform)
{
	real input = new_hud_function_evaluate(NONE, transform->name);
	return tag_function_scale_to_bounds(&transform->function,
		tag_function_evaluate_fraction(&transform->function, input, 1.0f));
}

// Moves a position along an axis by a distance in pixels.
static __forceinline void offset_widget_position(point2f *position, point2f const *axis, real distance)
{
	real x = axis->x * distance;
	real y = axis->y * distance;
	position->x += x;
	position->y += y;
}

// Evaluates the widget's functions to rotate its axes, move its position along the rotated axes and scale
// them. Each step has a flag of its own. A widget without a transform keeps all three as they are.
// @retail 0x22bcaf
void new_hud_apply_widget_transform(s_widget_transform_block const *block, point2f *position,
	point2f *axis_x, point2f *axis_y)
{
	if (block->count)
	{
		s_widget_transform *transform = block->address;
		if (transform->flags & k_hud_transform_rotation_flag)
		{
			real angle = widget_transform_value(&transform->rotation);
			real sine = (real)sin(angle);
			real cosine = (real)cos(angle);
			rotate2d(axis_x, sine, cosine);
			rotate2d(axis_y, sine, cosine);
		}
		if (transform->flags & k_hud_transform_offset_flag)
		{
			real x = widget_transform_value(&transform->offset_x);
			real y = widget_transform_value(&transform->offset_y);
			offset_widget_position(position, axis_x, x);
			offset_widget_position(position, axis_y, y);
		}
		if (transform->flags & k_hud_transform_scale_flag)
		{
			real x = widget_transform_value(&transform->scale_x);
			real y = widget_transform_value(&transform->scale_y);
			axis_x->x *= x;
			axis_x->y *= x;
			axis_y->x *= y;
			axis_y->y *= y;
		}
	}
}
