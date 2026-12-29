// @flags /O2 /arch:SSE /Gr
/* A shader pass can take colors and directions from the camera, fog, lights, the current object
   or a HUD widget. Biped transparency repeats one value across all three components.
   shader_external_vector_get reads one of these inputs. shader_inputs_refresh in shader_pass_parameters.cpp
   calls it for each vector that the pass uses and that is out of date. */

#include "view_context_storage.h"
#include "interface_draw_inputs.h"
#include "render_pass_states.h"
#include "base_definitions.h"
#include "frame_storage.h"
#include "real_math_types.h"
#include "shader_external_vector.h"
#include "globals.h"
#include "shader_input_state.h"
#include "color_conversion.h"
#include "render_lights_shadows_sky.h"

/* The keys of the vectors, as in g_shader_input_dependency_table (shader_pass_parameters.cpp). The table has more keys
   than shader_external_vector_get handles. */
enum e_shader_external_vector
{
	_shader_vector_camera_forward = 0,
	_shader_vector_tint_0 = 3,
	_shader_vector_tint_1 = 4,
	_shader_vector_projected_primary_color = 5,
	_shader_vector_projected_secondary_color = 6,
	_shader_vector_primary_direction = 14,
	_shader_vector_primary_color = 15,
	_shader_vector_secondary_direction = 16,
	_shader_vector_secondary_color = 17,
	_shader_vector_first_layer_color = 18,
	_shader_vector_plane_color = 19,
	_shader_vector_tint_2 = 21,
	_shader_vector_tint_3 = 22,
	_shader_vector_scaled_primary_color = 23,
	_shader_vector_boosted_ambient_color = 24,
	_shader_vector_fog_first_layer = 25,
	_shader_vector_fog_first_layer_scaled = 26,
	_shader_vector_fog_second_layer = 27,
	_shader_vector_fog_second_layer_scaled = 28,
	_shader_vector_fog_third_layer = 29,
	_shader_vector_fog_third_layer_scaled = 30,
	_shader_vector_fog_plane = 31,
	_shader_vector_fog_plane_scaled = 32,
	_shader_vector_marker_color = 33,
	_shader_vector_secondary_marker_color = 34,
	_shader_vector_half_scaled_primary_color = 35,
	_shader_vector_primary_bitmap_color = 36,
	_shader_vector_secondary_bitmap_color = 37,
	_shader_vector_tertiary_bitmap_color = 38,
	_shader_vector_unknown_hud_input = 39,
	_shader_vector_biped_transparency = 40,
	_shader_vector_fog_sheet_direction = 41
};

s_shader_input_context *g_shader_input_context;
s_default_color_view *g_color_argb_black = (s_default_color_view *)&g_color_opaque_black;

// Limits a color component to the range 0 to 1.
inline PRIVATE real pin_unit(real component)
{
	if (component < 0.0f)
	{
		component = 0.0f;
	}
	else if (component > 1.0f)
	{
		component = 1.0f;
	}
	return component;
}

// Writes the three components of a shader input. The selector must be a key handled by this function.
// g_shader_input_context supplies the tints and object lighting. The HUD can supply a context of its own.
// Missing tints default to white. Without a context, the object's lighting vectors default to zero.
// Biped transparency needs a context.
// @retail 0x33980
void shader_external_vector_get(long selector, vector3f *out)
{
	switch (selector)
	{
	case _shader_vector_camera_forward:
		out->i = g_frame_storage.camera.forward.i;
		out->j = g_frame_storage.camera.forward.j;
		out->k = g_frame_storage.camera.forward.k;
		break;

	// The four tint slots have two pairs of selector numbers.
	case _shader_vector_tint_0:
	case _shader_vector_tint_1:
	case _shader_vector_tint_2:
	case _shader_vector_tint_3:
	{
		long index;
		switch (selector)
		{
		case _shader_vector_tint_0:
			index = 0;
			break;
		case _shader_vector_tint_1:
			index = 1;
			break;
		case _shader_vector_tint_2:
			index = 2;
			break;
		case _shader_vector_tint_3:
			index = 3;
			break;
		default:
			__assume(0);
		}
		s_shader_input_context *context = g_shader_input_context;
		if (context && index >= 0 && index < context->tint_count)
			unpack_color3f(context->tints[index], (color3f *)out);
		else
			out->xyz = *g_color_rgb_white;
		break;
	}

	// The projected light's three consecutive color components form one vector per color.
	case _shader_vector_projected_primary_color:
		copy_vector(out, (vector3f *)&g_shader_input_state.projection.primary_red);
		break;
	case _shader_vector_projected_secondary_color:
		copy_vector(out, (vector3f *)&g_shader_input_state.projection.secondary_red);
		break;

	// Objects without a lighting context contribute no light.
	case _shader_vector_primary_direction:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector :
			&g_shader_input_context->lighting.primary_direction;
		copy_vector(out, vector);
		break;
	}
	case _shader_vector_primary_color:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector :
			&g_shader_input_context->lighting.primary_color_vector;
		copy_vector(out, vector);
		break;
	}
	case _shader_vector_secondary_direction:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector :
			&g_shader_input_context->lighting.secondary_direction;
		copy_vector(out, vector);
		break;
	}
	case _shader_vector_secondary_color:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector :
			&g_shader_input_context->lighting.secondary_color_vector;
		copy_vector(out, vector);
		break;
	}

	// These two inputs repeat the unscaled fog colors below.
	case _shader_vector_first_layer_color:
		copy_vector(out, &g_frame_storage.first_layer_color);
		break;
	case _shader_vector_plane_color:
		copy_vector(out, &g_frame_storage.plane_color);
		break;

	// This input and the next two scale a light color of the object by a setting of the material's shader.
	// The result is limited to the range 0 to 1. The scale is read again after each channel store.
	case _shader_vector_scaled_primary_color:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector :
			&g_shader_input_context->lighting.primary_color_vector;
		*out = *vector;
		out->i = pin_unit(out->i * g_shader_input_state.primary_light_scale);
		out->j = pin_unit(out->j * g_shader_input_state.primary_light_scale);
		out->k = pin_unit(out->k * g_shader_input_state.primary_light_scale);
		break;
	}
	case _shader_vector_half_scaled_primary_color:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector :
			&g_shader_input_context->lighting.primary_color_vector;
		*out = *vector;
		out->i = pin_unit(out->i * g_shader_input_state.primary_light_scale * 0.5f);
		out->j = pin_unit(out->j * g_shader_input_state.primary_light_scale * 0.5f);
		out->k = pin_unit(out->k * g_shader_input_state.primary_light_scale * 0.5f);
		break;
	}
	case _shader_vector_boosted_ambient_color:
	{
		vector3f *vector = !g_shader_input_context ? &g_color_argb_black->vector :
			&g_shader_input_context->lighting.ambient_color_vector;
		*out = *vector;
		out->i = pin_unit((g_shader_input_state.ambient_light_boost + 1.0f) * out->i);
		out->j = pin_unit((g_shader_input_state.ambient_light_boost + 1.0f) * out->j);
		out->k = pin_unit((g_shader_input_state.ambient_light_boost + 1.0f) * out->k);
		break;
	}

	// Each fog color also has an input weighted by the amount of fog.
	case _shader_vector_fog_first_layer:
		copy_vector(out, &g_frame_storage.first_layer_color);
		break;
	case _shader_vector_fog_first_layer_scaled:
		out->i = g_frame_storage.first_layer_amount * g_frame_storage.first_layer_color.i;
		out->j = g_frame_storage.first_layer_amount * g_frame_storage.first_layer_color.j;
		out->k = g_frame_storage.first_layer_amount * g_frame_storage.first_layer_color.k;
		break;
	case _shader_vector_fog_second_layer:
		copy_vector(out, &g_frame_storage.second_layer_color);
		break;
	case _shader_vector_fog_second_layer_scaled:
		out->i = g_frame_storage.second_layer_amount * g_frame_storage.second_layer_color.i;
		out->j = g_frame_storage.second_layer_amount * g_frame_storage.second_layer_color.j;
		out->k = g_frame_storage.second_layer_amount * g_frame_storage.second_layer_color.k;
		break;
	case _shader_vector_fog_third_layer:
		copy_vector(out, &g_frame_storage.third_layer_color);
		break;
	case _shader_vector_fog_third_layer_scaled:
		out->i = g_frame_storage.third_layer_amount * g_frame_storage.third_layer_color.i;
		out->j = g_frame_storage.third_layer_amount * g_frame_storage.third_layer_color.j;
		out->k = g_frame_storage.third_layer_amount * g_frame_storage.third_layer_color.k;
		break;
	case _shader_vector_fog_plane:
		copy_vector(out, &g_frame_storage.plane_color);
		break;
	case _shader_vector_fog_plane_scaled:
		out->i = g_frame_storage.plane_amount * g_frame_storage.plane_color.i;
		out->j = g_frame_storage.plane_amount * g_frame_storage.plane_color.j;
		out->k = g_frame_storage.plane_amount * g_frame_storage.plane_color.k;
		break;

	// HUD widgets supply their own marker and bitmap colors.
	// The red, green and blue components occupy the three coordinates of a vector.
	case _shader_vector_marker_color:
		copy_vector(out, (vector3f *)&g_interface_draw_inputs.marker_color);
		break;
	case _shader_vector_secondary_marker_color:
		copy_vector(out, (vector3f *)&g_interface_draw_inputs.secondary_marker_color);
		break;
	case _shader_vector_primary_bitmap_color:
		copy_vector(out, (vector3f *)&g_interface_draw_inputs.primary_bitmap_color);
		break;
	case _shader_vector_secondary_bitmap_color:
		copy_vector(out, (vector3f *)&g_interface_draw_inputs.secondary_bitmap_color);
		break;
	case _shader_vector_tertiary_bitmap_color:
		copy_vector(out, (vector3f *)&g_interface_draw_inputs.tertiary_bitmap_color);
		break;
	case _shader_vector_unknown_hud_input:
		copy_vector(out, &g_interface_draw_inputs.shader_vector_39);
		break;

	case _shader_vector_biped_transparency:
	{
		// Scalar input 37 supplies the same camouflage strength, from the first biped up the parent chain.
		real transparency = object_get_biped_transparency(g_shader_input_context->object_index);
		out->i = transparency;
		out->j = transparency;
		out->k = transparency;
		break;
	}

	/* The reversed view direction, divided by the range from the start to the end distance of the fog sheets.
	   Fog sheets are textures that drift over the view.
	   The fog sheet uses this direction and the offset from scalar input 39.
	   Both are zero unless the sheet has a positive distance range. */
	case _shader_vector_fog_sheet_direction:
		if (g_render_view_storage.view_context.sheets_tag_index != NONE &&
			g_render_view_storage.view_context.sheet_end_distance > g_render_view_storage.view_context.sheet_start_distance)
		{
			real inverse_range = 1.0f / (g_render_view_storage.view_context.sheet_end_distance -
				g_render_view_storage.view_context.sheet_start_distance);
			out->i = 0.0f - g_render_view_storage.camera.forward.i * inverse_range;
			out->j = 0.0f - g_render_view_storage.camera.forward.j * inverse_range;
			out->k = 0.0f - g_render_view_storage.camera.forward.k * inverse_range;
		}
		else
			*out = g_color_argb_black->vector;
		break;
	default:
		__assume(0);
	}
}
