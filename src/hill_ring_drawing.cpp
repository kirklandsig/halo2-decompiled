// @flags /O2 /arch:SSE /Gr
/* Draw the band around a hill or bomb site. Its texture scrolls with game time.
   The band fades with distance from the camera. */

#include "tag_groups.h"
#include "tag_links.h"
#include "base_definitions.h"
#include "render_globals_definition.h"
#include "globals.h"
#include "real_math_types.h"
#include "hill_ring_drawing.h"
#include "shader_pass_parameters.h"
#include "render_device.h"
#include <xtl.h>
#include <math.h>
#include "material_surface_passes.h"
#include "geometry_materials.h"
#include "shader_cache.h"
#include "shader_pass_records.h"
#include "vertex_inputs.h"
#include "particle_tag_interface.h"
#include "render_view_storage.h"
#include "effects.h"

#define k_ring_radius_inset 0.0001f
#define k_ring_fade_width_scale 2.0f
#define k_ring_texture_aspect 1.2f

// The ring sends its vertices one at a time. The first value is its layout in g_vertex_stream_descriptor_table.
// The two registers take the position and the color of a vertex. The texture coordinates have no fixed register,
// so hill_ring_draw looks for it in the inputs of the vertex program.
enum
{
	_ring_vertex_format = 59,
	_ring_position_register = 0,
	_ring_color_register = 11,
	k_ring_minimum_repeats = 2,
	k_ring_scroll_seconds = 2
};

CHECK_OFFSET(s_vertex_shader_entry, input_count, 4);
CHECK_OFFSET(s_vertex_shader_entry, inputs, 8);

// Returns the map data for a tag index.
PRIVATE inline byte *tag_get_data(long index)
{
	return g_tag_instances[index & k_tag_index_mask].bytes;
}

// Rounds a real to the nearest whole number, as real_to_long in x87_round.h does.
// The separate force-inline declaration expands the x87 conversion at both calls to match the original's code.
PRIVATE __forceinline long polygon_round(real value);

PRIVATE inline long polygon_round(real value)
{
	long result;
	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* The ring fades out over this many radii beyond its own radius.
   It stops drawing when the camera reaches 2.5 radii from the center. */
real g_hill_ring_fade_radius_scale = 1.5f;

// Returns the horizontal distance between two points. The fade ignores the height of the camera and the ring.
PRIVATE inline real planar_distance(point2f const *first, point2f const *second)
{
	double x = (double)first->x - (double)second->x;
	double y = (double)first->y - (double)second->y;
	return (real)sqrt(x * x + y * y);
}

// Draw a vertical band around the supplied outline for one material pass.
// Horizontal distance from the camera to the center sets the fade range.
// Distance to each vertex controls the opacity there.
// @retail 0x19f680
void hill_ring_draw(long material_tag, long group, long stage, long pass, void *sort_record,
	point2f const *vertices, long count, point3f const *center, real radius,
	real perimeter, point3f const *ring_color, real height)
{
	// fade first holds the camera's distance beyond the radius. It then becomes a fraction,
	// one inside the radius and zero at 2.5 radii from the center.
	// Outside the hill, the distance at which vertices begin to fade shrinks toward zero.
	real inner_radius = radius - k_ring_radius_inset;
	real fade = planar_distance((point2f const *)center, (point2f const *)&g_render_view_storage.camera.position) - radius;
	if (fade < 0.0f)
		fade = 0.0f;
	else if (fade > g_hill_ring_fade_radius_scale * radius)
		fade = g_hill_ring_fade_radius_scale * radius;
	fade = 1.0f - fade / (g_hill_ring_fade_radius_scale * radius);
	if (fade > 0.0f)
	{
		real fade_start_distance = fade * radius * k_ring_fade_width_scale;
		real maximum_distance = inner_radius + fade_start_distance;

		// Select the draw variant, then follow the material template to its pass.
		shader_inputs_set_context(0);
		vertex_compression_set_constants(0, 0);
		material_pass_select(material_tag, group, ((s_sorted_draw_record_view *)sort_record)->material_variant, stage, pass);
		long material = material_tag == NONE ? render_globals_get()->default_material.tag_index : material_tag;
		s_material_shader_data const *reference;
		// Only this lookup treats the low half of the tag index as signed.
		dword material_group = g_tag_instances[(short)material].group_tag;
		if (material_group == _tag_code_particle_model || material_group == _tag_code_particle)
			reference = (s_material_shader_data const *)particle_get_tag_interface(material)->shader_reference();
		else
			reference = ((s_material_shader *)tag_get_data(material))->data;
		s_shader_pass_tables *tables = ((s_material_shader_template *)tag_get_data(reference->template_index))->tables;
		long first_stage = tables->groups[group].stage_range & k_shader_range_first_mask;

		// The stage is relative to the group and the pass is relative to that stage.
		// Byte strides keep the index additions ahead of the table loads to match the original's code.
		// These read stage_ranges[first_stage + stage] and passes[first_pass + pass].pass_tag.
		long first_pass = *(word *)((byte *)tables->stage_ranges +
			(first_stage + stage) * (long)sizeof(word)) & k_shader_range_first_mask;
		long pass_tag = ((s_shader_pass_entry *)((byte *)tables->passes +
			(first_pass + pass) * (long)sizeof(s_shader_pass_entry)))->pass_tag;
		s_vertex_shader_entry *program = ((s_vertex_shader_tag *)tag_get_data(
			((s_shader_pass_tag *)tag_get_data(pass_tag))->definition->variants[0].vertex_shader_tag))->entries;

		// Only shaders with a texture input need scrolling coordinates.
		long input_count = program->input_count;
		long uv_register = NONE;
		for (long i = 0; i < input_count; ++i)
		{
			// The input codes are compared as signed shorts.
			if (((short *)program->inputs)[i] == _vertex_input_type_texture_coordinates)
			{
				uv_register = i;
				break;
			}
		}

		// Draw the strip directly without binding a vertex buffer.
		DWORD old_cull;
		D3DDevice_GetRenderState(D3DRS_CULLMODE, &old_cull);
		select_immediate_descriptor(_ring_vertex_format);
		// select_immediate_descriptor already applies the shader. The repeated shader call matches the original's
		// code.
		vertex_shader_apply(g_shader_cache.binding_cache);
		texture_stages_apply();
		D3DDevice_Begin(D3DPT_TRIANGLESTRIP);

		// A whole number of repeats closes the texture at the seam. It scrolls one repeat every two seconds.
		real repetitions = perimeter / (height * k_ring_texture_aspect);
		long rounded = polygon_round(repetitions);
		real texture_scale = (real)(rounded < k_ring_minimum_repeats ?
			(long)k_ring_minimum_repeats : polygon_round(repetitions)) / perimeter;
		long period = g_game_time_globals->ticks_per_second * k_ring_scroll_seconds;
		real texture_position = (real)(g_game_time_globals->game_time % period) / (real)period;

		// Repeat the first pair of vertices to close the strip.
		for (long step = 0; step <= count; ++step)
		{
			long index = step == count ? 0 : step;
			real alpha = (maximum_distance - planar_distance(&vertices[index],
				(point2f const *)&g_render_view_storage.camera.position)) / (maximum_distance - fade_start_distance);
			if (alpha < 0.0f)
				alpha = 0.0f;
			else if (alpha > 1.0f)
				alpha = 1.0f;
			point3f bottom = { vertices[index].x, vertices[index].y, center->z };
			point3f top = bottom;
			top.z += height;
			D3DDevice_SetVertexData4f(_ring_color_register, ring_color->x, ring_color->y, ring_color->z, alpha);
			if (uv_register != NONE)
				D3DDevice_SetVertexData2f(uv_register, texture_position, 1.0f);
			D3DDevice_SetVertexData4f(_ring_position_register, bottom.x, bottom.y, bottom.z, 1.0f);
			if (uv_register != NONE)
				D3DDevice_SetVertexData2f(uv_register, texture_position, 0.0f);
			D3DDevice_SetVertexData4f(_ring_position_register, top.x, top.y, top.z, 1.0f);
			// Advance once per vertex pair by the length of the incoming edge.
			long previous = index != 0 ? step - 1 : count - 1;
			point2f const *vertex = &vertices[index];
			double edge_x = (double)vertices[previous].x - (double)vertex->x;
			double edge_y = (double)vertices[previous].y - (double)vertex->y;
			texture_position = texture_position - (real)sqrt(edge_x * edge_x + edge_y * edge_y) * texture_scale;
		}
		D3DDevice_End();
		D3DDevice_SetRenderState(D3DRS_CULLMODE, old_cull);
	}
}
