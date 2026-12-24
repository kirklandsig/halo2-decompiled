// @flags /O2 /arch:SSE /Gr
#include "view_context_storage.h"
/* SHADER_EXTERNAL_VECTOR.CPP: vector getters */

#include "base_definitions.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "real_math_types.h"
#include "shader_external_vector.h"
#include "globals.h"
#include "normalize3d.h"
#include "reset_storage.h"

struct s_default_color_view
{
	dword unknown0;
	vector3f vector;
};

/* two vectors of the view result block g_light_projection_constants (include/reset_storage.h), which
   light_begin_rendering passes to 0x497a0 to fill: its reals 24 to 26 and 28 to 30 (0x4859dc and 0x4859ec,
   verified at 0x33a0d and 0x33a27, inside g_light_projection_constants's 36) */
s_shader_external_vectors *g_shader_input_context;
s_default_color_view *g_color_argb_black = (s_default_color_view *)&g_color_opaque_black;

inline PRIVATE real pin_unit(real value)
{
	if (value < 0.0f)
	{
		value = 0.0f;
	}
	else if (value > 1.0f)
	{
		value = 1.0f;
	}
	return value;
}

color3f *unpack_color3f(dword pixel, color3f *color);
real object_get_biped_transparency(long selector);

struct s_shader_player_values
{
	byte widget_inputs[0x70];
	real user_values[4];
};
extern s_shader_player_values g_interface_draw_inputs;

// Gives a color or vector shader input by its number: light, fog, object lighting, object or player colors.
// @retail 0x33980
void shader_external_vector_get(long selector, vector3f *out)
{
	switch (selector)
	{
	case 0:
		out->i = g_frame_storage.camera.forward.i;
		out->j = g_frame_storage.camera.forward.j;
		out->k = g_frame_storage.camera.forward.k;
		break;
	case 3:
	case 4:
	case 21:
	case 22:
	{
		long index;
		switch (selector)
		{
		case 3: index = 0; break;
		case 4: index = 1; break;
		case 21: index = 2; break;
		case 22: index = 3; break;
		default: __assume(0);
		}
		byte *view = (byte *)g_shader_input_context;
		if (view && index >= 0 && index < view[0x74])
			unpack_color3f(((dword *)(view + 0x64))[index], (color3f *)out);
		else *out = (*(vector3f *)g_color_rgb_white);
		break;
	}
	case 5:
		copy_vector(out, &(*(vector3f *)&g_reset_storage.projection_constants[24]));
		break;
	case 6:
		copy_vector(out, &(*(vector3f *)&g_reset_storage.projection_constants[28]));
		break;
	case 14:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector : &g_shader_input_context->primary_direction;
		copy_vector(out, vector);
		break;
	}
	case 15:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector : &g_shader_input_context->primary_color;
		copy_vector(out, vector);
		break;
	}
	case 16:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector : &g_shader_input_context->secondary_direction;
		copy_vector(out, vector);
		break;
	}
	case 17:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector : &g_shader_input_context->secondary_color;
		copy_vector(out, vector);
		break;
	}
	case 18:
		copy_vector(out, &g_frame_storage.first_layer_color);
		break;
	case 19:
		copy_vector(out, &g_frame_storage.plane_color);
		break;
	case 23:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector : &g_shader_input_context->primary_color;
		*out = *vector;
		/* the scale is a member of the reset storage aggregate: it is read again after every store through out */
		out->i = pin_unit(out->i * g_reset_storage.primary_light_scale);
		out->j = pin_unit(out->j * g_reset_storage.primary_light_scale);
		out->k = pin_unit(out->k * g_reset_storage.primary_light_scale);
		break;
	}
	case 35:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector : &g_shader_input_context->primary_color;
		*out = *vector;
		/* the scale is a member of the reset storage aggregate: it is read again after every store through out */
		out->i = pin_unit(out->i * g_reset_storage.primary_light_scale * 0.5f);
		out->j = pin_unit(out->j * g_reset_storage.primary_light_scale * 0.5f);
		out->k = pin_unit(out->k * g_reset_storage.primary_light_scale * 0.5f);
		break;
	}
	case 24:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector : &g_shader_input_context->ambient_color;
		*out = *vector;
		/* the scale is a member of the reset storage aggregate: it is read again after every store through out */
		out->i = pin_unit((g_reset_storage.ambient_light_boost + 1.0f) * out->i);
		out->j = pin_unit((g_reset_storage.ambient_light_boost + 1.0f) * out->j);
		out->k = pin_unit((g_reset_storage.ambient_light_boost + 1.0f) * out->k);
		break;
	}
	case 25:
		copy_vector(out, &g_frame_storage.first_layer_color);
		break;
	case 26:
		out->i = g_frame_storage.first_layer_amount * g_frame_storage.first_layer_color.i;
		out->j = g_frame_storage.first_layer_amount * g_frame_storage.first_layer_color.j;
		out->k = g_frame_storage.first_layer_amount * g_frame_storage.first_layer_color.k;
		break;
	case 27:
		copy_vector(out, &g_frame_storage.second_layer_color);
		break;
	case 28:
		out->i = g_frame_storage.second_layer_amount * g_frame_storage.second_layer_color.i;
		out->j = g_frame_storage.second_layer_amount * g_frame_storage.second_layer_color.j;
		out->k = g_frame_storage.second_layer_amount * g_frame_storage.second_layer_color.k;
		break;
	case 29:
		copy_vector(out, &g_frame_storage.third_layer_color);
		break;
	case 30:
		out->i = g_frame_storage.third_layer_amount * g_frame_storage.third_layer_color.i;
		out->j = g_frame_storage.third_layer_amount * g_frame_storage.third_layer_color.j;
		out->k = g_frame_storage.third_layer_amount * g_frame_storage.third_layer_color.k;
		break;
	case 31:
		copy_vector(out, &g_frame_storage.plane_color);
		break;
	case 32:
		out->i = g_frame_storage.plane_amount * g_frame_storage.plane_color.i;
		out->j = g_frame_storage.plane_amount * g_frame_storage.plane_color.j;
		out->k = g_frame_storage.plane_amount * g_frame_storage.plane_color.k;
		break;
	case 33: copy_vector(out, (vector3f *)(g_interface_draw_inputs.widget_inputs + 0x00)); break;
	case 34: copy_vector(out, (vector3f *)(g_interface_draw_inputs.widget_inputs + 0x0c)); break;
	case 36: copy_vector(out, (vector3f *)(g_interface_draw_inputs.widget_inputs + 0x40)); break;
	case 37: copy_vector(out, (vector3f *)(g_interface_draw_inputs.widget_inputs + 0x4c)); break;
	case 38: copy_vector(out, (vector3f *)(g_interface_draw_inputs.widget_inputs + 0x58)); break;
	case 39: copy_vector(out, (vector3f *)(g_interface_draw_inputs.widget_inputs + 0x64)); break;
	case 40:
	{
		real value = object_get_biped_transparency(*(long *)g_shader_input_context);
		out->i = value;
		out->j = value;
		out->k = value;
		break;
	}
	case 41:
		if (g_render_view_storage.view_context.fog_sheet_index != NONE && g_render_view_storage.view_context.sheet_end_distance > g_render_view_storage.view_context.sheet_start_distance)
		{
			real inverse = 1.0f / (g_render_view_storage.view_context.sheet_end_distance - g_render_view_storage.view_context.sheet_start_distance);
			out->i = 0.0f - g_render_view_storage.camera.forward.i * inverse;
			out->j = 0.0f - g_render_view_storage.camera.forward.j * inverse;
			out->k = 0.0f - g_render_view_storage.camera.forward.k * inverse;
		}
		else *out = g_color_argb_black->vector;
		break;
	default: __assume(0);
	}
}
