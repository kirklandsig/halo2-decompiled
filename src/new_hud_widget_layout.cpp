// @flags /O1 /arch:SSE /Gr
/* Prepares HUD widgets for drawing: the text of a text widget and its font, and the rotation, offset and
   scale that a widget's functions give it. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector2f_products.h"
#include "globals.h"
#include <math.h>
#include <stddef.h>

// Maps a HUD text font selector to the drawing font index or returns -1 for an unknown selector.
// @retail 0x22a85b
long new_hud_font_from_selector(
	char type)
{
	long result = NONE;

	switch (type)
	{
	case 0:
		result = 6;
		break;
	case 1:
		result = 8;
		break;
	}
	return result;
}

struct s_shader_player_values
{
	byte unknown00[0x30];
	color4f color;
	byte unknown40[0x40];
};

typedef char check_widget_color_offset[offsetof(s_shader_player_values, color) == 0x30 ? 1 : -1];
typedef char check_widget_interface_view_size[sizeof(s_shader_player_values) == 0x80 ? 1 : -1];

extern s_shader_player_values g_interface_draw_inputs;

struct s_text_widget
{
	byte unknown00[0x1c];
	word mode;
	word flags;
	byte unknown20[4];
	long font_tag;
	long text;
	byte unknown2c[4];
	char fonts[3];
};

struct s_text_widget_state
{
	byte unknown00[0x224];
	bool has_player;
	byte unknown225[3];
	long player_index;
};

long new_hud_get_layout_size(long mode);
real __stdcall new_hud_function_evaluate(long context, long name);
word *unicode_string_format(word *buffer, word const *format, ...);
void hud_get_message_text(long string_handle, word *buffer);
byte *record_pool_lookup(s_record_pool *data, long datum_index);
void parse_text(word *string);

// Formats the text of a widget and selects its font for the current layout size. Flag 1 shows the value of a
// HUD function as a number, kept to exactly two digits by flag 2 or three by flag 4. Flag 8 shows the name of
// the player who talks. Without either flag the text is a HUD message.
// @retail 0x22a871
void new_hud_prepare_widget_text(s_text_widget const *widget, s_text_widget_state const *state,
	color4f const *color, word *text, long *font)
{
	if (widget->text && widget->font_tag != NONE)
	{
		long mode = new_hud_get_layout_size(widget->mode);
		g_interface_draw_inputs.color = *color;
		if (widget->flags & 1)
		{
			long value = (long)new_hud_function_evaluate(NONE, widget->text);
			if (widget->flags & 2)
			{
				value = value < 0 ? 0 : value > 99 ? 99 : value;
				if (value < 10)
					unicode_string_format(text, (word const *)L"0%d", value);
				else
					unicode_string_format(text, (word const *)L"%d", value);
			}
			else if (widget->flags & 4)
			{
				value = value < 0 ? 0 : value > 999 ? 999 : value;
				if (value < 10)
					unicode_string_format(text, (word const *)L"00%d", value);
				else if (value < 100)
					unicode_string_format(text, (word const *)L"0%d", value);
				else
					unicode_string_format(text, (word const *)L"%d", value);
			}
			else
				unicode_string_format(text, (word const *)L"%d", value);
		}
		else if (widget->flags & 8)
		{
			long player_index = state->player_index;
			if (state->has_player && player_index != NONE)
			{
				byte *player = record_pool_lookup(g_player_records, player_index);
				if (player)
					unicode_string_format(text, (word const *)L"%s", player + 0x44);
				else
					unicode_string_format(text, (word const *)L"");
			}
			else
				unicode_string_format(text, (word const *)L"");
		}
		else
		{
			hud_get_message_text(widget->text, text);
			parse_text(text);
		}
		*font = NONE;
		switch (mode)
		{
		case 0: *font = new_hud_font_from_selector(widget->fonts[0]); break;
		case 1: *font = new_hud_font_from_selector(widget->fonts[1]); break;
		case 2: *font = new_hud_font_from_selector(widget->fonts[2]); break;
		}
	}
}

bool text_string_is_ready(word const *string, long font);

// Requests the characters of a text widget and reports whether all are ready. It asks for them in the font
// that is set at the time, not in the one selected for the widget.
// @retail 0x22a9bc
bool new_hud_text_is_ready(s_text_widget const *widget, long unused,
	s_text_widget_state const *state, color4f const *color)
{
	/* Written this way to match the original's code. */
	long const *unused_reference = &unused;
	(void)unused_reference;
	bool result = true;
	if (widget->text && widget->font_tag != NONE)
	{
		word text[256];
		long font;
		text[0] = 0;
		new_hud_prepare_widget_text(widget, state, color, text, &font);
		if (!text_string_is_ready(text, g_text_draw_state.font))
			result = false;
	}
	return result;
}

struct s_tag_data
{
	long size;
	byte *address;
};

struct s_widget_transform_function
{
	long name;
	byte unknown04[8];
	s_tag_data function;
};

struct s_widget_transform
{
	dword flags;
	s_widget_transform_function scale_x;
	s_widget_transform_function scale_y;
	s_widget_transform_function rotation;
	s_widget_transform_function offset_x;
	s_widget_transform_function offset_y;
};

struct s_widget_transform_block
{
	long count;
	s_widget_transform *address;
};

typedef char check_widget_transform_size[sizeof(s_widget_transform_function) == 0x14 ? 1 : -1];
typedef char check_widget_rotation_offset[offsetof(s_widget_transform, rotation) == 0x2c ? 1 : -1];
typedef char check_widget_font_offset[offsetof(s_text_widget, fonts) == 0x30 ? 1 : -1];

real tag_function_evaluate_fraction(void const *function, real input, real range);
real tag_function_scale_to_bounds(s_tag_data const *function, real value);

static __forceinline real widget_transform_value(s_widget_transform_function const *transform)
{
	real input = new_hud_function_evaluate(NONE, transform->name);
	return tag_function_scale_to_bounds(&transform->function, tag_function_evaluate_fraction(&transform->function, input, 1.0f));
}

static __forceinline void offset_widget_position(point2f *position, point2f const *axis, real distance)
{
	real x = axis->x * distance;
	real y = axis->y * distance;
	position->x += x;
	position->y += y;
}

// Evaluates the widget's functions to rotate its axes (flag 2), offset its position along the rotated axes
// (flag 4) and scale the axes (flag 1).
// @retail 0x22bcaf
void new_hud_apply_widget_transform(s_widget_transform_block const *block, point2f *position,
	point2f *axis_x, point2f *axis_y)
{
	if (block->count)
	{
		s_widget_transform *transform = block->address;
		if (transform->flags & 2)
		{
			real angle = widget_transform_value(&transform->rotation);
			real sine = (real)sin(angle);
			real cosine = (real)cos(angle);
			rotate2d(axis_x, sine, cosine);
			rotate2d(axis_y, sine, cosine);
		}
		if (transform->flags & 4)
		{
			real x = widget_transform_value(&transform->offset_x);
			real y = widget_transform_value(&transform->offset_y);
			offset_widget_position(position, axis_x, x);
			offset_widget_position(position, axis_y, y);
		}
		if (transform->flags & 1)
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
