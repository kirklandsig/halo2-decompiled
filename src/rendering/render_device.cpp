// @flags /O2 /Ob1 /arch:SSE /Gr
// The core of the renderer. It sets up the graphics device and its targets, tells the device which programs, streams and
// textures the next draw uses, and draws most of what is not plain geometry.
// The functions do not stand in the order of their subjects. These are the subjects, each with places to begin:
//   device, frame buffers, swap: render_device_initialize (near the end), frame_buffers_create, back_buffer_swap
//   what a map supplies to the renderer: render_map_begin, render_map_end
//   views and what a frame draws: view_stack_activate_frame, render_view_set_constants, render_view_draw_scene
//   gamma, fog and bloom settings: frame_apply_parameters, fog_set_vertex_constants, bloom_get_current_settings
//   render targets and textures: surface_select_with_viewport, texture_stage_bind_bitmap, texture_stages_apply
//   vertex programs and streams: vertex_shader_load, vertex_stream_add, vertex_shader_apply
//   constants of vertex programs, such as the matrices of a model's nodes: vertex_constants_set_nodes
//   shader passes: shader_pass_set, shader_load_textures, shader_draw_to_target
//   queues of visible and transparent items: render_queues_build, transparent_queue_draw
//   lens flares, sprites, light beams: lens_flares_render_additive, sprite_strip_draw, light_beam_draw
//   round ground shadows: simple_shadow_begin
//   contrails, liquids, weather: contrail_set_shader, liquid_queue_draw, weather_layer_draw
//   models, quads and flat shapes that a level repeats: placement_draw_models
//   a model without an object, such as the sky: render_model_draw_with_nodes
//   shapes without a texture: immediate_draw_begin_world, solid_rectangle_begin
//   patterns that stand for opacity: stipple_patterns_build, stipple_pattern_for_opacity
//   screen effects and flashes: screen_effects_draw, screen_effect_draw, screen_flash_draw, saved_screen_fade_draw
//   interface quads, text and the bitmap that caches its characters: interface_quad_draw, text_draw_string
//   screen refreshes between frame swaps: render_device_count_vblanks
// A lens flare is the glow and reflections around a bright light. Stippling simulates opacity by
// drawing a pattern that covers only some of the pixels.
// A shader is a program that processes vertices or pixels. A push buffer holds commands for the graphics device.
// Quads are four-sided faces. A sprite draws a texture on a face turned toward the viewer.
// A render target is the image being drawn into. A texture stage reads an image for a shader.
// Vertex streams supply positions, colors and other inputs. A pass draws geometry with one set of shaders.
// The byte arrays g_shader_cache.binding_cache and g_shader_input_state.data hold an s_shader_cache
// and an s_shader_pass_state respectively. The latter records what the last pass changed.
// Many draws put their pixel shader together here. pixel_shader_words.h explains its words.
// Locals named ..._reference hold the address of a parameter, which keeps the parameter on the stack as in the
// original's code.

#include "tag_groups.h"
#include "bit_vector.h"
#include "depth_ramp.h"
#include "shader_pass_records.h"
#include "pixel_shader_words.h"
#include "render_geometry.h"
#include "light_beams.h"
#include "screen_effects.h"
#include "shader_pass_state.h"
#include "interface_rectangle.h"
#include "interface_bitmap_quad.h"
#include "bitmap_sequences.h"
#include "screen_transition.h"
#include "render_globals_definition.h"
#include "x87_round.h"
#include "placement_table.h"
#include "render_state_cache.h"
#include "render_queue_sources.h"
#include "visibility_query_record.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "depth_of_field_layers.h"
#include "shader_input_state.h"
#include "render_modes.h"
#include "render_mode_pass.h"
#include "visible_geometry_list.h"
#include "lightmap_device_palettes.h"
#include "render_device_settings.h"
#include "default_palette.h"
#include "vertical_blank_counts.h"
#include "shader_cache_block.h"
#include "visibility_test_storage.h"
#include "glyph_cache.h"
#include "saved_frames_storage.h"
#include "projection_storage.h"
#include "render_view_records.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "particle_tag_views.h"
#include "tag_links.h"
#include "vector_products.h"
#include "globals.h"
#include "lightmap_object_lookup.h"
#include "visible_geometry_entries.h"
#include "depth_groups_layout_checks.h"
#include "quaternion_and_segment_math.h"
#include <xtl.h>
#include <string.h>
#include <math.h>
#include <xmmintrin.h>
#include "effects.h"
#include "timed_effect.h"
#include "layout_checks.h"

#include "render_device.h"
#include "render_filters_and_visibility.h"
#include "render_depth_layer.h"
#include "bitmap_tag_lookups.h"
#include "render_lights_shadows_sky.h"
#include "bitmap_layout.h"
#include "texture_creation.h"
#include "hs_game_evaluators.h"
#include "bloom_overrides.h"
#include "shader_pass_parameters.h"
#include "fixed_hash_table.h"
#include "fixed_hash_table_layout.h"
#include "main_frame_timing.h"
#include "timed_effects.h"
#include "fullscreen_passes.h"
#include "cutscene_begin_end.h"
#include "object_render_cache.h"
#include "effect_sprite_drawing.h"
#include "render_pass_states.h"
#include "contrail_points.h"
#include "liquid_draw.h"
#include "bitmap_pixels.h"
#include "movie_player.h"
#include "render_queue.h"
#include "breakable_surface_groups.h"
#include "render_visibility_lists.h"
#include "vector_angle_and_perpendicular.h"
#include "matrix4x3.h"
#include "color_packing.h"
#include "unicode_strings.h"
#include "geometry_materials.h"
#include "geometry_cache_memory.h"
#include "geometry_cache_blocks.h"
#include "xbox_texture_cache_update.h"
#include "render_light_setup.h"
#include "sprite_strip.h"
#include "scenario_value_interpolation.h"
#include "tag_function.h"
#include "color_conversion.h"
#include "quad_vertex_copy.h"
#include "effect_instances.h"
#include "particle_simulation_and_rendering.h"
#include "font_character_loading.h"
#include "texture_cache_bitmaps.h"
#include "view_projection_and_weather.h"
#include "weather_particles.h"
#include "shader_external_vector.h"
#include "visibility_slots.h"
#include "font_loading.h"
#include "particle_tag_interface.h"

// Each texture stage has five bits in PSTextureModes.
enum { k_texture_mode_bits = 5 };

// The packed shader words specify how each stage combines color and alpha (pixel_shader_words.h).
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
PRIVATE inline dword select_global_vertex_shader(long index);
PRIVATE inline bool apply_pixel_shader_program(D3DPIXELSHADERDEF const *program);
byte g_light_shader_rendering, g_light_bitmap_missing_seen;
#include "interface_draw_inputs.h"
long g_screen_effect_filter_targets[2];
extern byte g_first_person_rendering;
#include "texture_stage_storage.h"
#include "sampler_state.h"
#include "vertex_inputs.h"
#include "shader_cache.h"
#include "structure_geometry.h"
#include "render_model_matrix_set.h"
#include "floor_to_long.h"
#include "vector_magnitudes.h"
#include "port_differences.h"
#include "render_depth_state.h"

/* Where a quad over all of _render_target_small_first starts and ends, as the device counts pixels */
#define k_flare_target_size 64.0f
#define k_first_pixel_center 0.53125f
#define k_past_last_pixel_center 64.53125f

// Draws a corner of a 64 by 64 pixel fan, sets the next texture coordinates and returns next.
// Null current opens the fan. The caller sets the first texture coordinates.
// Null next closes the fan after the last corner.
PRIVATE __forceinline point2f const *draw_fan_edge(point2f const *current, point2f const *next)
{
	if (current)
	{
		D3DDevice_SetVertexData4f(k_vertex_attribute_position, k_first_pixel_center + current->x * k_flare_target_size,
			k_first_pixel_center + current->y * k_flare_target_size, k_maximum_depth, k_maximum_depth);
		if (next)
			D3DDevice_SetVertexData2s(k_vertex_attribute_texture_coordinates, (short)next->x, (short)next->y);
		else
			D3DDevice_End();
	}
	else
		D3DDevice_Begin(D3DPT_TRIANGLEFAN);
	return next;
}

#define k_flare_mask_alpha 0xc0000000

// Copies part of the screen's alpha, as drawn so far, into the color channels of a 64 by 64 target.
// The target's alpha comes from the round mask. The shader doubles the product of the
// mask's alpha and the constant's alpha.
// The bounds are the left, right, top and bottom edges in pixels.
// @retail 0x46230
void __stdcall lens_flare_capture_mask(short target, real const *bounds)
{
	// Stage 0 reads the frame being drawn. Stage 1 requests the round mask or its default.
	texture_stage_bind_render_target(0, _render_target_frame_buffer);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_POINT);
	sampler_clear_adjustments(0);
	texture_stage_bind_tag_bitmap(render_globals_get()->round_spot.tag_index, 0, 1, 0.0f);
	sampler_state_write(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(1, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(1, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(1, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
	sampler_clear_adjustments(1);
	g_render_state_cache[_render_state_cull_mode] = _cull_mode_none;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, _cull_mode_none);
	g_render_state_cache[_render_state_color_write_mask] = k_color_write_all;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, k_color_write_all);
	g_render_state_cache[_render_state_alpha_blend_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	g_render_state_cache[_render_state_alpha_test_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	g_render_state_cache[_render_state_depth_mode] = 0;
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	g_render_state_cache[_render_state_depth_bias] = 0;
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
	select_global_vertex_shader(_global_vertex_shader_four_textures);
	vertex_shader_apply(g_shader_cache.binding_cache);
	// Stage 0 maps the quad to the pixel bounds. The other transforms are identities.
	real constants[32] = {
		bounds[1] - bounds[0], 0.0f, 0.0f, bounds[0],
		0.0f, bounds[3] - bounds[2], 0.0f, bounds[2],
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f
	};
	D3DDevice_SetVertexShaderConstant(_vertex_constant_of_shader_pass, constants, 8);
	// Stage 0 supplies color from alpha. Stage 1 supplies the mask alpha.
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_two;
	g_render_pixel_shader_definition.PSCombinerCount = 1;
	g_render_pixel_shader_definition.PSConstant0[0] = k_flare_mask_alpha;
	g_render_pixel_shader_definition.PSAlphaInputs[0] =
		PS_COMBINERINPUTS(_combiner_texture1 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha, 0, 0);
	g_render_pixel_shader_definition.PSAlphaOutputs[0] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | k_combiner_result_doubled;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
		PS_COMBINERINPUTS(0, 0, 0, _combiner_texture0 | k_combiner_alpha);
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	apply_pixel_shader_program(&g_render_pixel_shader_definition);
	surface_select_with_viewport(target, 0, false);
	texture_stages_apply();

	point2f const fan_0 = { 0.0f, 0.0f };
	point2f const fan_1 = { 1.0f, 0.0f };
	point2f const fan_2 = { 1.0f, 1.0f };
	point2f const fan_3 = { 0.0f, 1.0f };
	point2f const *corner = draw_fan_edge(NULL, &fan_0);
	D3DDevice_SetVertexData2s(k_vertex_attribute_texture_coordinates, (short)corner->x, (short)corner->y);
	corner = draw_fan_edge(corner, &fan_1);
	corner = draw_fan_edge(corner, &fan_2);
	corner = draw_fan_edge(corner, &fan_3);
	draw_fan_edge(corner, NULL);

	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
}

// Sets up round ground shadows and returns true when ready. Only a failed first texture
// request returns false. A missing tag or empty bitmap list leaves the requested texture unchanged.
// @retail 0x32ac0
bool simple_shadow_begin(void)
{
	bool result = false;
	if (!texture_stage_try_tag_bitmap(render_globals_get()->round_spot.tag_index, 0, 0))
	{
		// Clamp and smooth stage 0's texture.
		g_render_shader_state_dirty = true;
		shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
		sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
		sampler_clear_adjustments(0);
		texture_stages_apply();
		surface_select_with_viewport((short)g_render_main_target_index, 0, true);
		// color: black, alpha: the texture's times the vertex's
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSAlphaInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
		D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
		// Darkens what lies behind the shadow's quads by their alpha.
		device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
		device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_all);
		device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		device_state_write_cached(D3DRS_ZENABLE, D3DZB_USEW);
		device_state_write_cached(D3DRS_ZBIAS, 0);
		device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
		device_state_write_cached(D3DRS_STENCILENABLE, 0);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
		device_state_write_cached(D3DRS_SRCBLEND, k_blend_factor_zero);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		vertex_shader_select_global(_global_vertex_shader_ground_shadow);
		result = true;
	}
	return result;
}

bool render_target_get_size(long index, long *width, long *height);

// Gives the next vertex the same texture coordinates for all four stages. This helper writes attributes
// 1 to 4, of which k_vertex_attribute_texture_coordinates is the third.
PRIVATE __forceinline void write_vertex_texture_coordinates(real u, real v)
{
	D3DDevice_SetVertexData2f(1, u, v);
	D3DDevice_SetVertexData2f(2, u, v);
	D3DDevice_SetVertexData2f(k_vertex_attribute_texture_coordinates, u, v);
	D3DDevice_SetVertexData2f(4, u, v);
}

// Draws a full quad with the current shader into each level of a render target, one unit ahead of the viewer.
// The two small lens flare targets have no levels here.
// The vertex program gets the level as a fraction from 0 to 1, or 0 for a single level.
// @retail 0x15ec0
void __stdcall render_target_fill_levels(long index)
{
	long width = 0;
	long height = 0;
	long count;
	s_render_target *entry = &g_render_targets[index];
	if (entry->data && !entry->is_pending_release)
		count = entry->level_surface_count;
	else
		count = index == _render_target_frame_buffer || index == _render_target_depth_as_color ? 1 : 0;
	render_target_get_size(index, &width, &height);
	for (long level = 0; level < count; ++level)
	{
		real x = (real)width;
		real y = (real)height;
		real ratio = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
		real z = (ratio - g_render_clip_distances.lo * ratio) * k_maximum_depth;
		if (z < 0.0f)
			z = 0.0f;
		else if (z > k_maximum_depth)
			z = k_maximum_depth;
		real w = (1.0f / g_render_clip_distances.hi) * k_maximum_depth;
		if (w < 0.0f)
			w = 0.0f;
		else if (w > k_maximum_depth)
			w = k_maximum_depth;
		surface_select_with_viewport((short)index, (short)level, false);
		D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
		// The vertex program finds the fraction in the last number of attribute 5. Attribute 6 stays zero.
		real fraction = count > 1 ? (real)level / (count - 1) : 0.0f;
		D3DDevice_SetVertexData4f(5, 0.0f, 0.0f, 0.0f, fraction);
		D3DDevice_SetVertexData4f(6, 0.0f, 0.0f, 0.0f, 0.0f);
		write_vertex_texture_coordinates(0.0f, 0.0f);
		D3DDevice_SetVertexData4f(k_vertex_attribute_position, 0.0f, 0.0f, z, w);
		write_vertex_texture_coordinates(1.0f, 0.0f);
		D3DDevice_SetVertexData4f(k_vertex_attribute_position, x, 0.0f, z, w);
		write_vertex_texture_coordinates(0.0f, 1.0f);
		D3DDevice_SetVertexData4f(k_vertex_attribute_position, 0.0f, y, z, w);
		write_vertex_texture_coordinates(1.0f, 1.0f);
		D3DDevice_SetVertexData4f(k_vertex_attribute_position, x, y, z, w);
		D3DDevice_End();
		width /= 2;
		height /= 2;
	}
}

__declspec(noinline) bool device_palette_new(long index, D3DPalette **out);
/* The colors in each size of palette that the device has */
const long g_palette_color_count_table[4] = { 32, 64, 128, 256 };
enum { k_palette_of_256_colors = 3 };

// Creates a palette of 32 to 256 colors and returns true if creation succeeds, even if no colors are copied.
// index chooses the number of colors in g_palette_color_count_table. Null colors leave the palette unfilled.
// @retail 0x1d3f0
bool palette_create_from_colors(long index, void const *colors, D3DPalette **out)
{
	D3DPalette *palette = NULL;
	bool result;
	do
	{
		result = device_palette_new(index, &palette);
		if (!result || !colors)
			break;
		D3DCOLOR *destination = D3DPalette_Lock2(palette, 0);
		if (destination)
			memcpy(destination, colors, g_palette_color_count_table[index] * sizeof(D3DCOLOR));
		D3DPalette_Unlock(palette);
	} while (false);
	*out = palette;
	return result;
}

// Sets the addressing and filters of a texture stage from an e_texture_sampling_mode.
// @retail 0x15780
void texture_stage_set_sampling_mode(long stage, long mode)
{
	sampler_clear_adjustments(stage);
	switch (mode)
	{
	case _texture_sampling_clamp_unsmoothed:
	case _texture_sampling_clamp_unsmoothed_again:
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_POINT);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_POINT);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		break;
	case _texture_sampling_clamp:
	case _texture_sampling_clamp_again:
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
		break;
	case _texture_sampling_repeat:
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
		sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_WRAP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
		break;
	case _texture_sampling_clamp_one_level:
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		break;
	case _texture_sampling_border:
	case _texture_sampling_border_again:
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
		sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_BORDER);
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
		break;
	default: __assume(0);
	}
}

short_rectangle2d g_screen_overlay_bounds;

void *g_render_device;

bool texture_build_cubemap(long edge, short format, long levels, long usage_index,
	D3DCubeTexture **out);
// Creates a volume texture and returns true if the device supplies one.
// usage_index comes first here, unlike in texture_create_2d and texture_build_cubemap, to match the original's
// code.
bool texture_build_volume(long usage_index, short format, long width, long height, long depth,
	long levels, D3DVolumeTexture **out);

// Prepares a bitmap's texture and returns true if creation succeeds or there is no device.
// With a device it creates an empty flat, volume or cube texture. Without one it leaves the texture null.
// @retail 0x1d000
bool bitmap_create_texture(byte *data)
{
	s_bitmap_element *bitmap = (s_bitmap_element *)data;

	bitmap->texture = NULL;
	short levels = bitmap_get_mipmap_count(bitmap->width, bitmap->height, bitmap->depth,
		bitmap->format, (bitmap->flags & k_bitmap_linear_flag) != 0, bitmap->mipmap_count);
	bitmap->mipmap_count = levels;

	if (g_render_device)
	{
		// All three device texture types share the bitmap's one texture pointer.
		// Only the volume call takes the usage first.
		switch (bitmap->type)
		{
		case _bitmap_type_flat:
			return texture_create_2d(bitmap->format, (bitmap->flags & k_bitmap_linear_flag) != 0,
				bitmap->width, bitmap->height, levels, _texture_usage_plain, (D3DTexture **)&bitmap->texture);
		case _bitmap_type_volume:
			return texture_build_volume(_texture_usage_plain, bitmap->format, bitmap->width, bitmap->height,
				bitmap->depth, levels, (D3DVolumeTexture **)&bitmap->texture);
		default:
			return texture_build_cubemap(bitmap->width, bitmap->format, levels, _texture_usage_plain,
				(D3DCubeTexture **)&bitmap->texture);
		}
	}
	return true;
}

enum
{
	k_vertex_input_count = 16,
	k_vertex_format_unused = 2,
};

/* Where the graphics device finds an input of the vertex program */
struct s_vertex_input_attribute
{
	long stream;
	long offset;
	long format;
	byte cleared_flag_1, cleared_flag_2;  /* The input builder always clears both device flags. */
	short cleared_word;  /* It never sets this one either. Its meaning to the device is unknown. */
};

// Maps vertex inputs to streams, byte offsets and formats in register order.
// The program tag lists the inputs. Built-in programs use fixed registers for position, texture coordinates and color.
// Applying each layout clears its request and descriptors_changed.
// @retail 0x1c330
void vertex_shader_build_inputs(s_shader_cache *state, s_vertex_input_attribute *output)
{
	memset(output, 0, k_vertex_input_count * sizeof(*output));
	long i;
	for (i = 0; i < k_vertex_input_count; ++i)
		output[i].format = k_vertex_format_unused;
	// The register that receives each input type, or NONE
	long mapping[k_vertex_input_type_count];
	memset(mapping, 0xff, sizeof(mapping));
	s_shader_binding *selection = &state->bindings[state->active];
	long tag = selection->tag;
	if (tag != NONE)
	{
		s_vertex_shader_entry *entry = &((s_vertex_shader_tag *)g_tag_instances[tag & k_tag_index_mask].bytes)->entries[selection->index];
		dword count = entry->input_count;
		dword j = 0;
		if (count > 0)
		{
			word *indices = entry->inputs;
			do
			{
				mapping[*indices] = j;
				++j;
				++indices;
			} while (j < count);
		}
	}
	else
	{
		// The layout names the input type; the program fixes the receiving register. Only for color do they differ.
		mapping[_vertex_input_type_position] = k_vertex_attribute_position;
		mapping[_vertex_input_type_texture_coordinates] = k_vertex_attribute_texture_coordinates;
		mapping[_vertex_input_type_color] = k_vertex_attribute_color;
	}
	// A layout is its number in one byte, then pairs of bytes in the order of the vertex: an input type and its
	// format. A negative type is k_vertex_layout_skips_bytes, with the count in place of the format, or the end.
	for (long stream = 0; stream < state->stream_count ||
		(state->stream_count == 0 && (dword)stream < k_vertex_input_count); ++stream)
	{
		char *source = (char *)state->wanted[stream];
		if (source)
		{
			long offset = 0;
			for (dword element = 0; element < k_vertex_layout_element_limit; ++element)
			{
				char *pair = source + 1 + element * 2;
				if (pair[0] >= 0)
				{
					long target = mapping[pair[0]];
					if (target >= 0)
					{
						s_vertex_input_attribute *entry = &output[target];
						entry->stream = stream;
						entry->offset = offset;
						entry->format = vertex_element_get_device_type(pair[1]);
						entry->cleared_flag_1 = false;
						entry->cleared_flag_2 = false;
					}
					long size = vertex_element_get_size(pair[1]);
					offset = (byte)size + offset;
				}
				else if (pair[0] == k_vertex_layout_skips_bytes)
					offset += pair[1];
				else
					break;
			}
			state->current[stream] = (byte const *)source;
			state->wanted[stream] = NULL;
			state->descriptors_changed = false;
		}
	}
}
long g_screen_overlay_pixels;
long g_screen_overlay_brightness;

// Sets the grayscale picture that screen_overlay_draw puts over every frame: its bounds, the address of its pixels and
// its brightness. Address 0 disables the overlay.
// Drawing multiplies each grayscale byte by brightness_scale and clamps the result to 0 through 255.
// @retail 0x13d50
void screen_overlay_set_image(short_rectangle2d const *bounds, long pixels, long brightness_scale)
{
	g_screen_overlay_pixels = pixels;
	g_screen_overlay_bounds = *bounds;
	g_screen_overlay_brightness = brightness_scale;
}

s_texture_stage_storage g_texture_stage_storage;
long g_single_node_upload_unused; /* set to 0 when the transform of a node is uploaded, and never read */

#include "surface_resource_pairs.h"
D3DTexture *g_frame_buffer_textures[2];
D3DSurface *g_frame_buffer_surfaces[2], *g_frame_buffer_depth_surface, *g_frame_buffer_depth_color_surface;
D3DTexture *g_frame_buffer_depth_texture, *g_frame_buffer_depth_alternate_texture;
D3DSurface *g_shadow_map_color_surface;
D3DTexture *g_render_shared_target_texture;
/* The surfaces of the six targets from _render_target_shared_first (33) to _render_target_shared_last (38). They share
   one depth buffer, and g_render_shared_target_texture reads them all. The game never sets any of these pointers. */
D3DSurface *g_render_target_33_surface, *g_render_target_34_surface, *g_render_target_35_surface;
D3DSurface *g_render_target_36_surface, *g_render_target_37_surface, *g_render_target_38_surface;
D3DSurface *g_render_shared_depth_surface;

// Draws a quad from four s_interface_quad_vertex records in the screen view.
// @retail 0x363a0
void __stdcall interface_quad_draw_corners(void *vertices)
{
	if (g_frame_storage.mode == _view_mode_screen)
	{
		texture_stages_apply();
		D3DDevice::Begin(D3DPT_TRIANGLEFAN);
		s_interface_quad_vertex const *vertex = (s_interface_quad_vertex *)vertices;
		for (long i = 0; i < (int)k_quad_corner_count; ++i, ++vertex)
		{
			D3DDevice_SetVertexDataColor(k_vertex_attribute_color, vertex->color);
			D3DDevice_SetVertexData2f(k_vertex_attribute_texture_coordinates, vertex->u, vertex->v);
			D3DDevice_SetVertexData2f(k_vertex_attribute_position, vertex->x, vertex->y);
		}
		D3DDevice::End();
	}
}

// Draws a rectangle of one color, for which solid_rectangle_begin sets the states.
// @retail 0x36880
void solid_rectangle_draw(short_rectangle2d const *rectangle, color4f const *color)
{
	short_rectangle2d const *const *rectangle_reference = &rectangle;
	texture_stages_apply();
	D3DDevice::Begin(D3DPT_TRIANGLEFAN);
	D3DDevice_SetVertexData4f(k_vertex_attribute_color, color->red, color->green, color->blue, color->alpha);
	for (short i = 0; i < (long)k_quad_corner_count; ++i)
	{
		bool top = i < 2;
		bool right = i == 1 || i == 2;
		short y = top ? (*rectangle_reference)->top : (*rectangle_reference)->bottom;
		short x = right ? (*rectangle_reference)->right : (*rectangle_reference)->left;
		D3DDevice_SetVertexData2f(k_vertex_attribute_position, (real)x, (real)y);
	}
	D3DDevice::End();
}

// Releases the back, front and depth buffers and frees the textures made on them.
// @retail 0x14980
void frame_buffers_release(void)
{
	if (g_frame_buffer_surfaces[0])
	{
		D3DResource_Release(g_frame_buffer_surfaces[0]);
		g_frame_buffer_surfaces[0] = NULL;
	}
	if (g_frame_buffer_surfaces[1])
	{
		D3DResource_Release(g_frame_buffer_surfaces[1]);
		g_frame_buffer_surfaces[1] = NULL;
	}
	if (g_frame_buffer_depth_surface)
	{
		D3DResource_Release(g_frame_buffer_depth_surface);
		g_frame_buffer_depth_surface = NULL;
	}
	long i = 0;
	do
	{
		if (g_frame_buffer_textures[i])
		{
			if (!VirtualFree(g_frame_buffer_textures[i], 0, MEM_RELEASE))
				GetLastError();
			g_frame_buffer_textures[i] = NULL;
		}
		++i;
	} while (i < 2);
	if (g_frame_buffer_depth_texture)
	{
		if (!VirtualFree(g_frame_buffer_depth_texture, 0, MEM_RELEASE))
			GetLastError();
		g_frame_buffer_depth_texture = NULL;
	}
	if (g_frame_buffer_depth_alternate_texture)
	{
		if (!VirtualFree(g_frame_buffer_depth_alternate_texture, 0, MEM_RELEASE))
			GetLastError();
		g_frame_buffer_depth_alternate_texture = NULL;
	}
	if (g_frame_buffer_depth_color_surface)
	{
		if (!VirtualFree(g_frame_buffer_depth_color_surface, 0, MEM_RELEASE))
			GetLastError();
		g_frame_buffer_depth_color_surface = NULL;
	}
}
real g_render_viewport_scale = 1.0f;
#include "texture_stage_dimensions.h"
s_texture_stage_dimensions g_texture_stage_dimensions;

#include "bitmap_texture_fetch.h"

// Returns the cached texture if it stays valid beyond the current frame, or null.
PRIVATE inline D3DTexture *cached_bitmap_texture(s_bitmap_view *bitmap)
{
	s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
	D3DTexture *texture = NULL;
	if (view->last_valid_frame > g_texture_cache_frame_index)
		texture = view->texture;
	return texture;
}

// Returns the bitmap's cached texture or asks the texture cache for one. Returns null if none is available.
// level_bias favors a smaller level of the texture, one unit for each halving of width and height.
// The flags control loading, waiting, full size and read priority.
PRIVATE __forceinline D3DTexture *fetch_bitmap_texture(s_bitmap_view *bitmap, dword flags, real level_bias)
{
	s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
	D3DTexture *texture = cached_bitmap_texture(bitmap);
	if (!texture)
	{
		_mm_prefetch((char const *)&view->flags, _MM_HINT_T0);
		_mm_prefetch((char const *)&view->block_index_0, _MM_HINT_T0);
		_mm_prefetch((char const *)&view->block_index_1, _MM_HINT_T0);
		_mm_prefetch((char const *)&view->block_index_2, _MM_HINT_T0);
		_mm_prefetch((char const *)view->texture, _MM_HINT_T0);
		texture = texture_cache_bitmap_get_texture((s_bitmap_data *)bitmap, flags, level_bias);
		if (!texture)
			texture = texture_cache_bitmap_fetch_texture((s_bitmap_data *)bitmap, flags, level_bias);
	}
	return texture;
}

// Requests the texture with a wait and returns it, a substitute or null.
// @retail 0x12310
D3DTexture *bitmap_get_texture_wait(s_bitmap_view *bitmap, real level_bias)
{
	return fetch_bitmap_texture(bitmap, k_bitmap_fetch_load_and_wait, level_bias);
}

// Returns the cached texture or requests it without asking to wait.
// The cache can still wait, return a substitute or return null.
// @retail 0x12360
D3DTexture *bitmap_request_texture(s_bitmap_view *bitmap, real level_bias)
{
	return fetch_bitmap_texture(bitmap, k_bitmap_fetch_load_flag, level_bias);
}

// Requests the full-size texture, waits for it to load and returns it or null.
// A failed request does not fall back to a smaller image or a placeholder.
// @retail 0x1cfb0
D3DTexture *bitmap_get_full_texture(s_bitmap_view *bitmap)
{
	return fetch_bitmap_texture(bitmap, k_bitmap_fetch_load_and_wait | k_bitmap_fetch_full_size_flag, 0.0f);
}

// Puts a bitmap on a texture stage for the next draw: requests its texture and records its full size.
// Always returns true. A null bitmap does nothing.
// @retail 0x14390
bool texture_stage_bind_bitmap(short stage, s_bitmap_element *bitmap, real level_bias)
{
	if (bitmap)
	{
		long slot = stage;
		g_texture_stage_storage.textures[_texture_stage_row_next_draw][slot] = bitmap_get_texture_wait((s_bitmap_view *)bitmap, level_bias);
		long width = bitmap->width;
		long height = bitmap->height;
		g_texture_stage_dimensions.width[slot] = width;
		g_texture_stage_dimensions.height[slot] = height;
	}
	return true;
}

// Tries to bind the indexed bitmap and returns true only if the first texture request fails.
// The index wraps at the bitmap count. NONE, a missing bitmap or a negative remainder
// leaves the stage unchanged and returns false.
// @retail 0x14480
bool texture_stage_try_tag_bitmap(long tag, short stage, short index)
{
	short const *stage_reference = &stage;
	bool result = false;
	if (tag != NONE)
	{
		s_bitmap_tag *group = g_tag_instances[tag & k_tag_index_mask].bitmap;
		if (group->bitmap_count > 0)
		{
			s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, (short)(index % group->bitmap_count));
			if (bitmap)
			{
				if (bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f))
					texture_stage_bind_bitmap(*stage_reference, bitmap, 0.0f);
				else
					result = true;
			}
		}
	}
	return result;
}

// Binds the indexed bitmap if its type matches, otherwise tries the default for that type.
// Here and in texture_stage_try_typed_bitmap, bitmap_type indexes three consecutive members of
// s_render_globals_definition. They are default_bitmap, default_volume_bitmap and default_cube_map_bitmap.
// @retail 0x144f0
void texture_stage_bind_typed_bitmap(short stage, long bitmap_type, long tag, short fallback_index, short index, real level_bias)
{
	if (tag != NONE)
	{
		s_bitmap_tag *group = g_tag_instances[tag & k_tag_index_mask].bitmap;
		if (group->bitmap_count > 0)
		{
			s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, (short)(index % group->bitmap_count));
			if ((long)bitmap->type == bitmap_type)
			{
				texture_stage_bind_bitmap(stage, bitmap, level_bias);
				return;
			}
		}
	}
	long fallback_tag = (&render_globals_get()->default_bitmap)[bitmap_type].tag_index;
	if (fallback_tag != NONE)
	{
		s_bitmap_element *bitmap = bitmap_tag_get_bitmap(fallback_tag, fallback_index);
		if (bitmap)
			texture_stage_bind_bitmap(stage, bitmap, level_bias);
	}
}

short g_texture_stage_bitmap_width, g_texture_stage_bitmap_height;

// Tries to bind a bitmap of the requested type. Only a failed texture request before the type check
// returns true and leaves the stage unchanged. NONE, an empty group or a wrong type selects the default
// for that type if available. A bind records the bitmap's size.
// @retail 0x14560
bool texture_stage_try_typed_bitmap(short stage, long tag, long bitmap_type, short fallback_index, short index)
{
	bool result = false;
	s_bitmap_element *bitmap;
	if (tag != NONE)
	{
		s_bitmap_tag *group = g_tag_instances[tag & k_tag_index_mask].bitmap;
		if (group->bitmap_count > 0)
		{
			bitmap = bitmap_tag_get_bitmap(tag, (short)(index % group->bitmap_count));
			if (bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f))
			{
				if (bitmap->type == bitmap_type)
				{
					texture_stage_bind_bitmap(stage, bitmap, 0.0f);
					g_texture_stage_bitmap_width = bitmap->width;
					g_texture_stage_bitmap_height = bitmap->height;
					goto done;
				}
			}
			else
			{
				result = true;
				goto done;
			}
		}
	}
	tag = (&render_globals_get()->default_bitmap)[bitmap_type].tag_index;
	if (tag != NONE)
	{
		bitmap = bitmap_tag_get_bitmap(tag, fallback_index);
		if (bitmap)
		{
			texture_stage_bind_bitmap(stage, bitmap, 0.0f);
			g_texture_stage_bitmap_width = bitmap->width;
			g_texture_stage_bitmap_height = bitmap->height;
		}
	}
done:
	return result;
}

// Waits for the full texture and returns writable pixels or null. An unavailable texture leaves pitch unchanged.
// A lock writes the row pitch in bytes even if it returns no pixels.
// With wait clear, the caller must avoid writing pixels still in use by the device.
// @retail 0x1d5e0
void *bitmap_lock_pixels(s_bitmap_view *bitmap, long wait, long *pitch)
{
	void *result = NULL;
	D3DTexture *texture = bitmap_get_full_texture(bitmap);
	if (texture)
	{
		D3DLOCKED_RECT locked;
		dword flags = 0;
		if (!wait)
			flags = D3DLOCK_NOOVERWRITE;
		D3DTexture_LockRect(texture, 0, &locked, NULL, flags);
		*pitch = locked.Pitch;
		result = locked.pBits;
	}
	return result;
}

// Requests a bitmap for a texture stage, records its size and returns true if found, even without a texture.
// NONE or an out-of-range index selects the first bitmap of the default tag.
// @retail 0x143c0
bool texture_stage_bind_tag_bitmap(long tag, short index, short stage, real level_bias)
{
	bool result = false;
	short slot = stage;
	if (tag == NONE)
	{
		tag = render_globals_get()->default_bitmap.tag_index;
		index = 0;
	}
	if (tag != NONE)
	{
		s_bitmap_tag *group = g_tag_instances[tag & k_tag_index_mask].bitmap;
		_mm_prefetch((char const *)(group->bitmaps + index), _MM_HINT_T0);
		_mm_prefetch((char const *)g_texture_stage_dimensions.width, _MM_HINT_T0);
		if (index < 0 || index >= group->bitmap_count)
		{
			tag = render_globals_get()->default_bitmap.tag_index;
			index = 0;
			group = g_tag_instances[tag & k_tag_index_mask].bitmap;
		}
		if (group && group->bitmap_count > 0)
		{
			s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, index);
			if (bitmap)
			{
				g_texture_stage_storage.textures[_texture_stage_row_next_draw][slot] = bitmap_get_texture_wait((s_bitmap_view *)bitmap, level_bias);
				g_texture_stage_dimensions.width[slot] = bitmap->width;
				g_texture_stage_dimensions.height[slot] = bitmap->height;
				result = true;
			}
		}
	}
	return result;
}

void *render_target_get_surface(long index);
void *render_target_get_level_surface(long index, long level);
void *render_target_get_texture(long index);
bool render_target_get_size(long index, long *width, long *height);
long render_target_get_screen_copy(void);
bool render_target_bind_surfaces(D3DSurface *target, D3DSurface *depth, bool is_frame_buffer);

#define k_minimum_viewport_scale 0.0625f
#define k_viewport_pixel_bias 0.03125f

// Selects a drawing surface and sets the viewport, with a depth buffer if requested and available.
// Only targets that hold a view of the screen use the frame's bounds.
// level chooses a size of _render_target_shader_texture, 0 for the full one. The other targets ignore it.
// Supply a target with a drawing surface. _render_target_current_frame and
// _render_target_exposure_sample leave the surface null. Outside a small view,
// the viewport setup reads the surface description for both.
// @retail 0x14bc0
void surface_select_with_viewport(short index, short level, bool use_depth)
{
	D3DSurface *target = NULL;
	D3DSurface *depth = NULL;
	bool is_frame_buffer = false;
	// The surface to draw into and the depth buffer that goes with it
	switch (index)
	{
	case _render_target_frame_buffer:
		target = g_frame_buffer_surfaces[0];
		depth = g_frame_buffer_depth_surface;
		is_frame_buffer = true;
		break;
	case _render_target_front_buffer:
		target = g_frame_buffer_surfaces[1];
		is_frame_buffer = true;
		break;
	case _render_target_small_first:
	case _render_target_radar:
		target = (D3DSurface *)g_surface_resource_pairs.pairs[0].surface;
		break;
	case _render_target_small_second:
		target = (D3DSurface *)g_surface_resource_pairs.pairs[1].surface;
		break;
	case _render_target_depth_as_color:
		target = g_frame_buffer_depth_color_surface;
		depth = g_frame_buffer_depth_surface;
		is_frame_buffer = true;
		break;
	case _render_target_offscreen:
		target = (D3DSurface *)render_target_get_surface(_render_target_offscreen);
		depth = g_frame_buffer_depth_surface;
		break;
	case _render_target_screen_copy:
		target = (D3DSurface *)render_target_get_surface(_render_target_screen_copy);
		depth = g_frame_buffer_depth_surface;
		break;
	case _render_target_shadow_map:
		// The shadow map uses the same memory for color and depth.
		target = g_shadow_map_color_surface;
		depth = (D3DSurface *)render_target_get_surface(_render_target_shadow_map);
		target->Size = depth->Size;
		target->Data = ((D3DSurface *)render_target_get_surface(_render_target_shadow_map))->Data;
		break;
	case _render_target_object_shadow:
	case _render_target_object_shadow_blur:
	case _render_target_shadow_shared_128:
	case _render_target_filter_first:
	case _render_target_filter_second:
	case _render_target_filter_third:
		target = (D3DSurface *)render_target_get_surface(index);
		depth = NULL;
		break;
	case _render_target_shader_texture:
		target = (D3DSurface *)render_target_get_level_surface(_render_target_shader_texture, level);
		depth = NULL;
		break;
	case _render_target_fog_sheets:
		target = (D3DSurface *)render_target_get_surface(_render_target_fog_sheets);
		depth = NULL;
		break;
	case _render_target_second_screen_copy:
		target = (D3DSurface *)render_target_get_surface(_render_target_second_screen_copy);
		depth = NULL;
		break;
	case _render_target_current_frame:
		depth = NULL;
		break;
	case _render_target_half_size_first:
	case _render_target_half_size_second:
	case _render_target_quarter_size_first:
	case _render_target_quarter_size_second:
	case _render_target_exposure_curve:
		target = (D3DSurface *)render_target_get_surface(index);
		depth = g_frame_buffer_depth_surface;
		break;
	case _render_target_shared_first:
		// All six surfaces share one depth buffer.
		target = g_render_target_33_surface;
		depth = g_render_shared_depth_surface;
		break;
	case _render_target_shared_first + 1:
		target = g_render_target_34_surface;
		depth = g_render_shared_depth_surface;
		break;
	case _render_target_shared_first + 2:
		target = g_render_target_35_surface;
		depth = g_render_shared_depth_surface;
		break;
	case _render_target_shared_first + 3:
		target = g_render_target_36_surface;
		depth = g_render_shared_depth_surface;
		break;
	case _render_target_shared_first + 4:
		target = g_render_target_37_surface;
		depth = g_render_shared_depth_surface;
		break;
	case _render_target_shared_last:
		target = g_render_target_38_surface;
		depth = g_render_shared_depth_surface;
		break;
	case _render_target_water_refraction:
		target = (D3DSurface *)render_target_get_surface(_render_target_water_refraction);
		depth = NULL;
		break;
	case _render_target_sky_reflection:
		target = (D3DSurface *)render_target_get_surface(_render_target_sky_reflection);
		depth = NULL;
		break;
	case _render_target_exposure_sample:
		break;
	default: __assume(0);
	}
	render_target_bind_surfaces(target, use_depth ? depth : NULL, is_frame_buffer);
	// The viewport: a small view, a part of the screen or the whole target. The test for a part of the screen
	// also names _render_target_unused_2, which the switch above leaves out.
	D3DVIEWPORT8 viewport;
	if (g_frame_storage.mode == _view_mode_small)
	{
		viewport.X = 0;
		viewport.Y = 0;
		viewport.Width = k_small_view_size;
		viewport.Height = k_small_view_size;
	}
	else if (index == _render_target_frame_buffer || index == _render_target_unused_2 ||
		index == _render_target_offscreen || index == _render_target_screen_copy || index == render_target_get_screen_copy())
	{
		real scale;
		if (index == render_target_get_screen_copy())
		{
			// The selected screen copy gets a full viewport even for a scaled view.
			if (g_frame_storage.scaled)
			{
				viewport.X = 0;
				viewport.Y = 0;
				viewport.Width = k_screen_width;
				viewport.Height = k_screen_height;
				goto viewport_ready;
			}
			scale = 1.0f;
		}
		else
		{
			// A replacement object camera keeps the frame's original bounds.
			if (g_frame_storage.scaled && !g_object_camera_replaces_view)
				scale = g_render_viewport_scale < k_minimum_viewport_scale ? k_minimum_viewport_scale :
					g_render_viewport_scale > 1.0f ? 1.0f : g_render_viewport_scale;
			else
				scale = 1.0f;
		}
		viewport.X = (long)((short)g_frame_storage.left * (double)scale);
		viewport.Y = (long)((short)g_frame_storage.top * (double)scale);
		viewport.Width = (long)(((short)g_frame_storage.right - (short)g_frame_storage.left) * (double)scale);
		viewport.Height = (long)(((short)g_frame_storage.bottom - (short)g_frame_storage.top) * (double)scale);
	}
	else
	{
		D3DSURFACE_DESC desc;
		D3DSurface_GetDesc(target, &desc);
		viewport.X = 0;
		viewport.Y = 0;
		viewport.Width = desc.Width;
		viewport.Height = desc.Height;
	}
viewport_ready:
	viewport.MinZ = 0.0f;
	viewport.MaxZ = 1.0f;
	D3DDevice_SetViewport(&viewport);
}

// Selects a render target as a texture and records the size reported by render_target_get_size, which can
// differ from the texture's size. The frame buffer and _render_target_current_frame select the same texture.
// @retail 0x14f60
void texture_stage_bind_render_target(short stage, short index)
{
	D3DBaseTexture *texture = NULL;
	struct { long width; long height; } dimensions = { 0, 0 };
	render_target_get_size(index, &dimensions.width, &dimensions.height);
	long texture_slot = stage;
	g_texture_stage_dimensions.width[texture_slot] = dimensions.width;
	g_texture_stage_dimensions.height[texture_slot] = dimensions.height;
	switch (index)
	{
	case _render_target_frame_buffer:
		// Each texture stays on its memory, while each frame swap exchanges the buffers' memory and counts one frame.
		// This selects the back buffer unless the settings change rebuilds the textures on an even frame.
		// The next odd frame corrects the selection.
		texture = g_frame_buffer_textures[(g_render_frame_count - 1) % 2];
		break;
	case _render_target_front_buffer:
		texture = g_frame_buffer_textures[g_render_frame_count % 2];
		break;
	case _render_target_small_first:
	case _render_target_radar:
		texture = (D3DBaseTexture *)g_surface_resource_pairs.pairs[0].texture;
		break;
	case _render_target_small_second:
		texture = (D3DBaseTexture *)g_surface_resource_pairs.pairs[1].texture;
		break;
	case _render_target_depth_as_color:
		texture = g_frame_buffer_depth_texture;
		break;
	case _render_target_depth_as_swapped_color:
		texture = g_frame_buffer_depth_alternate_texture;
		break;
	case _render_target_offscreen:
		texture = (D3DBaseTexture *)render_target_get_texture(_render_target_offscreen);
		break;
	case _render_target_screen_copy:
		texture = (D3DBaseTexture *)render_target_get_texture(_render_target_screen_copy);
		break;
	case _render_target_fog_sheets:
		texture = (D3DBaseTexture *)render_target_get_texture(_render_target_fog_sheets);
		break;
	case _render_target_current_frame:
		texture = g_frame_buffer_textures[(g_render_frame_count - 1) % 2];
		break;
	case _render_target_shader_texture:
		texture = (D3DBaseTexture *)render_target_get_texture(_render_target_shader_texture);
		break;
	case _render_target_second_screen_copy:
		texture = (D3DBaseTexture *)render_target_get_texture(_render_target_second_screen_copy);
		break;
	case _render_target_shared_first:
	case _render_target_shared_first + 1:
	case _render_target_shared_first + 2:
	case _render_target_shared_first + 3:
	case _render_target_shared_first + 4:
	case _render_target_shared_last:
		// All six surfaces read back through one texture.
		texture = g_render_shared_target_texture;
		break;
	case _render_target_half_size_first:
	case _render_target_half_size_second:
	case _render_target_quarter_size_first:
	case _render_target_quarter_size_second:
	case _render_target_shadow_map:
	case _render_target_object_shadow:
	case _render_target_object_shadow_blur:
	case _render_target_shadow_shared_128:
	case _render_target_exposure_curve:
	case _render_target_sky_reflection:
	case _render_target_water_refraction:
	case _render_target_filter_first:
	case _render_target_filter_second:
	case _render_target_filter_third:
		texture = (D3DBaseTexture *)render_target_get_texture(index);
		break;
	case _render_target_exposure_sample:
		// The exposure sample leaves this stage without a texture.
		break;
	default: __assume(0);
	}
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][texture_slot] = texture;
}

/* The patterns repeat every 4 by 4 pixels, so opacity has this many steps. */
enum { k_stipple_tile_side = 4, k_stipple_pattern_pixels = k_stipple_tile_side * k_stipple_tile_side };
#define k_stipple_pattern_scale 16.0f  // A fully opaque tile covers all 16 pixels.

/* The order in which the pixels of a block of 4 by 4 are filled as opacity rises */
short_point2d const g_stipple_pixel_order_table[k_stipple_pattern_pixels] =
{
	{0, 0}, {2, 2}, {0, 2}, {2, 0},
	{1, 1}, {3, 3}, {3, 1}, {1, 3},
	{0, 1}, {2, 3}, {3, 0}, {1, 2},
	{1, 0}, {3, 2}, {0, 3}, {2, 1}
};

// Builds the 17 stipple patterns of 32 by 32 pixels, from empty to full, that stand for opacity.
// @retail 0x1c1b0
void stipple_patterns_build(void)
{
	memset(g_shader_input_state.stipple_patterns, 0, sizeof(g_shader_input_state.stipple_patterns));
	for (long count = 0; count <= k_stipple_pattern_pixels; count++)
	{
		long x;
		dword *mask = g_shader_input_state.stipple_patterns[count];
		for (x = 0; x < k_bit_vector_dword_bits; x += k_stipple_tile_side)
		{
			long base = x;
			for (long rows = k_stipple_pattern_rows / k_stipple_tile_side; rows > 0;
				rows--, base += k_bit_vector_dword_bits * k_stipple_tile_side)
			{
				for (long i = 0; i < count; i++)
				{
					long bit = g_stipple_pixel_order_table[i].y * k_bit_vector_dword_bits + base + g_stipple_pixel_order_table[i].x;
					long word_index = bit / k_bit_vector_dword_bits;
					mask[word_index] |= 1 << (bit % k_bit_vector_dword_bits);
				}
			}
		}
	}
}

// Sets the color and depth surfaces if either pointer changes and always returns true.
// is_frame_buffer marks targets in frame or depth buffer memory. Its saved value is never read.
// @retail 0x1cd30
bool render_target_bind_surfaces(D3DSurface *target, D3DSurface *depth, bool is_frame_buffer)
{
	if (g_texture_stage_storage.target != target || g_texture_stage_storage.depth != depth)
	{
		if (g_texture_stage_storage.target && target &&
			target->Common == g_texture_stage_storage.target->Common &&
			target->Format == g_texture_stage_storage.target->Format &&
			target->Size == g_texture_stage_storage.target->Size)
			D3DDevice_SetRenderTargetFast(target, depth, 0);
		else
			D3DDevice_SetRenderTarget(target, depth);
		g_texture_stage_storage.target = target;
		g_texture_stage_storage.depth = depth;
		g_texture_stage_storage.last_target_is_frame_buffer = is_frame_buffer;
	}
	return true;
}

PRIVATE inline real clamp_real(real x, real low, real high);

// Uploads count rows of vertex constants starting at register first.
PRIVATE inline void vertex_constants_apply(long first, real const *values, long count)
{
	D3DDevice_SetVertexShaderConstant(first, values, count);
}

// Gives an opacity, limited to 0 to 1, to the vertices that follow.
PRIVATE inline void apply_vertex_alpha(real alpha)
{
	alpha = clamp_real(alpha, 0.0f, 1.0f);
	D3DDevice::SetVertexData2f(k_vertex_attribute_opacity, alpha, 0.0f);
}

// Gets the stipple pattern for an opacity from 0 to 1.
// @retail 0x1c290
dword *stipple_pattern_for_opacity(real opacity)
{
	long index = real_to_long(opacity * k_stipple_pattern_scale);
	if (index < 0)
		index = 0;
	else if (index > k_stipple_pattern_pixels)
		index = k_stipple_pattern_pixels;
	return g_shader_input_state.stipple_patterns[index];
}

// Sends the shader state's pixel program to the device and clears its changed mark.
// @retail 0x1b050
void shader_state_apply_pixel_program(s_shader_pass_state *state)
{
	D3DDevice_SetPixelShaderProgram(&state->program);
	state->program_changed = false;
}

// Sets the device's pixel shader program.
// @retail 0x15180
void combiner_program_set(D3DPIXELSHADERDEF const *program)
{
	D3DDevice_SetPixelShaderProgram(program);
}

// Uploads the three rows of one transform to the vertex constants of the first node.
// @retail 0x151c0
void vertex_constants_set_transform(real const *constants)
{
	D3DDevice_SetVertexShaderConstantFast(_vertex_constant_nodes, constants, 3);
	g_single_node_upload_unused = 0;
}

// Sets the device's pixel shader program and returns true.
// @retail 0x1ccf0
bool pixel_shader_apply(D3DPIXELSHADERDEF const *program)
{
	D3DDevice_SetPixelShaderProgram(program);
	return true;
}

// Sets the device's pixel shader program and returns true.
// This copy of pixel_shader_apply expands where it is called.
PRIVATE inline bool apply_pixel_shader_program(D3DPIXELSHADERDEF const *program)
{
	D3DDevice::SetPixelShaderProgram(program);
	return true;
}

// Sets the wanted texture of each of the four stages where it differs from the current one.
// @retail 0x1cf50
void texture_stages_apply()
{
	IDirect3DBaseTexture8 **wanted = g_texture_stage_storage.textures[_texture_stage_row_next_draw];
	for (long stage = 0; stage < k_texture_stage_count; wanted++, stage++)
	{
		// This form stands to match the original's code.
		IDirect3DBaseTexture8 **current = wanted - k_texture_stage_count;
		if (*current != *wanted)
		{
			D3DDevice_SetTexture(stage, *wanted);
			*current = *wanted;
		}
	}
}

// Sets the wanted textures of all four stages, whether they changed or not.
// @retail 0x1cf80
void texture_stages_apply_all(void)
{
	for (long stage = 0; stage < k_texture_stage_count; stage++)
	{
		D3DDevice_SetTexture(stage, g_texture_stage_storage.textures[_texture_stage_row_next_draw][stage]);
		g_texture_stage_storage.textures[_texture_stage_row_device][stage] = g_texture_stage_storage.textures[_texture_stage_row_next_draw][stage];
	}
}

// Sets the requested textures, draws using count indices and always returns true.
// @retail 0x1c8a0
bool __stdcall geometry_draw_indexed(D3DPRIMITIVETYPE type, word const *indices, long count)
{
	texture_stages_apply();
	D3DDevice_DrawIndexedVertices(type, count, indices);
	return true;
}

/* A vertex program of the game itself, with the vertex layout that it is used with */
struct s_shader_program
{
	dword const *program;
	long unused04;  /* NONE, never read */
	dword byte_count;
	long immediate_vertex_format;  /* e_vertex_layout */
	real unused10;  /* 1, never read */
};

/* The programs in g_render_builtin_vertex_shader_table */
enum
{
	_built_in_vertex_shader_screen_quad = 0,
	k_built_in_vertex_shader_count
};

extern s_shader_program g_render_builtin_vertex_shader_table[k_built_in_vertex_shader_count];

// Returns the vertex program at index and optionally its length in 16-byte instructions.
// NONE for tag selects a built-in program, whose index is then _built_in_vertex_shader_screen_quad.
// @retail 0x1c2e0
dword const *vertex_shader_get_program(long tag, long index, long *count)
{
	dword const *result;
	if (tag != NONE)
	{
		s_vertex_shader_entry *entry = &((s_vertex_shader_tag *)g_tag_instances[tag & k_tag_index_mask].bytes)->entries[index];
		result = entry->program;
		if (count)
			*count = entry->byte_count >> k_vertex_instruction_size_shift;
	}
	else
	{
		result = g_render_builtin_vertex_shader_table[index].program;
		if (count)
			*count = g_render_builtin_vertex_shader_table[index].byte_count >> k_vertex_instruction_size_shift;
	}
	return result;
}

/* The kinds of vertices that a vertex shader tag has programs for, called modes below. The vertex_kind of a section
   of geometry is one of them. The first two count as rigid geometry, the others as skinned geometry, whose vertices
   can follow several nodes of the model (render_queue.cpp). */
enum
{
	_vertex_kind_rigid = 0,
	_vertex_kind_follows_one_node = 1,
	_vertex_kind_skinned = 2,
	_vertex_kind_skinned_by_section = 3,  /* the section names the program (s_geometry_part_summary) */
};

// Returns the index of the vertex program for a mode. The first three modes have the program of their own number.
// _vertex_kind_skinned_by_section requires a valid tag and returns variant_index + 2 if in range, even for an empty
// entry, else 0.
// @retail 0x1cb20
inline long vertex_shader_get_variant(long mode, dword variant_index, long tag)
{
	dword const *variant_index_reference = &variant_index;
	switch (mode)
	{
	case _vertex_kind_follows_one_node: return 1;
	case _vertex_kind_skinned: return 2;
	case _vertex_kind_skinned_by_section:
		if (*variant_index_reference + 2 < ((s_vertex_shader_tag *)g_tag_instances[tag & k_tag_index_mask].bytes)->entry_count)
			return *variant_index_reference + 2;
	case _vertex_kind_rigid: return 0;
	default: __assume(0);
	}
}

// Gets a mask of the inputs that a vertex program reads.
// @retail 0x1cb70
dword vertex_shader_get_input_mask(long tag, long index)
{
	dword result = 0;
	s_vertex_shader_entry *entry = &((s_vertex_shader_tag *)g_tag_instances[tag & k_tag_index_mask].bytes)->entries[index];
	for (dword i = 0; i < entry->input_count; i++)
		result |= 1 << entry->inputs[i];
	return result;
}

// Sends what changed in the vertex streams, input layouts and vertex program to the device.
// The next stream added is then stream zero of the next draw.
// Rebuilding the inputs can clear descriptors_changed before either device call.
// In that case only streams_changed requests new stream bindings and only program_changed
// requests another selection of the vertex program.
// @retail 0x1c710
void __stdcall vertex_shader_apply(void *shader_cache)
{
	s_shader_cache *state = (s_shader_cache *)shader_cache;
	bool changed = false;
	if (state->descriptors_changed)
		vertex_shader_build_inputs(state, (s_vertex_input_attribute *)state->vertex_attributes);
	if (state->descriptors_changed || state->streams_changed)
	{
		D3DDevice_SetVertexShaderInputDirect(
			state->stream_count > 0 ? (D3DVERTEXATTRIBUTEFORMAT *)state->vertex_attributes : NULL,
			state->stream_count,
			state->stream_count > 0 ? (D3DSTREAM_INPUT *)state->streams : NULL);
		state->streams_changed = false;
		changed = true;
	}
	if (state->program_changed || state->descriptors_changed)
	{
		changed = true;
		D3DDevice_SelectVertexShaderDirect((D3DVERTEXATTRIBUTEFORMAT *)state->vertex_attributes, state->program_start);
		state->program_changed = false;
	}
	state->stream_count = 0;
	if (changed)
		state->descriptors_changed = false;
}

// Initializes the vertex shader cache. All eight program slots start empty and no vertex streams are selected.
// @retail 0x1c4a0
s_shader_cache::s_shader_cache()
{
	streams_changed = false;
	descriptors_changed = false;
	stream_count = 0;
	for (long i = 0; i < k_vertex_shader_binding_count; i++)
	{
		bindings[i].unused_slot_state = NONE;
		bindings[i].tag = NONE;
		bindings[i].index = NONE;
	}
	active = NONE;
	for (long j = 0; j < k_vertex_stream_count; j++)
		wanted[j] = NULL;
	for (long k = 0; k < k_vertex_stream_count; k++)
	{
		streams[k].offset = 0;
		streams[k].stride = 0;
		streams[k].vertex_source = 0;
	}
}

// Clears all vertex streams and their layouts and marks them as changed.
// @retail 0x1c6b0
void vertex_streams_reset(void *shader_cache)
{
	s_shader_cache *state = (s_shader_cache *)shader_cache;
	state->stream_count = 0;
	state->streams_changed = true;
	state->descriptors_changed = true;
	for (long i = 0; i < k_vertex_stream_count; i++)
	{
		state->streams[i].offset = 0;
		state->streams[i].stride = 0;
		state->streams[i].vertex_source = 0;
	}
	state->descriptors_changed = true;
	memset(state->current, 0, sizeof(state->current));
	memset(state->wanted, 0, sizeof(state->wanted));
}

// Makes a vertex program the one for the draws that follow. Only a change of tag or program index loads it, into slot
// 0, and clears the streams and current layouts.
// @retail 0x1c590
void vertex_shader_load(s_shader_cache *state, long tag, long index)
{
	long count;
	dword const *program = vertex_shader_get_program(tag, index, &count);
	state->active = 0;
	if (state->bindings[0].tag != tag || state->bindings[0].index != index)
	{
		state->bindings[0].unused_load_word = 0;
		state->bindings[0].tag = tag;
		state->bindings[0].index = index;
		state->bindings[0].unused_slot_state = 0;
		D3DDevice_LoadVertexShaderProgram(program, 0);
		state->program_start = 0;
		state->program_changed = true;
		memset(state->current, 0, sizeof(state->current));
		state->descriptors_changed = true;
		for (long i = 0; i < k_vertex_stream_count; i++)
		{
			state->streams[i].offset = 0;
			state->streams[i].stride = 0;
			state->streams[i].vertex_source = 0;
		}
		state->streams_changed = true;
		state->stream_count = 0;
	}
}

// Adds the next vertex stream with its layout, and marks what changed.
// @retail 0x1c620
inline void vertex_stream_add(s_shader_cache *state, long buffer, long stride, long offset, byte const *layout)
{
	long index = state->stream_count;
	if (state->streams[index].stride != stride || state->streams[index].vertex_source != buffer || state->streams[index].offset != offset)
	{
		state->streams[index].offset = offset;
		state->streams[index].stride = stride;
		state->streams[index].vertex_source = buffer;
		state->streams_changed = true;
	}
	state->wanted[index] = layout;
	if (state->current[index] != layout)
		state->descriptors_changed = true;
	state->stream_count++;
}

byte g_vertex_compression_reset_needed;

// Loads the program of a vertex shader tag that suits a mode, and returns its input mask.
// @retail 0x1cbb0
dword vertex_shader_select_variant(long mode, dword variant_index, long tag)
{
	long const *mode_reference = &mode;
	long selected = vertex_shader_get_variant(*mode_reference, variant_index, tag);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, tag, selected);
	return vertex_shader_get_input_mask(tag, selected);
}

// Loads one of the global vertex shaders in the variant for a mode, and returns its input mask.
// @retail 0x1cbe0
inline dword vertex_shader_select_global_variant(long mode, dword variant_index, long slot_index)
{
	s_tag_reference *slot = &render_globals_get()->vertex_shaders[slot_index];
	long selected = vertex_shader_get_variant(mode, variant_index, slot->tag_index);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, slot->tag_index, selected);
	return vertex_shader_get_input_mask(slot->tag_index, selected);
}

// Loads one of the global vertex shaders and returns its input mask.
// @retail 0x1cc30
dword vertex_shader_select_global(long index)
{
	s_tag_reference *slot = &render_globals_get()->vertex_shaders[index];
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, slot->tag_index, 0);
	return vertex_shader_get_input_mask(slot->tag_index, 0);
}

// Loads a global vertex shader and returns the mask of inputs it reads.
// This copy of vertex_shader_select_global expands where it is called.
PRIVATE inline dword select_global_vertex_shader(long index)
{
	s_tag_reference *slot = &render_globals_get()->vertex_shaders[index];
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, slot->tag_index, 0);
	return vertex_shader_get_input_mask(slot->tag_index, 0);
}

// Clears the slot of a vertex program when the cache throws its block out. The low word of the handle is the slot.
// @retail 0x1c7f0
void __stdcall vertex_shader_cache_release_block(long block_handle)
{
	long const *reference = &block_handle;
	s_shader_binding *binding = &((s_shader_cache *)g_shader_cache.binding_cache)->bindings[*reference & k_record_pool_index_mask];
	binding->unused_slot_state = NONE;
	binding->tag = NONE;
	binding->index = NONE;
}

#include "physical_memory.h"

s_page_cache_allocator *g_vertex_shader_cache;

/* The instructions of the graphics device's vertex programs, all programs together */
enum { k_vertex_instruction_limit = 136 };

// Tells the program cache whether a block is in use. The answer is always false, so only the allocator's age check
// protects recent programs.
PRIVATE bool __stdcall shader_block_busy(long block_handle)
{
	return false;
}

// Clears the cached texture bindings and target and creates the cache of vertex programs.
// @retail 0x1c810
void vertex_shader_cache_initialize(void)
{
	g_texture_stage_storage.unused_cache_flag = false;
	g_texture_stage_storage.target = NULL;
	g_texture_stage_storage.depth = NULL;
	g_texture_stage_storage.last_target_is_frame_buffer = false;
	memset(g_texture_stage_storage.textures[_texture_stage_row_device], 0, sizeof(g_texture_stage_storage.textures[_texture_stage_row_device]));
	memset(g_texture_stage_storage.textures[_texture_stage_row_next_draw], 0, sizeof(g_texture_stage_storage.textures[_texture_stage_row_next_draw]));
	g_vertex_shader_cache = physical_memory_new("vertex shader lruv cache", k_vertex_instruction_limit, 0, k_vertex_shader_binding_count,
		vertex_shader_cache_release_block, shader_block_busy, NULL, g_memory_virtual_allocator);
}

// Mixes the four bytes of a key into a hash.
// @retail 0x1e8c0
long __stdcall transparent_plane_key_hash(char const *key)
{
	char const *const *reference = &key;
	return (*reference)[3] * 59 + (*reference)[2] * 53 + (*reference)[1] * 43 + (*reference)[0] * 17;
}

/* The key of a transparent plane (s_transparent_plane), with is_instance and part read as one word */
struct s_transparent_plane_key
{
	word index;
	word flags;  /* is_instance in bit 0, part above it */
};
enum { k_transparent_plane_is_instance_flag = 1 };

// Returns 1 for the same part of the same cluster or instanced geometry definition, else 0.
// @retail 0x1e8f0
long __stdcall transparent_plane_key_equal(s_transparent_plane_key const *first, s_transparent_plane_key const *second)
{
	s_transparent_plane_key const *const *first_reference = &first;
	s_transparent_plane_key const *const *second_reference = &second;
	word second_flags = (*second_reference)->flags;
	word first_flags = (*first_reference)->flags;
	if ((bool)(second_flags & k_transparent_plane_is_instance_flag) == (bool)(first_flags & k_transparent_plane_is_instance_flag) &&
		(*first_reference)->index == (*second_reference)->index &&
		(short)((first_flags ^ second_flags) & ~k_transparent_plane_is_instance_flag) == 0)
		return 1;
	return 0;
}

/* The part of a queued item that the functions that take one fill in. s_transparent_draw_item names the rest.
   The queueing functions cast from this type to that one, because their compiled code changes with a single type. */
struct s_transparent_queue_item
{
	long type;
	real depth;
	long flags;
	byte has_sort_plane;
	byte remaining_item_data[0x63];
};
CHECK_OFFSET(s_transparent_queue_item, depth, 4);
CHECK_OFFSET(s_transparent_queue_item, flags, 8);

/* A whole item of the transparent queue: what the sort compares, then the callback that draws the item and its data.
   s_transparent_material_item (render_queue.h) names what the payload holds for a material. */
struct s_transparent_draw_item
{
	long type;  /* Lower types draw first. */
	real depth;  /* Negated camera depth, with any sort bias applied, so that distant items sort first. */
	long flags;
	byte has_sort_plane;
	byte unknown0d[3];
	plane3f sort_plane;
	void (__stdcall *callback)(void *);  /* Takes the payload. */
	byte payload[0x40];
	point3f position;
};
CHECK_SIZE(s_transparent_draw_item, sizeof(s_transparent_queue_item));
CHECK_OFFSET(s_transparent_draw_item, sort_plane, 0x10);
CHECK_OFFSET(s_transparent_draw_item, callback, 0x20);
CHECK_OFFSET(s_transparent_draw_item, position, 0x64);

enum
{
	k_transparent_queue_limit = 1024,
	k_transparent_plane_bucket_count = 4096,
	k_transparent_plane_limit = 2048
};

s_transparent_queue_state g_transparent_queue;

/* Each part of a cluster or an instanced geometry definition can have a sort plane. */
struct s_transparent_plane
{
	short index;
	word is_instance : 1;
	word part : 15;
	plane3f sort_plane;
};
CHECK_OFFSET(s_transparent_plane, sort_plane, 4);

// Returns the part's sort plane or null. For instances, the caller transforms it to world coordinates.
// @retail 0x1e280
plane3f *transparent_plane_find(short index, bool is_instance, short part)
{
	s_transparent_plane key;
	key.index = index;
	key.is_instance = is_instance;
	key.part = (word)part;
	hash_node *node = hash_table_lookup_node(g_transparent_plane_table, &key);
	// The address of sort_plane is worked out in bytes, since the plain field gives visible_part_get_sort_info other
	// code.
	if (node && node->key)
		// Byte addressing keeps the original code when this lookup is inlined in visible_part_get_sort_info.
		return (plane3f *)((byte *)node->key + (long)offsetof(s_transparent_plane, sort_plane));
	return 0;
}

// Frees the transparent plane table and any allocated draw queue. The table must exist.
// @retail 0x1e310
void transparent_queue_dispose(void)
{
	if (g_transparent_queue.records)
	{
		if (!VirtualFree(g_transparent_queue.records, 0, MEM_RELEASE))
			GetLastError();
		if (!VirtualFree(g_transparent_queue.sorted_indices, 0, MEM_RELEASE))
			GetLastError();
	}
	g_transparent_plane_table->allocator->deallocate(g_transparent_plane_table);
	g_transparent_plane_table = 0;
}

// Takes the next free item of the transparent queue, or null when all 1024 are used.
// @retail 0x1e2d0
s_transparent_queue_item *transparent_queue_new_item(void)
{
	s_transparent_queue_item *result = 0;
	if (g_transparent_queue.count < k_transparent_queue_limit)
	{
		result = &g_transparent_queue.records[g_transparent_queue.count];
		result->type = 0;
		g_transparent_queue.count++;
		result->has_sort_plane = 0;
	}
	else if (g_transparent_queue.has_not_overflowed)
		g_transparent_queue.has_not_overflowed = false;
	return result;
}

/* Takes the next free item from the transparent queue or returns null when the queue is full.
   The inline copies of transparent_queue_new_item differ in how they clear and count records.
   They are written this way to match the original's code. */
PRIVATE __forceinline s_transparent_queue_item *transparent_queue_new_item_clear_type(void)
{
	s_transparent_queue_item *result = 0;
	if (g_transparent_queue.count < k_transparent_queue_limit)
	{
		result = &g_transparent_queue.records[g_transparent_queue.count];
		memset(&result->type, 0, sizeof(result->type));
		g_transparent_queue.count++;
		result->has_sort_plane = 0;
	}
	else if (g_transparent_queue.has_not_overflowed)
		g_transparent_queue.has_not_overflowed = false;
	return result;
}

// Reserves an item or returns null when the queue is full.
// This copy of transparent_queue_new_item expands where it is called.
PRIVATE __forceinline s_transparent_queue_item *transparent_queue_new_item_inline(void)
{
	s_transparent_queue_item *result = 0;
	if (g_transparent_queue.count < k_transparent_queue_limit)
	{
		result = &g_transparent_queue.records[g_transparent_queue.count];
		result->type = 0;
		g_transparent_queue.count++;
		result->has_sort_plane = 0;
	}
	else if (g_transparent_queue.has_not_overflowed)
		g_transparent_queue.has_not_overflowed = false;
	return result;
}

// Returns the middle between the two values of a pair.
PRIVATE inline real render_bounds_midpoint(real const *pair)
{
	return (pair[0] + pair[1]) * 0.5f;
}

// Uploads scales and offsets that map compressed positions and texture coordinates from -1 to 1
// back to their bounds. Supply minimum and maximum pairs for x, y, z, u and v.
// @retail 0x1cdd0
void vertex_compression_set_constants(real const *bounds, long flags)
{
	// The first row is the scale of positions, the second their offset. The third holds the scale and the
	// offset of texture coordinates.
	real constants[12];
	constants[0] = 1.0f;
	constants[1] = 1.0f;
	constants[2] = 1.0f;
	constants[3] = 1.0f;
	constants[4] = 0.0f;
	constants[5] = 0.0f;
	constants[6] = 0.0f;
	constants[7] = 0.0f;
	constants[8] = 1.0f;
	constants[9] = 1.0f;
	constants[10] = 0.0f;
	constants[11] = 0.0f;
	bool active = false;
	if ((flags & (k_compressed_positions_flag | k_compressed_texture_coordinates_flag)) && bounds)
	{
		active = true;
		if (flags & k_compressed_positions_flag)
		{
			constants[0] = (bounds[1] - bounds[0]) * 0.5f;
			constants[1] = (bounds[3] - bounds[2]) * 0.5f;
			constants[2] = (bounds[5] - bounds[4]) * 0.5f;
			constants[3] = 1.0f;
			constants[4] = (bounds[1] + bounds[0]) * 0.5f;
			constants[5] = (bounds[2] + bounds[3]) * 0.5f;
			constants[6] = (bounds[4] + bounds[5]) * 0.5f;
			constants[7] = 0.0f;
		}
		if (flags & k_compressed_texture_coordinates_flag)
		{
			constants[8] = (bounds[7] - bounds[6]) * 0.5f;
			constants[9] = (bounds[9] - bounds[8]) * 0.5f;
			constants[10] = (bounds[6] + bounds[7]) * 0.5f;
			constants[11] = render_bounds_midpoint(bounds + 8);
		}
	}
	// Reset once on the first uncompressed call after frame setup or a compressed upload.
	if (active || g_vertex_compression_reset_needed)
	{
		D3DDevice_SetVertexShaderConstantFast(_vertex_constant_compression, constants, 3);
		g_vertex_compression_reset_needed = active;
	}
}

/* Each vertex layout starts with its number, followed by pairs of input type and format.
   See e_vertex_input_type and e_vertex_element_format in vertex_inputs.h. The vertex program
   determines which register receives each input type. For example, the last pair in the screen quad
   layout (0x24) is 0x0e, 0x11. It supplies a four-byte color to register 9 of a built-in program.
   In place of an input type, 0xfe skips as many bytes as the second value says and 0xff ends the layout. */
extern byte const g_vertex_stream_descriptor_table[k_vertex_layout_count][k_vertex_layout_bytes] =
{
	{ 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x01, 0x00, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x02, 0x00, 0x0e, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x03, 0x00, 0x02, 0x01, 0x04, 0xfe, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x04, 0x00, 0x0e, 0x01, 0x04, 0xfe, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x05, 0x00, 0x02, 0x01, 0x05, 0x02, 0x05, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x06, 0x00, 0x0e, 0xfe, 0x02, 0x01, 0x05, 0x02, 0x05, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x07, 0x00, 0x02, 0x01, 0x06, 0xfe, 0x01, 0x02, 0x06, 0xfe, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x08, 0x00, 0x0e, 0x01, 0x06, 0x02, 0x06, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x09, 0x00, 0x02, 0x01, 0x07, 0x02, 0x07, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0a, 0x00, 0x0e, 0xfe, 0x02, 0x01, 0x07, 0x02, 0x07, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0b, 0x01, 0x04, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0c, 0x01, 0x05, 0x02, 0x05, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0d, 0x01, 0x06, 0x02, 0x06, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0e, 0x01, 0x07, 0x02, 0x07, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0f, 0x0a, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x10, 0x0a, 0x0e, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x11, 0x0a, 0x02, 0x0b, 0x04, 0xfe, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x12, 0x0a, 0x0e, 0x0b, 0x04, 0xfe, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x13, 0x0d, 0x04, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x14, 0x00, 0x02, 0xfe, 0x04, 0x10, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x15, 0x00, 0x0e, 0xfe, 0x02, 0x10, 0x0f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x16, 0x00, 0x02, 0x01, 0x04, 0xfe, 0x03, 0x10, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x17, 0x00, 0x0e, 0x01, 0x04, 0xfe, 0x01, 0x10, 0x0f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x18, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x19, 0x03, 0x0d, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1a, 0x04, 0x02, 0x05, 0x02, 0x06, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1b, 0x04, 0x10, 0x05, 0x10, 0x06, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1c, 0x07, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1d, 0x07, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1e, 0x09, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1f, 0x09, 0x0d, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x20, 0x03, 0x01, 0x04, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x21, 0x03, 0x0d, 0x04, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x22, 0x03, 0x01, 0x04, 0x10, 0x05, 0x10, 0x06, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x23, 0x03, 0x0d, 0x04, 0x10, 0x05, 0x10, 0x06, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x24, 0x00, 0x01, 0x03, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x25, 0x00, 0x03, 0x03, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x26, 0x00, 0x03, 0x01, 0x01, 0x02, 0x01, 0x03, 0x01, 0x04, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x27, 0x00, 0x02, 0x03, 0x0d, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x28, 0x00, 0x02, 0x03, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x29, 0x00, 0x02, 0x03, 0x02, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2a, 0x00, 0x03, 0x01, 0x02, 0x02, 0x00, 0x03, 0x03, 0x04, 0x02, 0x05, 0x01, 0x06, 0x03, 0x07, 0x03, 0x09, 0x11, 0xff, 0x00 },
	{ 0x2b, 0x00, 0x0b, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2c, 0x00, 0x02, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2d, 0x00, 0x02, 0x03, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2e, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2f, 0x0e, 0x06, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x30, 0x08, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x31, 0x00, 0x03, 0x03, 0x01, 0x0e, 0x11, 0x0f, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x32, 0x00, 0x02, 0x04, 0x02, 0x06, 0x02, 0x05, 0x02, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x33, 0x00, 0x02, 0x04, 0x10, 0x06, 0x10, 0x05, 0x10, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x34, 0x00, 0x02, 0x03, 0x01, 0x09, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x35, 0x00, 0x02, 0x03, 0x0d, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x36, 0x00, 0x02, 0x11, 0x02, 0x12, 0x02, 0x03, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x37, 0x00, 0x02, 0x11, 0x10, 0x12, 0x10, 0x03, 0x0d, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x38, 0x13, 0x00, 0x14, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x39, 0x13, 0x08, 0x14, 0x0f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3a, 0x00, 0x01, 0x01, 0x01, 0x05, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3b, 0x00, 0x02, 0x04, 0x02, 0x06, 0x02, 0x05, 0x02, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3c, 0x00, 0x02, 0x04, 0x02, 0x06, 0x02, 0x05, 0x02, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3d, 0x00, 0x02, 0x04, 0x10, 0x06, 0x10, 0x05, 0x10, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3e, 0x00, 0x03, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
};

// One row per e_render_mode. The columns are the fields of s_render_mode_pass. render_mode_begin ignores the sixth
// (unused14), eighth (unknown1a) and tenth (unknown20). The sixth is not the number of the mode, which is that of the row:
// several rows share a value. The tenth holds the next row's number, or the bits of 0.0001 in the last row.
s_render_mode_pass const g_render_mode_pass_table[k_render_mode_count] =
{
	{ NONE, 0, 0, 0.0f, 0, -1, _stipple_mode_off, 0, NONE, 1 },  /* none */
	{ _render_target_offscreen, k_clear_color, 0, 0.0f, 0, 2, _stipple_mode_on, 0, _render_queue_view, 2 },  /* offscreen */
	{ NONE, 0, 0, 0.0f, 0, 14, _stipple_mode_on, 0, _render_queue_view, 3 },  /* after lights */
	{ NONE, 0, 0, 0.0f, 0, 3, _stipple_mode_on, 0, _render_queue_view, 4 },  /* lightmap */
	{ NONE, 0, 0, 0.0f, 0, 3, _stipple_mode_off, 0, _render_queue_view, 5 },
	{ NONE, 0, 0, 0.0f, 0, 4, _stipple_mode_off, 0, _render_queue_view, 6 },  /* light transfer */
	{ NONE, k_clear_alpha, 0, 0.0f, 0, 5, _stipple_mode_off, 0, _render_queue_view, 7 },  /* water */
	{ NONE, 0, 0, 0.0f, 0, 6, _stipple_mode_off, 0, _render_queue_view, 8 },  /* last before lights */
	{ NONE, 0, 0, 0.0f, 0, 7, _stipple_mode_off, 0, _render_queue_view, 9 },  /* before lights */
	{ NONE, 0, 0, 0.0f, 0, 8, _stipple_mode_off, 0, _render_queue_shadow_casters, 0xa },
	{ NONE, 0, 0, 0.0f, 0, 9, _stipple_mode_off, 0, _render_queue_shadow_casters, 0xb },  /* shadow casters */
	{ NONE, 0, 0, 0.0f, 0, 10, _stipple_mode_off, 0, _render_queue_lit, 0xc },  /* shadow receivers */
	{ NONE, 0, 0, 0.0f, 0, 11, _stipple_mode_off, 0, _render_queue_lit, 0xd },  /* light color */
	{ NONE, 0, 0, 0.0f, 0, 12, _stipple_mode_off, 0, _render_queue_lit, 0xe },  /* light second color */
	{ _render_target_offscreen, 0, 0, 0.0f, 0, 13, _stipple_mode_off, 0, _render_queue_lit, 0xf },  /* light offscreen */
	{ NONE, 0, 0, 0.0f, 0, 15, _stipple_mode_on, 0, _render_queue_view, 0x10 },  /* transparent */
	{ NONE, 0, 0, 0.0f, 0, 16, _stipple_mode_off, 0, _render_queue_view, 0x11 },  /* fog */
	{ NONE, k_clear_alpha, 0, 0.0f, 0, 18, _stipple_mode_off, 0, _render_queue_view, 0x12 },  /* bloom mask */
	{ NONE, 0, 0, 0.0f, 0, 15, _stipple_mode_on, 0, _render_queue_view, 0x13 },  /* transparent object */
	{ _render_target_depth_as_color, 0, 0, 0.0f, 0, 15, _stipple_mode_off, 0, _render_queue_view, 0x14 },  /* transparent object fog */
	{ NONE, 0, 0, 0.0f, 0, 14, _stipple_mode_off, 0, _render_queue_view, 0x15 },  /* second before lights */
	{ NONE, 0, 0, 0.0f, 0, 15, _stipple_mode_off, 0, _render_queue_view, 0x16 },  /* object overlay */
	{ NONE, 0, 0, 0.0f, 0, 24, _stipple_mode_off, 0, _render_queue_view, 0x17 },
	{ NONE, 0, 0, 0.0f, 0, 25, _stipple_mode_off, 0, _render_queue_view, 0x18 },
	{ NONE, 0, 0, 0.0f, 0, 26, _stipple_mode_off, 0, _render_queue_view, 0x38d1b717 },  /* interface */
};

// The built-in program that draws screen quads: a header word, with the count 21 (0x15) in its high half, and 21
// instructions of four words. vertex_shader_get_program divides the byte count by 16, which drops the header.
// render_device_initialize selects its layout, _vertex_layout_screen_quad.
extern dword const g_vertex_shader_builtin_code[85] =
{
	0x00152078, 0x00000000, 0x0056e000, 0x7c2a1000, 0x2ca00000,
	0x00000000, 0x0056e0aa, 0x7c021000, 0x23a00000, 0x00000000,
	0x00570000, 0x8c2a1000, 0x2cb00000, 0x00000000, 0x0096e615,
	0x38aaf856, 0x9ca00000, 0x00000000, 0x0096e601, 0x39fefaae,
	0x93a00000, 0x00000000, 0x00970615, 0x38ab1856, 0xdcb00000,
	0x00000000, 0x00d6201b, 0x08363800, 0x20b08800, 0x00000000,
	0x00d6401b, 0x08365800, 0x20b04800, 0x00000000, 0x00d6601b,
	0x08367800, 0x20b02800, 0x00000000, 0x00d6801b, 0x08369800,
	0x20b01800, 0x00000000, 0x02575215, 0xa42b586e, 0x6ca0f81c,
	0x00000000, 0x065740ab, 0xa5575bff, 0x13a10000, 0x00000000,
	0x00576015, 0xb42b7800, 0x2cb00000, 0x00000000, 0x00770015,
	0xa40012fe, 0x3ca00000, 0x00000000, 0x007720ab, 0xa4001006,
	0x73a00000, 0x00000000, 0x00772015, 0xb40012fe, 0x7cb00000,
	0x00000000, 0x0041401a, 0xc4355800, 0x20b0e800, 0x00000000,
	0x0056a015, 0xa42ab800, 0x2090c848, 0x00000000, 0x0056c0bf,
	0xa42ad800, 0x20a0c850, 0x00000000, 0x0056c015, 0xb57ed800,
	0x20a0c858, 0x00000000, 0x0081601a, 0xc5fe286a, 0xf0b0e801,
};

s_shader_program g_render_builtin_vertex_shader_table[k_built_in_vertex_shader_count] =
{
	{ g_vertex_shader_builtin_code, NONE, sizeof(g_vertex_shader_builtin_code), NONE, 1.0f }
};

// Adds a stream of vertices from its description.
// @retail 0x1cda0
void vertex_stream_add_buffer(s_stream_description const *stream)
{
	vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, stream->buffer, stream->stride,
		stream->offset, g_vertex_stream_descriptor_table[stream->format]);
}

/* What the console reports about its video output */
enum
{
	k_video_standard_pal = 3,
	k_video_widescreen_flag = 1,
	k_video_480p_flag = 8,
	_video_letterbox_bit = 4,
	k_video_60_hertz_flag = 0x40,
};

byte g_video_letterbox_enabled, g_video_standard_is_pal, g_video_480p_enabled;
bool g_video_progressive_enabled;

// Reads the video standard, widescreen, letterbox and 480p settings and the PAL refresh rate.
// The 480p flag sets both progressive indicators.
// @retail 0x123b0
void video_settings_read(void)
{
	dword standard = XGetVideoStandard();
	dword flags = XGetVideoFlags();
	if (standard == k_video_standard_pal)
		g_video_refresh_rate = (byte)flags & k_video_60_hertz_flag ? 60 : 50;
	byte is_widescreen = (byte)(flags & k_video_widescreen_flag);
	byte is_letterbox = (byte)((flags >> _video_letterbox_bit) & 1);
	flags &= k_video_480p_flag;
	g_video_widescreen_enabled = is_widescreen;
	g_video_letterbox_enabled = is_letterbox;
	g_video_progressive_enabled = (long)flags != 0;
	g_video_480p_enabled = flags ? 1 : 0;
	g_video_standard_is_pal = standard == k_video_standard_pal;
}

long g_render_unbind_unused_value = NONE; /* render_device_unbind_resources sets it to NONE again. Nothing reads it. */

// Unbinds the textures, index buffer and pixel shader and clears the pending texture bindings.
// @retail 0x13cd0
void render_device_unbind_resources(void)
{
	g_render_unbind_unused_value = NONE;
	memset(g_texture_stage_storage.textures[_texture_stage_row_next_draw], 0, sizeof(g_texture_stage_storage.textures[_texture_stage_row_next_draw]));
	texture_stages_apply();
	D3DDevice_SetIndices(0, 0);
	D3DDevice_SetPixelShader(0);
}

bool render_target_create_temporary(long index, long width, long height);
bool render_target_is_available(long index);

// Fades the saved screen over the new frame, first copying the camera rectangle if requested.
// An unavailable copy target resets all timed effects.
// @retail 0x13b90
void saved_screen_fade_draw(void)
{
	s_timed_effect_globals *state = timed_effect_update(NULL);
	if (state && state->fade_strength > 0.0f)
	{
		if (state->is_capture_requested)
		{
			if ((g_render_targets[_render_target_screen_copy].data || render_target_create_temporary(_render_target_screen_copy, k_screen_width, k_screen_height)) && render_target_is_available(_render_target_screen_copy))
			{
				render_target_copy(g_render_main_target_index, _render_target_screen_copy);
				timed_effect_finish_screen_capture();
			}
			else
				timed_effect_reset();
		}
		render_filter_fade_saved_frame(state->fade_strength, state->current_fade_exponent);
	}
}

// Clears a 640 by 480 area of the current target to black, whatever the viewport is.
// @retail 0x14ac0
void render_target_clear_full_screen(void)
{
	D3DVIEWPORT8 viewport;
	D3DVIEWPORT8 saved;
	viewport.X = 0;
	viewport.Y = 0;
	viewport.Width = k_screen_width;
	viewport.Height = k_screen_height;
	viewport.MinZ = 0.0f;
	viewport.MaxZ = 1.0f;
	D3DDevice_GetViewport(&saved);
	D3DDevice_SetViewport(&viewport);
	D3DDevice_Clear(0, 0, k_device_clear_color, 0, 0.0f, 0);
	D3DDevice_SetViewport(&saved);
}

long g_render_main_target_index;

#define k_clear_channel_mask 0x1e
#define k_device_depth_stencil_mask 3
enum { k_clear_channel_shift = 3, k_clear_depth_stencil_shift = 5 };

// Clears the chosen parts of the current target using the k_clear_ flags in render_targets.h.
// For a scaled frame with the frame buffer as main target, first clears 640 by 480 pixels
// at the origin to black.
// @retail 0x14b60
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil)
{
	// The four channels lie three bits higher in the device's flags, depth and stencil five bits lower.
	dword clear_flags = (flags & k_clear_color ? k_device_clear_color : 0) |
		((flags & k_clear_channel_mask) << k_clear_channel_shift) |
		((flags >> k_clear_depth_stencil_shift) & k_device_depth_stencil_mask);
	if (clear_flags)
	{
		if (g_frame_storage.scaled && !g_render_main_target_index)
			render_target_clear_full_screen();
		D3DDevice_Clear(0, NULL, clear_flags, color, depth, stencil);
	}
}

// These linear formats have no entry in the bitmap format table. The names give the channels from the highest
// bit down. The alternate view of the depth buffer, k_linear_swapped_color_format, holds 0x3f in bits 8 to 15.
enum
{
	k_device_format_red_8_blue_8_linear = 0x16,
	k_device_format_color_5_no_alpha_linear = 0x1c,
	k_device_format_gray_16_linear = 0x35,
	k_device_format_red_6_green_5_blue_5_linear = 0x37,
	k_device_format_color_5_alpha_1_linear = 0x3d,
	k_device_format_color_4_alpha_4_linear = 0x3e,
	k_device_format_alpha_blue_green_red_linear = 0x3f,
	k_device_format_blue_green_red_alpha_linear = 0x40,
	k_device_format_red_green_blue_alpha_linear = 0x41,
};

// Maps a device format to an e_bitmap_format or NONE and reports whether it is linear.
// Linear formats give NONE. The linear flag misses the depth and own-color formats in bitmap_layout.h.
// The caller tells whether a palette holds surface normals, which the format does not say.
// @retail 0x1d4b0
void bitmap_format_from_surface_format(long format, bool palette_contains_normals, long *result, bool *linear)
{
	*linear = false;
	// A linear image stores its pixels row by row. The second switch maps only nonlinear formats.
	switch (format)
	{
	case k_device_format_alpha_1_color_5_linear:
	case k_device_format_red_5_green_6_blue_5_linear:
	case k_device_format_color_linear:
	case k_device_format_gray_8_linear:
	case k_device_format_red_8_blue_8_linear:
	case k_device_format_two_channels_linear:
	case k_device_format_alpha_gray_8_linear:
	case k_device_format_color_5_no_alpha_linear:
	case k_device_format_alpha_4_color_4_linear:
	case k_device_format_color_no_alpha_linear:
	case k_device_format_alpha_8_linear:
	case k_device_format_alpha_8_gray_8_linear:
	case k_device_format_gray_16_linear:
	case k_device_format_red_6_green_5_blue_5_linear:
	case k_device_format_color_5_alpha_1_linear:
	case k_device_format_color_4_alpha_4_linear:
	case k_device_format_alpha_blue_green_red_linear:
	case k_device_format_blue_green_red_alpha_linear:
	case k_device_format_red_green_blue_alpha_linear:
		*linear = true;
		break;
	}
	*result = NONE;
	switch (format)
	{
	case k_device_format_alpha_8: *result = _bitmap_format_alpha_8; break;
	case k_device_format_gray_8: *result = _bitmap_format_gray_8; break;
	case k_device_format_alpha_gray_8: *result = _bitmap_format_alpha_gray_8; break;
	case k_device_format_alpha_8_gray_8: *result = _bitmap_format_alpha_8_gray_8; break;
	case k_device_format_red_5_green_6_blue_5: *result = _bitmap_format_red_5_green_6_blue_5; break;
	case k_device_format_alpha_1_color_5: *result = _bitmap_format_alpha_1_color_5; break;
	case k_device_format_alpha_4_color_4: *result = _bitmap_format_alpha_4_color_4; break;
	case k_device_format_color_no_alpha: *result = _bitmap_format_color_8; break;
	case k_device_format_color: *result = _bitmap_format_alpha_8_color_8; break;
	case k_device_format_dxt1: *result = _bitmap_format_dxt1; break;
	case k_device_format_dxt3: *result = _bitmap_format_dxt3; break;
	case k_device_format_dxt5: *result = _bitmap_format_dxt5; break;
	case k_device_format_palette: *result = palette_contains_normals ? _bitmap_format_palette_normals : _bitmap_format_palette; break;
	}
}
real g_render_near_depth, g_render_far_depth;

/* A change of the bloom: the start and end time in seconds, and the values at each */
struct s_bloom_fade
{
	real times[2];
	real base_strength[2];
	real strength_adjustment[2];
};

/* What g_bloom_settings holds: one fade for the game and one for cutscenes */
struct s_bloom_settings
{
	long is_cutscene_active;
	s_bloom_fade entries[2];
};

/* One of the pairs of a fade. The offset from the bytes is there to match the original's code. */
#define BLOOM_FADE_VALUES(entry, field) ((real *)(g_bloom_settings + offsetof(s_bloom_settings, entries[entry].field)))
#define k_minimum_bloom_fade_duration 0.0001f

// Interpolates the bloom's base strength and adjustment between their start and end values.
// The first byte of g_bloom_settings is the low byte of is_cutscene_active.
// A nonzero byte selects the cutscene fade. Zero selects the game fade.
// @retail 0x137a0
void __stdcall bloom_get_current_settings(real *strength, real *adjustment)
{
	real now = (real)g_frame_parameters.time;
	real *times;
	real *strengths;
	real *adjustments;
	if (*g_bloom_settings)
	{
		times = BLOOM_FADE_VALUES(1, times);
		strengths = BLOOM_FADE_VALUES(1, base_strength);
		adjustments = BLOOM_FADE_VALUES(1, strength_adjustment);
	}
	else
	{
		times = BLOOM_FADE_VALUES(0, times);
		strengths = BLOOM_FADE_VALUES(0, base_strength);
		adjustments = BLOOM_FADE_VALUES(0, strength_adjustment);
	}
	real current_strength, current_adjustment;
	if (now <= times[0])
	{
		current_strength = strengths[0];
		current_adjustment = adjustments[0];
	}
	else if (!(now > times[1]) && times[1] - times[0] > k_minimum_bloom_fade_duration)
	{
		real fraction = (now - times[0]) / (times[1] - times[0]);
		current_strength = (strengths[1] - strengths[0]) * fraction + strengths[0];
		current_adjustment = (adjustments[1] - adjustments[0]) * fraction + adjustments[0];
	}
	else
	{
		current_strength = strengths[1];
		current_adjustment = adjustments[1];
	}
	*strength = current_strength;
	*adjustment = current_adjustment;
}

// Sets the device's depth clip planes to the current near and far values, ignoring its arguments.
// @retail 0x15720
void __stdcall render_depth_planes_apply(real near_depth, real far_depth)
{
	// The detour through planes and the two pointers matches the original's code.
	struct { real near_value; real far_value; } planes;
	planes.near_value = g_render_near_depth;
	planes.far_value = g_render_far_depth;
	near_depth = planes.near_value;
	far_depth = planes.far_value;
	real const *near_plane = &near_depth;
	real const *far_plane = &far_depth;
	D3DDevice_SetDepthClipPlanes(*near_plane, *far_plane, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
}

// Ends a depth layer and always returns true.
// If a depth layer mode is set, restores the frame buffer as the main target and the full depth range.
// Without a mode it only marks the layer inactive.
// @retail 0x13630
bool scene_restore_main_target(void)
{
	g_transparent_queue.is_depth_layer_active = false;
	if (g_render_current_depth_layer.mode)
	{
		g_render_near_depth = 0.0f;
		g_render_main_target_index = _render_target_frame_buffer;
		g_render_far_depth = k_maximum_depth;
		surface_select_with_viewport(_render_target_frame_buffer, 0, true);
		render_depth_planes_apply(0.0f, 0.0f);
	}
	return true;
}

byte g_light_pass_active;

// Ends the drawing of a light or shadow: stencil and scissors off, main target and depth range back.
// @retail 0x4a780
void light_pass_end(void)
{
	g_light_pass_active = false;
	g_render_state_cache[_render_state_stencil_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetScissors(0, FALSE, 0);
	render_depth_planes_apply(0.0f, 0.0f);
	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
}

byte g_render_shader_state_dirty = true;

// Resets the shader state and marks the default render states to be set again.
// @retail 0x1bbd0
void shader_state_invalidate(void)
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
}

typedef void (__stdcall *t_antenna_draw_callback)(long object_index, long antenna_index);

/* An antenna to draw later, with its object: the payload of transparent_queue_add_antenna. An antenna is a chain that
   swings from an object (flexible_chain.cpp). */
struct s_antenna_draw_request
{
	long object_index;
	long antenna_index;
	t_antenna_draw_callback callback;
};

// Draws a queued antenna: resets the shader state and calls its callback with the object and the antenna.
// The game's only callback (flexible_chain.cpp) is empty, so nothing appears.
// @retail 0x48e40
void __stdcall transparent_item_draw_antenna(s_antenna_draw_request const *request)
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	request->callback(request->object_index, request->antenna_index);
}

/* Set the first time an antenna finds the queue full. Only that check reads it.
   The queue has a flag of its own for all items. */
byte g_transparent_queue_overflowed;

// Queues an antenna of an object, to be drawn by callback, sorted by the depth of position.
// A null callback is ignored. A full queue sets the overflow flag and drops the request.
// @retail 0x47870
void transparent_queue_add_antenna(long object_index, long antenna_index, point3f const *position, t_antenna_draw_callback callback)
{
	if (callback)
	{
		s_transparent_queue_item *record = transparent_queue_new_item();
		if (record)
		{
			real x = position->x - g_frame_storage.camera.position.x;
			real y = position->y - g_frame_storage.camera.position.y;
			real z = position->z - g_frame_storage.camera.position.z;
			record->type = k_transparent_type_usual;
			record->depth = 0.0f - (g_frame_storage.camera.forward.k * z + g_frame_storage.camera.forward.j * y + g_frame_storage.camera.forward.i * x);
			((s_transparent_draw_item *)record)->callback = (t_transparent_draw_callback)transparent_item_draw_antenna;
			((s_transparent_draw_item *)record)->position = *position;
			s_antenna_draw_request *request = (s_antenna_draw_request *)((s_transparent_draw_item *)record)->payload;
			request->object_index = object_index;
			request->antenna_index = antenna_index;
			request->callback = callback;
		}
		else if (!g_transparent_queue_overflowed)
			g_transparent_queue_overflowed = true;
	}
}

// Sends the shader state's changed vertex attribute values to the device.
// @retail 0x18d70
void shader_state_apply_vertex_attributes(s_shader_pass_state *state)
{
	dword remaining = state->changed_attributes;
	while (remaining)
	{
		// the lowest bit that is set
		long index;
		__asm
		{
			bsf ecx, remaining
			mov index, ecx
		}
		D3DDevice_SetVertexData4f(index, state->attributes[index][0], state->attributes[index][1],
			state->attributes[index][2], state->attributes[index][3]);
		remaining &= ~(1 << index);
		state->changed_attributes &= ~(1 << index);
	}
}

// Sends the shader state's changed vertex constants to the device.
// @retail 0x18e80
void shader_state_apply_vertex_constants(s_shader_pass_state *state)
{
	dword remaining = state->changed_constants;
	while (remaining)
	{
		// the lowest bit that is set
		long index;
		__asm
		{
			bsf ecx, remaining
			mov index, ecx
		}
		D3DDevice_SetVertexShaderConstantFast(index + _vertex_constant_of_shader_pass, state->constants[index], 1);
		remaining &= ~(1 << index);
		state->changed_constants &= ~(1 << index);
	}
}

#include "first_person_render_models.h"

enum { k_object_render_state_limit = 256 };

// Creates the pool that caches object lighting and other drawing state between frames.
// @retail 0x3d270
void object_render_state_pool_create(void)
{
	g_object_lighting_cache_pool = data_new_inlined("cached object render states", k_object_render_state_limit,
		(long)sizeof(s_object_drawing_state), 0, g_game_state_allocator);
	g_first_person_render_models.object_index = NONE;
}

typedef dword (__stdcall *t_cache_hash)(void const *);
typedef bool (__stdcall *t_cache_compare)(void const *, void const *);
__declspec(noinline) hash_table *fixed_hash_table_allocate(char const *name, long data_size, long bucket_count,
	t_cache_hash hash, t_cache_compare compare, long maximum_count, c_data_allocator *allocator);

// Sets up the transparent queue and returns true if it allocates the 1024 draw records.
// It also allocates their sort indices and a table of 2048 planes. The result covers only the draw records.
// @retail 0x1e110
bool transparent_queue_initialize(void)
{
	bool result = true;
	void *buffer = VirtualAlloc(0, k_transparent_queue_limit * sizeof(s_transparent_queue_item), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!buffer)
		GetLastError();
	g_transparent_queue.records = (s_transparent_queue_item *)buffer;
	buffer = VirtualAlloc(0, k_transparent_queue_limit * sizeof(word), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!buffer)
		GetLastError();
	g_transparent_queue.sorted_indices = (word *)buffer;
	g_transparent_queue.has_not_overflowed = true;
	if (!g_transparent_queue.records)
		result = false;
	g_transparent_queue.count = 0;
	g_transparent_queue.first_draw_index = 0;
	g_transparent_queue.is_depth_layer_active = 0;
	g_transparent_plane_table = fixed_hash_table_allocate("transparent planes", (long)sizeof(plane3f),
		k_transparent_plane_bucket_count,
		(t_cache_hash)transparent_plane_key_hash, (t_cache_compare)transparent_plane_key_equal,
		k_transparent_plane_limit, g_memory_virtual_allocator);
	return result;
}

// Adds the current level section's sort planes to the table for transparent draws.
// Keep the plane records valid while the table uses them as keys.
// @retail 0x1e1c0
void transparent_planes_load(void)
{
	s_structure_bsp_tag *source = g_loaded_level_section;
	if (g_transparent_plane_table)
	{
		for (long i = 0; i < source->transparent_plane_count; ++i)
		{
			s_transparent_plane *key = &source->transparent_planes[i];
			hash_table_insert_copy(g_transparent_plane_table, key, &key->sort_plane);
		}
	}
}

struct s_shader_transform_row
{
	real x, y, z;
	long position_bits; /* This holds the last column of s_node_matrix as 32 bits. */
};

/* The nodes that a region of the model uses: a run in transforms, three rows for each */
struct s_shader_transform_entry
{
	short first;
	word count;
};

/* A view of s_render_model_matrix_set (render_model_matrix_set.h) */
struct s_shader_transform_table
{
	short base_matrix_count;
	short region_count;
	s_shader_transform_entry entries[k_model_region_limit];
	s_shader_transform_row transforms[1][3];
};

CHECK_LAYOUT(offsetof(s_shader_transform_table, transforms) == offsetof(s_render_model_matrix_set, transforms));

s_shader_transform_table *g_render_model_transform_table;

// Uploads a region's node transforms from the current table, or the identity matrix for NONE.
// @retail 0x151e0
void vertex_constants_set_current_nodes(long index)
{
	if (index != NONE)
	{
		s_shader_transform_table *data = g_render_model_transform_table;
		s_shader_transform_row *transform = data->transforms[data->entries[index].first];
		long count = data->entries[index].count * 3;
		D3DDevice_SetVertexShaderConstantFast(_vertex_constant_nodes, transform, count);
		g_effect_sprite_constants_stale = true;
	}
	else
	{
		s_shader_transform_row transform[3];
		transform[0].x = 1.0f;
		transform[0].y = 0.0f;
		transform[0].z = 0.0f;
		transform[0].position_bits = 0;
		transform[1].x = 0.0f;
		transform[1].y = 1.0f;
		transform[1].z = 0.0f;
		transform[1].position_bits = 0;
		transform[2].x = 0.0f;
		transform[2].y = 0.0f;
		transform[2].z = 1.0f;
		transform[2].position_bits = 0;
		D3DDevice_SetVertexShaderConstantFast(_vertex_constant_nodes, transform, 3);
	}
}

#include "array_sort.h"

// Returns true if the first item sorts after the second. Lower types draw first.
// Within a type, items across the first available plane from the camera draw before the plane.
// Points on the plane count as positive. Without a plane, draw farthest first, breaking ties by flags.
// @retail 0x1e700
bool __stdcall transparent_items_compare(word first, word second, void const *context)
{
	s_transparent_draw_item const *a = (s_transparent_draw_item const *)context + (short)first;
	s_transparent_draw_item const *b = (s_transparent_draw_item const *)context + (short)second;
	int type_difference = a->type - b->type;
	long comparison = type_difference;
	if (!comparison)
	{
		if (a->has_sort_plane)
		{
			real point = b->position.z * a->sort_plane.k;
			point += b->position.y * a->sort_plane.j;
			point += b->position.x * a->sort_plane.i;
			plane3f const *camera_plane = &a->sort_plane;
			real camera = camera_plane->k * g_render_view_storage.camera.position.z + camera_plane->j * g_render_view_storage.camera.position.y;
			camera = camera + camera_plane->i * g_render_view_storage.camera.position.x;
			long camera_side = a->sort_plane.d > camera ? 1 : 0;
			long point_side = a->sort_plane.d > point ? 1 : 0;
			comparison = camera_side != point_side ? 1 : -1;
		}
		else if (b->has_sort_plane)
		{
			real point = a->position.z * b->sort_plane.k;
			point += a->position.y * b->sort_plane.j;
			point += a->position.x * b->sort_plane.i;
			plane3f const *camera_plane = &b->sort_plane;
			real camera = camera_plane->k * g_render_view_storage.camera.position.z + camera_plane->j * g_render_view_storage.camera.position.y;
			camera = camera + camera_plane->i * g_render_view_storage.camera.position.x;
			long camera_side = b->sort_plane.d > camera ? 1 : 0;
			long point_side = b->sort_plane.d > point ? 1 : 0;
			comparison = camera_side == point_side ? 1 : -1;
		}
		else if (a->depth > b->depth)
			comparison = 1;
		else if (b->depth > a->depth)
			comparison = -1;
		else
			comparison = a->flags - b->flags;
	}
	return comparison > 0;
}

// Sorts and draws items from first_draw_index on, then disables stippling and requests full opacity.
// @retail 0x1e370
void transparent_queue_draw(void)
{
	sorted_records_draw_begin();
	long first = g_transparent_queue.first_draw_index;
	word *indices = g_transparent_queue.sorted_indices;
	for (long i = first; i < g_transparent_queue.count; ++i)
		indices[i - first] = (word)i;
	{
		c_array_sorter sorter;
		sorter.sort_2byte(indices, g_transparent_queue.count - first, transparent_items_compare, g_transparent_queue.records);
	}
	for (long i = 0; i < g_transparent_queue.count - (long)g_transparent_queue.first_draw_index; ++i)
	{
		s_transparent_draw_item *record = (s_transparent_draw_item *)&g_transparent_queue.records[g_transparent_queue.sorted_indices[i]];
		if (record->callback)
			record->callback(record->payload);
	}
	device_state_write_cached(D3DRS_STIPPLEENABLE, 0);
	// What apply_stipple_opacity does for 1, written out with a cast to match the original's code
	if (!(fabs(*(real const *)&g_stipple_opacity - 1.0f) < k_stipple_opacity_tolerance))
	{
		long index = real_to_long(1.0f * k_stipple_pattern_scale);
		if (index < 0)
			index = 0;
		else if (index > k_stipple_pattern_pixels)
			index = k_stipple_pattern_pixels;
		D3DDevice_SetStipple(g_shader_input_state.stipple_patterns[index]);
		g_stipple_opacity = 1.0f;
	}
}

// Clamps opacity to 0 through 1 and updates the stipple pattern if the change reaches the tolerance.
PRIVATE inline void apply_stipple_opacity(real opacity)
{
	opacity = clamp_real(opacity, 0.0f, 1.0f);
	if (!(fabs(g_stipple_opacity - opacity) < k_stipple_opacity_tolerance))
	{
		D3DDevice_SetStipple(stipple_pattern_for_opacity(opacity));
		g_stipple_opacity = opacity;
	}
}

// Queues a draw callback at the depth of position and returns true if the queue has room.
// The callback gets a copy of the data, which must fit in 64 bytes. The size is unchecked.
// A null callback still takes a slot.
// @retail 0x1e4e0
bool transparent_queue_add_callback(long size, point3f const *position, t_transparent_draw_callback callback, void const *data)
{
	bool result = false;
	s_transparent_draw_item *record = (s_transparent_draw_item *)transparent_queue_new_item_clear_type();
	if (record)
	{
		vector3f delta;
		delta.i = position->x - g_frame_storage.camera.position.x;
		delta.j = position->y - g_frame_storage.camera.position.y;
		delta.k = position->z - g_frame_storage.camera.position.z;
		if (size)
			memcpy(record->payload, data, size);
		record->type = k_transparent_type_usual;
		record->flags = 0;
		record->callback = callback;
		real depth = g_frame_storage.camera.forward.k * delta.k;
		depth += g_frame_storage.camera.forward.j * delta.j;
		depth += g_frame_storage.camera.forward.i * delta.i;
		record->depth = 0.0f - depth;
		record->position = *position;
		result = true;
	}
	return result;
}

typedef void (__stdcall *t_vertex_fill_callback)(void *, long, void *);

/* The payload of transparent_queue_add_geometry. The callback data occupies the remaining 36 bytes. */
struct s_transparent_geometry_payload
{
	t_transparent_draw_callback begin;
	t_vertex_fill_callback fill;
	t_transparent_draw_callback end;
	long primitive;
	long layout;
	long stride;
	long count;
	byte data[36];
};
CHECK_OFFSET(s_transparent_geometry_payload, data, 0x1c);
CHECK_SIZE(s_transparent_geometry_payload, sizeof(((s_transparent_draw_item *)0)->payload));

void __stdcall transparent_item_draw_geometry(void *payload);

// Queues transparent geometry and returns true if the queue has room.
// At draw time, fill supplies the vertices. The begin and end callbacks may be null.
// The callback data must fit in 36 bytes. The size is unchecked.
// @retail 0x1e5e0
bool transparent_queue_add_geometry(long size, long begin, long fill, long end,
	long primitive, long layout, long stride, long count, void const *data, point3f const *position)
{
	bool result = false;
	s_transparent_draw_item *record = (s_transparent_draw_item *)transparent_queue_new_item_inline();
	if (record)
	{
		s_transparent_geometry_payload *payload = (s_transparent_geometry_payload *)record->payload;
		// The queue receives the three callback addresses as 32-bit integers.
		payload->begin = (t_transparent_draw_callback)begin;
		payload->fill = (t_vertex_fill_callback)fill;
		payload->end = (t_transparent_draw_callback)end;
		payload->primitive = primitive;
		payload->layout = layout;
		payload->stride = stride;
		payload->count = count;
		if (size > 0)
			memcpy(payload->data, data, size);
		record->type = k_transparent_type_usual;
		record->flags = 0;
		record->callback = transparent_item_draw_geometry;
		vector3f delta;
		delta.i = position->x - g_frame_storage.camera.position.x;
		delta.j = position->y - g_frame_storage.camera.position.y;
		delta.k = position->z - g_frame_storage.camera.position.z;
		real depth = (real)(g_frame_storage.camera.forward.k * delta.k) + (real)(g_frame_storage.camera.forward.j * delta.j) + (real)(g_frame_storage.camera.forward.i * delta.i);
		record->depth = 0.0f - depth;
		record->position = *position;
		result = true;
	}
	return result;
}

/* The device's code of each e_push_buffer_primitive */
__declspec(align(8)) DWORD const g_push_buffer_primitive_code_table[k_push_buffer_primitive_count] = {
	D3DPT_POINTLIST, D3DPT_LINELIST, D3DPT_TRIANGLELIST, D3DPT_QUADLIST, D3DPT_TRIANGLESTRIP
};
// The first oversized draw in mode 0 clears this flag. No warning is displayed.
bool g_render_push_buffer_warn_once = true;

/* The device divides its command buffer into segments. The draw limit and overhead count 32-bit words. */
enum
{
	k_device_push_buffer_bytes = 0x100000,
	k_device_push_segment_bytes = 0x8000,
	k_push_buffer_draw_limit = 2048,  /* first word count too large for a draw */
	k_push_buffer_draw_overhead = 5,
};

// Draws vertices that fill writes into the command buffer. Always returns NONE.
// Supply a whole number of 32-bit words. Only mode 0 with fewer than 2043 words calls fill and draws.
// Both callers pass mode 0. Nothing here shows what another mode means.
// The callback gets the destination, byte count and context.
// @retail 0x4b220
long push_buffer_draw_vertices(long stride, long mode, long primitive, long count, t_vertex_fill_callback fill, void *context)
{
	long result = NONE;
	// Taking the parameter addresses preserves the stack layout to match the original's code.
	long const *mode_reference = &mode;
	(void)&primitive;
	(void)&count;
	(void)&fill;
	(void)&context;
	if (!*mode_reference)
	{
		dword words = (dword)(stride * count) >> 2;
		long requested = words + k_push_buffer_draw_overhead;
		if (requested < k_push_buffer_draw_limit)
		{
			texture_stages_apply();
			DWORD *push = D3DDevice_BeginPush(requested);
			*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
			*push++ = g_push_buffer_primitive_code_table[primitive];
			*push++ = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY | D3DPUSH_NOINCREMENT_FLAG, words);
			fill(push, stride * count, context);
			push += words;
			*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
			*push++ = 0; // Zero ends the current primitive.
			D3DDevice_EndPush(push);
		}
		else if (g_render_push_buffer_warn_once)
			g_render_push_buffer_warn_once = false;
	}
	return result;
}

// Uploads a region's node transforms, or the identity matrix for index NONE.
// Otherwise supply a valid render memory handle and region index.
// @retail 0x152a0
void vertex_constants_set_nodes(long handle, long index)
{
	if (index != NONE)
	{
		s_shader_transform_table *data = (s_shader_transform_table *)table_entry_data(handle);
		s_shader_transform_row *transform = data->transforms[data->entries[index].first];
		long count = data->entries[index].count * 3;
		D3DDevice_SetVertexShaderConstantFast(_vertex_constant_nodes, transform, count);
		g_effect_sprite_constants_stale = true;
	}
	else
	{
		s_shader_transform_row transform[3];
		transform[0].x = 1.0f;
		transform[0].y = 0.0f;
		transform[0].z = 0.0f;
		transform[0].position_bits = 0;
		transform[1].x = 0.0f;
		transform[1].y = 1.0f;
		transform[1].z = 0.0f;
		transform[1].position_bits = 0;
		transform[2].x = 0.0f;
		transform[2].y = 0.0f;
		transform[2].z = 1.0f;
		transform[2].position_bits = 0;
		D3DDevice_SetVertexShaderConstantFast(_vertex_constant_nodes, transform, 3);
	}
}

enum { k_prefetch_block_bytes = 32 };

// Prefetches each complete 32-byte block and advances the caller's pointer by that many bytes.
PRIVATE __inline void prefetch_table_lines(byte *&data, long size)
{
	for (long i = size / k_prefetch_block_bytes; i > 0; --i, data += k_prefetch_block_bytes)
		_mm_prefetch((char const *)data, _MM_HINT_T0);
}

/* The part of s_visible_geometry_entry that says where it lies */
struct s_render_transform_record
{
	dword render_flags;
	long tag;
	long transform_table_handle;
	dword flags;
	byte draw_context_before_transform[k_visible_transform_offset];
	transform4x3f const *transform;
};
CHECK_SIZE(s_render_transform_record, sizeof(s_visible_geometry_entry));
CHECK_LAYOUT(offsetof(s_render_transform_record, transform_table_handle) ==
	offsetof(s_visible_geometry_entry, transform_table_handle));

// Uploads the entry's explicit transform or, failing that, its node transforms.
// Without either, the vertex constants stay unchanged.
// @retail 0x4d830
void visible_entry_set_transform(s_render_transform_record const *record)
{
	if (record->transform)
	{
		// Three shader rows for x, y and z, each taking one component from all three axes and the position.
		transform4x3f const *matrix = record->transform;
		real constants[12];
		constants[0] = matrix->forward.i;
		constants[1] = matrix->left.i;
		constants[2] = matrix->up.i;
		constants[3] = matrix->position.x;
		constants[4] = matrix->forward.j;
		constants[5] = matrix->left.j;
		constants[6] = matrix->up.j;
		constants[7] = matrix->position.y;
		constants[8] = matrix->forward.k;
		constants[9] = matrix->left.k;
		constants[10] = matrix->up.k;
		constants[11] = matrix->position.z;
		D3DDevice_SetVertexShaderConstantFast(_vertex_constant_nodes, constants, 3);
		g_single_node_upload_unused = 0;
	}
	else if (record->transform_table_handle != NONE)
	{
		byte *data = (byte *)table_entry_data(record->transform_table_handle);
		long base_matrix_count = (word)((s_shader_transform_table const *)data)->base_matrix_count;
		long size = 0;
		if (base_matrix_count > 0)
			size = base_matrix_count * sizeof(((s_shader_transform_table *)0)->transforms[0]) +
				offsetof(s_shader_transform_table, transforms);
		prefetch_table_lines(data, size);
		dword flags = record->flags;
		// Vertices that all follow one node need only its transform, preferably the region's copy.
		if ((flags & k_visible_entry_vertex_kind_mask) == k_visible_entry_follows_one_node)
		{
			long index = render_model_section_get_node(VISIBLE_ENTRY_SECTION(flags), record->tag);
			if (index != NONE)
			{
				s_shader_transform_table *table = (s_shader_transform_table *)table_entry_data(record->transform_table_handle);
				s_shader_transform_row *constants;
				if (table->entries[VISIBLE_ENTRY_REGION(flags)].count == 1)
					constants = table->transforms[table->entries[VISIBLE_ENTRY_REGION(flags)].first];
				else
					constants = table->transforms[index];
				if (constants)
				{
					D3DDevice_SetVertexShaderConstantFast(_vertex_constant_nodes, constants, 3);
					g_single_node_upload_unused = 0;
					return;
				}
			}
		}
		vertex_constants_set_nodes(record->transform_table_handle, VISIBLE_ENTRY_REGION(flags));
	}
}

// Uploads the viewer's fractional depth in planar fog, from 0 to 1, and both fog intensities.
// Disabling planar fog zeros only its intensity.
// @retail 0x25ca0
void fog_set_vertex_constants(bool enabled)
{
	real constants[4];
	// constants[3] holds the reciprocal for a moment, to match the original's code.
	constants[3] = 1.0f / (k_real_math_minimum_length > g_render_view_storage.view_context.plane_full_depth ?
		k_real_math_minimum_length : g_render_view_storage.view_context.plane_full_depth);
	real value = g_render_view_storage.view_context.plane_distance * constants[3];
	value = 0.0f - value;
	constants[0] = value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
	constants[1] = 0.0f;
	constants[2] = g_render_view_storage.view_context.first_layer_amount;
	constants[3] = enabled ? g_render_view_storage.view_context.plane_amount : 0.0f;
	D3DDevice_SetVertexShaderConstant(_vertex_constant_fog, constants, 1);
}

// Sends what changed in the streams, inputs and vertex program of the renderer's one cache.
// @retail 0x1cd90
void vertex_shader_apply_current(void)
{
	vertex_shader_apply(g_shader_cache.binding_cache);
}

// Clears the streams and applies the layout for vertices sent one by one. Select a vertex program first.
// @retail 0x1ccb0
void vertex_format_select_immediate(long layout)
{
	select_immediate_descriptor(layout);
}

// Loads a built in vertex program and the immediate vertex format that goes with it.
// @retail 0x1cc60
void vertex_shader_select_built_in(long index)
{
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, NONE, index);
	select_immediate_descriptor(g_render_builtin_vertex_shader_table[index].immediate_vertex_format);
}

// Draws and removes the transparent items from first_draw_index on and always returns true.
// @retail 0x40870
bool transparent_queue_draw_and_empty(void)
{
	transparent_queue_draw();
	g_transparent_queue.count = g_transparent_queue.first_draw_index;
	return true;
}

// Resets the shader state, selects the vertex layout and draws queued transparent geometry.
// The optional begin and end callbacks run even if the vertices exceed the push buffer limit.
// @retail 0x35b00
void __stdcall transparent_item_draw_geometry(void *payload)
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	s_transparent_geometry_payload *request = (s_transparent_geometry_payload *)payload;
	if (request->begin)
		request->begin(request->data);
	select_immediate_descriptor(request->layout);
	vertex_shader_apply(g_shader_cache.binding_cache);
	texture_stages_apply();
	push_buffer_draw_vertices(request->stride, 0, request->primitive, request->count, request->fill, request->data);
	if (request->end)
		request->end(request->data);
}

typedef bool (__stdcall *t_glyph_quad_callback)(s_interface_quad_vertex *vertices, void *context);

// Draws a part of a character from the font bitmap as a colored quad in screen mode only. glyph gives the
// character's place in the bitmap, u_offset and v_offset the part's place in the character. A callback may
// change the corners or, by returning false, stop the draw.
// @retail 0x1f3a0
void text_draw_glyph_quad(s_font_render_entry const *glyph, real x, real y, long width, long height,
	short u_offset, short v_offset, real scale, dword color,
	t_glyph_quad_callback callback, void *context)
{
	s_interface_quad_vertex vertices[k_quad_corner_count];
	short u = glyph->position.x + u_offset;
	short v = glyph->position.y + v_offset;
	vertices[0].color = vertices[1].color = vertices[2].color = vertices[3].color = color;
	vertices[1].x = vertices[2].x = (real)width * scale + x;
	vertices[0].x = vertices[3].x = x;
	vertices[2].y = vertices[3].y = (real)height * scale + y;
	vertices[0].u = vertices[3].u = (real)u;
	vertices[1].u = vertices[2].u = (real)(u + width);
	vertices[0].v = vertices[1].v = (real)v;
	vertices[0].y = vertices[1].y = y;
	vertices[2].v = vertices[3].v = (real)(v + height);
	if (!callback || callback(vertices, context))
		interface_quad_draw_corners(vertices);
}

void __stdcall light_beam_draw(void *payload);

/* Takes the next free item from the transparent queue or returns null when the queue is full.
   Both depth group functions use this inline copy of transparent_queue_new_item. */
PRIVATE inline s_transparent_queue_item *transparent_queue_new_item_counted(void)
{
	s_transparent_queue_item *result = 0;
	if (g_transparent_queue.count < k_transparent_queue_limit)
	{
		result = &g_transparent_queue.records[g_transparent_queue.count++];
		result->type = 0;
		result->has_sort_plane = 0;
	}
	else if (g_transparent_queue.has_not_overflowed)
		g_transparent_queue.has_not_overflowed = false;
	return result;
}

/* Copies a depth group's depth and position to whichever outputs are given. */
PRIVATE inline void depth_group_get(s_transparent_depth_group const *group, real *depth, point3f *position)
{
	if (depth)
		*depth = group->depth;
	if (position)
		*position = group->position;
}

// Queues one item for each overlay group (_depth_group_overlay) while the queue has room. These groups draw one by one.
// overlay_object_render expands selection_mask so every marked entry passes the mask test.
// @retail 0x42760
void transparent_queue_add_overlay_groups(long selection_mask)
{
	long count = g_visible_geometry.list.depth_group_count;
	long i = 0;
	if (count > 0)
	{
		do
		{
			s_transparent_depth_group const *entry = &g_visible_geometry.list.depth_groups[i];
			if (entry->type == _depth_group_overlay)
			{
				s_transparent_draw_item *record = (s_transparent_draw_item *)transparent_queue_new_item_counted();
				if (record)
				{
					record->type = k_transparent_type_usual;
					record->flags = 0;
					record->callback = overlay_object_render;
					real *depth = &record->depth;
					depth_group_get(entry, depth, &record->position);
					((s_overlay_draw_request *)record->payload)->depth_group_index = i;
					((s_overlay_draw_request *)record->payload)->selection_mask = selection_mask;
					*depth = 0.0f - *depth;
				}
			}
		} while (++i < count);
	}
}

// Queues all rows of sprites in a light beam as one item for sorted drawing.
// @retail 0x42850
void light_beam_queue_draw(long object_index, long tag_index, point3f const *position,
	vector3f const *direction, vector3f const *up, real scale, real opacity,
	vector3f const *color)
{
	s_transparent_draw_item *record = (s_transparent_draw_item *)transparent_queue_new_item_inline();
	if (record)
	{
		s_light_beam_request *payload = (s_light_beam_request *)record->payload;
		payload->object_index = object_index;
		payload->tag_index = tag_index;
		payload->position = *position;
		payload->direction = *direction;
		payload->up = *up;
		payload->scale = scale;
		payload->opacity = opacity;
		payload->color = *color;
		vector3f delta;
		delta.i = position->x - g_render_view_storage.camera.position.x;
		delta.j = position->y - g_render_view_storage.camera.position.y;
		delta.k = position->z - g_render_view_storage.camera.position.z;
		record->type = k_transparent_type_usual;
		record->flags = 0;
		record->callback = light_beam_draw;
		real depth = g_render_view_storage.camera.forward.k * delta.k;
		depth += g_render_view_storage.camera.forward.j * delta.j;
		depth += g_render_view_storage.camera.forward.i * delta.i;
		record->depth = 0.0f - depth;
		record->position = *position;
	}
}

// Queues a liquid effect for sorted drawing. Without an endpoint a targeted arc ends where it starts.
// Opacity from 0 to 1 is stored as a byte.
// @retail 0x429a0
void liquid_queue_draw(byte is_weapon_view, long object_index, long tag_index, long liquid_index,
	point3f const *position, point3f const *endpoint, vector3f const *forward, vector3f const *up, real opacity)
{
	s_transparent_draw_item *record = (s_transparent_draw_item *)transparent_queue_new_item_clear_type();
	if (record)
	{
		s_liquid_draw_payload *payload = (s_liquid_draw_payload *)record->payload;
		payload->weapon_view_byte = is_weapon_view;
		payload->object_index = object_index;
		payload->tag_index = tag_index;
		payload->liquid_index = liquid_index;
		payload->position = *position;
		payload->endpoint = *(endpoint ? endpoint : position);
		payload->forward = *forward;
		payload->up = *up;
		long value = (long)(opacity * 256.0f);
		long clamped;
		if (value < 0)
			clamped = 0;
		else
			clamped = value > 255 ? 255 : value;
		payload->opacity = (byte)clamped;
		vector3f delta;
		delta.i = position->x - g_render_view_storage.camera.position.x;
		delta.j = position->y - g_render_view_storage.camera.position.y;
		delta.k = position->z - g_render_view_storage.camera.position.z;
		record->type = k_transparent_type_usual;
		record->flags = 0;
		record->callback = liquid_draw;
		real depth = g_render_view_storage.camera.forward.k * delta.k;
		depth += g_render_view_storage.camera.forward.j * delta.j;
		depth += g_render_view_storage.camera.forward.i * delta.i;
		record->depth = 0.0f - depth;
		record->position = *position;
	}
}

// Returns one bit per input type in the layout. vertex_shader_build_inputs maps these types to registers.
PRIVATE __forceinline dword stream_input_type_mask(byte const *descriptor)
{
	dword mask = 0;
	signed char const *item = (signed char const *)descriptor + 1;
	while (*item != -1)
	{
		if (*item >= 0)
			mask |= 1 << *item;
		item += 2;
	}
	return mask;
}

// Sets the vertex streams for a geometry part and returns true if they supply every input in the mask.
// Up to three extra streams can supply inputs. The directions always use packed normals.
// The extra streams start at data_offset, the geometry's own at offset.
// @retail 0x1c8c0
bool vertex_streams_set_for_geometry(byte const *geometry_data, dword mask,
	s_stream_description const *light_transfer, s_stream_description const *directions, s_stream_description const *colors)
{
	long count = 0;
	s_draw_geometry const *geometry = (s_draw_geometry const *)geometry_data;
	if (geometry->stream_count > 0)
	{
		for (short i = 0; i < geometry->stream_count; ++i)
		{
			s_stream_description const *stream = &TABLE_ENTRY(s_geometry_stream const, geometry->streams, i)->description;
			mask &= ~stream_input_type_mask(g_vertex_stream_descriptor_table[stream->format]);
			vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, stream->buffer, stream->stride, stream->offset, g_vertex_stream_descriptor_table[stream->format]);
			++count;
		}
	}
	if (colors)
	{
		vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, colors->buffer, colors->stride, colors->data_offset, g_vertex_stream_descriptor_table[colors->format]);
		mask &= ~stream_input_type_mask(g_vertex_stream_descriptor_table[colors->format]);
		++count;
	}
	if (directions)
	{
		vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, directions->buffer, directions->stride, directions->data_offset, g_vertex_stream_descriptor_table[_vertex_layout_packed_normal]);
		mask &= ~stream_input_type_mask(g_vertex_stream_descriptor_table[_vertex_layout_packed_normal]);
		++count;
	}
	if (light_transfer)
	{
		vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, light_transfer->buffer, light_transfer->stride, light_transfer->data_offset, g_vertex_stream_descriptor_table[light_transfer->format]);
		mask &= ~stream_input_type_mask(g_vertex_stream_descriptor_table[light_transfer->format]);
		++count;
	}
	if (count > 0)
		vertex_shader_apply(g_shader_cache.binding_cache);
	return mask == 0;
}

// Loads a part's vertex program and sets its streams, returning true if they supply every input it needs.
// info is the section's s_geometry_part_summary. It names one program for parts with a lightmap and one for parts
// without, and the part type chooses between them. Only _vertex_kind_skinned_by_section uses that choice.
// @retail 0x1caa0
bool geometry_part_set_vertex_shader(long tag, byte const *info, word const *part_type, byte const *geometry_data,
	s_stream_description const *light_transfer, s_stream_description const *directions, s_stream_description const *colors)
{
	word type = *part_type;
	long mode = ((s_geometry_part_summary const *)info)->vertex_kind;
	bool is_lightmapped;
	switch (type)
	{
	case _geometry_part_lightmapped_first:
	case _geometry_part_lightmapped_second:
	case _geometry_part_lightmapped_third:
		is_lightmapped = true;
		break;
	case _geometry_part_without_lightmap:
	case _geometry_part_not_drawn_without_lightmap:
		is_lightmapped = false;
		break;
	default:
		is_lightmapped = true;
		break;
	}
	signed char index = is_lightmapped ? ((s_geometry_part_summary const *)info)->lightmapped_program : ((s_geometry_part_summary const *)info)->no_lightmap_program;
	long shader = vertex_shader_get_variant(mode, index, tag);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, tag, shader);
	dword mask = vertex_shader_get_input_mask(tag, shader);
	return vertex_streams_set_for_geometry(geometry_data, mask, light_transfer, directions, colors);
}

long g_render_device_basic_creation_attempted;
/* What the renderer notes as the abilities of the graphics device, without asking the device. The words have the order
   of the graphics library's D3DCAPS8: a hardware device (1) on adapter 0, masks of what it can do, then limits such as
   a texture's largest width and height (0x1000). The last 24 words are left at zero. */
enum { k_device_capability_word_count = 53 };
const dword g_render_device_default_capabilities[k_device_capability_word_count] = {
	0x00000001, 0x00000000, 0x00020000, 0x00000000, 0x00000000, 0x80000007, 0x00000000, 0x007bbef0,
	0x00000cf2, 0x00377101, 0x000000ff, 0x00001fff, 0x00001fff, 0x000000ff, 0x00084208, 0x0007ec87,
	0x1f030700, 0x1f030700, 0x03030300, 0x00000017, 0x00000017, 0x0000001f, 0x00001000, 0x00001000,
	0x00000200, 0x00002000, 0x00000000, 0x00000004, 0x501502f9, 0x00000000, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000
};
dword g_render_device_capabilities[k_device_capability_word_count]; /* the copy, which nothing reads */

// Creates a device with the default 640 by 480 settings and returns true if the device exists.
// @retail 0x12490
bool render_device_create_basic()
{
	bool result = true;
	D3DPRESENT_PARAMETERS parameters;
	memset(&parameters, 0, sizeof(parameters));
	g_render_device_basic_creation_attempted = 1;
	parameters.FullScreen_RefreshRateInHz = (short)g_video_refresh_rate;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.Windowed = false;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = k_screen_width;
	parameters.BackBufferHeight = k_screen_height;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	if (g_video_widescreen_enabled)
		parameters.Flags |= D3DPRESENTFLAG_WIDESCREEN;
	if (g_video_progressive_enabled)
		parameters.Flags |= D3DPRESENTFLAG_PROGRESSIVE;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&g_render_device);
	if (!g_render_device)
	{
		g_render_device = NULL;
		result = false;
	}
	else
		memcpy(g_render_device_capabilities, g_render_device_default_capabilities, sizeof(g_render_device_capabilities));
	return result;
}

// Builds a bitmap over the surface's pixels. Linear and unknown formats return false before the lock.
// The bitmap gets its signature, dimensions and type even on failure. Otherwise the function
// assumes the lock succeeds, leaves the surface locked and returns true.
// @retail 0x1d2f0
bool __stdcall bitmap_from_surface(D3DSurface *surface, byte *bitmap)
{
	// The volatile result keeps the return value in memory as in the original's code.
	volatile bool result = true;
	D3DSURFACE_DESC description;
	D3DSurface_GetDesc(surface, &description);
	// The first fields are written by offset to match the original's code.
	// The first four bytes hold the bitmap tag code.
	memset(bitmap, 0, sizeof(s_bitmap_element));
	*(dword *)(bitmap + (long)offsetof(s_bitmap_element, signature)) = _tag_code_bitmap;
	*(short *)(bitmap + offsetof(s_bitmap_element, width)) = (short)description.Width;
	*(short *)(bitmap + offsetof(s_bitmap_element, height)) = (short)description.Height;
	bitmap[offsetof(s_bitmap_element, depth)] = 1;
	s_bitmap_element *image = (s_bitmap_element *)bitmap;
	image->type = _bitmap_type_flat;
	bool linear;
	long format;
	bitmap_format_from_surface_format(description.Format, false, &format, &linear);
	if (format == NONE)
		return false;
	image->format = (short)format;
	if (!linear)
		image->flags |= k_bitmap_is_power_of_two_flag;
	else
		image->flags |= k_bitmap_linear_flag;
	if ((short)format >= _bitmap_format_dxt1 && (short)format <= _bitmap_format_dxt5)
		image->flags |= k_bitmap_is_compressed_flag;
	if ((short)format == _bitmap_format_palette)
		image->flags |= k_bitmap_has_palette_flag;
	// The count leaves out the full image, so level_sizes[0] below gets the bytes of two levels.
	image->mipmap_count = 1;
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(surface, &locked, NULL, D3DLOCK_NOOVERWRITE);
	image->base_address = locked.pBits;
	image->level_sizes[0] = bitmap_count_bytes_all_levels(image);
	return result;
}

D3DSurface g_render_shadow_map_color_surface;

// Creates two 64 by 64 lens flare targets and returns true if both textures and surfaces exist.
// The first doubles as the radar target. Also sets up the shadow map's color surface.
// @retail 0x14850
bool small_render_targets_create()
{
	bool result = true;
	// Each has its full size only, with 0 smaller mipmap levels.
	texture_create_2d(_bitmap_format_alpha_8_color_8, false, k_small_target_size, k_small_target_size, 0, _texture_usage_render_target, &g_surface_resource_pairs.pairs[0].texture);
	g_surface_resource_pairs.pairs[0].surface = D3DTexture_GetSurfaceLevel2(g_surface_resource_pairs.pairs[0].texture, 0);
	texture_create_2d(_bitmap_format_alpha_8_color_8, false, k_small_target_size, k_small_target_size, 0, _texture_usage_render_target, &g_surface_resource_pairs.pairs[1].texture);
	g_surface_resource_pairs.pairs[1].surface = D3DTexture_GetSurfaceLevel2(g_surface_resource_pairs.pairs[1].texture, 0);
	if (!g_surface_resource_pairs.pairs[0].texture || !g_surface_resource_pairs.pairs[0].surface || !g_surface_resource_pairs.pairs[1].texture || !g_surface_resource_pairs.pairs[1].surface)
		result = false;
	g_render_shadow_map_color_surface.Common = k_surface_header_common;
	g_render_shadow_map_color_surface.Data = 0;
	g_render_shadow_map_color_surface.Lock = 0;
	g_render_shadow_map_color_surface.Format = k_linear_color_format;
	g_render_shadow_map_color_surface.Size = k_shadow_map_packed_size;
	g_render_shadow_map_color_surface.Parent = NULL;
	g_shadow_map_color_surface = &g_render_shadow_map_color_surface;
	return result;
}

s_runtime_device_configuration g_runtime_device_configuration;
long g_render_flicker_filter_level = NONE, g_render_soft_display_filter_state = NONE;
bool g_frame_buffers_need_rebuild;

// Creates or resets the device and returns true if the device pointer is nonnull, even after a failed reset.
// It stores the requested display settings before either operation.
// @retail 0x128c0
bool render_device_configure(s_render_device_settings const *settings)
{
	// The low byte of flags is depth_format and the high byte interval_immediate_flag of s_render_device_settings.
	memcpy(&g_runtime_device_configuration, settings, sizeof(g_runtime_device_configuration));
	bool result = true;
	D3DPRESENT_PARAMETERS parameters;
	memset(&parameters, 0, sizeof(parameters));
	parameters.AutoDepthStencilFormat = (D3DFORMAT)(D3DFMT_D24S8 + ((byte)g_runtime_device_configuration.flags ? 1 : 0));
	parameters.Windowed = false;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.EnableAutoDepthStencil = true;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = g_render_display_setup.screen_rectangles.display.right - g_render_display_setup.screen_rectangles.display.left;
	parameters.BackBufferHeight = g_render_display_setup.screen_rectangles.display.bottom - g_render_display_setup.screen_rectangles.display.top;
	// Interval 0 swaps immediately. For 1 or 2 refreshes, interval_immediate_flag can also set the immediate bit.
	switch (g_runtime_device_configuration.interval)
	{
	case 0:
		parameters.SwapEffect = D3DSWAPEFFECT_FLIP;
		parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
		break;
	case 1:
		parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
		parameters.FullScreen_PresentationInterval = 1 +
			((byte)(g_runtime_device_configuration.flags >> 8) != 0 ? D3DPRESENT_INTERVAL_IMMEDIATE : 0);
		break;
	case 2:
		parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
		parameters.FullScreen_PresentationInterval = 2 +
			((byte)(g_runtime_device_configuration.flags >> 8) != 0 ? D3DPRESENT_INTERVAL_IMMEDIATE : 0);
		break;
	default:
		parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
		// An invalid interval becomes one locally and zero on the device.
		g_runtime_device_configuration.interval = 1;
		parameters.FullScreen_PresentationInterval = 0;
		break;
	}
	parameters.FullScreen_RefreshRateInHz = (short)g_video_refresh_rate;
	if (!g_render_device)
		Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&g_render_device);
	else
		D3DDevice_Reset(&parameters);
	if (!g_render_device)
	{
		result = false;
		g_render_device = NULL;
	}
	else
	{
		memcpy(g_render_device_capabilities, g_render_device_default_capabilities, sizeof(g_render_device_capabilities));
		if (g_runtime_device_configuration.flicker_filter_level < 0 || g_runtime_device_configuration.flicker_filter_level > k_maximum_flicker_filter_level)
			g_runtime_device_configuration.flicker_filter_level = k_default_flicker_filter_level;
		// Request a frame buffer rebuild on the next odd frame, with no retry on failure.
		g_render_flicker_filter_level = NONE;
		g_render_soft_display_filter_state = NONE;
		g_frame_buffers_need_rebuild = true;
	}
	return result;
}
namespace D3D {
	void __stdcall BlockOnResource(D3DResource *resource);
	namespace PixelJar {
	void __stdcall FindSurfaceWithinTexture(D3DPixelContainer *container, D3DCUBEMAP_FACES face, unsigned int level,
		byte **bits, dword *pitch, dword *width, dword *height, dword *slice);
	}
}

/* The top bits of the addresses through which the game reads and writes a surface that it has locked */
#define k_locked_memory_address_bits 0xf0000000

// Copies the grayscale overlay into the back buffer. It must fit within 640 by 480 pixels.
// The brightness-adjusted gray level fills all four bytes of each pixel, including alpha.
// @retail 0x13d80
void screen_overlay_draw()
{
	if (g_screen_overlay_pixels && g_screen_overlay_bounds.left >= 0 && g_screen_overlay_bounds.top >= 0 && g_screen_overlay_bounds.right <= k_screen_width && g_screen_overlay_bounds.bottom <= k_screen_height)
	{
		D3DSurface *surface = D3DDevice_GetBackBuffer2(0);
		D3DSURFACE_DESC description;
		D3DSurface_GetDesc(surface, &description);
		if (description.Size == description.Width * description.Height * 4)
		{
			byte *bits;
			dword pitch, width, height, slice;
			D3D::BlockOnResource(surface);
			D3D::PixelJar::FindSurfaceWithinTexture(surface, (D3DCUBEMAP_FACES)0, 0,
				&bits, &pitch, &width, &height, &slice);
			bits = (byte *)((dword)bits | k_locked_memory_address_bits);
			if (bits)
			{
				long columns = g_screen_overlay_bounds.right - g_screen_overlay_bounds.left;
				long rows = g_screen_overlay_bounds.bottom - g_screen_overlay_bounds.top;
				for (long y = 0; y < rows; ++y)
				{
					for (long x = 0; x < columns; ++x)
					{
						long value = ((byte const *)g_screen_overlay_pixels)[y * columns + x] * g_screen_overlay_brightness;
						byte level = (byte)(value < 0 ? 0 : value > 255 ? 255 : value);
						((dword *)(bits + (g_screen_overlay_bounds.top + y) * pitch))[g_screen_overlay_bounds.left + x] =
							(((((dword)level << 8) | level) << 8 | level) << 8) | level;
					}
				}
			}
			D3DSurface_UnlockRect(surface);
		}
		D3DResource_Release(surface);
	}
}

enum { k_placeholder_size = 4 };

extern D3DResource *g_placeholder_flat_texture, *g_placeholder_volume_texture, *g_placeholder_cube_texture;

// Creates flat, volume and cube textures for missing bitmaps and returns true if all three
// creations succeed and supply textures.
// Each texture has four texels per side and two colors that alternate in memory.
// @retail 0x1d0e0
bool placeholder_textures_create()
{
	// All three have 0 mipmap levels below their full size.
	bool result = texture_create_2d(_bitmap_format_alpha_4_color_4, false, k_placeholder_size, k_placeholder_size, 0, _texture_usage_plain, (D3DTexture **)&g_placeholder_flat_texture) &&
		texture_build_volume(_texture_usage_plain, _bitmap_format_alpha_4_color_4, k_placeholder_size, k_placeholder_size, k_placeholder_size, 0, (D3DVolumeTexture **)&g_placeholder_volume_texture) &&
		texture_build_cubemap(k_placeholder_size, _bitmap_format_alpha_4_color_4, 0, _texture_usage_plain, (D3DCubeTexture **)&g_placeholder_cube_texture);
	if (result)
	{
		if (!g_placeholder_flat_texture || !g_placeholder_volume_texture || !g_placeholder_cube_texture)
			result = false;
		else
		{
			word colors[2] = { 0x0f00, 0xf0f0 };  // red without alpha, and opaque green
			D3DLOCKED_RECT locked;
			D3DTexture_LockRect((D3DTexture *)g_placeholder_flat_texture, 0, &locked, NULL, 0);
			long i = 0;
			word *i_out = (word *)locked.pBits;
			for (long i_remaining = k_placeholder_size * k_placeholder_size; i_remaining; --i_remaining)
			{
				*i_out = colors[i & 1];
				++i;
				++i_out;
			}
			D3DTexture_UnlockRect((D3DTexture *)g_placeholder_flat_texture, 0);
			D3DLOCKED_BOX box;
			D3DVolumeTexture_LockBox((D3DVolumeTexture *)g_placeholder_volume_texture, 0, &box, NULL, 0);
			long j = 0;
			word *j_out = (word *)box.pBits;
			for (long j_remaining = k_placeholder_size * k_placeholder_size * k_placeholder_size; j_remaining; --j_remaining)
			{
				*j_out = colors[j & 1];
				++j;
				++j_out;
			}
			D3DVolumeTexture_UnlockBox((D3DVolumeTexture *)g_placeholder_volume_texture, 0);
			long face = 0;
			for (long faces_left = 6; faces_left; --faces_left)
			{
				D3DCubeTexture_LockRect((D3DCubeTexture *)g_placeholder_cube_texture, (D3DCUBEMAP_FACES)face, 0, &locked, NULL, 0);
				long k = 0;
				word *k_out = (word *)locked.pBits;
				for (long k_remaining = k_placeholder_size * k_placeholder_size; k_remaining; --k_remaining)
				{
					*k_out = colors[k & 1];
					++k;
					++k_out;
				}
				D3DCubeTexture_UnlockRect((D3DCubeTexture *)g_placeholder_cube_texture, (D3DCUBEMAP_FACES)face, 0);
				++face;
			}
		}
	}
	return result;
}

// The packed shader words specify how each stage combines color and alpha (pixel_shader_words.h).
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;

// Sets the states to draw untextured shapes in the world with vertex colors, opaque or blended.
// @retail 0x1e930
void __stdcall immediate_draw_begin_world(long opaque)
{
	// color: the vertex's; the alpha is the vertex's too, when blended
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = 0;
	g_render_pixel_shader_definition.PSCombinerCount = 1;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_vertex_color);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	device_state_write_cached(D3DRS_ZENABLE, D3DZB_USEW);
	// The depth bias brings the shapes toward the viewer, in front of the surfaces they lie on.
	device_state_write_cached(D3DRS_ZBIAS, 8);
	device_state_write_cached(D3DRS_STENCILENABLE, 0);
	if ((byte)opaque)
	{
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
		device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
		device_state_write_cached(D3DRS_ZWRITEENABLE, 1);
	}
	else
	{
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			PS_COMBINERINPUTS(0, 0, _combiner_vertex_color | k_combiner_alpha, 0);
	}
	select_global_vertex_shader(_global_vertex_shader_world_shapes);
	vertex_shader_apply(g_shader_cache.binding_cache);
	combiner_program_set(&g_render_pixel_shader_definition);
	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	texture_stages_apply();
	g_immediate_primitive_type = _immediate_primitive_none;
	g_immediate_draw_active = true;
}

bool g_render_projection_depth_scaled;

/* The first-person model is drawn with this share of its depth, so that it does not cut into walls. */
#define k_first_person_depth_scale 0.15f

// Sets the depth clip planes and computes the view projection matrix. Scaling brings geometry nearer.
// Writes 16 values to output if supplied. Otherwise uploads the matrix and saves scaled
// only when scaled changes.
// @retail 0x12d50
void render_projection_set_constants(bool scaled, real const *projection, real *output)
{
	real constants[16];
	D3DDevice_SetDepthClipPlanes((scaled ? k_first_person_depth_scale : 1.0f) * g_render_near_depth, g_render_far_depth,
		D3DSDCP_SET_VERTEXPROGRAM_PLANES);
	s_projection_storage const *matrix =
		(s_projection_storage const *)(projection ? projection : g_frame_storage.projection);
	if (!output)
		output = constants;
	real scale = k_maximum_depth / g_frame_storage.camera.far_distance;
	// The casts group the named fields into rows for multiplication. The writer in
	// view_compute_projection_matrices calls these two blocks world_to_camera and matrix.
	// The inverse transform has four triples (the three world axes and the world's origin in camera space).
	// The projection matrix has four rows of four reals from projection_scale_x, continuing past the end of
	// s_camera into s_projection_storage.
	real const (*axes)[3] = (real const (*)[3])&matrix->camera.world_x_axis;
	real const (*clip)[4] = (real const (*)[4])&matrix->camera.projection_scale_x;
	long k = 0;
	for (long i = 0; i < 4; ++i)
	{
		for (long j = 0; j < 4; ++j)
		{
			output[k++] = (axes[j][0] * clip[0][i] +
				axes[j][1] * clip[1][i] +
				axes[j][2] * clip[2][i]) * scale;
		}
		output[k - 1] += clip[3][i] * scale;
	}
	if (scaled)
		for (long j = 0; j < 16; ++j)
			output[j] *= k_first_person_depth_scale;
	if (output == constants && scaled != g_render_projection_depth_scaled)
	{
		D3DDevice_SetVertexShaderConstant(_vertex_constant_view, output, 4);
		g_render_projection_depth_scaled = scaled;
	}
}

// Gets the back, front and depth buffers and returns true if all required surfaces and textures exist.
// All textures read the buffers as colors. The depth buffer has a second one that exchanges red and blue.
// The depth setup still reads the back buffer and the depth surface if the initial check fails.
// Both must exist for those reads.
// @retail 0x14600
bool frame_buffers_create()
{
	bool result = true;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_frame_buffer_surfaces[0]);
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &g_frame_buffer_surfaces[1]);
	D3DDevice_GetDepthStencilSurface(&g_frame_buffer_depth_surface);
	if (g_frame_buffer_surfaces[0] && g_frame_buffer_surfaces[1] && g_frame_buffer_depth_surface)
	{
		void *memory = VirtualAlloc(NULL, sizeof(D3DTexture), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
		if (!memory)
			GetLastError();
		g_frame_buffer_textures[0] = (D3DTexture *)memory;
		memory = VirtualAlloc(NULL, sizeof(D3DTexture), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
		if (!memory)
			GetLastError();
		g_frame_buffer_textures[1] = (D3DTexture *)memory;
		if (g_frame_buffer_textures[0] && g_frame_buffer_textures[1])
		{
			for (short i = 0; i < 2; ++i)
			{
				D3DTexture *texture = g_frame_buffer_textures[i];
				texture->Common = k_texture_header_common;
				texture->Data = g_frame_buffer_surfaces[i]->Data;
				texture->Lock = 0;
				texture->Size = k_screen_packed_size;
				texture->Format = k_linear_color_format;
			}
		}
		else
			result = false;
	}
	else
		result = false;
	// Write colors to the depth buffer as a surface and read them as a texture.
	void *memory = VirtualAlloc(NULL, sizeof(D3DSurface), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!memory)
		GetLastError();
	g_frame_buffer_depth_color_surface = (D3DSurface *)memory;
	if (g_frame_buffer_depth_color_surface)
	{
		*g_frame_buffer_depth_color_surface = *g_frame_buffer_surfaces[0];
		g_frame_buffer_depth_color_surface->Data = g_frame_buffer_depth_surface->Data;
	}
	else
		result = false;
	memory = VirtualAlloc(NULL, sizeof(D3DTexture), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!memory)
		GetLastError();
	g_frame_buffer_depth_texture = (D3DTexture *)memory;
	if (g_frame_buffer_depth_texture)
	{
		g_frame_buffer_depth_texture->Common = k_texture_header_common;
		g_frame_buffer_depth_texture->Data = g_frame_buffer_depth_surface->Data;
		g_frame_buffer_depth_texture->Lock = 0;
		g_frame_buffer_depth_texture->Size = k_screen_packed_size;
		g_frame_buffer_depth_texture->Format = k_linear_color_format;
	}
	else
		result = false;
	// The same texture with red and blue exchanged
	memory = VirtualAlloc(NULL, sizeof(D3DTexture), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!memory)
		GetLastError();
	g_frame_buffer_depth_alternate_texture = (D3DTexture *)memory;
	if (g_frame_buffer_depth_alternate_texture)
	{
		g_frame_buffer_depth_alternate_texture->Common = k_texture_header_common;
		g_frame_buffer_depth_alternate_texture->Data = g_frame_buffer_depth_surface->Data;
		g_frame_buffer_depth_alternate_texture->Lock = 0;
		g_frame_buffer_depth_alternate_texture->Size = k_screen_packed_size;
		g_frame_buffer_depth_alternate_texture->Format = k_linear_swapped_color_format;
	}
	else
		result = false;
	return result;
}

// Sets the states to draw untextured shapes in screen coordinates with vertex colors.
// @retail 0x1eb00
void immediate_draw_begin_screen()
{
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_ZENABLE, 0);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	select_global_vertex_shader(_global_vertex_shader_screen_shapes);
	vertex_shader_apply(g_shader_cache.binding_cache);
	short width = g_frame_storage.right - g_frame_storage.left;
	short height = g_frame_storage.bottom - g_frame_storage.top;
	// From pixels to the range -1 to 1, with a depth in the middle; the last row scales texture coordinates.
	real constants[20] = {
		2.0f * (1.0f / width), 0.0f, 0.0f, -1.0f - 1.0f / width,
		0.0f, -2.0f * (1.0f / height), 0.0f, 1.0f + 1.0f / height,
		0.0f, 0.0f, 0.0f, 0.5f,
		0.0f, 0.0f, 0.0f, 1.0f,
		1.0f, 1.0f, 0.0f, 1.0f
	};
	D3DDevice_SetVertexShaderConstant(_vertex_constant_screen_transform, constants, 5);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = 0;
	g_render_pixel_shader_definition.PSCombinerCount = 1;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_vertex_color);
	apply_pixel_shader_program(&g_render_pixel_shader_definition);
	texture_stages_apply();
	g_immediate_primitive_type = _immediate_primitive_none;
	g_immediate_draw_active = true;
}

// Sets the states to draw blended rectangles of one color in screen coordinates.
// @retail 0x36580
void solid_rectangle_begin()
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
	device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	device_state_write_cached(D3DRS_ZENABLE, 0);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	short width = g_frame_storage.right - g_frame_storage.left;
	short height = g_frame_storage.bottom - g_frame_storage.top;
	// From pixels to the range -1 to 1, with a depth in the middle; the last row scales texture coordinates.
	real constants[20] = {
		2.0f * (1.0f / width), 0.0f, 0.0f, -1.0f - 1.0f / width,
		0.0f, -2.0f * (1.0f / height), 0.0f, 1.0f + 1.0f / height,
		0.0f, 0.0f, 0.0f, 0.5f,
		0.0f, 0.0f, 0.0f, 1.0f,
		1.0f, 1.0f, 0.0f, 1.0f
	};
	real interface_quad_constants[24];
	memset(interface_quad_constants, 0, sizeof(interface_quad_constants));
	D3DDevice_SetVertexShaderConstant(_vertex_constant_screen_transform, constants, 5);
	D3DDevice_SetVertexShaderConstant(_vertex_constant_interface_quad, interface_quad_constants, 6);
	// color and alpha: the vertex's
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
	g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
	g_render_pixel_shader_definition.PSTextureModes = 0;
	g_render_pixel_shader_definition.PSCombinerCount = 1;
	g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(_combiner_one, _combiner_vertex_color, 0, 0);
	g_render_pixel_shader_definition.PSAlphaInputs[0] =
		PS_COMBINERINPUTS(_combiner_one, _combiner_vertex_color | k_combiner_alpha, 0, 0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	apply_pixel_shader_program(&g_render_pixel_shader_definition);
	vertex_shader_select_built_in(_built_in_vertex_shader_screen_quad);
}

// Resumes untextured drawing in opaque world mode if a screen quad interrupted it.
// @retail 0x36560
void immediate_draw_resume()
{
	if (g_immediate_draw_interrupted)
	{
		immediate_draw_begin_world(k_draw_opaque);
		g_immediate_draw_interrupted = 0;
	}
}

// Shows one empty frame and returns whether the temporary device was created.
// Reads the video settings before creation and releases the device after the swap.
// @retail 0x12420
bool render_device_show_blank_frame()
{
	video_settings_read();
	bool result = render_device_create_basic();
	if (result)
	{
		D3DDevice_Swap(0);
		if (g_render_device)
		{
			((D3DDevice *)g_render_device)->Release();
			g_render_device = NULL;
		}
	}
	return result;
}

extern byte g_transparent_objects_rendering, g_first_person_rendering;

#define k_flare_blur_half_texel 0.0078125f
#define k_flare_blur_full_alpha 0xffu
#define k_flare_blur_half_alpha 0x7fu

// Blurs a 64 by 64 mask from first to second and back. Returns second for odd counts,
// first for even counts. Nonpositive counts draw nothing.
// @retail 0x467c0
short __stdcall lens_flare_blur_mask(short first, short second, short count)
{
	if (count > 0)
	{
		device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
		device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_SRCBLEND, k_blend_factor_target_alpha);
		device_state_write_cached(D3DRS_DESTBLEND, k_blend_factor_zero);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
		device_state_write_cached(D3DRS_ZENABLE, 0);
		device_state_write_cached(D3DRS_ZBIAS, 0);
		// Sample the same texture at all four combinations of half-texel offsets in x and y.
		select_global_vertex_shader(_global_vertex_shader_four_textures);
		vertex_shader_apply(g_shader_cache.binding_cache);
		real constants[32] = {
			1.0f,0.0f,0.0f,-k_flare_blur_half_texel, 0.0f,1.0f,0.0f,-k_flare_blur_half_texel,
			1.0f,0.0f,0.0f,k_flare_blur_half_texel, 0.0f,1.0f,0.0f,k_flare_blur_half_texel,
			1.0f,0.0f,0.0f,-k_flare_blur_half_texel, 0.0f,1.0f,0.0f,k_flare_blur_half_texel,
			1.0f,0.0f,0.0f,k_flare_blur_half_texel, 0.0f,1.0f,0.0f,-k_flare_blur_half_texel
		};
		D3DDevice_SetVertexShaderConstant(_vertex_constant_of_shader_pass, constants, 8);
		// Add average blue from samples 0 and 1 to average RGB from 2 and 3, then multiply by the constant and target
		// alpha values.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_all_four;
		g_render_pixel_shader_definition.PSCombinerCount = 2;
		g_render_pixel_shader_definition.PSConstant0[0] = k_black_color;
		g_render_pixel_shader_definition.PSAlphaInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_one_half, _combiner_texture1, _combiner_one_half);
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture2, _combiner_one_half, _combiner_texture3, _combiner_one_half);
		g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(
			_combiner_temporary0 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha,
			_combiner_temporary0, _combiner_constant0 | k_combiner_alpha);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
		apply_pixel_shader_program(&g_render_pixel_shader_definition);
		for (short i = 0; i < count; ++i)
		{
			short source = i & 1 ? second : first;
			short target = i & 1 ? first : second;
			for (short stage = 0; stage < (long)k_texture_stage_count; ++stage)
			{
				texture_stage_bind_render_target(stage, source);
				sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
				sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
				sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
				sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
				sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_POINT);
				sampler_clear_adjustments(stage);
			}
			surface_select_with_viewport(target, 0, false);
			// The first pass uses full strength and later passes use about half.
			g_render_pixel_shader_definition.PSConstant0[0] =
				(i > 0 ? k_flare_blur_half_alpha : k_flare_blur_full_alpha) << k_flare_alpha_shift;
			apply_pixel_shader_program(&g_render_pixel_shader_definition);
			texture_stages_apply();
			D3DDevice_Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData2s(k_vertex_attribute_texture_coordinates, 0, 0);
			D3DDevice_SetVertexData4f(k_vertex_attribute_position, k_first_pixel_center, k_first_pixel_center, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2s(k_vertex_attribute_texture_coordinates, 1, 0);
			D3DDevice_SetVertexData4f(k_vertex_attribute_position, k_past_last_pixel_center, k_first_pixel_center, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2s(k_vertex_attribute_texture_coordinates, 1, 1);
			D3DDevice_SetVertexData4f(k_vertex_attribute_position, k_past_last_pixel_center, k_past_last_pixel_center, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2s(k_vertex_attribute_texture_coordinates, 0, 1);
			D3DDevice_SetVertexData4f(k_vertex_attribute_position, k_first_pixel_center, k_past_last_pixel_center, k_maximum_depth, k_maximum_depth);
			D3DDevice_End();
		}
		surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	}
	return count & 1 ? second : first;
}

/* At full opacity the entry leaves the stipple mask alone. */
enum { k_opaque = 0xff };

// Sets opacity, depth scale and stencil for a visible entry. With setup_water true, also uploads
// ripple matrices and water constants from the section's first water plane, if any.
// @retail 0x4d640
void __stdcall visible_entry_begin_draw(short index, long mode, bool setup_water)
{
	// The volatile read keeps index on the stack, as in the original's code.
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[*(short const volatile *)&index];
	if (VISIBLE_ENTRY_OPACITY(entry) != k_opaque)
	{
		real opacity = (real)VISIBLE_ENTRY_OPACITY(entry) * (1.0f / 255.0f);
		if (!(fabs(g_stipple_opacity - opacity) < k_stipple_opacity_tolerance))
		{
			D3DDevice_SetStipple(stipple_pattern_for_opacity(opacity));
			g_stipple_opacity = opacity;
		}
	}
	if (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_first_person_foreground_bit))
		render_projection_set_constants(true, NULL, NULL);
	if (mode == _render_mode_offscreen || mode == _render_mode_lightmap)
	{
		if (g_transparent_objects_rendering || g_first_person_rendering)
			render_state_set_stencil_mode(_stencil_mode_off);
		else if (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_in_sky_bit))
			render_state_set_stencil_mode(_stencil_mode_write_255);
	}
	if (setup_water)
	{
		if (g_loaded_level_section->water_plane_count > 0)
		{
			s_water_plane_view const *state = g_loaded_level_section->water_planes;
			water_set_ripple_matrices(state);
			water_set_vertex_constants(state);
		}
	}
}

// Resets opacity and depth scaling as needed after a visible entry.
// In offscreen and lightmap passes, sky, transparent and first-person draws leave stencil writes set to zero.
// @retail 0x4d720
void visible_entry_end_draw(short index, long mode, bool unused_palette_requested)
{
	// The volatile read keeps index on the stack, as in the original's code.
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[*(short const volatile *)&index];
	if (VISIBLE_ENTRY_OPACITY(entry) != k_opaque)
		apply_stipple_opacity(1.0f);
	if (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_first_person_foreground_bit))
		render_projection_set_constants(false, NULL, NULL);
	if ((mode == _render_mode_offscreen || mode == _render_mode_lightmap) && ((entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_in_sky_bit)) || g_transparent_objects_rendering || g_first_person_rendering))
		render_state_set_stencil_mode(_stencil_mode_write_0);
}

#include "visibility_slot.h"
#include "lens_flares.h"
typedef long (__stdcall *visibility_draw_callback)(s_visibility_slot *slot, byte *data);
void __stdcall visibility_slots_draw(long view_index, dword mask, long const *indices, long count, bool query, visibility_draw_callback draw);
long __stdcall lens_flare_draw_test_quad(s_visibility_slot *slot, s_lens_flare_record const *record);

#define k_square_root_of_two 1.4142135f
#define k_flare_test_minimum_half_extent 2.0f
#define k_flare_test_maximum_half_extent 128.0f
#define k_flare_test_maximum_area 2147483648.0f

// Draws the lens flare test quad and returns its area in pixels before occlusion, or zero if undrawn.
// @retail 0x2e540
long __stdcall lens_flare_draw_test_quad(s_visibility_slot *slot, s_lens_flare_record const *record)
{
	long result = 0;
	long tag;
	point3f position;
	vector3f direction;
	real scale;
	lens_flare_record_unpack(record, &tag, &position, &direction, NULL, NULL, NULL, &scale);
	if (tag != NONE)
	{
		s_lens_flare_definition const *definition = (s_lens_flare_definition const *)g_tag_instances[tag & k_tag_index_mask].bytes;
		if (!(definition->flags_low & k_lens_flare_skips_visibility_test_flag))
		{
			// Test at the light or offset the sphere along the light's direction or the camera's backward axis.
			real radius = definition->test_radius * scale;
			if (slot->kind == _visibility_slot_second_flare_test)
			{
				real sizes[7] = { 1.0f, 0.5f, 0.25f, 0.125f, 0.0625f, 0.03125f, 0.015625f };
				radius *= sizes[definition->second_test_halvings];
			}
			switch (definition->test_place)
			{
			case _lens_flare_test_toward_viewer:
				point_offset_along_vector(&position, &g_render_view_storage.camera.forward, -radius, &position);
				break;
			case _lens_flare_test_along_direction:
				point_offset_along_vector(&position, &direction, radius * k_square_root_of_two, &position);
				break;
			}
			real screen[4], extent[2];
			if (render_project_sphere_to_screen(&position, radius, screen, extent))
			{
				// The rectangle around it, 4 to 256 pixels a side
				if (extent[0] < k_flare_test_minimum_half_extent)
					extent[0] = k_flare_test_minimum_half_extent;
				else if (extent[0] > k_flare_test_maximum_half_extent)
					extent[0] = k_flare_test_maximum_half_extent;
				if (extent[1] < k_flare_test_minimum_half_extent)
					extent[1] = k_flare_test_minimum_half_extent;
				else if (extent[1] > k_flare_test_maximum_half_extent)
					extent[1] = k_flare_test_maximum_half_extent;
				box2f bounds;
				bounds.x0 = floorf(screen[0] - extent[0]);
				bounds.y0 = floorf(screen[1] - extent[1]);
				bounds.x1 = floorf(screen[0] + extent[0]);
				bounds.y1 = floorf(screen[1] + extent[1]);
				real area = (bounds.y1 - bounds.y0) * (bounds.x1 - bounds.x0);
				if (area > 0.0f && area <= k_flare_test_maximum_area)
				{
					if (screen[2] < 0.0f)
						screen[2] = 0.0f;
					else if (screen[2] > k_maximum_depth)
						screen[2] = k_maximum_depth;
					if (screen[3] < 0.0f)
						screen[3] = 0.0f;
					else if (screen[3] > k_maximum_depth)
						screen[3] = k_maximum_depth;
					D3DDevice::Begin(D3DPT_TRIANGLEFAN);
					D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds.x0, bounds.y0, screen[2], screen[3]);
					D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds.x1, bounds.y0, screen[2], screen[3]);
					D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds.x1, bounds.y1, screen[2], screen[3]);
					D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds.x0, bounds.y1, screen[2], screen[3]);
					D3DDevice::End();
					result = (long)area;
				}
			}
		}
	}
	return result;
}

// Tests lens flares without writing color or depth. The slot list must be active for this frame and view.
// Skips unused frame modes and slots with a pending result in the current test set.
// It passes the view's mode as the render target. The two agree only for _view_mode_screen, which is 0 like
// _render_target_frame_buffer.
// @retail 0x2dd30
void lens_flares_test_visibility()
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	surface_select_with_viewport(g_frame_storage.mode, 0, true);
	render_state_set_stencil_mode(_stencil_mode_off);
	apply_stipple_opacity(1.0f);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, 0);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_ZENABLE, D3DZB_USEW);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][0] = NULL;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][1] = NULL;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][2] = NULL;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][3] = NULL;
	texture_stages_apply();
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0;
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
	apply_pixel_shader_program(&g_render_pixel_shader_definition);
	select_global_vertex_shader(_global_vertex_shader_sprite);
	vertex_shader_apply(g_shader_cache.binding_cache);
	if (g_frame_parameters.mode < k_first_unused_frame_mode || g_frame_parameters.mode > k_last_unused_frame_mode)
		visibility_slots_draw(g_render_view_storage.view_context.view_index, k_visibility_slots_flare_tests, NULL, 0, true, (visibility_draw_callback)lens_flare_draw_test_quad);
}

// Draws the overlay and presents the frame. Before the overlay, an optional copy writes to a
// 32-bit color bitmap without mipmaps. A nonzero low byte of read_depth_buffer selects the
// depth buffer instead of the back buffer.
// @retail 0x13f10
void back_buffer_swap(long bitmap_address, long read_depth_buffer)
{
	s_bitmap_element *bitmap = (s_bitmap_element *)bitmap_address;
	if (bitmap && bitmap->base_address)
	{
		short_rectangle2d bounds = g_render_display_setup.screen_rectangles.display;
		bounds.right = bounds.right > bounds.left + bitmap->width ?
			bounds.left + bitmap->width : bounds.right;
		bounds.bottom = bounds.bottom > bounds.top + bitmap->height ?
			bounds.top + bitmap->height : bounds.bottom;
		long width = bounds.right - bounds.left;
		long height = bounds.bottom - bounds.top;
		if ((bitmap->format == _bitmap_format_alpha_8_color_8 || bitmap->format == _bitmap_format_color_8) && bitmap->mipmap_count == 0)
		{
			D3DSurface *surface;
			if ((byte)read_depth_buffer != 0)
				D3DDevice_GetDepthStencilSurface(&surface);
			else
				D3DDevice::GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &surface);
			D3DSURFACE_DESC description;
			D3DSurface_GetDesc(surface, &description);
			if (description.Size == description.Width * description.Height * 4)
			{
				D3DLOCKED_RECT locked;
				D3DSurface_LockRect(surface, &locked, NULL, 0);
				byte *source = (byte *)((dword)locked.pBits | k_locked_memory_address_bits);
				if (source)
				{
					long size = bitmap_format_bit_count(bitmap->format) * width / 8;
					for (long y = 0; y < height; ++y)
						memcpy(bitmap_locate_pixel(bitmap, 0, 0, (short)y), source + y * locked.Pitch, size);
				}
			}
			if (surface)
				D3DResource_Release(surface);
		}
	}
	screen_overlay_draw();
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	D3DDevice_Swap(0);
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	if (g_render_flicker_filter_level != g_runtime_device_configuration.flicker_filter_level || g_render_soft_display_filter_state != (byte)g_runtime_device_configuration.soft_picture_filter)
	{
		D3DDevice_SetFlickerFilter(g_runtime_device_configuration.flicker_filter_level);
		D3DDevice_SetSoftDisplayFilter((byte)g_runtime_device_configuration.soft_picture_filter);
		g_render_flicker_filter_level = g_runtime_device_configuration.flicker_filter_level;
		g_render_soft_display_filter_state = (byte)g_runtime_device_configuration.soft_picture_filter;
	}
	++g_render_frame_count;
}

#define k_camera_position_row_w 767.8125f

// Uploads the projection, camera axes and position, and the scale and offset to pixels.
// _view_mode_small uses an unscaled square at the origin with no pixel bias.
// The camera and projection bytes hold an s_frame_camera and an s_projection_storage.
// @retail 0x12fa0
void render_view_set_constants(bool scaled, byte const *camera, real const *projection, long mode)
{
	real width = (real)(((s_frame_camera const *)camera)->right - ((s_frame_camera const *)camera)->left);
	real height = (real)(((s_frame_camera const *)camera)->bottom - ((s_frame_camera const *)camera)->top);
	real left = (real)((s_frame_camera const *)camera)->left;
	real top = (real)((s_frame_camera const *)camera)->top;
	real scale;
	if (scaled && !g_object_camera_replaces_view)
	{
		scale = g_render_viewport_scale < k_minimum_viewport_scale ? k_minimum_viewport_scale :
			g_render_viewport_scale > 1.0f ? 1.0f : g_render_viewport_scale;
	}
	else
		scale = 1.0f;
	real bias = k_viewport_pixel_bias;
	if (mode == _view_mode_small)
	{
		height = width = (real)k_small_view_size;
		top = left = 0.0f;
		scale = 1.0f;
		bias = 0.0f;
	}
	// Rows 0 to 3: the projection; 4 to 6: the axes of the camera (world_right, world_up and world_backward of
	// s_camera), with numbers that the programs need in the last places
	real constants[48];
	render_projection_set_constants(false, projection, constants);
	constants[16] = ((s_projection_storage const *)projection)->camera.world_right.i;
	constants[17] = ((s_projection_storage const *)projection)->camera.world_right.j;
	constants[18] = ((s_projection_storage const *)projection)->camera.world_right.k;
	constants[19] = 1.0f;
	constants[20] = ((s_projection_storage const *)projection)->camera.world_up.i;
	constants[21] = ((s_projection_storage const *)projection)->camera.world_up.j;
	constants[22] = ((s_projection_storage const *)projection)->camera.world_up.k;
	constants[23] = 0.5f;
	constants[24] = ((s_projection_storage const *)projection)->camera.world_backward.i;
	constants[25] = ((s_projection_storage const *)projection)->camera.world_backward.j;
	constants[33] = 0.0f;  // belongs to row 8
	constants[26] = ((s_projection_storage const *)projection)->camera.world_backward.k;
	constants[27] = 2.0f;
	// Row 7 holds the camera position in its first three components.
	// The fourth is always 767.8125. This code does not show how the vertex programs use it.
	constants[28] = ((s_frame_camera const *)camera)->position.x;
	constants[29] = ((s_frame_camera const *)camera)->position.y;
	constants[30] = ((s_frame_camera const *)camera)->position.z;
	constants[31] = k_camera_position_row_w;
	// Rows 8 to 11: from the view to pixels
	real half_width = width * 0.5f;
	constants[32] = half_width * scale;
	constants[34] = 0.0f;
	constants[35] = ((width + 1.0f) * 0.5f + left) * scale + bias;
	constants[36] = 0.0f;
	constants[37] = scale * (height * -0.5f);
	constants[38] = 0.0f;
	constants[39] = ((height + 1.0f) * 0.5f + top) * scale + bias;
	constants[40] = half_width * scale;
	constants[41] = scale * (height * -0.5f);
	constants[42] = k_maximum_depth;
	constants[43] = 0.0f;
	constants[44] = (half_width + left) * scale + 0.5f;
	constants[45] = (height * 0.5f + top) * scale + 0.5f;
	constants[46] = 0.0f;
	constants[47] = 0.0f;
	D3DDevice_SetVertexShaderConstant(_vertex_constant_view, constants, 12);
}

#include "matrix_transform.h"
#include "visible_geometry_frustums.h"
#include "value_limits.h"

struct s_model_section_lookup
{
	s_render_model_tag_view *definition;
	s_model_section_record *section;
};

/* Each level above neutral reduces sort depth by 0.001. Level zero disables the bias. */
enum { k_neutral_sort_level = 5 };
#define k_depth_bias_per_sort_level 0.001f
#define k_no_breakable_surface_bit 0xff

// Gets the part's material, sort position, depth bias, detail scale and any sort plane.
// Missing geometry, a missing model section or a broken surface returns false.
// The model section lookup precedes the check for k_no_render_model_section.
// @retail 0x45ce0
bool visible_part_get_sort_info(short index, s_visible_part_sort_context *context, short part, short region_index)
{
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[index];
	s_draw_geometry *geometry = visible_entry_geometry(index);
	bool visible = false;
	if (geometry)
	{
		s_geometry_part_range *part_range = TABLE_ENTRY(s_geometry_part_range, geometry->parts, part);
		visible = true;
		context->sort_depth_bias = 0.0f;
		context->detail_size_scale = part_range->detail_size_scale > 0.0f ? part_range->detail_size_scale : 1.0f;
		// The material. A part of the level can be a surface that breaks.
		s_material_shader_reference *material;
		if (entry->tag != NONE)
			material = TABLE_ENTRY(s_material_shader_reference,
				((s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes)->materials, part_range->material_index);
		else
		{
			material = TABLE_ENTRY(s_material_shader_reference, g_loaded_level_section->materials, part_range->material_index);
			long instance = VISIBLE_ENTRY_INSTANCE(entry->packed_indices);
			long selected_instance = instance == k_no_visible_instance ? NONE : instance;
			long bit = material->breakable_surface_bit == k_no_breakable_surface_bit ? NONE : material->breakable_surface_bit;
			// Only the low byte of the result counts. It is read through test to match the original's code.
			union { long value; bool enabled; } test;
			test.value = breakable_surface_is_intact(selected_instance, bit);
			visible = test.enabled;
		}
		context->material = material->shader_tag_index;
		context->has_sort_plane = false;
		if (visible)
		{
			// Sort by the section's node, using the region's first matrix for k_render_model_has_region_nodes_flag or
			// matrix 0 if the node is missing.
			if (entry->tag != NONE)
			{
				long section_index = VISIBLE_ENTRY_SECTION(entry->packed_indices);
				if (section_index != k_no_render_model_section)
				{
					s_model_section_lookup model;
					model.definition = (s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes;
					model.section = TABLE_ENTRY(s_model_section_record, model.definition->sections, section_index);
					s_render_model_matrix_set *transforms = (s_render_model_matrix_set *)table_entry_data(entry->transform_table_handle);
					short selected = model.section->node_index;
					if (selected != NONE)
					{
						s_node_matrix *transform;
						if (model.definition->flags & k_render_model_has_region_nodes_flag)
						{
							selected = transforms->region_matrix_ranges[region_index][0];
							transform = &transforms->transforms[selected];
						}
						else
							transform = &transforms->transforms[selected];
						context->position.x = transform->rows[0][3];
						context->position.y = transform->rows[1][3];
						context->position.z = transform->rows[2][3];
					}
					else
					{
						context->position.x = transforms->transforms[0].rows[0][3];
						context->position.y = transforms->transforms[0].rows[1][3];
						context->position.z = transforms->transforms[0].rows[2][3];
					}
					if (VISIBLE_ENTRY_SORT_LEVEL(entry) & k_visible_entry_sort_level_mask)
						context->sort_depth_bias = ((VISIBLE_ENTRY_SORT_LEVEL(entry) & k_visible_entry_sort_level_mask) -
							k_neutral_sort_level) * k_depth_bias_per_sort_level;
				}
				else
					visible = false;
			}
			// An instance has a center and can have a plane, which turns with it.
			else if (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_instance_bit))
			{
				s_structure_geometry_instance const *instance = g_loaded_level_section->instances + VISIBLE_ENTRY_INSTANCE(entry->packed_indices);
				plane3f const *plane = transparent_plane_find(instance->definition_index, true, part);
				context->has_sort_plane = plane != NULL;
				if (context->has_sort_plane)
					context->plane = *plane;
				context->position = instance->center;
				if (context->has_sort_plane)
				{
					// The normal is rotated in place: matrix_transform_vector reads all of it before it
					// writes.
					plane3f *output_plane = &context->plane;
					plane3f const *input_plane = &context->plane;
					matrix_transform_vector(&instance->transform, &input_plane->n, &output_plane->n);
					real distance = input_plane->d * instance->transform.scale;
					distance += instance->transform.position.z * output_plane->k;
					distance += instance->transform.position.y * output_plane->j;
					distance += instance->transform.position.x * output_plane->i;
					output_plane->d = distance;
				}
			}
			else
			{
				plane3f const *plane = transparent_plane_find((short)VISIBLE_ENTRY_SECTION(entry->packed_indices), false, part);
				context->has_sort_plane = plane != NULL;
				if (context->has_sort_plane)
					context->plane = *plane;
				context->position = part_range->position;
			}
		}
	}
	return visible;
}

__declspec(noinline) dword __cdecl pack_color4f(color4f const *color);

// Covers the view with a color in one of the blend modes of e_screen_flash_blend, for a screen flash.
// @retail 0x40890
void screen_flash_draw(void)
{
	if (!g_frame_storage.flash_blend_mode)
		return;
	// The color of the flash and its opposite, both at the flash's strength
	color4f color, inverse;
	color.alpha = g_frame_storage.flash_amount * g_frame_storage.flash_color.alpha;
	color.red = g_frame_storage.flash_amount * g_frame_storage.flash_color.red;
	color.green = g_frame_storage.flash_amount * g_frame_storage.flash_color.green;
	color.blue = g_frame_storage.flash_amount * g_frame_storage.flash_color.blue;
	inverse.alpha = color.alpha;
	inverse.red = (1.0f - g_frame_storage.flash_color.red) * g_frame_storage.flash_amount;
	inverse.green = (1.0f - g_frame_storage.flash_color.green) * g_frame_storage.flash_amount;
	inverse.blue = (1.0f - g_frame_storage.flash_color.blue) * g_frame_storage.flash_amount;
	dword packed = pack_color4f(&color);
	dword constant = pack_color4f(&inverse);
	device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
	// The pixel shader takes its color from the constant, called C below, in one of five ways.
	dword flash_alpha_sources, rgb_inputs;
	switch (g_frame_storage.flash_blend_mode)
	{
	case _screen_flash_alpha:
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		constant = packed;
		rgb_inputs = PS_COMBINERINPUTS(_combiner_constant0, _combiner_one, 0, 0);  // C
		flash_alpha_sources =  // the alpha of C
			PS_COMBINERINPUTS(_combiner_constant0 | k_combiner_alpha, _combiner_one, 0, 0);
		break;
	case _screen_flash_subtract:
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_BLENDOP, k_blend_operation_target_minus_source);
		constant = packed;
		rgb_inputs = PS_COMBINERINPUTS(_combiner_constant0, _combiner_one, 0, 0);  // C
		flash_alpha_sources =  // the alpha of C
			PS_COMBINERINPUTS(_combiner_constant0 | k_combiner_alpha, _combiner_one, 0, 0);
		break;
	case _screen_flash_maximum:
		device_state_write_cached(D3DRS_SRCBLEND, k_blend_factor_inverse_target_color);
		device_state_write_cached(D3DRS_DESTBLEND, k_blend_factor_inverse_constant_color);
		device_state_write_cached(D3DRS_BLENDOP, k_blend_operation_maximum);
		device_state_write_cached(D3DRS_BLENDCOLOR, packed);
		constant = packed;
		rgb_inputs = PS_COMBINERINPUTS(  // C less its alpha
			_combiner_constant0, _combiner_one, _combiner_constant0 | k_combiner_alpha, _combiner_minus_one);
		flash_alpha_sources = 0;
		break;
	case _screen_flash_minimum:
		device_state_write_cached(D3DRS_SRCBLEND, k_blend_factor_inverse_target_color);
		device_state_write_cached(D3DRS_DESTBLEND, k_blend_factor_inverse_constant_color);
		device_state_write_cached(D3DRS_BLENDOP, k_blend_operation_minimum);
		device_state_write_cached(D3DRS_BLENDCOLOR, packed);
		constant = packed;
		rgb_inputs = PS_COMBINERINPUTS(  // C plus its alpha
			_combiner_constant0, _combiner_one, _combiner_constant0 | k_combiner_alpha, _combiner_one);
		flash_alpha_sources = 0;
		break;
	case _screen_flash_invert:
		device_state_write_cached(D3DRS_SRCBLEND, k_blend_factor_inverse_target_color);
		device_state_write_cached(D3DRS_DESTBLEND, k_blend_factor_inverse_constant_color);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		device_state_write_cached(D3DRS_BLENDCOLOR, packed);
		constant = packed;
		rgb_inputs = PS_COMBINERINPUTS(  // C times (2 C - 1) plus its alpha
			_combiner_constant0, _combiner_constant0 | k_combiner_expanded,
			_combiner_constant0 | k_combiner_alpha, _combiner_one);
		flash_alpha_sources = 0;
		break;
	case _screen_flash_tint:
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, k_blend_factor_inverse_constant_color);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		device_state_write_cached(D3DRS_BLENDCOLOR, constant);
		rgb_inputs =  // the alpha of C
			PS_COMBINERINPUTS(_combiner_constant0 | k_combiner_alpha, _combiner_one, 0, 0);
		flash_alpha_sources = 0;
		break;
	default:
		__assume(0);
	}
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_ZENABLE, 0);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	vertex_shader_select_global(_global_vertex_shader_screen_shapes);
	vertex_shader_apply(g_shader_cache.binding_cache);
	short width = g_frame_storage.right - g_frame_storage.left;
	short height = g_frame_storage.bottom - g_frame_storage.top;
	real constants[20] = {
		2.0f * (1.0f / width), 0.0f, 0.0f, -1.0f - 1.0f / width,
		0.0f, -2.0f * (1.0f / height), 0.0f, 1.0f + 1.0f / height,
		0.0f, 0.0f, 0.0f, 0.5f,
		0.0f, 0.0f, 0.0f, 1.0f,
		0.0f, 0.0f, 0.0f, 1.0f
	};
	D3DDevice_SetVertexShaderConstant(_vertex_constant_screen_transform, constants, 5);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSAlphaInputs[0] = flash_alpha_sources;
	g_render_pixel_shader_definition.PSCombinerCount = 1;
	g_render_pixel_shader_definition.PSConstant0[0] = constant;
	g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_SUM_TO(_combiner_temporary0);
	g_render_pixel_shader_definition.PSRGBInputs[0] = rgb_inputs;
	g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_SUM_TO(_combiner_temporary0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	combiner_program_set(&g_render_pixel_shader_definition);
	width = g_frame_storage.right - g_frame_storage.left;
	height = g_frame_storage.bottom - g_frame_storage.top;
	texture_stages_apply();
	D3DDevice_Begin(D3DPT_TRIANGLEFAN);
	D3DDevice_SetVertexData2s(k_vertex_attribute_position, 0, 0);
	D3DDevice_SetVertexData2s(k_vertex_attribute_position, width, 0);
	D3DDevice_SetVertexData2s(k_vertex_attribute_position, width, height);
	D3DDevice_SetVertexData2s(k_vertex_attribute_position, 0, height);
	D3DDevice_End();
}

enum
{
	k_depth_sprite_screen_coordinates = 1,
	k_depth_sprite_bitmap_coordinates = 2,
	k_depth_sprite_color = 5
};

// Draws a rotated sprite at a given depth, with its screen position as texture coordinates.
// The vertex program takes screen coordinates in attribute 1, bitmap coordinates in 2 and color in 5.
// @retail 0x484b0
void __stdcall sprite_draw_at_depth(point3f const *point, real depth, real half_width, real half_height, real cosine, real sine, dword color)
{
	real screen[4], extent[2];
	if (half_width > 0.0f && half_height > 0.0f && render_project_sphere_to_screen(point, 1.0f, screen, extent))
	{
		real ratio = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
		real z = ((ratio * depth - g_render_clip_distances.lo * ratio) / depth) * k_maximum_depth;
		if (z < 0.0f)
			z = 0.0f;
		else if (z > k_maximum_depth)
			z = k_maximum_depth;
		real w = (depth / g_render_clip_distances.hi) * k_maximum_depth;
		if (w < 0.0f)
			w = 0.0f;
		else if (w > k_maximum_depth)
			w = k_maximum_depth;
		texture_stages_apply();
		D3DDevice::Begin(D3DPT_TRIANGLEFAN);
		D3DDevice::SetVertexDataColor(k_depth_sprite_color, color);
		D3DDevice::SetVertexData2f(k_depth_sprite_bitmap_coordinates, 1.0f, 0.0f);
		/* Width and height are half sizes. Rotation precedes conversion to pixels. */
		D3DDevice::SetVertexData2f(k_depth_sprite_screen_coordinates, screen[0] + (half_width * cosine - half_height * sine) * extent[0],
			screen[1] - (half_width * sine + half_height * cosine) * extent[1]);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, screen[0] + (half_width * cosine - half_height * sine) * extent[0],
			screen[1] - (half_width * sine + half_height * cosine) * extent[1], z, w);
		D3DDevice::SetVertexData2f(k_depth_sprite_bitmap_coordinates, 1.0f, 1.0f);
		D3DDevice::SetVertexData2f(k_depth_sprite_screen_coordinates, screen[0] + (half_width * cosine + half_height * sine) * extent[0],
			screen[1] - (half_width * sine - half_height * cosine) * extent[1]);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, screen[0] + (half_width * cosine + half_height * sine) * extent[0],
			screen[1] - (half_width * sine - half_height * cosine) * extent[1], z, w);
		D3DDevice::SetVertexData2f(k_depth_sprite_bitmap_coordinates, 0.0f, 1.0f);
		D3DDevice::SetVertexData2f(k_depth_sprite_screen_coordinates, screen[0] - (half_width * cosine - half_height * sine) * extent[0],
			screen[1] + (half_width * sine + half_height * cosine) * extent[1]);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, screen[0] - (half_width * cosine - half_height * sine) * extent[0],
			screen[1] + (half_width * sine + half_height * cosine) * extent[1], z, w);
		D3DDevice::SetVertexData2f(k_depth_sprite_bitmap_coordinates, 0.0f, 0.0f);
		D3DDevice::SetVertexData2f(k_depth_sprite_screen_coordinates, screen[0] - (half_width * cosine + half_height * sine) * extent[0],
			screen[1] + (half_width * sine - half_height * cosine) * extent[1]);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, screen[0] - (half_width * cosine + half_height * sine) * extent[0],
			screen[1] + (half_width * sine - half_height * cosine) * extent[1], z, w);
		D3DDevice::End();
	}
}

// Draws a rotated sprite centered at a world point, given its half sizes.
// @retail 0x480a0
void __stdcall sprite_draw(point3f const *point, real half_width, real half_height, real cosine, real sine, dword color)
{
	real screen[4], extent[2];
	if (half_width > 0.0f && half_height > 0.0f && render_project_sphere_to_screen(point, 1.0f, screen, extent))
	{
		texture_stages_apply();
		D3DDevice::Begin(D3DPT_TRIANGLEFAN);
		D3DDevice::SetVertexDataColor(k_vertex_attribute_color, color);
		/* Width and height are half sizes. Rotation precedes conversion to pixels. */
		D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 1, 0);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, screen[0] + (half_width * cosine - half_height * sine) * extent[0],
			screen[1] - (half_width * sine + half_height * cosine) * extent[1], screen[2], screen[3]);
		D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 1, 1);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, screen[0] + (half_width * cosine + half_height * sine) * extent[0],
			screen[1] - (half_width * sine - half_height * cosine) * extent[1], screen[2], screen[3]);
		D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 0, 1);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, screen[0] - (half_width * cosine - half_height * sine) * extent[0],
			screen[1] + (half_width * sine + half_height * cosine) * extent[1], screen[2], screen[3]);
		D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 0, 0);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, screen[0] - (half_width * cosine + half_height * sine) * extent[0],
			screen[1] + (half_width * sine - half_height * cosine) * extent[1], screen[2], screen[3]);
		D3DDevice::End();
	}
}

/* The address of g_transparent_queue.has_not_overflowed as a global of its own, which no code uses. Its name gives that
   address to the checker and to the port, which joins the two (port/link/inside_known.tsv). */
byte g_4b6291;

// Queues depth groups together for transparent_objects_render when their screen bounds do not overlap.
// Each item starts with an unused _depth_group_camouflage group and can take unused groups of any type.
// Sort by the box center of the groups' world positions and the negated minimum depth.
// @retail 0x420a0
void transparent_queue_add_merged_groups(void)
{
	long count = g_visible_geometry.list.depth_group_count;
	dword used[1] = { 0 };
	long i = 0;
	if (count > 0)
	{
		do
		{
			s_transparent_depth_group const *entry = &g_visible_geometry.list.depth_groups[i];
			if (entry->type == _depth_group_camouflage &&
				!(used[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask))))
			{
				s_transparent_draw_item *record = (s_transparent_draw_item *)transparent_queue_new_item_counted();
				if (record)
				{
					byte indices[k_depth_group_limit];
					indices[0] = (byte)i;
					long selected = 1;
					record->type = k_transparent_type_usual;
					record->flags = 0;
					record->callback = transparent_objects_render;
					real depth = entry->depth;
					used[i >> k_bit_vector_dword_shift] |= 1 << (i & k_bit_vector_dword_mask);
					point3f position = entry->position;
					box3f bounds;
					bounds.x0 = bounds.x1 = position.x;
					bounds.y0 = bounds.y1 = position.y;
					bounds.z0 = bounds.z1 = position.z;
					// Look for more groups that can be drawn at the same time.
					long j = 0;
					do
					{
						if (used[j >> k_bit_vector_dword_shift] & (1 << (j & k_bit_vector_dword_mask)))
							continue;
						s_transparent_depth_group const *candidate = &g_visible_geometry.list.depth_groups[j];
						point3f candidate_position = candidate->position;
						box2f candidate_bounds = candidate->screen_bounds;
						bool overlaps = false;
						for (long k = 0; k < selected; ++k)
						{
							s_transparent_depth_group const *other = &g_visible_geometry.list.depth_groups[(signed char)indices[k]];
							box2f previous = other->screen_bounds;
							if (candidate_bounds.x1 > previous.x0 && candidate_bounds.y1 > previous.y0 &&
								previous.x1 > candidate_bounds.x0 && previous.y1 > candidate_bounds.y0)
							{
								overlaps = true;
								break;
							}
						}
						if (overlaps)
							continue;
						indices[selected++] = (byte)j;
						used[j >> k_bit_vector_dword_shift] |= 1 << (j & k_bit_vector_dword_mask);
						if (!(candidate_position.x > bounds.x0))
							bounds.x0 = candidate_position.x;
						if (!(candidate_position.y > bounds.y0))
							bounds.y0 = candidate_position.y;
						if (!(candidate_position.z > bounds.z0))
							bounds.z0 = candidate_position.z;
						if (candidate_position.x > bounds.x1)
							bounds.x1 = candidate_position.x;
						if (candidate_position.y > bounds.y1)
							bounds.y1 = candidate_position.y;
						if (candidate_position.z > bounds.z1)
							bounds.z1 = candidate_position.z;
						real candidate_depth = candidate->depth;
						if (depth > candidate_depth)
							depth = candidate_depth;
					} while (++j < count);
					// The selected groups share a queue item at their nearest depth.
					((s_merged_depth_groups *)record->payload)->count = (byte)selected;
					memcpy(((s_merged_depth_groups *)record->payload)->indices, indices, selected);
					record->depth = 0.0f - depth;
					record->position.x = (bounds.x0 + bounds.x1) * 0.5f;
					record->position.y = (bounds.y0 + bounds.y1) * 0.5f;
					record->position.z = (bounds.z0 + bounds.z1) * 0.5f;
				}
			}
		} while (++i < count);
	}
}

CONSOLE_ONLY(dword g_render_state_depth_function;)
CONSOLE_ONLY(dword g_render_state_depth_write_enabled;)

enum
{
	k_sprite_draws_both_sides_flag = 1,
	k_sprite_tests_depth_flag = 2,  /* the same number as D3DZB_USEW */
	_sprite_writes_depth_bit = 2,
	k_sprite_writes_no_color_flag = 8,
	/* Two textures multiplied can be made brighter again. */
	k_sprite_doubles_color_flag = 0x10,
	k_sprite_quadruples_color_flag = 0x20,
	k_sprite_doubles_alpha_flag = 0x40,
	k_sprite_quadruples_alpha_flag = 0x80,
};

/* The space of a sprite's vertices */
enum e_sprite_space
{
	_sprite_space_screen = 0,
	_sprite_space_world = 1,
	_sprite_space_screen_again = 2,
};

/* How a sprite gets its color and joins the picture */
enum e_sprite_shading
{
	_sprite_shading_white = 0,
	_sprite_shading_opaque = 1,
	_sprite_shading_opaque_without_texture_color = 2,
	_sprite_shading_opaque_two_textures = 3,
	_sprite_shading_blended = 4,
	_sprite_shading_blended_two_textures = 5,
	_sprite_shading_added = 6,
	_sprite_shading_added_with_bright_core = 7,
	_sprite_shading_added_two_textures = 8,
};

// Sets the states, the vertex program and the pixel shader for sprites. The game asks only for the choice in
// sprite_set_default_states.
// @retail 0x47930
void sprite_set_render_states(word flags, long space, long shading)
{
	device_state_write_cached(D3DRS_CULLMODE, (flags & k_sprite_draws_both_sides_flag) ? 0 : D3DCULL_CCW);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, (flags & k_sprite_writes_no_color_flag) ? 0 : k_color_write_rgb);
	device_state_write_cached(D3DRS_ZENABLE, flags & k_sprite_tests_depth_flag);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	device_state_write_cached(D3DRS_ZWRITEENABLE, (flags >> _sprite_writes_depth_bit) & 1);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	apply_vertex_alpha(1.0f);
	immediate_vertex_set_color((real const *)g_color_argb_white);
	apply_stipple_opacity(1.0f);
	switch (space)
	{
	case _sprite_space_screen:
		select_global_vertex_shader(_global_vertex_shader_sprite);
		vertex_format_select_immediate(_vertex_layout_sprite);
		break;
	case _sprite_space_world:
		select_global_vertex_shader(_global_vertex_shader_textured_shapes);
		vertex_format_select_immediate(_vertex_layout_textured_shape);
		{
			real identity[12] = { 1.0f, 0.0f, 0.0f, 0.0f,
				0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };
			vertex_constants_apply(_vertex_constant_shape_transform, identity, 3);
		}
		break;
	case _sprite_space_screen_again:
		select_global_vertex_shader(_global_vertex_shader_sprite);
		vertex_format_select_immediate(_vertex_layout_sprite);
		break;
	default:
		__assume(0);
	}
	vertex_shader_apply(g_shader_cache.binding_cache);
	switch (shading)
	{
	case _sprite_shading_white:
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
		device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSCombinerCount = 1;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_one);
		apply_pixel_shader_program(&g_render_pixel_shader_definition);
		break;
	default:
		// How the color joins the picture
		if (shading == _sprite_shading_opaque || shading == _sprite_shading_opaque_without_texture_color || shading == _sprite_shading_opaque_two_textures)
		{
			device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
		}
		else if (shading == _sprite_shading_blended || shading == _sprite_shading_blended_two_textures)
		{
			device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
			device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
			device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
			device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		}
		else
		{
			device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
			device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
			device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_ONE);
			device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		}
		device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
		// Most modes use the second vertex color. The bright core uses the first and the second's alpha.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = (shading == _sprite_shading_opaque_two_textures || shading == _sprite_shading_blended_two_textures || shading == _sprite_shading_added_two_textures) ?
			k_texture_modes_first_two : k_texture_modes_first_only;
		if (shading == _sprite_shading_added_with_bright_core)
		{
			// RGB = texture * color1 + texture^6 * (1 - color1) * alpha2. Alpha = alpha1.
			g_render_pixel_shader_definition.PSCombinerCount = 3;
			g_render_pixel_shader_definition.PSRGBInputs[0] =
				PS_COMBINERINPUTS(_combiner_texture0, _combiner_texture0, 0, 0);
			g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSRGBInputs[1] =
				PS_COMBINERINPUTS(_combiner_temporary0, _combiner_temporary0, 0, 0);
			g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_PRODUCT_TO(_combiner_temporary1);
			g_render_pixel_shader_definition.PSRGBInputs[2] = PS_COMBINERINPUTS(
				_combiner_vertex_color, _combiner_texture0,
				_combiner_vertex_color | k_combiner_inverted, _combiner_second_vertex_color | k_combiner_alpha);
			g_render_pixel_shader_definition.PSRGBOutputs[2] = COMBINER_PRODUCT_TO(_combiner_vertex_color) |
				COMBINER_SECOND_PRODUCT_TO(_combiner_second_vertex_color);
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
				PS_COMBINERINPUTS(_combiner_second_vertex_color, _combiner_product_ef, 0, _combiner_vertex_color);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(
				_combiner_temporary0, _combiner_temporary1, _combiner_vertex_color | k_combiner_alpha, 0);
		}
		else if (shading == _sprite_shading_opaque_two_textures || shading == _sprite_shading_blended_two_textures || shading == _sprite_shading_added_two_textures)
		{
			// Both textures times the color, twice or four times as bright if asked
			g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSCombinerCount = 2;
			g_render_pixel_shader_definition.PSRGBInputs[0] =
				PS_COMBINERINPUTS(_combiner_texture0, _combiner_texture1, 0, 0);
			g_render_pixel_shader_definition.PSAlphaInputs[0] =
				PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_alpha, _combiner_texture1 | k_combiner_alpha, 0, 0);
			g_render_pixel_shader_definition.PSRGBInputs[1] =
				PS_COMBINERINPUTS(_combiner_second_vertex_color, _combiner_temporary0, 0, 0);
			if (flags & k_sprite_quadruples_color_flag)
				g_render_pixel_shader_definition.PSRGBOutputs[1] =
					COMBINER_PRODUCT_TO(_combiner_temporary1) | k_combiner_result_quadrupled;
			else if (flags & k_sprite_doubles_color_flag)
				g_render_pixel_shader_definition.PSRGBOutputs[1] =
					COMBINER_PRODUCT_TO(_combiner_temporary1) | k_combiner_result_doubled;
			else
				g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_PRODUCT_TO(_combiner_temporary1);
			g_render_pixel_shader_definition.PSAlphaInputs[1] = PS_COMBINERINPUTS(
				_combiner_second_vertex_color | k_combiner_alpha, _combiner_temporary0 | k_combiner_alpha, 0, 0);
			if (flags & k_sprite_quadruples_alpha_flag)
				g_render_pixel_shader_definition.PSAlphaOutputs[1] =
					COMBINER_PRODUCT_TO(_combiner_temporary1) | k_combiner_result_quadrupled;
			else if (flags & k_sprite_doubles_alpha_flag)
				g_render_pixel_shader_definition.PSAlphaOutputs[1] =
					COMBINER_PRODUCT_TO(_combiner_temporary1) | k_combiner_result_doubled;
			else
				g_render_pixel_shader_definition.PSAlphaOutputs[1] = COMBINER_PRODUCT_TO(_combiner_temporary1);
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
				PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary1);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
				PS_COMBINERINPUTS(0, 0, _combiner_temporary1 | k_combiner_alpha, 0);
		}
		else if (shading == _sprite_shading_opaque_without_texture_color)
		{
			// The color alone, with its alpha times the texture's alpha
			g_render_pixel_shader_definition.PSCombinerCount = 1;
			g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
				_combiner_second_vertex_color | k_combiner_alpha, _combiner_texture0 | k_combiner_alpha, 0, 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
				PS_COMBINERINPUTS(0, 0, 0, _combiner_second_vertex_color);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
				PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
		}
		else
		{
			// The texture times the color
			g_render_pixel_shader_definition.PSCombinerCount = 1;
			g_render_pixel_shader_definition.PSRGBInputs[0] =
				PS_COMBINERINPUTS(_combiner_second_vertex_color, _combiner_texture0, 0, 0);
			g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
				_combiner_second_vertex_color | k_combiner_alpha, _combiner_texture0 | k_combiner_alpha, 0, 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
				PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
				PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
		}
		apply_pixel_shader_program(&g_render_pixel_shader_definition);
		break;
	}
}

byte g_sprite_render_state_dirty = true;

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Sets the default sprite states when marked dirty, including on the first call.
// @retail 0x4fe20
void sprite_set_default_states(void)
{
	if (g_sprite_render_state_dirty)
	{
		sprite_set_render_states(k_sprite_tests_depth_flag, _sprite_space_screen, _sprite_shading_added);
		g_render_state_cache[_render_state_alpha_test_enabled] = 0;
		/* Turns the alpha test off and clears the color sign of stage 0. The barrier is there to match the
		   original's code. */
		D3DDevice_SetRenderState_Simple(D3DSIMPLERENDERSTATEENCODE[D3DRS_ALPHATESTENABLE], 0);
		// The port's device can still be drawing from its own state tables while the game runs.
		// The port uses the device setter here. The console updates the tables directly.
		PORT_ONLY(D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);)
		CONSOLE_ONLY(D3D__DirtyFlags |= D3DDIRTYFLAG_TEXTURE_STATE_0;)
		CONSOLE_ONLY(_ReadWriteBarrier();)
		CONSOLE_ONLY(D3D__RenderState[D3DRS_ALPHATESTENABLE] = 0;)
		CONSOLE_ONLY(D3D__TextureState[0][D3DTSS_COLORSIGN] = 0;)
		D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
		g_render_state_cache[_render_state_alpha_blend_enabled] = 1;
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
		g_render_state_cache[_render_state_source_blend] = D3DBLEND_ONE;
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		g_render_state_cache[_render_state_destination_blend] = D3DBLEND_INVSRCALPHA;
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		g_render_state_cache[_render_state_blend_operation] = D3DBLENDOP_ADD;
		D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		// Zero shader alpha adds texture times vertex color times vertex alpha to RGB alone.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_vertex_color, _combiner_vertex_color | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_temporary0, 0, 0);
		D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
		g_sprite_render_state_dirty = false;
	}
}
#pragma function(_ReadWriteBarrier)

// Gets the target's size, or 0 by 0 if it has no memory or is pending release.
// render_target_get_size substitutes the screen size for the frame buffer and both depth textures.
PRIVATE __forceinline void texture_surface_dimensions(long index, long *width, long *height)
{
	if (g_render_targets[index].data && !g_render_targets[index].is_pending_release)
	{
		*width = g_render_targets[index].width;
		*height = g_render_targets[index].height;
	}
	else
	{
		*width = 0;
		*height = 0;
	}
}

// Binds an engine texture and reports its size to the shader, defaulting to 1 by 1.
// shader_load_textures handles lightmaps. A failed bitmap lookup can leave the stage unchanged.
// @retail 0x19530
void texture_stage_set_engine_source(s_shader_pass_state const *context, long stage, long source, long *width, long *height)
{
	long target_index;
again:
	*width = 1;
	*height = 1;
	switch (source)
	{
	case _engine_texture_globals_0c:
		texture_stage_bind_tag_bitmap(render_globals_get()->bitmap0c.tag_index, 0, stage, 0.0f);
		break;
	case _engine_texture_offscreen:
		texture_stage_bind_render_target(stage, _render_target_offscreen);
		break;
	case _engine_texture_offscreen_with_size:
		texture_stage_bind_render_target(stage, _render_target_offscreen);
		texture_surface_dimensions(_render_target_offscreen, width, height);
		break;
	case _engine_texture_cleared:
		g_texture_stage_storage.textures[_texture_stage_row_next_draw][stage] = NULL;
		break;
	case _engine_texture_main_target:
		texture_stage_bind_render_target(stage, g_render_main_target_index);
		render_target_get_size(g_render_main_target_index, width, height);
		break;
	case _engine_texture_depth:
		texture_stage_bind_render_target(stage, _render_target_depth_as_color);
		if (g_render_targets[_render_target_depth_as_color].data && !g_render_targets[_render_target_depth_as_color].is_pending_release)
		{
			*width = g_render_targets[_render_target_depth_as_color].width;
			*height = g_render_targets[_render_target_depth_as_color].height;
		}
		else
		{
			*width = k_screen_width;
			*height = k_screen_height;
		}
		break;
	case _engine_texture_spherical_light:
		texture_stage_bind_tag_bitmap(render_globals_get()->spherical_light_bitmap.tag_index, 0, stage, 0.0f);
		break;
	case _engine_texture_light:
		// Prefer the screen copy, then an idle light shader's target, then the light's bitmap.
		// A missing light or definition calls for the default flat bitmap if available.
		if (g_shader_input_state.light_kind && g_shader_input_state.light_projection_tag)
		{
			if (g_shader_input_state.light_projection_tag->flags & k_light_texture_is_screen_copy_flag)
			{
				source = _engine_texture_screen_copy;
				goto again;
			}
			if (g_shader_input_state.light_projection_tag->shader_index != NONE && !g_light_shader_rendering)
				texture_stage_bind_render_target(stage, _render_target_shader_texture);
			else
				texture_stage_bind_typed_bitmap(stage, _bitmap_type_flat, g_shader_input_state.light_projection_tag->bitmap_index,
					k_default_flat_bitmap_index, 0, 0.0f);
		}
		else
		{
			if (!g_light_bitmap_missing_seen)
				g_light_bitmap_missing_seen = true;
			long tag = render_globals_get()->default_bitmap.tag_index;
			if (tag != NONE)
			{
				s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, k_default_flat_bitmap_index);
				if (bitmap)
					texture_stage_bind_bitmap(stage, bitmap, 0.0f);
			}
		}
		break;
	case _engine_texture_light_bitmap:
		if (!g_shader_input_state.light_kind)
			texture_stage_bind_tag_bitmap(render_globals_get()->spherical_light_bitmap.tag_index, 0, stage, 0.0f);
		else
			texture_stage_bind_typed_bitmap(stage, _bitmap_type_flat, g_shader_input_state.light_projection_tag->bitmap_index,
				k_default_flat_bitmap_index, 0, 0.0f);
		break;
	case _engine_texture_shadow_map:
		texture_stage_bind_render_target(stage, _render_target_shadow_map);
		texture_surface_dimensions(_render_target_shadow_map, width, height);
		break;
	case _engine_texture_object_shadow_map:
		texture_stage_bind_render_target(stage, _render_target_object_shadow);
		texture_surface_dimensions(_render_target_object_shadow, width, height);
		break;
	case _engine_texture_depth_lookup_first:
		texture_stage_bind_tag_bitmap(render_globals_get()->depth_lookup_bitmap.tag_index, 0, stage, 0.0f);
		break;
	case _engine_texture_depth_lookup_second:
		texture_stage_bind_tag_bitmap(render_globals_get()->depth_lookup_bitmap.tag_index, 1, stage, 0.0f);
		break;
	case _engine_texture_interface_bitmap:
		// Report 1 by 1 unless the tag and bitmap index are valid.
		texture_stage_bind_tag_bitmap(g_interface_draw_inputs.bitmap_tag, g_interface_draw_inputs.bitmap_index, stage, 0.0f);
		if (g_interface_draw_inputs.bitmap_tag != NONE)
		{
			s_bitmap_tag *definition = g_tag_instances[g_interface_draw_inputs.bitmap_tag & k_tag_index_mask].bitmap;
			long clamped = PIN(g_interface_draw_inputs.bitmap_index, 0, definition->bitmap_count - 1);
			if (clamped == g_interface_draw_inputs.bitmap_index)
			{
				s_bitmap_element *bitmap = definition->bitmaps + g_interface_draw_inputs.bitmap_index;
				*width = bitmap->width;
				*height = bitmap->height;
			}
		}
		break;
	case _engine_texture_fog_sheets:
		texture_stage_bind_render_target(stage, _render_target_fog_sheets);
		texture_surface_dimensions(_render_target_fog_sheets, width, height);
		break;
	case _engine_texture_screen_copy:
		// Use the default bitmap if the frame is scaled or neither screen copy is available.
		if (!g_frame_storage.scaled)
		{
			target_index = render_target_get_screen_copy();
			if (target_index != NONE)
				goto set_target;
		}
		texture_stage_bind_tag_bitmap(render_globals_get()->default_bitmap.tag_index, 0, stage, 0.0f);
		break;
	case _engine_texture_sky_reflection:
		texture_stage_bind_render_target(stage, _render_target_sky_reflection);
		texture_surface_dimensions(_render_target_sky_reflection, width, height);
		break;
	case _engine_texture_water_refraction:
		texture_stage_bind_render_target(stage, _render_target_water_refraction);
		texture_surface_dimensions(_render_target_water_refraction, width, height);
		break;
	case _engine_texture_first_shader:
		texture_stage_bind_render_target(stage, _render_target_shader_texture);
		texture_surface_dimensions(_render_target_shader_texture, width, height);
		break;
	case _engine_texture_second_shader:
		texture_stage_bind_render_target(stage, _render_target_small_second);
		texture_surface_dimensions(_render_target_small_second, width, height);
		break;
	case _engine_texture_current_frame:
		texture_stage_bind_render_target(stage, _render_target_current_frame);
		texture_surface_dimensions(_render_target_current_frame, width, height);
		break;
	case _engine_texture_first_filter:
	case _engine_texture_second_filter:
		// A result outside the three filter targets selects the offscreen target as 1 by 1.
		target_index = g_screen_effect_filter_targets[source - _engine_texture_first_filter];
		if (target_index != _render_target_filter_first && target_index != _render_target_filter_second &&
			target_index != _render_target_filter_third)
		{
			texture_stage_bind_render_target(stage, _render_target_offscreen);
			break;
		}
	set_target:
		texture_stage_bind_render_target(stage, target_index);
		render_target_get_size(target_index, width, height);
		break;
	case _engine_texture_material_bitmap:
		{
			s_material_shader *definition = (s_material_shader *)g_tag_instances[context->part_material_tag & k_tag_index_mask].bytes;
			s_material_shader_data *parameters = definition->data;
			// Entry 8 holds the fifth pair's bitmap index. NONE selects the default material's index.
			long index = parameters->bitmap_index_table[8];
			if (index == NONE)
			{
				definition = (s_material_shader *)g_tag_instances[render_globals_get()->default_material.tag_index & k_tag_index_mask].bytes;
				parameters = definition->data;
				index = parameters->bitmap_index_table[8];
			}
			s_material_bitmap *bitmap = &parameters->bitmaps[index];
			texture_stage_bind_tag_bitmap(bitmap->bitmap_tag_index, bitmap->bitmap_index, stage, 0.0f);
			break;
		}
	case _engine_texture_crosshair:
		// Outside first person, report 4 by 4 and use the first default bitmap if available.
		if (g_first_person_rendering)
		{
			texture_stage_bind_render_target(stage, _render_target_small_first);
			texture_surface_dimensions(_render_target_small_first, width, height);
		}
		else
		{
			long tag = render_globals_get()->default_bitmap.tag_index;
			if (tag != NONE)
			{
				s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, 0);
				if (bitmap)
					texture_stage_bind_bitmap(stage, bitmap, 0.0f);
			}
			*width = 4;
			*height = 4;
		}
		break;
	default: __assume(0);
	}
}

// Sets up the texture stages that a shader pass requests.
// Material textures and usable lightmaps set bits in texture_stage_mask for shader_state_bind_textures.
// Other engine textures bind here. A missing source clears the stage's bitmap tag.
// An unusable lightmap gets the default tag. A linear image's size update changes only the
// material record because the stage already has its copy.
// Every field is addressed from the state at each use to match the original's code.
// @retail 0x18a90
void shader_load_textures(s_shader_pass_state *state, word const *range)
{
	s_shader_texture_binding *binding = TABLE_ENTRY(s_shader_texture_binding, state->pass_definition->texture_bindings, SHADER_RANGE_FIRST(*range));
	for (long i = 0; i < SHADER_RANGE_COUNT(*range); i++)
	{
		if (binding->texture != k_shader_binding_no_texture)
		{
			memcpy(SHADER_STATE_SLOT(state, binding->stage), SHADER_STATE_TEXTURE_SLOT(state, (signed char)binding->texture), sizeof(s_shader_texture_slot));
			if (binding->flags & k_shader_binding_uses_size_flag)
			{
				if (SHADER_STATE_TEXTURE_FIELD(state, (signed char)binding->texture, long, bitmap_tag) != NONE)
				{
					s_bitmap_tag *definition = g_tag_instances[SHADER_STATE_TEXTURE_FIELD(state, (signed char)binding->texture, long, bitmap_tag) & k_tag_index_mask].bitmap;
					if ((real)definition->bitmap_count > SHADER_STATE_TEXTURE_FIELD(state, (signed char)binding->texture, real, frame))
					{
						s_bitmap_element *bitmap = definition->bitmaps + floor_to_long_inline(SHADER_STATE_TEXTURE_FIELD(state, (signed char)binding->texture, real, frame));
						if (bitmap->low_flags & k_bitmap_linear_flag)
						{
							SHADER_STATE_TEXTURE_FIELD(state, (signed char)binding->texture, long, width) = bitmap->width;
							SHADER_STATE_TEXTURE_FIELD(state, (signed char)binding->texture, long, height) = bitmap->height;
						}
					}
				}
			}
			state->texture_stage_mask |= 1 << binding->stage;
		}
		else if (binding->engine_texture)
		{
			// Most engine textures bind here. The lightmap goes through the stage mask below.
			if (binding->engine_texture != _engine_texture_lightmap)
			{
				SHADER_STATE_SLOT_FIELD(state, binding->stage, long, bitmap_tag) = NONE;
				texture_stage_set_engine_source(state, (short)binding->stage, (signed char)binding->engine_texture,
					&SHADER_STATE_SLOT_FIELD(state, binding->stage, long, width), &SHADER_STATE_SLOT_FIELD(state, binding->stage, long, height));
			}
			else
			{
				// The lightmap counts only if it was made for the current section of the level.
				bool available = false;
				if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
				{
					s_level_lightmap *first = g_level_baked_lighting->lighting;
					if (first->bitmap_tag_index != NONE && first->checksum == g_loaded_level_section->checksum)
						available = true;
				}
				if (available && g_shader_input_state.bitmap_index != NONE)
				{
					s_level_lightmap *location = g_level_baked_lighting->lighting;
					if (SHADER_STATE_SLOT_FIELD(state, binding->stage, long, bitmap_tag) != location->bitmap_tag_index
						|| SHADER_STATE_SLOT_FIELD(state, binding->stage, real, frame) != (real)g_shader_input_state.bitmap_index)
					{
						s_bitmap_tag *definition = g_tag_instances[location->bitmap_tag_index & k_tag_index_mask].bitmap;
						s_bitmap_element *bitmap = &definition->bitmaps[g_shader_input_state.bitmap_index];
						SHADER_STATE_SLOT_FIELD(state, binding->stage, real, detail_level) = k_shader_texture_unbound_level;
						SHADER_STATE_SLOT_FIELD(state, binding->stage, long, bitmap_tag) = location->bitmap_tag_index;
						SHADER_STATE_SLOT_FIELD(state, binding->stage, real, frame) = (real)g_shader_input_state.bitmap_index;
						short width = bitmap->width;
						short height = bitmap->height;
						long maximum = width > height ? width : height;
						SHADER_STATE_SLOT_FIELD(state, binding->stage, real, detail_bias) = (real)log((double)maximum) * k_natural_log_of_two;
					}
					state->texture_stage_mask |= 1 << binding->stage;
				}
				else
					SHADER_STATE_SLOT_FIELD(state, binding->stage, long, bitmap_tag) = render_globals_get()->default_bitmap.tag_index;
			}
		}
		else
			SHADER_STATE_SLOT_FIELD(state, binding->stage, long, bitmap_tag) = NONE;
		++binding;
	}
}

// Applies one shader pass, resetting dirty shader state and restoring device defaults first.
// A shader tag supplies four lighting settings. NONE or another tag type clears them.
// shader_pass_apply still needs a valid tag to look up the material.
// @retail 0x1bbf0
void shader_pass_set(long tag, long group, long stage, long pass_index, long variant, real scale)
{
	if (g_render_shader_state_dirty)
	{
		shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
		D3DDevice_SetRenderState(D3DRS_LOGICOP, 0);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
		D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_SAMPLEALPHA, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CW);
		D3DDevice_SetRenderState(D3DRS_FRONTFACE, D3DCULL_CW);
		D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);
		D3DDevice_SetTextureStageState(1, D3DTSS_COLORSIGN, 0);
		D3DDevice_SetTextureStageState(2, D3DTSS_COLORSIGN, 0);
		D3DDevice_SetTextureStageState(3, D3DTSS_COLORSIGN, 0);
		g_texture_stage_storage.textures[_texture_stage_row_next_draw][0] = NULL;
		g_texture_stage_storage.textures[_texture_stage_row_next_draw][1] = NULL;
		g_texture_stage_storage.textures[_texture_stage_row_next_draw][2] = NULL;
		g_texture_stage_storage.textures[_texture_stage_row_next_draw][3] = NULL;
		g_render_shader_state_dirty = false;
	}
	if (tag != NONE && g_tag_instances[(short)tag].group_tag == _tag_code_shader)
	{
		s_material_shader *definition = (s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes;
		g_shader_input_state.secondary_color_mode = definition->secondary_color_mode;
		g_shader_input_state.shader_switch_5 = definition->shader_switch_5;
		g_shader_input_state.primary_light_scale = definition->primary_light_scale;
		g_shader_input_state.ambient_light_boost = definition->ambient_light_boost;
	}
	else
	{
		g_shader_input_state.secondary_color_mode = 0;
		g_shader_input_state.shader_switch_5 = 0;
		g_shader_input_state.primary_light_scale = 0.0f;
		g_shader_input_state.ambient_light_boost = 0.0f;
	}
	shader_pass_apply((s_shader_pass_state *)g_shader_input_state.data, tag, group, stage, pass_index, variant, scale);
}

// What shader_draw_to_target looks up on its way to a pass. The values are fields of one struct to match the
// original's code.
struct s_shader_pass_lookup
{
	s_material_shader *definition;
	s_material_shader_template *shader;
	long pass;
	s_shader_pass_entry *pass_entry;
	s_shader_pass_tag *pass_tag;
	s_shader_pass_contents *pass_definition;
	s_shader_pass_variant *record;
	long program;
};

// Sets up the requested pass or all passes for NONE, skipping variants without a vertex program.
// Returns true if it sets up any pass in the first detail group, even without target levels.
// With fill_levels set, each pass fills every level. Otherwise it only selects the target.
// @retail 0x16610
bool __stdcall shader_draw_to_target(long tag, long stage, long wanted_pass, long variant,
	long target, bool fill_levels)
{
	bool result = false;
	if (tag != NONE)
	{
		s_shader_pass_lookup lookup;
		lookup.definition = (s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes;
		lookup.shader = (s_material_shader_template *)g_tag_instances[lookup.definition->template_index & k_tag_index_mask].bytes;
		s_shader_pass_tables *tables = lookup.shader->tables;
		// Clamping index 0 to the last entry gives -1 for an empty table, so the lookup is skipped.
		long entry_index = 0;
		if (entry_index > tables->group_count - 1)
			entry_index = tables->group_count - 1;
		if (entry_index == 0)
		{
			s_shader_stage_group *detail_group = tables->groups;
			if (detail_group->stage_mask & (1 << stage))
			{
				word *pass_range = tables->stage_ranges + SHADER_RANGE_FIRST(detail_group->stage_range) + stage;
				for (lookup.pass = 0; lookup.pass < SHADER_RANGE_COUNT(*pass_range); ++lookup.pass)
				{
					if (wanted_pass == NONE || wanted_pass == lookup.pass)
					{
						lookup.pass_entry = TABLE_ENTRY(s_shader_pass_entry, tables->passes, SHADER_RANGE_FIRST(*pass_range) + lookup.pass);
						lookup.pass_tag = (s_shader_pass_tag *)g_tag_instances[lookup.pass_entry->pass_tag & k_tag_index_mask].bytes;
						lookup.pass_definition = lookup.pass_tag->definition;
						lookup.record = TABLE_ENTRY(s_shader_pass_variant, lookup.pass_definition->variants, variant);
						if (lookup.record->vertex_shader_tag != NONE)
						{
							g_render_shader_state_dirty = true;
							shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
							// The scale of zero gives the pass its default inverse scale (shader_pass_apply).
							shader_pass_set(tag, 0, stage, lookup.pass, variant, 0.0f);
							lookup.program = lookup.record->vertex_shader_tag;
							vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, lookup.program, 0);
							vertex_shader_apply(g_shader_cache.binding_cache);
							texture_stages_apply();
							g_render_state_cache[_render_state_cull_mode] = _cull_mode_none;
							D3DDevice_SetRenderState(D3DRS_CULLMODE, _cull_mode_none);
							if (fill_levels)
								render_target_fill_levels(target);
							else
								surface_select_with_viewport((short)target, 0, false);
							result = true;
						}
					}
				}
			}
		}
	}
	return result;
}

extern long g_render_mode_target;

// Runs up to two shaders that supply textures to the material for this stage.
// The first fills its target. The second has no target levels to fill.
// A transparent pass can request a copy of the camera rectangle in the fog sheets target.
// @retail 0x1c0d0
void shader_update_render_textures(long tag, long stage)
{
	if (tag != NONE)
	{
		s_material_shader *definition = (s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes;
		if (definition->template_index != NONE)
		{
			s_material_shader_template *shader = (s_material_shader_template *)g_tag_instances[definition->template_index & k_tag_index_mask].bytes;
			bool changed = false;
			if ((shader->flags & k_material_template_reads_screen_flag) && stage == _render_mode_transparent)
			{
				render_target_copy_screen(NONE, true);
				changed = true;
			}
			long first = shader->first_shader;
			if (first != NONE && render_mode_from_shader_setting(shader->first_mode) == stage)
			{
				shader_draw_to_target(first, stage, NONE, 0, _render_target_shader_texture, true);
				changed = true;
			}
			long second = shader->second_shader;
			if (second != NONE && render_mode_from_shader_setting(shader->second_mode) == stage)
			{
				// This surface lives in g_surface_resource_pairs. The fill finds zero levels, as in the original.
				shader_draw_to_target(second, stage, NONE, 0, _render_target_small_second, true);
				changed = true;
			}
			if (changed)
			{
				if (g_render_mode_target != NONE)
					surface_select_with_viewport((short)g_render_mode_target, 0, true);
				else
					surface_select_with_viewport((short)g_render_main_target_index, 0, true);
				g_render_shader_state_dirty = true;
				shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
			}
		}
	}
}

#define k_visible_part_shadow_offset 550.0f
#define k_visible_part_shadow_slope 2.0f

// Applies the shader pass at the part's screen scale.
// screen_size_weight holds a quarter of the projected diameter in pixels, rounded down and capped at 255.
// Shadow casters get a depth offset to keep a lit surface from shadowing itself.
// part_range is the s_geometry_part_range.
// @retail 0x4d9c0
void visible_part_apply_shader(byte const *part_range, long stage, byte screen_size_weight, short entry_index,
	long shader_tag, long group, long pass, long variant)
{
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[entry_index];
	real scale = screen_size_weight * ((s_geometry_part_range const *)part_range)->detail_size_scale *
		g_render_detail_scale * k_pixels_per_screen_size_weight;
	if (stage == _render_mode_shadow_casters)
	{
		g_render_state_cache[_render_state_solid_offset_enabled] = 1;
		D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
		// Render states take the bits of a real.
		real offset = k_visible_part_shadow_offset;
		g_render_state_cache[_render_state_polygon_offset] = *(dword *)&offset;
		D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, *(dword *)&offset);
		real slope = k_visible_part_shadow_slope;
		g_render_state_cache[_render_state_polygon_offset_slope] = *(dword *)&slope;
		D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, *(dword *)&slope);
	}
	shader_inputs_set_context(VISIBLE_ENTRY_OBJECT(entry));
	shader_pass_set(shader_tag, group, stage, pass, variant, scale);
}

extern real g_screen_effect_primary_weight, g_screen_effect_secondary_weight;
real g_screen_effect_third_weight, g_screen_effect_fourth_weight;
/* Set once a blur's targets, cut to the pixel limit, have a side below 64 pixels and become 64 by 64. The other side
   can shrink by this. Only the check before setting the flag reads it. */
byte g_screen_effect_blur_size_raised;

/* A vertex of the grid that screen_effect_draw draws. x and y are the place on the screen, z and w the
   texture coordinates. */
struct s_filter_vector
{
	union
	{
		struct { real x, y; };
		point2f position;
	};
	real z, w;
};
CHECK_SIZE(s_filter_vector, 0x10);
CHECK_OFFSET(s_filter_vector, z, 8);

// Grid vertices store screen x and y followed by texture coordinates z and w.
// Indexing from the first real keeps the original code in screen_effect_draw.
#define FILTER_COMPONENT(vertex, field) (vertex)[(long)offsetof(s_filter_vector, field) / (long)sizeof(real)]

s_filter_vector const *g_real_math_zero_vector4d = (s_filter_vector const *)g_real_math_zero_components;
void render_target_set_size(long index, dword width, dword height);

/* Each stage adds offsets to its texture coordinates. The flag then scales the first two by the far distance. */
struct s_filter_coordinates
{
	word flags[k_texture_stage_count];
	s_filter_vector offsets[k_texture_stage_count];
};
enum { k_filter_coordinates_scale_with_far_distance_flag = 1 };

/* Each filter's working targets have at least 64 pixels per side and at most 76,800 pixels. */
enum
{
	k_screen_filter_minimum_size = 64,
	k_screen_filter_pixel_limit = 76800,
};

/* Read the variant index by offset to match the original's code. NONE skips the pass. */
#define SCREEN_EFFECT_VARIANT(pass, field) (((signed char const *)(pass))[offsetof(s_screen_effect_pass, field)])

// Draws a screen effect. Each usable pass draws the grid in strips with its shader, then applies the blurs
// whose required weights are nonzero.
// Saves all four weights even without a tag. The first two weights select the shader variant.
// The while loops match the original's code.
// @retail 0x2d140
void screen_effect_draw(long tag, real const *weights, long columns, long rows, s_filter_vector const *grid)
{
	memcpy(&g_screen_effect_primary_weight, &weights[0], sizeof(real));
	memcpy(&g_screen_effect_secondary_weight, &weights[1], sizeof(real));
	memcpy(&g_screen_effect_third_weight, &weights[2], sizeof(real));
	memcpy(&g_screen_effect_fourth_weight, &weights[3], sizeof(real));
	if (tag == NONE)
		return;
	// Only a view with an area, in the frame buffer, has screen effects.
	bool visible = g_render_view_storage.camera.left < g_render_view_storage.camera.right && g_render_view_storage.camera.top < g_render_view_storage.camera.bottom;
	if (!visible || g_render_main_target_index)
		return;
	s_screen_effect_definition_view const *definition = (s_screen_effect_definition_view const *)g_tag_instances[tag & k_tag_index_mask].bytes;
	long width = g_render_view_storage.camera.right - g_render_view_storage.camera.left, height = g_render_view_storage.camera.bottom - g_render_view_storage.camera.top;
	// Count transparent passes in the shader's first detail group.
	long material = definition->material_tag;
	s_tag_instance const *instance = &g_tag_instances[(short)material];
	dword group = instance->group_tag;
	long const *template_index;
	if (group == _tag_code_particle_model || group == _tag_code_particle)
		template_index = particle_get_tag_interface(material)->shader_reference();
	else
	{
		s_material_shader const *shader_definition = (s_material_shader const *)g_tag_instances[material & k_tag_index_mask].bytes;
		template_index = &shader_definition->data->template_index;
	}
	s_material_shader_template const *shader = (s_material_shader_template const *)g_tag_instances[*template_index & k_tag_index_mask].bytes;
	s_shader_pass_tables const *tables = shader->tables;
	s_shader_stage_group const *detail_group = tables->groups;
	word range = *(tables->stage_ranges + SHADER_RANGE_FIRST(detail_group->stage_range) + _render_mode_transparent);
	long pass_count = SHADER_RANGE_COUNT(range);
	// Save the target sizes before the passes resize them. The second filter's size is restored to the first.
	long width0, height0, width1, height1, width2, height2, width3, height3;
	texture_surface_dimensions(_render_target_offscreen, &width0, &height0);
	texture_surface_dimensions(_render_target_filter_first, &width1, &height1);
	texture_surface_dimensions(_render_target_filter_second, &width2, &height2);
	texture_surface_dimensions(_render_target_filter_third, &width3, &height3);
	box2f viewport;
	viewport.x0 = (real)g_render_view_storage.camera.left;
	viewport.y0 = (real)g_render_view_storage.camera.top;
	viewport.x1 = (real)g_render_view_storage.camera.right;
	viewport.y1 = (real)g_render_view_storage.camera.bottom;
	for (long record_index = 0; record_index < definition->pass_count; ++record_index)
	{
		// The shader's pass and variant
		s_screen_effect_pass const *record = TABLE_ENTRY(s_screen_effect_pass const, definition->passes, record_index);
		short pass_word = record->pass_index;
		long pass = record_index;
		if (pass_word != NONE)
			pass = pass_word;
		long variant;
		if (weights[0] == 0.0f)
		{
			if (weights[1] == 0.0f)
				variant = SCREEN_EFFECT_VARIANT(record, variant_without_weights);
			else
				variant = SCREEN_EFFECT_VARIANT(record, variant_with_second);
		}
		else if (weights[1] == 0.0f)
			variant = SCREEN_EFFECT_VARIANT(record, variant_with_first);
		else
			variant = SCREEN_EFFECT_VARIANT(record, variant_with_both);
		bool valid = PIN(pass, 0, pass_count - 1) == pass && variant != NONE;
		if (!valid)
			continue;
		long target;
		word resolution = record->resolution;
		switch (resolution)
		{
		case _screen_effect_in_frame_buffer:
			target = _render_target_frame_buffer;
			break;
		case _screen_effect_full_size:
			target = _render_target_offscreen;
			render_target_set_size(target, width, height);
			break;
		case _screen_effect_half_size:
			target = _render_target_offscreen;
			render_target_set_size(target, width / 2, height / 2);
			break;
		case _screen_effect_quarter_size:
			target = _render_target_offscreen;
			render_target_set_size(target, width / 4, height / 4);
			break;
		default: __assume(0);
		}
		if (!shader_draw_to_target(definition->material_tag, _render_mode_transparent, pass, variant, target, false))
			continue;
		// Draw one triangle strip between each pair of adjacent rows.
		s_filter_coordinates const *coordinates = NULL;
		long coordinates_count = record->coordinate_count;
		if (coordinates_count > 0)
			coordinates = record->coordinates;
		long row = 0;
		while (row < rows - 1)
		{
			D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
			long column = 0;
			while (column < columns)
			{
				long side = 0;
				while (side <= 1)
				{
					// An s_filter_vector, read by index through a real pointer to match the original's code: x and y
					// are the place on the screen, z and w the texture coordinates.
					real const *vertex = &grid[(row + side) * columns + column].x;
					// Attributes 1 through 4 carry texture coordinates for stages 0 through 3.
					long attribute = 0;
					while (attribute < k_texture_stage_count)
					{
						real value[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
						switch (record->coordinate_modes[attribute])
						{
						case _screen_effect_coordinates_of_grid:
							value[0] = FILTER_COMPONENT(vertex, z);
							value[1] = FILTER_COMPONENT(vertex, w);
							break;
						case _screen_effect_coordinates_of_view:
							value[0] = (FILTER_COMPONENT(vertex, x) - viewport.x0) / (viewport.x1 - viewport.x0);
							value[1] = (FILTER_COMPONENT(vertex, y) - viewport.y0) / (viewport.y1 - viewport.y0);
							break;
						case _screen_effect_coordinates_view_pixels:
							value[0] = FILTER_COMPONENT(vertex, x) - viewport.x0;
							value[1] = FILTER_COMPONENT(vertex, y) - viewport.y0;
							break;
						case _screen_effect_coordinates_screen_pixels:
							value[0] = FILTER_COMPONENT(vertex, x);
							value[1] = FILTER_COMPONENT(vertex, y);
							break;
						case _screen_effect_coordinates_zero:
							memcpy(value, g_real_math_zero_vector4d, sizeof(value));
							break;
						default: __assume(0);
						}
						if (coordinates)
						{
							s_filter_vector const *offset = &coordinates->offsets[attribute];

							value[0] += offset->x;
							value[1] += offset->y;
							value[2] += offset->z;
							value[3] += offset->w;
							if (coordinates->flags[attribute] & k_filter_coordinates_scale_with_far_distance_flag)
							{
								value[0] *= g_render_view_storage.camera.far_distance;
								value[1] *= g_render_view_storage.camera.far_distance;
							}
						}
						D3DDevice_SetVertexData4f(attribute + 1, value[0], value[1], value[2], value[3]);
						++attribute;
					}
					// The place in the target
					point2f point;
					switch (record->resolution)
					{
					case _screen_effect_in_frame_buffer:
						point = ((s_filter_vector const *)vertex)->position;
						break;
					case _screen_effect_full_size:
						point.x = FILTER_COMPONENT(vertex, x) - viewport.x0;
						point.y = FILTER_COMPONENT(vertex, y) - viewport.y0;
						break;
					case _screen_effect_half_size:
						point.x = (FILTER_COMPONENT(vertex, x) - viewport.x0) * 0.5f;
						point.y = (FILTER_COMPONENT(vertex, y) - viewport.y0) * 0.5f;
						break;
					case _screen_effect_quarter_size:
						point.x = (FILTER_COMPONENT(vertex, x) - viewport.x0) * 0.25f;
						point.y = (FILTER_COMPONENT(vertex, y) - viewport.y0) * 0.25f;
						break;
					default: __assume(0);
					}
					D3DDevice_SetVertexData4f(D3DVSDE_POSITION, point.x, point.y, k_maximum_depth, k_maximum_depth);
					++side;
				}
				++column;
			}
			D3DDevice_End();
			++row;
		}
		// Each filter blurs this pass's image for later passes, keeping the original if a required weight or the pass
		// count is zero.
		for (long filter = 0; filter < record->filter_count; ++filter)
		{
			s_screen_effect_filter const *entry = TABLE_ENTRY(s_screen_effect_filter const, record->filters, filter);
			long result = target;
			long output, alternate;
			if (filter == 0)
			{
				output = _render_target_filter_first;
				alternate = _render_target_filter_second;
			}
			else
			{
				output = _render_target_filter_third;
				alternate = g_screen_effect_filter_targets[0] == _render_target_filter_first ? _render_target_filter_second : _render_target_filter_first;
			}
			if (!(entry->flags & k_screen_effect_filter_needs_first_weight_flag) || weights[0] != 0.0f)
			{
				if (!(entry->flags & k_screen_effect_filter_needs_second_weight_flag) || weights[1] != 0.0f)
				{
					// Fit both targets to the pixel limit. If either side then falls short, use 64 by 64.
					long target_width = 0, target_height = 0;
					render_target_get_size(target, &target_width, &target_height);
					long scaled_width = (long)(entry->target_scale * (real)target_width > (real)k_screen_filter_minimum_size ?
						entry->target_scale * (real)target_width : (real)k_screen_filter_minimum_size);
					long scaled_height = (long)(entry->target_scale * (real)target_height > (real)k_screen_filter_minimum_size ?
						entry->target_scale * (real)target_height : (real)k_screen_filter_minimum_size);
					if (scaled_width * scaled_height > k_screen_filter_pixel_limit)
					{
						real scale = sqrtf((real)k_screen_filter_pixel_limit / (target_width * target_height));
						scaled_width = (long)((real)target_width * scale);
						scaled_height = (long)((real)target_height * scale);
						if (scaled_width < k_screen_filter_minimum_size || scaled_height < k_screen_filter_minimum_size)
						{
							if (!g_screen_effect_blur_size_raised)
								g_screen_effect_blur_size_raised = true;
							scaled_width = k_screen_filter_minimum_size;
							scaled_height = k_screen_filter_minimum_size;
						}
					}
					render_target_set_size(output, scaled_width, scaled_height);
					render_target_set_size(alternate, scaled_width, scaled_height);
					// Both blurs set up their shader, cover the camera rectangle and leave the image in their last target
					// (output NONE). The zeros give bright samples no extra weight and leave mean alpha unboosted.
					if (entry->flags & k_screen_effect_filter_is_radial_flag)
						result = render_filter_radial_blur((long)entry->passes, target,
							entry->radius, entry->radial_low,
							entry->radial_high, output, alternate,
							NONE, true, false, 0.0f);
					else result = render_filter_blur(target, entry->passes,
						entry->distortion, entry->falloff,
						output, alternate, NONE, true, false, 0.0f, 0.0f);
				}
			}
			g_screen_effect_filter_targets[filter] = result;
		}
	}
	// The original writes the second filter target's saved size to the first, overwriting the size just restored
	// there and leaving the second unchanged.
	render_target_set_size(_render_target_offscreen, width0, height0);
	render_target_set_size(_render_target_filter_first, width1, height1);
	render_target_set_size(_render_target_filter_first, width2, height2);
	render_target_set_size(_render_target_filter_third, width3, height3);
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	memset(g_screen_effect_filter_targets, NONE, sizeof(g_screen_effect_filter_targets));
}

#undef FILTER_COMPONENT

// What material_pass_select looks up on its way to a pass. The values are fields of one struct to match the
// original's code.
struct s_shader_variant_lookup
{
	s_tag_instance const *instance;
	long const *template_index;
	s_material_shader_template *definition;
	s_shader_pass_tables *tables;
	s_shader_stage_group *entry;
	s_shader_pass_entry *pass;
	word *range;
	s_shader_pass_tag *pass_tag;
	s_shader_pass_contents *pass_definition;
	s_shader_pass_variant *record;
	long program;
};

#define k_material_pass_texture_detail_scale 640.0f

// Applies one pass of a material and loads its vertex program.
// The pass uses a fixed texture detail scale of 640.
// Supply a valid tag. NONE selects the default material for the pass, but the vertex program lookup still uses tag.
// @retail 0x4b2d0
void material_pass_select(long tag, long group, long variant, long stage, long pass_index)
{
	long selected = tag == NONE ? render_globals_get()->default_material.tag_index : tag;
	s_shader_variant_lookup lookup;
	lookup.instance = &g_tag_instances[(short)tag];
	dword shader_tag_kind = lookup.instance->group_tag;
	if (shader_tag_kind == _tag_code_particle_model || shader_tag_kind == _tag_code_particle)
		lookup.template_index = particle_get_tag_interface(tag)->shader_reference();
	else
		lookup.template_index = &((s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes)->data->template_index;
	lookup.definition = (s_material_shader_template *)g_tag_instances[*lookup.template_index & k_tag_index_mask].bytes;
	lookup.tables = lookup.definition->tables;
	lookup.entry = TABLE_ENTRY(s_shader_stage_group, lookup.tables->groups, group);
	lookup.range = lookup.tables->stage_ranges + (SHADER_RANGE_FIRST(lookup.entry->stage_range) + stage);
	lookup.pass = TABLE_ENTRY(s_shader_pass_entry, lookup.tables->passes, SHADER_RANGE_FIRST(*lookup.range) + pass_index);
	lookup.pass_tag = (s_shader_pass_tag *)g_tag_instances[lookup.pass->pass_tag & k_tag_index_mask].bytes;
	lookup.pass_definition = lookup.pass_tag->definition;
	lookup.record = TABLE_ENTRY(s_shader_pass_variant, lookup.pass_definition->variants, variant);
	lookup.program = lookup.record->vertex_shader_tag;
	shader_pass_set(selected, group, stage, pass_index, variant, k_material_pass_texture_detail_scale);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, lookup.program, 0);
}

#include "geometry_cache.h"
/* Which sizes were set by the first call, for the quads and for the flat shapes */
enum
{
	k_large_sizes_are_set_flag = 1,
	k_small_sizes_are_set_flag = 2,
};
dword g_placement_quads_sizes_initialized, g_placement_flat_shapes_sizes_initialized;
/* The first batch of quads and the first of flat shapes fill in a small and a large range of sizes. Nothing reads them.
   g_placement_flat_shape_middle_size and g_placement_flat_shape_largest_size belong to the large range. */
real g_placement_quad_small_minimum_size, g_placement_quad_small_middle_size, g_placement_quad_small_maximum_size;
real g_placement_quad_large_minimum_size, g_placement_quad_large_middle_size, g_placement_quad_large_maximum_size;
real g_placement_flat_small_minimum_size, g_placement_flat_small_middle_size, g_placement_flat_small_maximum_size;
real g_placement_flat_large_minimum_size, g_placement_flat_shape_middle_size, g_placement_flat_shape_largest_size;
t_placement_distance_table g_placement_fade_scale_table, g_placement_fade_bias_table;

inline vector3f *vector3f_normalize_in_place(vector3f *vector);
real g_placement_full_turn_radians = g_real_math_two_pi;

/* What a geometry page holds: the instances of placed models, the vertices of flat shapes and those of quads. */
struct s_placement_block_contents
{
	long instance_count;
	s_placement_instance const *instances;
	byte unknown08[0x18 - 8];
	s_stream_description flat_stream;
	byte unknown2c[0x58 - 0x2c];
	s_stream_description quad_stream;
};

CHECK_OFFSET(s_placement_block_contents, flat_stream, 0x18);
CHECK_OFFSET(s_placement_block_contents, quad_stream, 0x58);

/* The vertex attributes that placement_draw_models sets once for a whole model. The model's stream supplies the others. */
enum
{
	k_placement_attribute_direction_and_opacity = 11,
	k_placement_attribute_transform = 12,  /* three rows: x, y and z of the axes, scaled by the size, and of the position */
	k_placement_attribute_color = 15,
};

struct s_placement_definition_lookup
{
	s_tag_reference const *entry;
	s_placement_definition *definition;
};

// Draws placed models one by one. Each placement gives the position, rotation, size and color. Distance
// determines the fade. The repeated lookups are there to match the original's code.
// @retail 0x4e260
void __stdcall placement_draw_models(long tag, long context, long group, long stage,
	long pass, dword handle, byte *sort_record)
{
	shader_inputs_set_context(0);
	g_shader_input_state.bitmap_index = NONE;
	if ((stage == _render_mode_offscreen || stage == _render_mode_after_lights || stage == _render_mode_transparent) && !(fabs(g_stipple_opacity - 1.0f) < k_stipple_opacity_tolerance))
	{
		D3DDevice_SetStipple(stipple_pattern_for_opacity(1.0f));
		g_stipple_opacity = 1.0f;
	}
	device_state_write_cached(D3DRS_TWOSIDEDLIGHTING, 1);
	shader_inputs_set_context(0);
	// The batch, the model that it repeats and the block with its placements
	s_placement_visible_cell *cell = &g_placement_visible_cells[PLACEMENT_HANDLE_CELL(handle)];
	s_placement_table_view const *table = g_loaded_level_section->placement_tables;
	s_tag_reference const *references = g_scenario->placement_definitions;
	s_placement_batch const *batch = table->batches + PLACEMENT_HANDLE_BATCH(handle);
	s_placement_definition_lookup model;
	model.entry = references + batch->tag_reference_index;
	model.definition = TAG_GET(s_placement_definition, model.entry->tag_index);
	s_placement_block *page = table->pages + batch->page;
	word const *indices = model.definition->indices;
	if (geometry_cache_block_acquire(&page->block, k_geometry_block_read_and_wait)
		&& geometry_cache_block_acquire(&model.definition->block, k_geometry_block_read_and_wait))
	{
		// What all placements of the batch share: the fade settings, the vertex program and stream, and the shader
		real fade_start = model.definition->fade_start;
		real fade_scale = model.definition->fade_scale;
		real constants[4] = {g_placement_fade_scale_table[PLACEMENT_HANDLE_DISTANCE_CLASS(handle)],
			g_placement_fade_bias_table[PLACEMENT_HANDLE_DISTANCE_CLASS(handle)], 0.0f, 1.0f};
		D3DDevice_SetVertexShaderConstantFast(_vertex_constant_placement_fade, constants, 1);
		// The low corner of the cell, which is 8 units wide
		point3f cell_origin;
		cell_origin.x = cell->center.x - k_placement_cell_half_width;
		cell_origin.y = cell->center.y - k_placement_cell_half_width;
		cell_origin.z = cell->center.z - k_placement_cell_half_width;
		s_sort_record const *binding = (s_sort_record const *)sort_record;
		vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, binding->pass->vertex_shader_tag, _vertex_shader_variant_mesh);
		s_stream_description const *stream = model.definition->streams;
		vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, stream->buffer,
			stream->stride, stream->offset, g_vertex_stream_descriptor_table[stream->format]);
		vertex_shader_apply(g_shader_cache.binding_cache);
		vertex_compression_set_constants(0, 0);
		shader_pass_set(tag, group, stage, pass, binding->material_variant, k_shader_scale_for_full_detail);
		for (long instance_index = 0; instance_index < batch->count; ++instance_index)
		{
			if (batch->first + instance_index < 0)
				continue;
			s_placement_block_contents const *geometry = page->geometry;
			if (batch->first + instance_index >= geometry->instance_count)
				continue;
			s_placement_instance const *instance = geometry->instances + (batch->first + instance_index);
			// The model of this placement
			dword packed = instance->packed;
			s_placement_group const *placement_group = model.definition->groups + PLACEMENT_GROUP(packed);
			s_placement_variant const *settings = placement_group->variants + PLACEMENT_VARIANT(packed);
			byte draw_index = settings->draw_index;
			if (draw_index >= model.definition->draw_count)
				continue;
			s_placement_index_range const *draw = model.definition->draws + draw_index;
			if (model.definition->draws[draw_index].count <= 0)
				continue;
			// Its place, size, fade and color
			vector3f decoded_direction;
			vector3f instance_direction = *placement_unpack_direction(&decoded_direction, instance->direction);
			point3f decoded_position;  // coordinates holds 10 bits for x, 10 for y and 12 for z.
			point3f position = *placement_unpack_position(instance->coordinates & k_placement_xy_mask,
				(instance->coordinates >> k_placement_y_shift) & k_placement_xy_mask,
				instance->coordinates >> k_placement_z_shift, &decoded_position);
			real fraction = PLACEMENT_SIZE(packed) * k_placement_four_bit_scale;
			real alpha = (instance->distance - fade_start) * fade_scale;
			color3f light, color;
			placement_get_instance_colors(settings, instance, &light, &color);
			light.red *= color.red;
			light.green *= color.green;
			light.blue *= color.blue;
			position.x += cell_origin.x;
			position.y += cell_origin.y;
			position.z += cell_origin.z;
			real size = (1.0f - fraction) * settings->size.lo + fraction * settings->size.hi;
			// Its axes, turned about the direction of the ground or about the vertical
			transform4x3f basis;
			if (settings->flags & k_placement_follows_ground_flag)
			{
				real sine = (real)sin(PLACEMENT_TURN(packed) * g_placement_full_turn_radians * k_placement_four_bit_scale);
				real cosine = (real)cos(PLACEMENT_TURN(packed) * g_placement_full_turn_radians * k_placement_four_bit_scale);
				vector3f decoded_ground_up;
				basis.up = *placement_unpack_up_vector(&decoded_ground_up, PLACEMENT_GROUND(packed));
				vector3f perpendicular, cross;
				vector3f_get_any_perpendicular(&basis.up, &perpendicular);
				cross3f(&basis.up, &perpendicular, &cross);
				vector3f_normalize_in_place(&basis.up);
				basis.forward.i = perpendicular.i * cosine + cross.i * sine;
				basis.forward.j = perpendicular.j * cosine + cross.j * sine;
				basis.forward.k = perpendicular.k * cosine + cross.k * sine;
				basis.left.i = cross.i * cosine - perpendicular.i * sine;
				basis.left.j = cross.j * cosine - perpendicular.j * sine;
				basis.left.k = cross.k * cosine - perpendicular.k * sine;
			}
			else
			{
				matrix4x3_from_euler_angles(PLACEMENT_TURN(packed) * g_placement_full_turn_radians *
					k_placement_four_bit_scale, 0.0f, 0.0f, &basis);
			}
			basis.position = position;
			// These attributes stay the same for every vertex of the model, until the next instance sets them.
			real clamped_alpha = PIN(alpha, 0.0f, 1.0f);
			D3DDevice::SetVertexData4f(k_placement_attribute_direction_and_opacity, instance_direction.i, instance_direction.j, instance_direction.k, clamped_alpha);
			D3DDevice::SetVertexData4f(k_placement_attribute_transform, basis.forward.i * size, basis.left.i * size, basis.up.i * size, basis.position.x);
			D3DDevice::SetVertexData4f(k_placement_attribute_transform + 1, basis.forward.j * size, basis.left.j * size, basis.up.j * size, basis.position.y);
			D3DDevice::SetVertexData4f(k_placement_attribute_transform + 2, basis.forward.k * size, basis.left.k * size, basis.up.k * size, basis.position.z);
			D3DDevice::SetVertexData4f(k_placement_attribute_color, light.red, light.green, light.blue, 1.0f);
			word count = draw->count;
			word first_index = draw->first;
			texture_stages_apply();
			D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, count, indices + first_index);
		}
	}
	device_state_write_cached(D3DRS_TWOSIDEDLIGHTING, 0);
}

// Draws a batch of placed quads with the vertex program of their type.
// @retail 0x4ede0
void __stdcall placement_draw_quads(long tag, long context, long group, long stage,
	long pass, dword handle, byte *sort_record)
{
	s_sort_record const *binding = (s_sort_record const *)sort_record;
	if (!(g_placement_quads_sizes_initialized & k_large_sizes_are_set_flag))
	{
		g_placement_quads_sizes_initialized |= k_large_sizes_are_set_flag;
		g_placement_quad_large_middle_size = 128.0f;
		g_placement_quad_large_minimum_size = 64.0f;
		g_placement_quad_large_maximum_size = 512.0f;
	}
	if (!(g_placement_quads_sizes_initialized & k_small_sizes_are_set_flag))
	{
		g_placement_quads_sizes_initialized |= k_small_sizes_are_set_flag;
		g_placement_quad_small_minimum_size = 16.0f;
		g_placement_quad_small_middle_size = 32.0f;
		g_placement_quad_small_maximum_size = 64.0f;
	}
	s_placement_table_view const *table = g_loaded_level_section->placement_tables;
	s_placement_batch const *batch = TABLE_ENTRY(s_placement_batch const, table->batches, PLACEMENT_HANDLE_BATCH(handle));
	s_placement_block *block = TABLE_ENTRY(s_placement_block, table->pages, batch->page);
	if (geometry_cache_block_acquire(&block->block, k_geometry_block_read_and_wait))
	{
		s_stream_description const *stream = &block->geometry->quad_stream;
		if (stream->buffer)
		{
			shader_inputs_set_context(0);
			vertex_compression_set_constants(0, 0);
			real constants[4];
			constants[0] = g_placement_fade_scale_table[PLACEMENT_HANDLE_DISTANCE_CLASS(handle)];
			constants[1] = g_placement_fade_bias_table[PLACEMENT_HANDLE_DISTANCE_CLASS(handle)];
			constants[2] = 0.0f;
			constants[3] = 1.0f;
			D3DDevice_SetVertexShaderConstantFast(_vertex_constant_placement_fade, constants, 1);
			vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache,
				binding->pass->vertex_shader_tag, binding->vertex_shader_variant);
			vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, stream->buffer,
				stream->stride, stream->offset, g_vertex_stream_descriptor_table[stream->format]);
			vertex_shader_apply(g_shader_cache.binding_cache);
			shader_pass_set(tag, group, stage, pass, binding->material_variant, k_shader_scale_for_full_detail);
			texture_stages_apply();
			D3DDevice_SetRenderState(D3DRS_ZBIAS, 1);
			D3DDevice_DrawVertices(D3DPT_QUADLIST, batch->first_vertex, batch->vertex_count);
			D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
		}
	}
}

// Draws a batch of placed quads of the type _placement_quads_second, just as placement_draw_quads does. The record that
// the queue filled in selects _vertex_shader_variant_second_quad in place of _vertex_shader_variant_quad.
// @retail 0x4efa0
void __stdcall placement_draw_second_quads(long tag, long context, long group, long stage,
	long pass, dword handle, byte *sort_record)
{
	placement_draw_quads(tag, context, group, stage, pass, handle, sort_record);
}

// Draws a batch of placed quads of the type _placement_quads_third, with vertex shader variant 0.
// In the original this function and placement_draw_second_quads share one address.
void __stdcall placement_draw_third_quads(long tag, long context, long group, long stage,
	long pass, dword handle, byte *sort_record)
{
	placement_draw_quads(tag, context, group, stage, pass, handle, sort_record);
}

// Draws a batch of placed quads or triangles just above the surface they lie on.
// @retail 0x4ebd0
void __stdcall placement_draw_flat_shapes(long tag, long context, long group, long stage,
	long pass, dword handle, byte *sort_record)
{
	s_sort_record const *binding = (s_sort_record const *)sort_record;
	// The first batch sets the small and large size ranges.
	if (!(g_placement_flat_shapes_sizes_initialized & k_large_sizes_are_set_flag))
	{
		g_placement_flat_shapes_sizes_initialized |= k_large_sizes_are_set_flag;
		g_placement_flat_shape_middle_size = 128.0f;
		g_placement_flat_large_minimum_size = 64.0f;
		g_placement_flat_shape_largest_size = 512.0f;
	}
	if (!(g_placement_flat_shapes_sizes_initialized & k_small_sizes_are_set_flag))
	{
		g_placement_flat_shapes_sizes_initialized |= k_small_sizes_are_set_flag;
		g_placement_flat_small_minimum_size = 16.0f;
		g_placement_flat_small_middle_size = 32.0f;
		g_placement_flat_small_maximum_size = 64.0f;
	}
	// The batch pairs a page of vertices with a shape group.
	s_placement_table_view const *table = placement_table_get();
	s_placement_batch const *batch = TABLE_ENTRY(s_placement_batch const, table->batches, PLACEMENT_HANDLE_BATCH(handle));
	s_placement_block *block = TABLE_ENTRY(s_placement_block, table->pages, batch->page);
	s_tag_reference const *entry = g_scenario->placement_definitions + batch->tag_reference_index;
	// The two C++ references to locals match the original's code.
	s_tag_reference const *const &reference = entry;
	s_placement_definition const *definition = (s_placement_definition const *)g_tag_instances[reference->tag_index & k_tag_index_mask].bytes;
	s_placement_definition const *const &definition_ref = definition;
	s_placement_group const *shape_group = TABLE_ENTRY(s_placement_group const, definition_ref->groups, batch->group_index);
	if (geometry_cache_block_acquire(&block->block, k_geometry_block_read_and_wait))
	{
		s_placement_block_contents const *geometry = block->geometry;
		if (geometry->flat_stream.buffer)
		{
			// The batch's distance class determines how the shapes fade.
			// Flat shapes use the first vertex shader variant, the one placement_flat_shapes_fill_record looked for.
			real constants[4];
			constants[0] = g_placement_fade_scale_table[PLACEMENT_HANDLE_DISTANCE_CLASS(handle)];
			constants[1] = g_placement_fade_bias_table[PLACEMENT_HANDLE_DISTANCE_CLASS(handle)];
			constants[2] = 0.0f;
			constants[3] = 1.0f;
			shader_inputs_set_context(0);
			D3DDevice_SetVertexShaderConstantFast(_vertex_constant_placement_fade, constants, 1);
			vertex_compression_set_constants(0, 0);
			vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache,
				binding->pass->vertex_shader_tag, 0);
			vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, geometry->flat_stream.buffer,
				geometry->flat_stream.stride, geometry->flat_stream.offset, g_vertex_stream_descriptor_table[geometry->flat_stream.format]);
			vertex_shader_apply(g_shader_cache.binding_cache);
			shader_pass_set(tag, group, stage, pass, binding->material_variant, k_shader_scale_for_full_detail);
			texture_stages_apply();
			// A depth bias keeps the shapes above the surface.
			D3DDevice_SetRenderState(D3DRS_ZBIAS, 1);
			if (shape_group->type == _placement_flat_quads)
				D3DDevice_DrawVertices(D3DPT_QUADLIST, batch->first_vertex, batch->vertex_count);
			else if (shape_group->type == _placement_flat_triangles)
				D3DDevice_DrawVertices(D3DPT_TRIANGLELIST, batch->first_vertex, batch->vertex_count);
			D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
		}
	}
}

byte g_interface_quad_unused_flag; /* set to false here, and never read */
__declspec(noinline) void immediate_primitive_end(void);

/* A flag of a stage, read by its offset to match the original's code */
#define INTERFACE_QUAD_STAGE_FLAG(request, stage) (((byte const *)(request))[offsetof(s_interface_quad_request, stage_flags) + (stage)])

// Sets the vertex program, constants and up to three bitmaps for screen quads.
// preserve skips the shader reset and usual render state and pixel shader setup.
// Even outside screen mode this interrupts immediate drawing. Resume with immediate_draw_resume.
// @retail 0x35b90
void __stdcall interface_quad_set_material(void *material)
{
	s_interface_quad_request *source = (s_interface_quad_request *)material;
	if (g_immediate_draw_active)
	{
		D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
		immediate_primitive_end();
		g_immediate_draw_active = false;
		g_immediate_draw_interrupted = true;
	}
	else
		g_immediate_draw_interrupted = false;
	if (!source->preserve)
	{
		g_render_shader_state_dirty = true;
		shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	}
	g_interface_quad_unused_flag = false;
	if (g_frame_storage.mode != _view_mode_screen)
		return;
	if (!source->preserve)
	{
		device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_ZENABLE, 0);
		device_state_write_cached(D3DRS_ZBIAS, 0);
		device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
		render_state_set_blend_mode(source->blend_mode);
	}
	short width = (short)(g_frame_storage.right - g_frame_storage.left);
	short height = (short)(g_frame_storage.bottom - g_frame_storage.top);
	real *offset = source->offset;
	real x = offset ? offset[0] * 2.0f / width : 0.0f;
	real y = offset ? offset[1] * -2.0f / height : 0.0f;
	real inverse_x = 1.0f / width;
	// From pixels to the view, moved by the offset, and the scale of the texture coordinates
	real transform[20];
	transform[0] = inverse_x * 2.0f;
	transform[1] = 0.0f;
	transform[2] = 0.0f;
	transform[3] = x - (inverse_x + 1.0f);
	transform[4] = 0.0f;
	real inverse_y = 1.0f / height;
	transform[5] = inverse_y * -2.0f;
	transform[6] = 0.0f;
	transform[7] = inverse_y + y + 1.0f;
	transform[8] = 0.0f;
	transform[9] = 0.0f;
	transform[10] = 0.0f;
	transform[11] = 0.5f;
	transform[12] = 0.0f;
	transform[13] = 0.0f;
	transform[14] = 0.0f;
	transform[15] = 1.0f;
	transform[16] = source->transform_scale_x;
	transform[17] = source->transform_scale_y;
	transform[18] = 0.0f;
	transform[19] = 1.0f;
	// The constants of the quad's vertex program, in this order: vertex_constants, a pair of weights for each stage,
	// a pair of coordinates for each stage, the shader scales and extra_constants.
	// The weights are 1 and 0 if the stage's flag is set, 0 and 1 if it is clear.
	real constants[24];
	constants[0] = source->vertex_constants[0];
	constants[1] = source->vertex_constants[1];
	constants[2] = source->vertex_constants[2];
	constants[3] = source->vertex_constants[3];
	constants[4] = INTERFACE_QUAD_STAGE_FLAG(source, 0) ? 1.0f : 0.0f;
	constants[5] = source->stage_flags[0] ? 0.0f : 1.0f;
	constants[6] = source->stage_flags[1] ? 1.0f : 0.0f;
	constants[7] = source->stage_flags[1] ? 0.0f : 1.0f;
	constants[8] = source->stage_flags[2] ? 1.0f : 0.0f;
	constants[9] = source->stage_flags[2] ? 0.0f : 1.0f;
	{
		real *coordinates = source->coordinates[0];
		constants[10] = coordinates ? coordinates[0] : 0.0f;
		constants[11] = coordinates ? coordinates[1] : 0.0f;
	}
	{
		real *coordinates = source->coordinates[1];
		constants[12] = coordinates ? coordinates[0] : 0.0f;
		constants[13] = coordinates ? coordinates[1] : 0.0f;
	}
	{
		real *coordinates = source->coordinates[2];
		constants[14] = coordinates ? coordinates[0] : 0.0f;
		constants[15] = coordinates ? coordinates[1] : 0.0f;
	}
	constants[16] = source->shader_scale_x;
	constants[17] = source->shader_scale_y;
	constants[18] = source->extra_constants[0];
	constants[19] = source->extra_constants[1];
	constants[20] = source->extra_constants[2];
	constants[21] = source->extra_constants[3];
	constants[22] = 0.0f;
	constants[23] = 0.0f;
	D3DDevice_SetVertexShaderConstant(_vertex_constant_screen_transform, transform, 5);
	D3DDevice_SetVertexShaderConstant(_vertex_constant_interface_quad, constants, 6);
	// The bitmaps, up to the first that is missing
	short stage = 0;
	do
	{
		s_bitmap_element *bitmap = source->bitmaps[stage];
		if (!bitmap)
			break;
		g_texture_stage_storage.textures[_texture_stage_row_next_draw][stage] = bitmap_get_texture_wait((s_bitmap_view *)bitmap, 0.0f);
		int texture_width = bitmap->width;
		int texture_height = bitmap->height;
		g_texture_stage_dimensions.width[stage] = texture_width;
		g_texture_stage_dimensions.height[stage] = texture_height;
		sampler_state_write(stage, D3DTSS_ADDRESSU, source->wrap[stage] ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, source->wrap[stage] ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, source->point_sampled ? D3DTEXF_POINT : D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, source->point_sampled ? D3DTEXF_POINT : D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, source->point_sampled ? D3DTEXF_POINT : D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
		sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
		sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
		sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
		sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
		++stage;
	} while (stage < (int)k_interface_quad_stage_count);
	if (source->bitmaps[0] && !source->preserve)
	{
		// The shader tints all three textures but outputs only the first multiplied by the vertex color.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		// This form stands to match the original's code.
		g_render_pixel_shader_definition.PSTextureModes = (((source->bitmaps[2] != 0) << (long)k_texture_mode_bits) |
			(source->bitmaps[1] != 0)) << (long)k_texture_mode_bits | (source->bitmaps[0] != 0);
		color4f colors[k_interface_quad_stage_count];
		for (long i = 0; i < (int)k_interface_quad_stage_count; ++i)
		{
			color3f const *color = source->colors[i].color;
			colors[i].rgb = color ? *color : *(color3f *)g_color_rgb_white;
		}
		real *alpha = source->alphas[0];
		colors[0].alpha = alpha ? *alpha : 1.0f;
		alpha = source->alphas[1];
		colors[1].alpha = alpha ? *alpha : 1.0f;
		alpha = source->alphas[2];
		colors[2].alpha = alpha ? *alpha : 1.0f;
		g_render_pixel_shader_definition.PSConstant0[0] = pack_color4f(&colors[0]);
		g_render_pixel_shader_definition.PSConstant1[0] = pack_color4f(&colors[1]);
		g_render_pixel_shader_definition.PSConstant0[1] = pack_color4f(&colors[2]);
		g_render_pixel_shader_definition.PSConstant0[4] = pack_color4f(&source->constant_color);
		g_render_pixel_shader_definition.PSConstant0[5] = pack_color4f(&source->constant_color);
		g_render_pixel_shader_definition.PSConstant0[6] = pack_color4f(&source->constant_color);
		g_render_pixel_shader_definition.PSConstant0[7] = pack_color4f(&source->constant_color);
		g_render_pixel_shader_definition.PSRGBOutputs[0] =
			COMBINER_PRODUCT_TO(_combiner_texture0) | COMBINER_SECOND_PRODUCT_TO(_combiner_texture1);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] =
			COMBINER_PRODUCT_TO(_combiner_texture0) | COMBINER_SECOND_PRODUCT_TO(_combiner_texture1);
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0, _combiner_texture1, _combiner_constant1);
		g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha,
			_combiner_texture1 | k_combiner_alpha, _combiner_constant1 | k_combiner_alpha);
		g_render_pixel_shader_definition.PSRGBInputs[1] =
			PS_COMBINERINPUTS(_combiner_texture2, _combiner_constant0, _combiner_texture0, _combiner_vertex_color);
		g_render_pixel_shader_definition.PSRGBOutputs[1] =
			COMBINER_PRODUCT_TO(_combiner_texture2) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSAlphaInputs[1] = PS_COMBINERINPUTS(
			_combiner_texture2 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha,
			_combiner_texture0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha);
		g_render_pixel_shader_definition.PSAlphaOutputs[1] =
			COMBINER_PRODUCT_TO(_combiner_texture2) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSCombinerCount =
			2 | k_combiner_constants_per_stage | k_combiner_choose_by_high_bit;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
		combiner_program_set(&g_render_pixel_shader_definition);
	}
	vertex_shader_select_built_in(_built_in_vertex_shader_screen_quad);
}

byte g_text_drawing_disabled; /* Nonzero stops all text. Nothing in the game sets it. */
// Counts the calls that pass the first test of text_draw_characters, even those that draw no text. It starts at 12,
// and nothing reads it.
short g_text_draw_call_count = 12;
// text_draw_with_shadow names the arguments.
typedef void (__stdcall *t_glyph_draw_callback)(long, long, long, long, long,
	real, real, real, real, real, real, real, long, long);
void __stdcall text_draw_with_shadow(long, long, long, long, long,
	real, real, real, real, real, real, real, long, long);
void __stdcall text_layout_lines(t_glyph_draw_callback callback, short_rectangle2d const *bounds,
	short *position, short_rectangle2d const *clip, short line_gap, real scale, dword const *text);
void immediate_draw_resume(void);

// Moves a rectangle by dx to the right and dy down.
static __forceinline void text_rectangle_translate(short_rectangle2d *rectangle, short dx, short dy)
{
	rectangle->left += dx;
	rectangle->right += dx;
	rectangle->top += dy;
	rectangle->bottom += dy;
}

// Lays out and draws converted text from the font bitmap.
// Scaling and shadow offsets follow clipping and can put pixels outside the clip rectangle.
// @retail 0x1f070
void text_draw_characters(short_rectangle2d const *bounds, short_rectangle2d const *clip,
	short *position, long line_gap, dword const *text, real scale,
	void const *color, void const *shadow, bool preserve)
{
	short_rectangle2d wanted_clip;
	short_rectangle2d wanted_bounds;
	s_bitmap_view *bitmap;
	if (g_text_drawing_disabled || g_frame_storage.mode != _view_mode_screen)
		return;
	++g_text_draw_call_count;
	bitmap = g_glyph_cache.active ? g_glyph_cache.bitmap : 0;
	if (!bitmap || !*text)
		return;
	/* Without bounds the text gets the safe area. */
	if (!bounds)
	{
		wanted_bounds = g_render_view_storage.camera.safe_area;
		text_rectangle_translate(&wanted_bounds, -g_render_view_storage.camera.left, -g_render_view_storage.camera.top);
	}
	else
	{
		wanted_bounds = *bounds;
	}
	if (!clip)
	{
		// s_view groups the camera's four viewport edges into the default clip rectangle.
		wanted_clip = ((s_view const *)&g_render_view_storage.camera)->bounds;
		text_rectangle_translate(&wanted_clip, -g_render_view_storage.camera.left, -g_render_view_storage.camera.top);
	}
	else
	{
		long bottom = g_render_view_storage.camera.bottom - g_render_view_storage.camera.top > clip->bottom ? clip->bottom : g_render_view_storage.camera.bottom - g_render_view_storage.camera.top;
		long right = g_render_view_storage.camera.right - g_render_view_storage.camera.left > clip->right ? clip->right : g_render_view_storage.camera.right - g_render_view_storage.camera.left;
		long top = clip->top < 0 ? 0 : clip->top;
		long left = clip->left < 0 ? 0 : clip->left;
		wanted_clip.left = (short)left;
		wanted_clip.top = (short)top;
		wanted_clip.right = (short)right;
		wanted_clip.bottom = (short)bottom;
	}
	s_bitmap_element *image = (s_bitmap_element *)bitmap;
	s_interface_quad_request material;
	memset(&material, 0, sizeof(material));
	// Texture coordinates come in pixels, which only a linear bitmap takes as they are.
	if (image->low_flags & k_bitmap_linear_flag)
	{
		material.transform_scale_x = 1.0f;
		material.transform_scale_y = 1.0f;
	}
	else
	{
		material.transform_scale_x = 1.0f / image->width;
		material.transform_scale_y = 1.0f / image->height;
	}
	material.bitmaps[0] = (s_bitmap_element *)bitmap;
	material.shader_scale_y = 1.0f;
	material.shader_scale_x = 1.0f;
	material.signed_flags = 0;
	material.point_sampled = 0;
	material.unsigned_blend_mode = _blend_mode_alpha;
	material.preserve = preserve;
	if (color)
		material.colors[0].color = (color3f const *)color;
	if (shadow)
		material.colors[0].shadow = shadow;
	interface_quad_set_material(&material);
	text_layout_lines(text_draw_with_shadow, &wanted_bounds, position, &wanted_clip,
		(short)line_gap, scale, text);
	immediate_draw_resume();
}

#include "render_memory.h"
void vertex_constants_set_current_nodes(long index);

/* The detail level of a model drawn without an object: the second finest of the six */
enum { k_model_without_object_detail_level = 4 };
#define k_model_without_object_texture_detail_scale 1024.0f

// Draws a model without an object from node transforms, using each region's first permutation.
// Only parts without a lightmap draw, using transparent passes at texture detail scale 1024.
// Sections must be loaded and matrices must fit. Any shader input context set here dangles on return.
// @retail 0x4c690
void render_model_draw_with_nodes(long tag, transform4x3f const *nodes)
{
	s_shader_input_context context;
	s_model_region_sections sections;
	long matrix_count;
	s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[tag & k_tag_index_mask].bytes;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, k_depth_clip_control_clamp);
	render_context_initialize(&context);
	render_model_get_shown_sections(NONE, tag, sections.section_indices, k_model_without_object_detail_level);
	if (render_model_sections_are_loaded(tag, (byte const *)sections.section_indices))
	{
		long handle = sections.build_node_matrices(tag, k_model_without_object_detail_level, nodes, &matrix_count, 0);
		context.node_matrices_index = handle;
		bool available = handle != NONE;
		if (available)
		{
			// The node transforms of the frame's render memory take the place of an object's.
			s_shader_transform_table *table = 0;
			if (available && render_memory_handle_valid(handle))
				table = (s_shader_transform_table *)(g_render_memory_arena.workspace.data + (handle & k_render_memory_handle_offset_mask));
			g_render_model_transform_table = table;
			shader_inputs_set_context(&context);
			for (long index = 0; index < definition->region_count; ++index)
			{
				// The earlier load check keeps this section's geometry resident for the frame.
				long section_index = (byte)sections.section_indices[index];
				if (section_index == k_no_render_model_section)
					continue;
				s_model_section_record *section = TABLE_ENTRY(s_model_section_record, definition->sections, section_index);
				if (section->info.vertex_count <= 0 || section->info.triangle_count <= 0 || section->info.part_count <= 0)
					continue;
				s_draw_geometry *geometry = 0;
				if (!g_geometry_cache_memory || geometry_cache_block_acquire(&section->block, k_geometry_block_resident_only))
					geometry = section->geometry;
				// The transform of its node, or the transforms for its region
				short node_index = section->node_index;
				if (node_index != NONE)
				{
					D3DDevice_SetVertexShaderConstantFast(_vertex_constant_nodes, g_render_model_transform_table->transforms[node_index], 3);
					g_single_node_upload_unused = 0;
				}
				else
					vertex_constants_set_current_nodes(index);
				// The parts whose material has passes for the transparent stage
				for (long part_index = 0; part_index < geometry->part_count; ++part_index)
				{
					s_geometry_part_range *part = TABLE_ENTRY(s_geometry_part_range, geometry->parts, part_index);
					short material_index = part->material_index;
					if (material_index == NONE)
						continue;
					s_material_shader_reference *material = TABLE_ENTRY(s_material_shader_reference, definition->materials, material_index);
					long part_type = part->type;
					if (part_type == _geometry_part_not_drawn || part_type == _geometry_part_not_drawn_without_lightmap || part_type == _geometry_part_lightmapped_first)
						continue;
					if (material->shader_tag_index == NONE)
						continue;
					s_material_shader *shader = (s_material_shader *)g_tag_instances[material->shader_tag_index & k_tag_index_mask].bytes;
					s_material_shader_template *shader_definition = (s_material_shader_template *)g_tag_instances[shader->template_index & k_tag_index_mask].bytes;
					s_shader_pass_tables *tables = shader_definition->tables;
					s_shader_stage_group *detail_group = tables->groups;
					if (!(detail_group->stage_mask & RENDER_MODE_FLAG(_render_mode_transparent)))
						continue;
					word *pass_range = TABLE_ENTRY(word, tables->stage_ranges, SHADER_RANGE_FIRST(detail_group->stage_range)) + _render_mode_transparent;
					for (long pass = 0; pass < SHADER_RANGE_COUNT(*pass_range); ++pass)
					{
						// Draw both sides if the streams supply all inputs for the first variant.
						bool prepared = false;
						if (geometry_part_skips_lightmap(part->type))
						{
							s_shader_pass_entry *entry = TABLE_ENTRY(s_shader_pass_entry, tables->passes, SHADER_RANGE_FIRST(*pass_range) + pass);
							s_shader_pass_tag *pass_tag = (s_shader_pass_tag *)g_tag_instances[entry->pass_tag & k_tag_index_mask].bytes;
							s_shader_pass_variant *variant = pass_tag->definition->variants;
							prepared = geometry_part_set_vertex_shader(variant->vertex_shader_tag, (byte const *)&section->info, &part->type,
								(byte const *)geometry, 0, 0, 0);
						}
						if (prepared)
						{
							if (definition->vertex_bounds_count > 0)
								vertex_compression_set_constants(definition->vertex_bounds, section->info.compression_flags);
							else
								vertex_compression_set_constants(0, 0);
							// The first detail group of the shader, and the first variant of the pass
							shader_pass_set(material->shader_tag_index, 0, _render_mode_transparent, pass, 0,
								k_model_without_object_texture_detail_scale);
							D3DDevice_SetRenderState(D3DRS_CULLMODE, _cull_mode_none);
							long count = part->count;
							word const *indices = geometry->indices + part->first;
							texture_stages_apply();
							D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLESTRIP, count, indices);
						}
					}
				}
			}
			g_render_model_transform_table = 0;
		}
	}
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, _depth_clip_control_default);
}

/* Converted text capacity in 32-bit values, including the final zero. */
enum { k_drawn_text_limit = 2048 };

// Converts 16-bit text to at most 2047 32-bit values followed by a zero.
// Each known | escape produces one value. An unknown escape copies just the | on this iteration.
PRIVATE __forceinline void text_convert_escapes(word const *text, dword *out)
{
	long remaining = k_drawn_text_limit;
	do
	{
		if (remaining == 1) { *out = 0; break; }
		word const *next = text + 1;
		word first = *text;
		long value;
		if (first == '|')
		{
			bool recognized = false;
			word escape_character = *next;
			value = unicode_escape_character_lookup(escape_character, &recognized);
			if (recognized)
				++next;
		}
		else
			value = first;
		text = next;
		*out = value;
		if (!value)
			break;
		++out;
		--remaining;
	} while (remaining > 0);
}

// Expands escapes and draws the string with the given clip, scale and tint. A nonzero color points to a color3f.
// The text style supplies the shadow. Drawing ignores the shadow argument.
// If layout runs, position can receive the final x and baseline as two shorts, or the top left without a font header.
// @retail 0x1fa50
void text_draw_string(short_rectangle2d const *bounds, word const *string, void const *clip,
	void const *position, long line_gap, real scale, long color, void const *shadow)
{
	dword text[k_drawn_text_limit];
	text_convert_escapes(string, text);
	text_draw_characters(bounds, (short_rectangle2d const *)clip, (short *)position,
		line_gap, text, scale, (void const *)color, shadow, false);
}

// Draws a string at the default scale in the current text color. Colored icons take only its opacity.
// @retail 0x1fa30
void text_draw_string_in_bounds(short_rectangle2d *bounds, word const *text)
{
	text_draw_string(bounds, text, 0, 0, 0, 1.0f, 0, 0);
}

// Draws scaled text while skipping the usual render state and pixel shader setup for the font bitmap.
// @retail 0x1fb10
void c_text_string::text_draw_string_keep_states(short_rectangle2d const *bounds, real scale) const
{
	dword text[k_drawn_text_limit];
	text_convert_escapes((word const *)this, text);
	text_draw_characters(bounds, 0, 0, 0, text, scale, 0, 0, true);
}

s_render_frame_parameters g_frame_parameters;
extern dword g_render_default_near_clip, g_render_default_far_clip;  /* declared as the bits of two reals */

real g_fog_gamma_weight, g_fog_gamma;
real g_render_current_gamma = 1.0f;
byte g_render_unused_frame_flag, g_object_shadows_rendering; /* Nothing reads either. The first is set to false for each frame. */
void render_targets_update(void);

// Starts the frame, updates the caches and sets the gamma ramp if gamma changes.
// The depth range uses the previous clip distances. Fog affects gamma only for a 640 by 480 view
// at the origin with at most one player view. A gamma below 0.1 becomes 1.
// @retail 0x12a50
void frame_apply_parameters(s_render_frame_parameters const *parameters)
{
	g_frame_parameters = *parameters;
	// Positive script settings override each clip distance for cameras built from here on.
	depth_value_store(&g_render_near_depth, (1.0f / g_render_clip_distances.hi) * g_render_clip_distances.lo * k_maximum_depth);
	depth_value_store(&g_render_far_depth, (1.0f / g_render_clip_distances.hi) * g_render_clip_distances.hi * k_maximum_depth);
	if (g_render_clip_distances.lo == 0.0f)
		g_render_clip_distances.lo = *(real const *)&g_render_default_near_clip;
	if (g_render_clip_distances.hi == 0.0f)
		g_render_clip_distances.hi = *(real const *)&g_render_default_far_clip;
	real lower_bound = *(real const *)&g_render_default_near_clip;
	if (g_timed_effect_globals && g_timed_effect_globals->near_clip_distance > 0.0f)
		lower_bound = g_timed_effect_globals->near_clip_distance;
	g_render_clip_distances.lo = lower_bound;
	real upper_bound = *(real const *)&g_render_default_far_clip;
	if (g_timed_effect_globals && g_timed_effect_globals->far_clip_distance > 0.0f)
		upper_bound = g_timed_effect_globals->far_clip_distance;
	g_render_clip_distances.hi = upper_bound;
	// The caches, and the frame buffers after a change of the display settings. New textures fit an odd count only:
	// texture_stage_bind_render_target then takes the first one for the back buffer.
	visibility_slots_begin_frame();
	geometry_cache_update();
	texture_cache_update_frame();
	render_targets_update();
	if (g_frame_buffers_need_rebuild && (g_render_frame_count & 1))
	{
		frame_buffers_release();
		frame_buffers_create();
		g_frame_buffers_need_rebuild = false;
	}
	g_render_state_cache[_render_state_dxt1_noise_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_DXT1NOISEENABLE, 0);
	// The gamma ramp
	real gamma = g_timed_effect_globals->screen_gamma;
	if (g_fog_gamma_weight > 0.0f && g_frame_storage.left == 0 && g_frame_storage.top == 0 &&
		g_frame_storage.right == k_screen_width && g_frame_storage.bottom == k_screen_height && g_render_player_view_count <= 1)
	{
		real weight = g_fog_gamma_weight > 1.0f ? 1.0f : g_fog_gamma_weight;
		gamma += (g_fog_gamma - gamma) * weight;
	}
	if (gamma < 0.1f)
		gamma = 1.0f;
	if (g_render_current_gamma != gamma)
	{
		D3DGAMMARAMP ramp;
		for (long i = 0; i < 256; ++i)
		{
			byte value = (byte)(long)(pow(i * (1.0f / 255.0f), gamma) * 255.0f);
			ramp.red[i] = value;
			ramp.green[i] = value;
			ramp.blue[i] = value;
		}
		D3DDevice_SetGammaRamp(D3DSGR_IMMEDIATE, &ramp);
		g_render_current_gamma = gamma;
	}
	g_render_unused_frame_flag = false;
	g_object_shadows_rendering = false;
	g_vertex_compression_reset_needed = true;
	g_effect_sprite_constants_stale = true;
	light_samples_update();
}

void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);

/* The number of layers drawn for a glow and the number of passes that blur its mask */
enum
{
	k_glow_layer_count = 16,
	k_glow_blur_pass_count = 4,
};

#define k_flare_glow_minimum_dot 0.70710677f
#define k_flare_glow_strength_scale 3.4142134f
#define k_flare_glow_tint 0xb0b080
#define k_flare_glow_half_size 32.0f  // Pixels from the center to each edge of the captured square.

// Draws a light's glow. It writes a spot into the main target's alpha where the far plane is visible, blurs a copy
// of that alpha and adds the result to the picture in growing layers.
// @retail 0x46ea0
void lens_flare_draw_glow(long tag, point3f const *position)
{
	vector3f direction;
	s_lens_flare_definition *definition = (s_lens_flare_definition *)g_tag_instances[tag & k_tag_index_mask].bytes;
	// The glow fades to nothing 45 degrees away from the middle of the view.
	vector3d_from_points3d(&g_frame_storage.camera.position, position, &direction);
	vector3f_normalize_get_length(&direction);
	real dot = dot3f_kij(&direction, &g_frame_storage.camera.forward);
	real strength = PIN((dot - k_flare_glow_minimum_dot) * k_flare_glow_strength_scale, 0.0f, 1.0f);
	// The square of the glow: the place of the light, moved to the far distance, on the screen
	real scale = g_frame_storage.camera.far_distance / dot;
	point3f projected;
	for (long axis = 0; axis < 2; ++axis)
		projected.n[axis] = direction.n[axis] * scale + g_frame_storage.camera.position.n[axis];
	projected.z = direction.k * scale + g_frame_storage.camera.position.z;
	real screen[4], extent[2];
	if (!render_project_sphere_to_screen(&projected, definition->test_radius, screen, extent))
		return;
	screen[0] = (real)floor(screen[0] + 0.5f);
	real center_y = (real)floor(screen[1] + 0.5f);
	real bounds[4];
	bounds[0] = screen[0] - k_flare_glow_half_size;
	bounds[2] = center_y - k_flare_glow_half_size;
	bounds[1] = screen[0] + k_flare_glow_half_size;
	bounds[3] = center_y + k_flare_glow_half_size;
	real filter_bounds[4];
	memcpy(filter_bounds, bounds, sizeof(filter_bounds));
	if (!((real)(short)g_frame_storage.right > filter_bounds[0] && (real)(short)g_frame_storage.bottom > filter_bounds[2] &&
		filter_bounds[1] > (real)(short)g_frame_storage.left && filter_bounds[3] > (real)(short)g_frame_storage.top)) return;
	// Clear the alpha of the screen within the square.
	vertex_shader_select_global(_global_vertex_shader_sprite);
	vertex_shader_apply(g_shader_cache.binding_cache);
	device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_alpha);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSCombinerCount = 1;
	g_render_pixel_shader_definition.PSFinalCombinerConstant0 = 0;
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_constant0 | k_combiner_alpha, 0);
	pixel_shader_apply(&g_render_pixel_shader_definition);
	texture_stages_apply();
	D3DDevice::Begin(D3DPT_TRIANGLEFAN);
	D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[0], bounds[2], k_maximum_depth, k_maximum_depth);
	D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[1], bounds[2], k_maximum_depth, k_maximum_depth);
	D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[1], bounds[3], k_maximum_depth, k_maximum_depth);
	D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[0], bounds[3], k_maximum_depth, k_maximum_depth);
	D3DDevice::End();
	// Draw a round spot in the main target's alpha where the far plane is visible.
	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	vertex_shader_select_global(_global_vertex_shader_sprite);
	vertex_shader_apply(g_shader_cache.binding_cache);
	texture_stage_bind_tag_bitmap(render_globals_get()->round_spot.tag_index, 0, 0, 0.0f);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
	sampler_clear_adjustments(0);
	device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_alpha);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_ZENABLE, D3DZB_USEW);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	g_render_pixel_shader_definition.PSCombinerCount = 1;
	g_render_pixel_shader_definition.PSAlphaInputs[0] =
		PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_alpha, _combiner_one, 0, 0);
	g_render_pixel_shader_definition.PSAlphaOutputs[0] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | k_combiner_result_quadrupled;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
		PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0 | k_combiner_alpha);
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	pixel_shader_apply(&g_render_pixel_shader_definition);
	texture_stages_apply();
	D3DDevice::Begin(D3DPT_TRIANGLEFAN);
	D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 0, 0);
	D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[0], bounds[2], k_maximum_depth, k_maximum_depth);
	D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 1, 0);
	D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[1], bounds[2], k_maximum_depth, k_maximum_depth);
	D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 1, 1);
	D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[1], bounds[3], k_maximum_depth, k_maximum_depth);
	D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 0, 1);
	D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[0], bounds[3], k_maximum_depth, k_maximum_depth);
	D3DDevice::End();
	// Copy the alpha just drawn into the color channels of both small targets.
	// The round mask supplies their alpha. Blur the copied colors.
	lens_flare_capture_mask(_render_target_small_first, filter_bounds);
	lens_flare_capture_mask(_render_target_small_second, filter_bounds);
	short blurred_mask = lens_flare_blur_mask(_render_target_small_first, _render_target_small_second, k_glow_blur_pass_count);
	// Add the result to the picture in layers.
	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	vertex_shader_select_global(_global_vertex_shader_sprite);
	vertex_shader_apply_current();
	texture_stage_bind_render_target(0, blurred_mask);
	texture_stage_state_write_direct(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	texture_stage_state_write_direct(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	texture_stage_state_write_direct(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	texture_stage_state_write_direct(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	texture_stage_state_write_direct(0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
	texture_stage_state_write_direct(0, D3DTSS_MAXANISOTROPY, 0);
	texture_stage_state_write_direct(0, D3DTSS_MIPMAPLODBIAS, 0);
	texture_stage_state_write_direct(0, D3DTSS_MAXMIPLEVEL, 0);
	texture_stage_state_write_direct(0, D3DTSS_COLORSIGN, 0);
	texture_stage_state_write_direct(0, D3DTSS_ALPHAKILL, 0);
	device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
	device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_ONE);
	device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	g_render_pixel_shader_definition.PSCombinerCount = 2;
	g_render_pixel_shader_definition.PSConstant0[0] = k_flare_glow_tint;  // a yellow and white, mixed by the texture
	g_render_pixel_shader_definition.PSConstant1[0] = k_pixel32_rgb_mask;
	g_render_pixel_shader_definition.PSAlphaInputs[0] =
		PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_expanded, _combiner_one, 0, 0);
	g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
	g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(
		_combiner_temporary0 | k_combiner_inverted | k_combiner_alpha, _combiner_constant0,
		_combiner_temporary0 | k_combiner_alpha, _combiner_constant1);
	g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_SUM_TO(_combiner_temporary0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
		PS_COMBINERINPUTS(_combiner_temporary0, _combiner_texture0, 0, 0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_vertex_color | k_combiner_alpha, 0);
	pixel_shader_apply(&g_render_pixel_shader_definition);
	real opacity = 1.0f - g_frame_storage.flat_amount;
	opacity = opacity < 0.0f ? 0.0f : opacity > 1.0f ? 1.0f : opacity;
	strength *= opacity;
	for (short i = 0; i < k_glow_layer_count; ++i)
	{
		// From 4 pixels inside the square to 71 outside
		real offset = (i / 16.0f) * 80.0f - 4.0f;
		texture_stages_apply();
		D3DDevice::Begin(D3DPT_TRIANGLEFAN);
		D3DDevice::SetVertexData4f(k_vertex_attribute_color, 0.0f, 0.0f, 0.0f, strength / (i + 1));
		D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 0, 0);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[0] - offset, bounds[2] - offset, k_maximum_depth, k_maximum_depth);
		D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 1, 0);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[1] + offset, bounds[2] - offset, k_maximum_depth, k_maximum_depth);
		D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 1, 1);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[1] + offset, bounds[3] + offset, k_maximum_depth, k_maximum_depth);
		D3DDevice::SetVertexData2s(k_vertex_attribute_texture_coordinates, 0, 1);
		D3DDevice::SetVertexData4f(k_vertex_attribute_position, bounds[0] - offset, bounds[3] + offset, k_maximum_depth, k_maximum_depth);
		D3DDevice::End();
	}
}

extern long g_first_person_geometry_count, g_first_person_light_count;

__declspec(noinline) void *visible_geometry_get_section_data(short index, bool is_instance, bool load);
s_first_person_light_storage g_first_person_light_cache;

// Queues visible parts of marked entries matching the mask and depth group, with any material override.
// Group 0 selects the view, others the current light. Use k_no_depth_group for ungrouped entries.
// First-person entries go into separate lists without these tests. The view saves indices and the light saves copies.
// @retail 0x44ac0
void __stdcall visible_entries_queue_marked_parts(long group, dword selection_mask, long depth_group_index)
{
	// The entries of the view come first, those of a light behind them.
	long end = g_visible_geometry.list.camera_entry_count;
	if (group)
		end = g_visible_geometry.list.entry_count;
	end = (word)end;
	long begin;
	if (!group)
		begin = 0;
	else
		begin = (word)g_visible_geometry.list.camera_entry_count;
	for (long index = begin; index < end; ++index)
	{
		s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[(short)index];
		if (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_first_person_bit))
		{
			if (!group)
			{
				if (g_first_person_geometry_count < k_first_person_geometry_limit)
					g_first_person_light_cache.records.indices[g_first_person_geometry_count++] = (word)index;
			}
			else
			{
				long count = g_first_person_light_cache.records.blocks[g_first_person_light_count].count;
				if (count < k_first_person_geometry_limit)
				{
					g_first_person_light_cache.records.blocks[g_first_person_light_count].entries[count] = *entry;
					++g_first_person_light_cache.records.blocks[g_first_person_light_count].count;
				}
			}
			continue;
		}
		// Only visible entries of the requested depth group reach the queue.
		if (!((entry->render_flags & selection_mask) & k_visible_entry_flags_mask) ||
			VISIBLE_ENTRY_DEPTH_GROUP(entry->packed_indices) != depth_group_index || !(entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit)) ||
			VISIBLE_ENTRY_OPACITY(entry) <= 0u) continue;
		byte weight = g_visible_geometry.list.screen_size_weights[index];
		long region_index = VISIBLE_ENTRY_REGION(entry->packed_indices);
		byte material_index = g_visible_geometry.list.material_indices[(short)index];
		long material = NONE;
		if (material_index != k_no_replacement_material)
			material = g_visible_geometry.list.materials[material_index];
		s_draw_geometry *geometry = (s_draw_geometry *)visible_geometry_get_section_data((short)index,
			(bool)((entry->render_flags >> _visible_entry_is_instance_bit) & 1), false);
		if (!geometry)
			continue;
		for (long part = 0; part < geometry->part_count; ++part)
		{
			s_visible_part_sort_context context;
			if (visible_part_get_sort_info((short)index, &context, (short)part, (short)region_index) &&
				visible_geometry_part_is_visible(VISIBLE_ENTRY_SUBPARTS(entry), (short)index, part))
			{
				long chosen = context.material;
				if (material != NONE)
					chosen = material;
				if (chosen != NONE)
					render_queue_add_visible_part(index, part, group, weight,
						&context, chosen, depth_group_index != k_no_depth_group, k_keep_all_pass_flags, k_add_no_pass_flags);
			}
		}
	}
}

void lens_flare_draw_glow(long tag, point3f const *position);

// Adds lens flare images, then up to four glows, even from flares with no images drawn.
// Depth testing starts off and each element can change it.
// The view's mode stands in for the render target, as in lens_flares_test_visibility.
// @retail 0x2df00
void lens_flares_render_additive()
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	surface_select_with_viewport(g_frame_storage.mode, 0, true);
	render_state_set_stencil_mode(_stencil_mode_off);
	apply_stipple_opacity(1.0f);
	g_render_state_cache[_render_state_cull_mode] = _cull_mode_none;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, _cull_mode_none);
	// Each flare adds color in proportion to its opacity.
	g_render_state_cache[_render_state_color_write_mask] = k_color_write_rgb;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	g_render_state_cache[_render_state_alpha_blend_enabled] = 1;
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	g_render_state_cache[_render_state_source_blend] = D3DBLEND_SRCALPHA;
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	g_render_state_cache[_render_state_destination_blend] = D3DBLEND_ONE;
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	g_render_state_cache[_render_state_blend_operation] = D3DBLENDOP_ADD;
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	g_render_state_cache[_render_state_alpha_test_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	g_render_state_cache[D3DRS_ZENABLE] = 0;
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	g_render_state_depth_function = D3DCMP_LESSEQUAL;
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	g_render_state_depth_write_enabled = 0;
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	g_render_state_cache[_render_state_depth_bias] = 0;
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
	device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
	// The flare sprites start with all texture stages empty.
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][0] = NULL;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][1] = NULL;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][2] = NULL;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][3] = NULL;
	texture_stages_apply();
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	D3DPIXELSHADERDEF *fields = &g_render_pixel_shader_definition;
	fields->PSTextureModes = k_texture_modes_first_only;
	fields->PSCombinerCount = 2 | k_combiner_constants_per_stage;
	fields->PSRGBInputs[0] = PS_COMBINERINPUTS(
		_combiner_texture0, _combiner_texture0,
		_combiner_second_vertex_color | k_combiner_alpha, _combiner_vertex_color | k_combiner_inverted);
	fields->PSRGBOutputs[0] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_second_vertex_color);
	fields->PSRGBInputs[1] =
		PS_COMBINERINPUTS(_combiner_temporary0, _combiner_temporary0, _combiner_vertex_color, _combiner_texture0);
	fields->PSRGBOutputs[1] =
		COMBINER_PRODUCT_TO(_combiner_temporary1) | COMBINER_SECOND_PRODUCT_TO(_combiner_vertex_color);
	fields->PSFinalCombinerInputsABCD =
		PS_COMBINERINPUTS(_combiner_second_vertex_color, _combiner_product_ef, 0, _combiner_vertex_color);
	fields->PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(_combiner_temporary0, _combiner_temporary1, _combiner_vertex_color | k_combiner_alpha, 0);
	pixel_shader_apply(&g_render_pixel_shader_definition);
	select_global_vertex_shader(_global_vertex_shader_sprite);
	vertex_shader_apply(g_shader_cache.binding_cache);
	// Even flares with zero attenuation can save a glow for the second pass.
	g_lens_flare_depth_test_enabled = false;
	g_lens_flare_glow_list.count = 0;
	visibility_slots_draw(g_render_view_storage.view_context.view_index, k_visibility_slots_flares, NULL, 0, false, (visibility_draw_callback)lens_flare_render);
	for (long i = 0; i < (long)g_lens_flare_glow_list.count; ++i)
		lens_flare_draw_glow(g_lens_flare_glow_list.records[i].tag, &g_lens_flare_glow_list.records[i].position);
}

/* Caller limit, unchecked here, of 256 point sprites or 256 segments (257 points). */
enum { k_sprite_strip_limit = 256 };

/* Each texture stage uses two rows of vertex constants, one for u and one for v. */
struct s_texture_stage_transform
{
	struct { real x, y, z, w; } rows[2];
};

// Draws sprites at points or segment midpoints. Points use the supplied rotation. Segments follow their projection.
// Only a failed texture request returns false. True guarantees neither a bound bitmap nor a visible sprite.
// With fades_at_scene set, sprites fade where they meet the scene. They draw only if the shader can map their depth range
// to [0, 1] and adjust their depth.
// @retail 0x4f7e0
bool __stdcall sprite_strip_draw(long tag, s_sprite_strip_point const *points, long count, long bitmap_index,
	real cosine, real sine, bool segments, bool perspective, bool fades_at_scene)
{
	point2f rotations[k_sprite_strip_limit];
	s_sprite_strip_point midpoints[k_sprite_strip_limit];
	// NONE selects the round spot without fallback. Otherwise supply a nonnegative bitmap index.
	// Empty groups and ready bitmaps of the wrong type fall back to default flat bitmap 1.
	if (fades_at_scene)
	{
		if (!g_sprite_render_state_dirty)
		{
			device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
		}
		g_sprite_render_state_dirty = true;
	}
	else
		sprite_set_default_states();
	// A sprite that fades keeps stage 0 for the depth of the scene.
	short stage = fades_at_scene ? 1 : 0;
	bool skip = tag != NONE ? texture_stage_try_typed_bitmap(stage, tag, _bitmap_type_flat,
		k_default_flat_bitmap_index, bitmap_index) :
		texture_stage_try_tag_bitmap(render_globals_get()->round_spot.tag_index, stage, bitmap_index);
	if (!skip)
	{
		texture_stage_set_sampler_flags(stage, 0);
		// Points share a rotation. Segments follow their projection or use zero rotation on failure.
		if (segments)
		{
			long i = 0;
			long total = count - 1;
			for (; i < total; ++i)
			{
				sprite_strip_get_segment_midpoint(points + i, segments && perspective, midpoints + i);
				vector3f direction;
				vector3d_from_points3d(&points[i].position, &points[i + 1].position, &direction);
				normalize_inline(&direction);
				point2f screen;
				if (render_project_displacement(&direction, &midpoints[i].position, &g_render_view_storage.projection.camera, &g_render_view_storage.projection.scale, true, true, &screen))
				{
					rotations[i].x = (real)cos(atan2(screen.y, screen.x));
					rotations[i].y = (real)sin(atan2(screen.y, screen.x));
				}
				else
				{
					rotations[i].x = 1.0f;
					rotations[i].y = 0.0f;
				}
			}
			points = midpoints;
			count = total;
		}
		else
		{
			for (long i = 0; i < count; ++i)
			{
				rotations[i].x = cosine;
				rotations[i].y = sine;
			}
		}
		for (long i = 0; i < count; ++i)
		{
			if (fades_at_scene)
			{
				// Compare scene depth with the sprite's fade range, clipped to the camera's near and far planes.
				vector3f delta;
				vector3d_from_points3d(&points[i].position, &g_render_view_storage.camera.position, &delta);
				point3f position = points[i].position;
				real depth = 0.0f - basis_dot_xzy(&delta, &g_render_view_storage.camera.forward);
				real radius = points[i].half_height;
				real low = PIN(depth - radius, g_render_view_storage.camera.near_distance, g_render_view_storage.camera.far_distance);
				real high = PIN(depth + radius, g_render_view_storage.camera.near_distance, g_render_view_storage.camera.far_distance);
				if (high > low && depth != 0.0f)
				{
					// On success, adjusted_depth is the fade start in world units, clamped to the near plane.
					real adjusted_depth;
					if (depth_ramp_set_pixel_shader((byte const *)NONE, low, high, _depth_ramp_sprites, true, true, true, false, &adjusted_depth) && depth != adjusted_depth)
					{
						// The depth correction moves the sprite along the line of sight. Its size stays the same:
						// scale is always 1, because the ratio of the depths is multiplied by 0.
						real scale = (adjusted_depth / depth) * 0.0f + 1.0f;
						real shift = 0.0f - (depth - adjusted_depth) * points[i].half_height;
						point_offset_along_vector(&points[i].position, &delta, shift, &position);
						vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_sprite_at_depth].tag_index, 0);
						vertex_shader_apply(g_shader_cache.binding_cache);
						texture_stages_apply();
						// All four stages use unchanged coordinates. Stage 0 reads scene depth and stage 1 reads the
						// sprite bitmap.
						s_texture_stage_transform transforms[k_texture_stage_count];
						transforms[0].rows[0].x = 1.0f;
						transforms[0].rows[0].y = 0.0f;
						transforms[0].rows[0].z = 0.0f;
						transforms[0].rows[0].w = 0.0f;
						transforms[0].rows[1].x = 0.0f;
						transforms[0].rows[1].y = 1.0f;
						transforms[0].rows[1].z = 0.0f;
						transforms[0].rows[1].w = 0.0f;
						transforms[1].rows[0].x = 1.0f;
						transforms[1].rows[0].y = 0.0f;
						transforms[1].rows[0].z = 0.0f;
						transforms[1].rows[0].w = 0.0f;
						transforms[1].rows[1].x = 0.0f;
						transforms[1].rows[1].y = 1.0f;
						transforms[1].rows[1].z = 0.0f;
						transforms[1].rows[1].w = 0.0f;
						transforms[2].rows[0].x = 1.0f;
						transforms[2].rows[0].y = 0.0f;
						transforms[2].rows[0].z = 0.0f;
						transforms[2].rows[0].w = 0.0f;
						transforms[2].rows[1].x = 0.0f;
						transforms[2].rows[1].y = 1.0f;
						transforms[2].rows[1].z = 0.0f;
						transforms[2].rows[1].w = 0.0f;
						transforms[3].rows[0].x = 1.0f;
						transforms[3].rows[0].y = 0.0f;
						transforms[3].rows[0].z = 0.0f;
						transforms[3].rows[0].w = 0.0f;
						transforms[3].rows[1].x = 0.0f;
						transforms[3].rows[1].y = 1.0f;
						transforms[3].rows[1].z = 0.0f;
						transforms[3].rows[1].w = 0.0f;
						D3DDevice_SetVertexShaderConstant(_vertex_constant_of_shader_pass, transforms, 8);
						// The sprite stays at least as wide as it is tall.
						real half_width = points[i].half_width > points[i].half_height ? points[i].half_width : points[i].half_height;
						sprite_draw_at_depth(&position, adjusted_depth, half_width * scale, points[i].half_height * scale,
							rotations[i].x, rotations[i].y, points[i].color);
					}
				}
			}
			else
			{
				// Other sprites draw without a depth correction.
				real const &span = points[i].half_width;
				real const &radius = points[i].half_height;
				real half_width = span > radius ? span : radius;
				sprite_draw(&points[i].position, half_width, radius,
					rotations[i].x, rotations[i].y, points[i].color);
			}
		}
	}
	return !skip;
}

PRIVATE inline real clamp_real(real x, real low, real high);

/* Read motion fields by offset to match the original's code. Advance the base by one
   s_weather_layer_view per preceding view and, for offsets, one point2f per preceding layer. */
#define WEATHER_VIEW_VALUES(type, view, field) ((type *)((view) + offsetof(s_weather_layers, views[0].motion.field)))

/* A strip of quads, for which the headers of the graphics device used here have no name */
enum { k_primitive_quad_strip = 9 };

// Tries to draw a weather layer over the view from three moving textures and always returns true.
// The depth ramp fades the layer in, from 0 to 1 over the adjusted range. An unusable range skips the draw.
// @retail 0x37a60
bool __stdcall weather_layer_draw(void *context)
{
	long view_span_x = (short)g_frame_storage.right - (short)g_frame_storage.left;
	long view_span_y = (short)g_frame_storage.bottom - (short)g_frame_storage.top;
	s_weather_layers *input = (s_weather_layers *)context;
	byte *view = (byte *)input + g_frame_storage.index * (long)sizeof(s_weather_layer_view);
	real const *extents = WEATHER_VIEW_VALUES(real const, view, texture_scales);
	struct s_filter_vertex { real x, y; byte unused08[0x10]; point2f coordinates[k_weather_layer_count]; };
	s_filter_vertex vertices[k_quad_corner_count];
	point2f const corners[k_quad_corner_count] =
	{
		{-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}
	};
	// The texture coordinates of the corners, by the texture scale of each layer
	long i = 0;
	while (i < k_weather_layer_count)
	{
		vertices[0].coordinates[i].x = extents[i] * corners[0].x;
		vertices[0].coordinates[i].y = extents[i] * corners[0].y;
		vertices[1].coordinates[i].x = extents[i] * corners[1].x;
		vertices[1].coordinates[i].y = extents[i] * corners[1].y;
		vertices[2].coordinates[i].x = extents[i] * corners[2].x;
		vertices[2].coordinates[i].y = extents[i] * corners[2].y;
		vertices[3].coordinates[i].x = extents[i] * corners[3].x;
		vertices[3].coordinates[i].y = extents[i] * corners[3].y;
		++i;
	}
	// How far each layer has moved
	long layer = 0;
	real const *texture_scale = input->texture_scales;
	while (layer < k_weather_layer_count)
	{
		// The row and not the pair itself is kept, to match the original's code.
		byte const *row = view + layer * (long)sizeof(point2f);
		real constants[4];
		constants[0] = WEATHER_VIEW_VALUES(point2f const, row, offsets)->x * *texture_scale;
		constants[1] = WEATHER_VIEW_VALUES(point2f const, row, offsets)->y * *texture_scale;
		constants[2] = 0.0f;
		constants[3] = 0.0f;
		D3DDevice_SetVertexShaderConstant(_vertex_constant_weather_offsets + layer++, constants, 1);
		++texture_scale;
	}
	// The strength of each layer, which the pixel shader takes as the green of its color, and the final color
	s_weather_layer_ramp configuration;
	real gain = *WEATHER_VIEW_VALUES(real, view, weather_fade) * *WEATHER_VIEW_VALUES(real, view, gain);
	real first_layer_strength = WEATHER_VIEW_VALUES(real, view, fades)[0] * gain;
	real second_layer_strength = WEATHER_VIEW_VALUES(real, view, fades)[1] * gain;
	real third_layer_strength = WEATHER_VIEW_VALUES(real, view, fades)[2] * gain;
	configuration.use_texture_alpha = true;
	configuration.layer_colors[0].red = 0.0f;
	configuration.layer_colors[0].green = clamp_real(first_layer_strength, 0.0f, 1.0f);
	configuration.layer_colors[0].blue = 0.0f;
	configuration.layer_colors[1].red = 0.0f;
	configuration.layer_colors[1].green = clamp_real(second_layer_strength, 0.0f, 1.0f);
	configuration.layer_colors[1].blue = 0.0f;
	configuration.layer_colors[2].red = 0.0f;
	configuration.layer_colors[2].green = clamp_real(third_layer_strength, 0.0f, 1.0f);
	configuration.layer_colors[2].blue = 0.0f;
	configuration.final_color.red = PIN(input->final_color.red, 0.0f, 1.0f);
	configuration.final_color.green = PIN(input->final_color.green, 0.0f, 1.0f);
	configuration.final_color.blue = PIN(input->final_color.blue, 0.0f, 1.0f);
	// Vertices use the fade start clamped to the near plane. Depth testing runs only beyond that plane.
	real depth;
	if (depth_ramp_set_pixel_shader((byte const *)&configuration, input->ramp_start, input->ramp_end, _depth_ramp_weather,
		false, false, true, true, &depth))
	{
		real ratio = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
		real z = ((ratio * depth - ratio * g_render_clip_distances.lo) / depth) * k_maximum_depth;
		if (z < 0.0f)
			z = 0.0f;
		else if (z > k_maximum_depth)
			z = k_maximum_depth;
		real w = (depth / g_render_clip_distances.hi) * k_maximum_depth;
		if (w < 0.0f)
			w = 0.0f;
		else if (w > k_maximum_depth)
			w = k_maximum_depth;
		real x = (real)(short)g_frame_storage.left;
		real y = (real)(short)g_frame_storage.top;
		g_render_shader_state_dirty = true;
		shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
		// The whole view, at the depth from which the layer can be seen
		vertices[0].x = x - 0.5f;
		vertices[0].y = y - 0.5f;
		vertices[1].x = (real)view_span_x + x - 0.5f;
		vertices[1].y = y - 0.5f;
		vertices[2].x = x - 0.5f;
		vertices[2].y = (real)view_span_y + y - 0.5f;
		vertices[3].x = (real)view_span_x + x - 0.5f;
		vertices[3].y = (real)view_span_y + y - 0.5f;
		surface_select_with_viewport((short)g_render_main_target_index, 0, true);
		// Stage 0 reads the depth of the scene, the others the three textures.
		texture_stage_bind_render_target(0, _render_target_depth_as_color);
		sampler_clamp_unsmoothed(0);
		device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		device_state_write_cached(D3DRS_BLENDCOLOR, k_pixel32_rgb_mask);
		device_state_write_cached(D3DRS_ALPHATESTENABLE, 1);
		device_state_write_cached(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
		device_state_write_cached(D3DRS_ALPHAREF, 0);
		device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
		device_state_write_cached(D3DRS_STENCILENABLE, 0);
		device_state_write_cached(D3DRS_ZENABLE, depth > g_frame_storage.camera.near_distance ? D3DZB_USEW : 0);
		device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
		device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		device_state_write_cached(D3DRS_ZBIAS, 0);
		long stage = 1;
		while (stage <= k_weather_layer_count)
		{
			texture_stage_bind_tag_bitmap(input->textures[stage - 1].tag_index, 0, (short)stage, 0.0f);
			sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
			sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
			sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
			sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
			sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
			sampler_clear_adjustments(stage);
			++stage;
		}
		texture_stages_apply_all();
		vertex_shader_select_global_variant(0, 0, _global_vertex_shader_weather_layer);
		vertex_shader_apply(g_shader_cache.binding_cache);
		// Attributes 1 to 4 are the texture coordinates of the four stages.
		D3DDevice_Begin((D3DPRIMITIVETYPE)k_primitive_quad_strip);
		D3DDevice_SetVertexData2f(1, vertices[0].x, vertices[0].y);
		D3DDevice_SetVertexData2f(2, vertices[0].coordinates[0].x, vertices[0].coordinates[0].y);
		D3DDevice_SetVertexData2f(3, vertices[0].coordinates[1].x, vertices[0].coordinates[1].y);
		D3DDevice_SetVertexData2f(4, vertices[0].coordinates[2].x, vertices[0].coordinates[2].y);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertices[0].x, vertices[0].y, z, w);
		D3DDevice_SetVertexData2f(1, vertices[1].x, vertices[1].y);
		D3DDevice_SetVertexData2f(2, vertices[1].coordinates[0].x, vertices[1].coordinates[0].y);
		D3DDevice_SetVertexData2f(3, vertices[1].coordinates[1].x, vertices[1].coordinates[1].y);
		D3DDevice_SetVertexData2f(4, vertices[1].coordinates[2].x, vertices[1].coordinates[2].y);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertices[1].x, vertices[1].y, z, w);
		D3DDevice_SetVertexData2f(1, vertices[2].x, vertices[2].y);
		D3DDevice_SetVertexData2f(2, vertices[2].coordinates[0].x, vertices[2].coordinates[0].y);
		D3DDevice_SetVertexData2f(3, vertices[2].coordinates[1].x, vertices[2].coordinates[1].y);
		D3DDevice_SetVertexData2f(4, vertices[2].coordinates[2].x, vertices[2].coordinates[2].y);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertices[2].x, vertices[2].y, z, w);
		D3DDevice_SetVertexData2f(1, vertices[3].x, vertices[3].y);
		D3DDevice_SetVertexData2f(2, vertices[3].coordinates[0].x, vertices[3].coordinates[0].y);
		D3DDevice_SetVertexData2f(3, vertices[3].coordinates[1].x, vertices[3].coordinates[1].y);
		D3DDevice_SetVertexData2f(4, vertices[3].coordinates[2].x, vertices[3].coordinates[2].y);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertices[3].x, vertices[3].y, z, w);
		D3DDevice_End();
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
		D3DDevice_SetPixelShader(0);
	}
	return true;
}

real g_exposure_histogram_table[256];
__declspec(noinline) void exposure_update(s_exposure_state *state, real *histogram, short mode);

// Submits scenario effects for an unscaled full-screen view outside depth layers.
// The frame mode must allow effects. Each needs a tag and at least one nonzero ramp weight.
PRIVATE __forceinline void scenario_screen_effects_draw()
{
	if (g_scenario && !frame_mode_omits_screen_effects() && !g_frame_storage.scaled && !g_render_current_depth_layer.mode && render_view_is_full_screen())
	{
		real weights[4];
		s_filter_vector grid[k_quad_corner_count];

		// A grid of two by two: the corners of the view
		grid[0].x = (real)g_render_view_storage.camera.left;
		grid[0].y = (real)g_render_view_storage.camera.top;
		grid[1].x = (real)g_render_view_storage.camera.right;
		grid[1].y = (real)g_render_view_storage.camera.top;
		grid[2].x = (real)g_render_view_storage.camera.left;
		grid[2].y = (real)g_render_view_storage.camera.bottom;
		grid[3].x = (real)g_render_view_storage.camera.right;
		grid[3].y = (real)g_render_view_storage.camera.bottom;
		grid[0].z = 0.0f;
		grid[0].w = 0.0f;
		grid[1].z = 1.0f;
		grid[1].w = 0.0f;
		grid[2].z = 0.0f;
		grid[2].w = 1.0f;
		grid[3].z = 1.0f;
		grid[3].w = 1.0f;

		for (long i = 0; i < g_scenario->screen_effect_count; ++i)
		{
			s_scenario_screen_effect const *entry = g_scenario->screen_effects + i;
			if (entry->effect_tag != NONE &&
				(entry->interpolators[0] != NONE || entry->interpolators[1] != NONE))
			{
				weights[0] = 0.0f;
				weights[1] = 0.0f;
				weights[2] = 0.0f;
				weights[3] = 0.0f;
				if (entry->interpolators[0] != NONE)
					weights[0] = interpolator_evaluate_current(entry->interpolators[0]);
				if (entry->interpolators[1] != NONE)
					weights[1] = interpolator_evaluate_current(entry->interpolators[1]);
				if (weights[0] != 0.0f || weights[1] != 0.0f)
					screen_effect_draw(entry->effect_tag, weights, 2, 2, grid);
			}
		}
	}
}

#define k_default_bloom_threshold 0.9f
#define k_bloom_blur_passes 3.992f
#define k_bloom_blur_falloff 0.25f

// Draws the effects over the finished picture: bloom, then the scenario's screen effects, then lens flares, which add
// their light. First resets the view's exposure if it has one.
// @retail 0x13870
void __stdcall screen_effects_draw(bool show_lens_flares, bool draw_bloom)
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	if (g_frame_storage.exposure)
	{
		g_frame_storage.exposure->curve.histogram_index = g_frame_storage.index;
		exposure_update(g_frame_storage.exposure, g_exposure_histogram_table, _exposure_mode_reset);
	}
	s_exposure_state *state = g_frame_storage.exposure;
	if (draw_bloom)
	{
		real strength = 0.0f;
		real strength_adjustment = 0.0f;
		real brightness_threshold = k_default_bloom_threshold;
		bloom_get_current_settings(&strength, &strength_adjustment);
		if (state)
			brightness_threshold = (1.0f - (1.0f - state->curve.range.smoothed_high)) * k_default_bloom_threshold;
		if (strength > 0.0f)
		{
			real scaled = (strength_adjustment + 1.0f) * strength * 0.5f;
			strength = PIN(scaled, 0.0f, 1.0f);
			if (g_render_view_storage.view_context.gamma_weight > 0.0f)
			{
				brightness_threshold = (g_render_view_storage.view_context.brightness_threshold - brightness_threshold) * g_render_view_storage.view_context.gamma_weight + brightness_threshold;
				strength = (g_render_view_storage.view_context.bloom_strength - strength) * g_render_view_storage.view_context.gamma_weight + strength;
			}
			render_filter_bloom(k_bloom_blur_passes, brightness_threshold, strength, k_bloom_blur_falloff,
				0.0f, true, g_frame_parameters.mode == _frame_mode_without_lens_flares);
		}
	}
	scenario_screen_effects_draw();
	if (show_lens_flares)
		lens_flares_render_additive();
}

// Limits a number to a range.
PRIVATE inline real clamp_real(real x, real low, real high)
{
	return low > x ? low : x > high ? high : x;
}

// Evaluates a light beam curve at the given position, or returns zero for missing data.
// Numeric curves map the fraction to their bounds. Color curves keep it.
// angle_time blends two ranges and gives the fraction directly for a two-range constant.
PRIVATE __forceinline real light_beam_evaluate_curve(s_tag_data const *curve, real position_fraction, real angle_time)
{
	if (!curve->address || curve->size <= 0)
		return 0.0f;
	real value = tag_function_evaluate_fraction(curve, position_fraction, angle_time);
	s_function_header *data = (s_function_header *)curve->address;
	if (!(data->flags & k_function_output_kind_mask))
	{
		real low = data->minimum;
		real high = data->maximum;
		value = low + (high - low) * clamp_real(value, 0.0f, 1.0f);
	}
	return value;
}

#define k_light_beam_width_tolerance 0.0001f
#define k_light_beam_minimum_width_ratio (1.0f / 256.0f)

// Draws a queued light beam: rows of sprites whose width, color and opacity follow curves.
// @retail 0x4f010
void __stdcall light_beam_draw(void *payload)
{
	s_sprite_strip_point points[k_sprite_strip_limit];
	s_light_beam_request *state = (s_light_beam_request *)payload;
	if (state->tag_index == NONE)
		return;
	s_light_beam_definition_view *definition = (s_light_beam_definition_view *)g_tag_instances[state->tag_index & k_tag_index_mask].bytes;
	s_tag_array const *groups = &definition->groups;
	if (groups->count <= 0)
		return;
	// The beam fades with distance only if fade_end exceeds fade_start.
	real fade = 1.0f;
	vector3f direction;
	direction.i = g_render_view_storage.camera.position.x - state->position.x;
	direction.j = g_render_view_storage.camera.position.y - state->position.y;
	direction.k = g_render_view_storage.camera.position.z - state->position.z;
	real distance = vector3f_normalize_get_length(&direction);
	if (definition->fade_end > definition->fade_start)
	{
		if (0.0f > ((definition->fade_end - distance) / (definition->fade_end - definition->fade_start)))
			fade = 0.0f;
		else if (((definition->fade_end - distance) / (definition->fade_end - definition->fade_start)) > 1.0f)
			fade = 1.0f;
		else
			fade = ((definition->fade_end - distance) / (definition->fade_end - definition->fade_start));
	}
	fade *= state->opacity;
	if (!(fade > 0.0f))
		return;
	g_sprite_render_state_dirty = true;
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	for (long group = 0; group < groups->count; ++group)
	{
		s_light_beam_group *entry = TABLE_ENTRY(s_light_beam_group, groups->address, group);
		if (entry->point_count > 0)
		{
			// The curves have two inputs: the place along the beam and a time derived from the angle at which
			// the beam is seen.
			bool fades_at_scene = (bool)((entry->flags >> _light_beam_reads_scene_depth_bit) & 1);
			real facing = fabsf(dot3f(&direction, &state->direction));
			real angle_input = clamp_real(1.0f - facing, 0.0f, 1.0f);
			real time = 1.0f - tag_function_evaluate_fraction(&entry->angle_to_time, angle_input, 0.0f);
			long count = entry->point_count;
			real stretch_weight = 0.0f, rotation_cosine = 1.0f, rotation_sine = 0.0f;
			real size_scales[2] = {1.0f, 1.0f};
			s_light_beam_position *positions = NULL;
			real step = 1.0f / (real)(count - 1);
			real width_multiplier = 1.0f, current_width = 1.0f, inverse_width_difference = 1.0f, position_offset = 0.0f;
			s_tag_array const *samples = &entry->positions;
			if (samples->count == count)
				positions = (s_light_beam_position *)samples->address;
			if (entry->spacing_flags & k_light_beam_spacing_follows_width_flag)
			{
				// Limit the end width ratio to 256 to 1 before computing the width multiplier per step.
				real first = tag_function_evaluate(&entry->width, 0.0f, time);
				real second = tag_function_evaluate(&entry->width, 1.0f, time);
				if (second > first)
				{
					real minimum = second * k_light_beam_minimum_width_ratio;
					first = first > minimum ? first : minimum;
				}
				else
				{
					real minimum = first * k_light_beam_minimum_width_ratio;
					second = second > minimum ? second : minimum;
				}
				if (!(fabs(first) < k_light_beam_width_tolerance))
				{
					real ratio = second / first;
					width_multiplier = (real)pow(ratio, step);
				}
				current_width = first;
				if (!(fabs(first - second) < k_light_beam_width_tolerance))
					inverse_width_difference = 1.0f / (second - first);
				position_offset = 0.0f - first * inverse_width_difference;
			}
			for (long i = 0; i < entry->point_count; ++i)
			{
				real position;
				if (entry->spacing_flags & k_light_beam_spacing_is_even_flag)
					position = (real)i * step;
				else if (entry->spacing_flags & k_light_beam_spacing_follows_width_flag)
				{
					position = inverse_width_difference * current_width + position_offset;
					current_width *= width_multiplier;
				}
				else if (positions)
					position = (1.0f - time) * positions[i].start +
						positions[i].end * time;
				else
					position = 0.0f;
				// The place, size, opacity and color of this sprite
				real length = state->scale * light_beam_evaluate_curve(&entry->length, position, time);
				real width = state->scale * light_beam_evaluate_curve(&entry->width, position, time);
				real opacity = light_beam_evaluate_curve(&entry->opacity, position, time);
				beam_get_facing_stretch((byte const *)entry, (byte const *)state, i == 0, position, facing,
					&stretch_weight, &rotation_cosine, &rotation_sine, size_scales);
				real color_fraction = tag_function_evaluate_fraction(&entry->color, position, time);
				color4f color;
				if (entry->color.address && entry->color.size > 0)
					unpack_color3f(tag_function_get_packed_color(&entry->color, color_fraction), &color.rgb);
				else
					color.rgb = g_color_argb_white->rgb;
				real red = state->color.i * color.red;
				color.red = clamp_real(red, 0.0f, 1.0f);
				real green = state->color.j * color.green;
				color.green = clamp_real(green, 0.0f, 1.0f);
				real blue = state->color.k * color.blue;
				color.blue = clamp_real(blue, 0.0f, 1.0f);
				color.alpha = clamp_real(opacity * fade, 0.0f, 1.0f);
				point3f point;
				point_offset_along_vector(&state->position, &state->direction, length, &point);
				points[i].position = point;
				points[i].half_width = width * size_scales[0];
				points[i].half_height = width * size_scales[1];
				points[i].color = pack_color4f(&color);
			}
			sprite_strip_draw(entry->sprite_tag, points, entry->point_count, 0,
				rotation_cosine, rotation_sine, false, false, fades_at_scene);
		}
	}
	if (!g_sprite_render_state_dirty)
	{
		device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
	}
	g_sprite_render_state_dirty = true;
}

// Sets the initial render states for an interface quad.
PRIVATE __forceinline void interface_quad_set_render_states()
{
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_ZENABLE, 0);
	device_state_write_cached(D3DRS_ZBIAS, 0);
}

// Draws a quad with up to three bitmaps in the screen view only.
// If both the blend constants and the first bitmap are absent, it reapplies g_render_pixel_shader_definition.
// @retail 0x52040
void __stdcall interface_quad_draw(void const *request, void const *vertices)
{
	s_interface_quad_request const *quad = (s_interface_quad_request const *)request;
	if (g_frame_storage.mode != _view_mode_screen)
		return;
	interface_quad_set_render_states();
	render_state_set_blend_mode(quad->blend_mode);
	{
	short width = (short)(g_frame_storage.right - g_frame_storage.left);
	short height = (short)(g_frame_storage.bottom - g_frame_storage.top);
	real *offset = quad->offset;
	real x = offset ? offset[0] * 2.0f / width : 0.0f;
	real y = offset ? offset[1] * -2.0f / height : 0.0f;
	real inverse_x = 1.0f / width;
	// From pixels to the view, moved by the offset, and the scale of the texture coordinates
	real transform[20];
	transform[0] = inverse_x * 2.0f;
	transform[1] = 0.0f;
	transform[2] = 0.0f;
	transform[3] = x - (inverse_x + 1.0f);
	transform[4] = 0.0f;
	real inverse_y = 1.0f / height;
	transform[5] = inverse_y * -2.0f;
	transform[6] = 0.0f;
	transform[7] = inverse_y + y + 1.0f;
	transform[8] = 0.0f;
	transform[9] = 0.0f;
	transform[10] = 0.0f;
	transform[11] = 0.5f;
	transform[12] = 0.0f;
	transform[13] = 0.0f;
	transform[14] = 0.0f;
	transform[15] = 1.0f;
	transform[16] = quad->transform_scale_x;
	transform[17] = quad->transform_scale_y;
	transform[18] = 0.0f;
	transform[19] = 1.0f;
	// Each stage's flag selects weights (1, 0) when set and (0, 1) when clear.
	real constants[24];
	constants[0] = quad->vertex_constants[0];
	constants[1] = quad->vertex_constants[1];
	constants[2] = quad->vertex_constants[2];
	constants[3] = quad->vertex_constants[3];
	constants[4] = INTERFACE_QUAD_STAGE_FLAG(quad, 0) ? 1.0f : 0.0f;
	constants[5] = INTERFACE_QUAD_STAGE_FLAG(quad, 0) ? 0.0f : 1.0f;
	constants[6] = INTERFACE_QUAD_STAGE_FLAG(quad, 1) ? 1.0f : 0.0f;
	constants[7] = INTERFACE_QUAD_STAGE_FLAG(quad, 1) ? 0.0f : 1.0f;
	constants[8] = INTERFACE_QUAD_STAGE_FLAG(quad, 2) ? 1.0f : 0.0f;
	constants[9] = INTERFACE_QUAD_STAGE_FLAG(quad, 2) ? 0.0f : 1.0f;
	{
		real const *coordinates = quad->coordinates[0];
		constants[10] = coordinates ? coordinates[0] : 0.0f;
		constants[11] = coordinates ? coordinates[1] : 0.0f;
	}
	{
		real const *coordinates = quad->coordinates[1];
		constants[12] = coordinates ? coordinates[0] : 0.0f;
		constants[13] = coordinates ? coordinates[1] : 0.0f;
	}
	{
		real const *coordinates = quad->coordinates[2];
		constants[14] = coordinates ? coordinates[0] : 0.0f;
		constants[15] = coordinates ? coordinates[1] : 0.0f;
	}
	constants[16] = quad->shader_scale_x;
	constants[17] = quad->shader_scale_y;
	constants[18] = quad->extra_constants[0];
	constants[19] = quad->extra_constants[1];
	constants[20] = quad->extra_constants[2];
	constants[21] = quad->extra_constants[3];
	constants[22] = 0.0f;
	constants[23] = 0.0f;
	D3DDevice_SetVertexShaderConstant(_vertex_constant_screen_transform, transform, 5);
	D3DDevice_SetVertexShaderConstant(_vertex_constant_interface_quad, constants, 6);
	}
	// The bitmaps, up to the first that is missing
	short stage = 0;
	do
	{
		s_bitmap_element *bitmap = quad->bitmaps[stage];
		if (!bitmap)
			break;
		g_texture_stage_storage.textures[_texture_stage_row_next_draw][stage] = bitmap_get_texture_wait((s_bitmap_view *)bitmap, 0.0f);
		int texture_height = bitmap->height;
		g_texture_stage_dimensions.width[stage] = bitmap->width;
		g_texture_stage_dimensions.height[stage] = texture_height;
		sampler_state_write(stage, D3DTSS_ADDRESSU, quad->wrap[stage] ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, quad->wrap[stage] ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, quad->point_sampled ? D3DTEXF_POINT : D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, quad->point_sampled ? D3DTEXF_POINT : D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, quad->point_sampled ? D3DTEXF_POINT : D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
		sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
		sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
		sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
		sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
		++stage;
	} while (stage < (int)k_interface_quad_stage_count);
	vertex_shader_select_global_variant(0, 0, _global_vertex_shader_interface_quad);
	select_immediate_descriptor(_vertex_layout_screen_quad);
	vertex_shader_apply(g_shader_cache.binding_cache);
	s_quad_blend_constants const *record = quad->blend_constants;
	if (record)
	{
		// One bitmap whose channels choose between four colors, such as a bar that fills up
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA);
		device_state_write_cached(D3DRS_BLENDCOLOR, record->blend_color);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, k_alpha_kill_on);
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount =
			4 | k_combiner_constants_per_stage | k_combiner_choose_by_high_bit;
		g_render_pixel_shader_definition.PSConstant0[0] = record->colors[0];
		// Stage 0 replaces the second color's opacity with 1 / max(1, 8 * alpha_scale).
		// It uses this value and the bitmap's blue channel to set the weight for mixing
		// the first two colors in stage 1. Stage 1 gets the original second color.
		// Stage 2 adds or subtracts a share of the fourth color and sets a new alpha.
		// Its high bit selects the third color or the mixed result in stage 3.
		real scaled = record->alpha_scale * 8.0f;
		real denominator = scaled > 1.0f ? scaled : 1.0f;
		g_render_pixel_shader_definition.PSConstant1[0] = (record->colors[1] & k_pixel32_rgb_mask) | pack_alpha(1.0f / denominator);
		g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_constant1 | k_combiner_alpha, _combiner_texture0,
			_combiner_constant1 | k_combiner_alpha, _combiner_texture0);
		g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(
			_combiner_constant0 | k_combiner_alpha, _combiner_one,
			_combiner_texture0 | k_combiner_signed_negated, _combiner_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_quadrupled;
		g_render_pixel_shader_definition.PSRGBOutputs[0] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_quadrupled;
		g_render_pixel_shader_definition.PSConstant0[1] = record->colors[0];
		g_render_pixel_shader_definition.PSConstant1[1] = record->colors[1];
		g_render_pixel_shader_definition.PSAlphaInputs[1] =
			PS_COMBINERINPUTS(_combiner_temporary0 | k_combiner_expanded_negated, _combiner_one, 0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[1] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(
			_combiner_temporary0 | k_combiner_inverted | k_combiner_alpha, _combiner_constant0,
			_combiner_temporary0 | k_combiner_alpha, _combiner_constant1);
		g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSConstant0[2] = record->colors[0];
		g_render_pixel_shader_definition.PSConstant1[2] = record->colors[3];
		g_render_pixel_shader_definition.PSAlphaInputs[2] = PS_COMBINERINPUTS(
			_combiner_texture0, _combiner_one,
			_combiner_constant1 | k_combiner_half_minus | k_combiner_alpha, _combiner_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSRGBInputs[2] =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one, _combiner_temporary0 | k_combiner_alpha, 0) |
			(record->subtracts_fourth_color ? _combiner_constant1 | k_combiner_signed_negated : _combiner_constant1);
		g_render_pixel_shader_definition.PSRGBOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSConstant0[3] = record->colors[2];
		g_render_pixel_shader_definition.PSConstant1[3] = record->blend_color;
		g_render_pixel_shader_definition.PSAlphaInputs[3] = PS_COMBINERINPUTS(
			_combiner_constant1 | k_combiner_alpha, _combiner_one,
			_combiner_constant0 | k_combiner_alpha, _combiner_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[3] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_choose_product;
		g_render_pixel_shader_definition.PSRGBInputs[3] =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one, _combiner_constant0, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[3] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_choose_product;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_texture0 | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	}
	else if (quad->bitmaps[0])
	{
		// Up to three bitmaps have a color and an alpha each. The default white is stored as a point.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		// This form stands to match the original's code.
		g_render_pixel_shader_definition.PSTextureModes = (((quad->bitmaps[2] != 0) << (long)k_texture_mode_bits) |
			(quad->bitmaps[1] != 0)) << (long)k_texture_mode_bits | (quad->bitmaps[0] != 0);
		color4f colors[k_interface_quad_stage_count];
		color3f const *color0 = quad->colors[0].color;
		memcpy(&colors[0].rgb, color0 ? color0 : (color3f const *)g_color_rgb_white, sizeof(color3f));
		color3f const *color1 = quad->colors[1].color;
		memcpy(&colors[1].rgb, color1 ? color1 : (color3f const *)g_color_rgb_white, sizeof(color3f));
		color3f const *color2 = quad->colors[2].color;
		memcpy(&colors[2].rgb, color2 ? color2 : (color3f const *)g_color_rgb_white, sizeof(color3f));
		real const *alpha0 = quad->alphas[0];
		colors[0].alpha = alpha0 ? *alpha0 : 1.0f;
		real const *alpha1 = quad->alphas[1];
		colors[1].alpha = alpha1 ? *alpha1 : 1.0f;
		real const *alpha2 = quad->alphas[2];
		colors[2].alpha = alpha2 ? *alpha2 : 1.0f;
		g_render_pixel_shader_definition.PSConstant0[0] = pack_color4f(&colors[0]);
		g_render_pixel_shader_definition.PSConstant1[0] = pack_color4f(&colors[1]);
		g_render_pixel_shader_definition.PSConstant0[1] = pack_color4f(&colors[2]);
		g_render_pixel_shader_definition.PSConstant0[4] = pack_color4f(&quad->constant_color);
		g_render_pixel_shader_definition.PSConstant0[5] = pack_color4f(&quad->constant_color);
		g_render_pixel_shader_definition.PSConstant0[6] = pack_color4f(&quad->constant_color);
		g_render_pixel_shader_definition.PSConstant0[7] = pack_color4f(&quad->constant_color);
		g_render_pixel_shader_definition.PSRGBOutputs[0] =
			COMBINER_PRODUCT_TO(_combiner_texture0) | COMBINER_SECOND_PRODUCT_TO(_combiner_texture1);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] =
			COMBINER_PRODUCT_TO(_combiner_texture0) | COMBINER_SECOND_PRODUCT_TO(_combiner_texture1);
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0, _combiner_texture1, _combiner_constant1);
		g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha,
			_combiner_texture1 | k_combiner_alpha, _combiner_constant1 | k_combiner_alpha);
		g_render_pixel_shader_definition.PSRGBInputs[1] =
			PS_COMBINERINPUTS(_combiner_texture2, _combiner_constant0, _combiner_texture0, _combiner_vertex_color);
		g_render_pixel_shader_definition.PSRGBOutputs[1] =
			COMBINER_PRODUCT_TO(_combiner_texture2) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSAlphaInputs[1] = PS_COMBINERINPUTS(
			_combiner_texture2 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha,
			_combiner_texture0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha);
		g_render_pixel_shader_definition.PSAlphaOutputs[1] =
			COMBINER_PRODUCT_TO(_combiner_texture2) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary0);
		// The first two stages tint each bitmap, including alpha. All but difference mode start
		// with the first tinted bitmap multiplied by the vertex color and alpha.
		short count = 2;
		if (quad->bitmaps[1])
		{
			switch (quad->second_stage_mode)
			{
			case _interface_quad_combine_add:
				g_render_pixel_shader_definition.PSRGBInputs[2] =
					PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one, _combiner_texture1, _combiner_one);
				g_render_pixel_shader_definition.PSRGBOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
				g_render_pixel_shader_definition.PSAlphaInputs[2] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_one,
					_combiner_texture1 | k_combiner_alpha, _combiner_one);
				g_render_pixel_shader_definition.PSAlphaOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
				break;
			case _interface_quad_combine_multiply:
				g_render_pixel_shader_definition.PSRGBInputs[2] =
					PS_COMBINERINPUTS(_combiner_temporary0, _combiner_texture1, 0, 0);
				g_render_pixel_shader_definition.PSRGBOutputs[2] = COMBINER_PRODUCT_TO(_combiner_temporary0);
				g_render_pixel_shader_definition.PSAlphaInputs[2] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_texture1 | k_combiner_alpha, 0, 0);
				g_render_pixel_shader_definition.PSAlphaOutputs[2] = COMBINER_PRODUCT_TO(_combiner_temporary0);
				break;
			case _interface_quad_combine_subtract:
				g_render_pixel_shader_definition.PSRGBInputs[2] = PS_COMBINERINPUTS(
					_combiner_temporary0, _combiner_one,
					_combiner_texture1 | k_combiner_signed_negated, _combiner_one);
				g_render_pixel_shader_definition.PSRGBOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
				g_render_pixel_shader_definition.PSAlphaInputs[2] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_one,
					_combiner_texture1 | k_combiner_signed_negated | k_combiner_alpha, _combiner_one);
				g_render_pixel_shader_definition.PSAlphaOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
				break;
			case _interface_quad_combine_multiply_and_double:
				g_render_pixel_shader_definition.PSRGBInputs[2] =
					PS_COMBINERINPUTS(_combiner_temporary0, _combiner_texture1, 0, 0);
				g_render_pixel_shader_definition.PSRGBOutputs[2] =
					COMBINER_PRODUCT_TO(_combiner_temporary0) | k_combiner_result_doubled;
				g_render_pixel_shader_definition.PSAlphaInputs[2] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_texture1 | k_combiner_alpha, 0, 0);
				g_render_pixel_shader_definition.PSAlphaOutputs[2] =
					COMBINER_PRODUCT_TO(_combiner_temporary0) | k_combiner_result_doubled;
				break;
			case _interface_quad_combine_dot_product:
				g_render_pixel_shader_definition.PSRGBInputs[2] =
					PS_COMBINERINPUTS(_combiner_temporary0, _combiner_texture1, 0, 0);
				g_render_pixel_shader_definition.PSRGBOutputs[2] =
					COMBINER_PRODUCT_TO(_combiner_temporary0) | k_combiner_dot_product;
				g_render_pixel_shader_definition.PSAlphaInputs[2] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_texture1 | k_combiner_alpha, 0, 0);
				g_render_pixel_shader_definition.PSAlphaOutputs[2] = COMBINER_PRODUCT_TO(_combiner_temporary0);
				break;
			case _interface_quad_combine_difference:
				// Difference mode uses four stages for the second bitmap.
				// Stage 2 puts the difference of the blue channels plus one half in alpha.
				// It puts the opposite difference of the alpha channels plus one half in RGB.
				// Stage 3 uses the high bit of alpha to choose which value to square and quadruple.
				// Stage 4 uses the new alpha's high bit to choose zero or the square of
				// twice that alpha minus one. Stage 5 averages the two results into RGB.
				g_render_pixel_shader_definition.PSAlphaInputs[2] = PS_COMBINERINPUTS(
					_combiner_texture0, _combiner_one, _combiner_texture1 | k_combiner_half_minus, _combiner_one);
				g_render_pixel_shader_definition.PSAlphaOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
				g_render_pixel_shader_definition.PSRGBInputs[2] = PS_COMBINERINPUTS(
					_combiner_texture1 | k_combiner_alpha, _combiner_one,
					_combiner_texture0 | k_combiner_half_minus | k_combiner_alpha, _combiner_one);
				g_render_pixel_shader_definition.PSRGBOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
				g_render_pixel_shader_definition.PSAlphaInputs[3] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_temporary0 | k_combiner_alpha,
					_combiner_temporary0, _combiner_temporary0);
				g_render_pixel_shader_definition.PSAlphaOutputs[3] =
					COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_choose_product | k_combiner_result_quadrupled;
				g_render_pixel_shader_definition.PSRGBInputs[3] = 0;
				g_render_pixel_shader_definition.PSRGBOutputs[3] = 0;
				g_render_pixel_shader_definition.PSAlphaInputs[4] = PS_COMBINERINPUTS(
					0, 0,
					_combiner_temporary0 | k_combiner_expanded | k_combiner_alpha, _combiner_temporary0 | k_combiner_expanded | k_combiner_alpha);
				g_render_pixel_shader_definition.PSAlphaOutputs[4] =
					COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_choose_product;
				g_render_pixel_shader_definition.PSRGBInputs[4] = 0;
				g_render_pixel_shader_definition.PSRGBOutputs[4] = 0;
				count = 5;
				g_render_pixel_shader_definition.PSAlphaInputs[5] = 0;
				g_render_pixel_shader_definition.PSAlphaOutputs[5] = COMBINER_SUM_TO(_combiner_temporary0);
				g_render_pixel_shader_definition.PSRGBInputs[5] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_one_half,
					_combiner_temporary1 | k_combiner_alpha, _combiner_one_half);
				g_render_pixel_shader_definition.PSRGBOutputs[5] = COMBINER_SUM_TO(_combiner_temporary0);
				break;
			}
			++count;
		}
		// Addition after difference scales the previous RGB by constant_color, or zero if
		// the second bitmap is missing. Here vertex_color_scales_third_bitmap also multiplies
		// stage 2's tinted RGB by the vertex color. A missing second bitmap prevents binding the third.
		if (quad->bitmaps[2])
		{
			switch (quad->third_stage_mode)
			{
			case _interface_quad_combine_add:
				if (quad->second_stage_mode == _interface_quad_combine_difference)
					g_render_pixel_shader_definition.PSRGBInputs[count] =
						PS_COMBINERINPUTS(_combiner_temporary0, _combiner_constant0, _combiner_texture2, 0) |
						(quad->vertex_color_scales_third_bitmap ? _combiner_vertex_color : _combiner_one);
				else
					g_render_pixel_shader_definition.PSRGBInputs[count] =
						PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one, _combiner_texture2, _combiner_one);
				g_render_pixel_shader_definition.PSRGBOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
				g_render_pixel_shader_definition.PSAlphaInputs[count] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_one,
					_combiner_texture2 | k_combiner_alpha, _combiner_one);
				g_render_pixel_shader_definition.PSAlphaOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
				break;
			case _interface_quad_combine_multiply:
				g_render_pixel_shader_definition.PSRGBInputs[count] =
					PS_COMBINERINPUTS(_combiner_temporary0, _combiner_texture2, 0, 0);
				g_render_pixel_shader_definition.PSRGBOutputs[count] = COMBINER_PRODUCT_TO(_combiner_temporary0);
				g_render_pixel_shader_definition.PSAlphaInputs[count] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_texture2 | k_combiner_alpha, 0, 0);
				g_render_pixel_shader_definition.PSAlphaOutputs[count] = COMBINER_PRODUCT_TO(_combiner_temporary0);
				break;
			case _interface_quad_combine_subtract:
				g_render_pixel_shader_definition.PSRGBInputs[count] = PS_COMBINERINPUTS(
					_combiner_temporary0, _combiner_one,
					_combiner_texture2 | k_combiner_signed_negated, _combiner_one);
				g_render_pixel_shader_definition.PSRGBOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
				g_render_pixel_shader_definition.PSAlphaInputs[count] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_one,
					_combiner_texture2 | k_combiner_signed_negated | k_combiner_alpha, _combiner_one);
				g_render_pixel_shader_definition.PSAlphaOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
				break;
			case _interface_quad_combine_multiply_and_double:
				g_render_pixel_shader_definition.PSRGBInputs[count] =
					PS_COMBINERINPUTS(_combiner_temporary0, _combiner_texture2, 0, 0);
				g_render_pixel_shader_definition.PSRGBOutputs[count] =
					COMBINER_PRODUCT_TO(_combiner_temporary0) | k_combiner_result_doubled;
				g_render_pixel_shader_definition.PSAlphaInputs[count] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_texture2 | k_combiner_alpha, 0, 0);
				g_render_pixel_shader_definition.PSAlphaOutputs[count] =
					COMBINER_PRODUCT_TO(_combiner_temporary0) | k_combiner_result_doubled;
				break;
			case _interface_quad_combine_dot_product:
				g_render_pixel_shader_definition.PSRGBInputs[count] =
					PS_COMBINERINPUTS(_combiner_temporary0, _combiner_texture2, 0, 0);
				g_render_pixel_shader_definition.PSRGBOutputs[count] =
					COMBINER_PRODUCT_TO(_combiner_temporary0) | k_combiner_dot_product;
				g_render_pixel_shader_definition.PSAlphaInputs[count] = PS_COMBINERINPUTS(
					_combiner_temporary0 | k_combiner_alpha, _combiner_texture2 | k_combiner_alpha, 0, 0);
				g_render_pixel_shader_definition.PSAlphaOutputs[count] = COMBINER_PRODUCT_TO(_combiner_temporary0);
				break;
			}
			++count;
		}
		g_render_pixel_shader_definition.PSCombinerCount =
			(long)(k_combiner_constants_per_stage | k_combiner_choose_by_high_bit) | count;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	}
	// Every blend mode uses the same layout for the four corners.
	D3DDevice::SetPixelShaderProgram(&g_render_pixel_shader_definition);
	device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache,
		render_globals_get()->vertex_shaders[_global_vertex_shader_interface_quad].tag_index, 0);
	vertex_format_select_immediate(_vertex_layout_screen_quad);
	vertex_shader_apply(g_shader_cache.binding_cache);
	texture_stages_apply();
	push_buffer_draw_vertices((long)sizeof(s_interface_quad_vertex), 0, _push_buffer_quads, k_quad_corner_count,
		(t_vertex_fill_callback)screen_quad_fill_vertices, (void *)vertices);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
}

enum
{
	k_contrail_supported_shader_mode = 1,
	/* flags of contrail_set_shader, neither of which its only caller sets */
	k_contrail_keeps_strength_flag = 4,  /* leaves the alpha of the vertices out */
	k_contrail_in_camera_space_flag = 0x20,
};

// Sets the bitmap, blend mode, transform and pixel shader for a contrail, a ribbon trailing a moving object.
// Only shader mode 1 changes the drawing state.
// @retail 0x52d40
void contrail_set_shader(long bitmap_index, byte *shader, long tag, dword flags)
{
	switch (((s_contrail_shader *)shader)->mode)
	{
	case k_contrail_supported_shader_mode:
		break;
	default:
		return;
	}
	bool has_bright_core = (((s_contrail_shader *)shader)->combiner_flags & k_contrail_has_bright_core_flag) != 0;
	texture_stage_bind_tag_bitmap(tag, (short)bitmap_index, 0, 0.0f);
	// Without the flag the result is D3DTADDRESS_WRAP, with it D3DTADDRESS_CLAMP.
	sampler_state_write(0, D3DTSS_ADDRESSU, (((s_contrail_shader *)shader)->sampler_flags & k_contrail_clamps_u_flag) | D3DTADDRESS_WRAP);
	sampler_state_write(0, D3DTSS_ADDRESSV, ((((s_contrail_shader *)shader)->sampler_flags & k_contrail_clamps_v_flag) | 2) >> 1);
	sampler_state_write(0, D3DTSS_MAGFILTER, ((s_contrail_shader *)shader)->sampler_flags & k_contrail_unsmoothed_flag ? D3DTEXF_POINT : D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MINFILTER, ((s_contrail_shader *)shader)->sampler_flags & k_contrail_unsmoothed_flag ? D3DTEXF_POINT : D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MIPFILTER, ((s_contrail_shader *)shader)->sampler_flags & k_contrail_unsmoothed_flag ? D3DTEXF_POINT : D3DTEXF_LINEAR);
	sampler_clear_adjustments(0);
	// The ribbon tests scene depth without changing it.
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_STENCILENABLE, 0);
	device_state_write_cached(D3DRS_ZENABLE, D3DZB_USEW);
	device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	render_state_set_blend_mode(((s_contrail_shader *)shader)->blend_mode);
	if (!(fabs(g_stipple_opacity - 1.0f) < k_stipple_opacity_tolerance))
	{
		D3DDevice_SetStipple(stipple_pattern_for_opacity(1.0f));
		g_stipple_opacity = 1.0f;
	}
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache,
		render_globals_get()->vertex_shaders[_global_vertex_shader_textured_shapes].tag_index, 0);
	// Only ribbons in camera space need the camera's transform.
	real transform[12] = {1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
	if (flags & k_contrail_in_camera_space_flag)
	{
		transform[0] = g_frame_storage.rotation[0];
		transform[1] = g_frame_storage.rotation[3];
		transform[2] = g_frame_storage.rotation[6];
		transform[3] = g_frame_storage.camera.position.x;
		transform[4] = g_frame_storage.rotation[1];
		transform[5] = g_frame_storage.rotation[4];
		transform[6] = g_frame_storage.rotation[7];
		transform[7] = g_frame_storage.camera.position.y;
		transform[8] = g_frame_storage.rotation[2];
		transform[9] = g_frame_storage.rotation[5];
		transform[10] = g_frame_storage.rotation[8];
		transform[11] = g_frame_storage.camera.position.z;
	}
	D3DDevice_SetVertexShaderConstant(_vertex_constant_shape_transform, transform, 3);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
		_combiner_texture0 | k_combiner_alpha, _combiner_one,
		_combiner_one, _combiner_second_vertex_color | k_combiner_alpha);
	g_render_pixel_shader_definition.PSAlphaOutputs[0] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_vertex_color);
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	short count;
	if (has_bright_core)
	{
		// Each RGB channel blends from bitmap^4 to bitmap by the second vertex color.
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_texture0, 0, 0);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSRGBInputs[1] =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_temporary0, 0, 0);
		g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSRGBInputs[2] = PS_COMBINERINPUTS(
			_combiner_second_vertex_color | k_combiner_inverted, _combiner_temporary0,
			_combiner_second_vertex_color, _combiner_texture0);
		g_render_pixel_shader_definition.PSRGBOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
		count = 3;
	}
	else
	{
		// The bitmap times the color
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_second_vertex_color, 0, 0);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		count = 1;
	}
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	// Stage 0 copies the second vertex color's alpha into the first color register.
	// Unless k_contrail_keeps_strength_flag is set, the blend mode determines how that alpha fades the trail.
	// A bright core puts the fade in stage 3 instead of 1. Unlisted modes leave the stage empty.
	if (!(flags & k_contrail_keeps_strength_flag))
	{
		switch (((s_contrail_shader *)shader)->blend_mode)
		{
		case _blend_mode_alpha:
			g_render_pixel_shader_definition.PSAlphaInputs[count] = PS_COMBINERINPUTS(
				_combiner_temporary0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha, 0, 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
			break;
		case _blend_mode_multiply:
		case _blend_mode_minimum:
			g_render_pixel_shader_definition.PSRGBInputs[count] = PS_COMBINERINPUTS(
				_combiner_temporary0, _combiner_vertex_color | k_combiner_alpha,
				_combiner_one, _combiner_vertex_color | k_combiner_inverted | k_combiner_alpha);
			g_render_pixel_shader_definition.PSRGBOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
			break;
		case _blend_mode_double_multiply:
			g_render_pixel_shader_definition.PSRGBInputs[count] = PS_COMBINERINPUTS(
				_combiner_temporary0, _combiner_vertex_color | k_combiner_alpha,
				_combiner_one_half, _combiner_vertex_color | k_combiner_inverted | k_combiner_alpha);
			g_render_pixel_shader_definition.PSRGBOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
			break;
		case _blend_mode_add:
		case _blend_mode_subtract:
		case _blend_mode_maximum:
			g_render_pixel_shader_definition.PSRGBInputs[count] =
				PS_COMBINERINPUTS(_combiner_temporary0, _combiner_vertex_color | k_combiner_alpha, 0, 0);
			g_render_pixel_shader_definition.PSRGBOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
			break;
		case _blend_mode_premultiplied_alpha:
			g_render_pixel_shader_definition.PSAlphaInputs[count] = PS_COMBINERINPUTS(
				_combiner_temporary0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha, 0, 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSRGBInputs[count] =
				PS_COMBINERINPUTS(_combiner_temporary0, _combiner_vertex_color | k_combiner_alpha, 0, 0);
			g_render_pixel_shader_definition.PSRGBOutputs[count] = COMBINER_SUM_TO(_combiner_temporary0);
			break;
		}
		++count;
	}
	g_render_pixel_shader_definition.PSCombinerCount = count;
	combiner_program_set(&g_render_pixel_shader_definition);
}

#include "font_cache_characters.h"

// Invalidates cached glyph entries without clearing the bitmap pixels. The loop visits four entries at a
// time to match the original's code.
// @retail 0x1f2b0
void font_render_cache_clear()
{
	if (g_glyph_cache.active)
		for (long i = 0; i < k_glyph_entry_count; i += 4)
		{
			if ((dword)g_glyph_cache.entries[i].character_index != (dword)NONE)
			{
				long index = i;
				font_render_entry_clear(index);
			}
			if ((dword)g_glyph_cache.entries[i + 1].character_index != (dword)NONE)
			{
				long index = i + 1;
				font_render_entry_clear(index);
			}
			if ((dword)g_glyph_cache.entries[i + 2].character_index != (dword)NONE)
			{
				long index = i + 2;
				font_render_entry_clear(index);
			}
			if ((dword)g_glyph_cache.entries[i + 3].character_index != (dword)NONE)
			{
				long index = i + 3;
				font_render_entry_clear(index);
			}
		}
}

// Queues marked geometry and object widgets for a camera, light or object shadow.
// Only the camera resets the transparent queue and submits attached effects, depth groups
// and placements. The main menu queues particles through effects. layer_mode is an e_depth_layer_mode.
// @retail 0x40e90
void render_queues_build(long layer_mode)
{
	// Entries crossing the plane qualify for both layers. First-person entries bypass this mask.
	long mask;
	if (!layer_mode)
		mask = NONE;
	else
		mask = layer_mode == _depth_layer_near ? VISIBLE_ENTRY_FLAG(_visible_entry_is_behind_plane_bit) : VISIBLE_ENTRY_FLAG(_visible_entry_is_in_front_of_plane_bit);
	s_visibility_query *query = g_visible_geometry.list.query;
	long group = query->mode;
	if (!group)
	{
		g_render_queues.groups[_render_queue_view].count = 0;
		g_render_queues.groups[_render_queue_view].first = 0;
		g_render_queues.groups[_render_queue_view].flags = 0;
		g_transparent_queue.count = 0;
		g_transparent_queue.first_draw_index = 0;
	}
	else
	{
		g_render_queues.groups[_render_queue_lit].count = 0;
		g_render_queues.groups[_render_queue_lit].first = 0;
		g_render_queues.groups[_render_queue_lit].flags = 0;
		g_render_queues.groups[_render_queue_shadow_casters].count = 0;
		g_render_queues.groups[_render_queue_shadow_casters].first = 0;
		g_render_queues.groups[_render_queue_shadow_casters].flags = 0;
	}
	visible_objects_submit_attachments((short)group, (s_visibility_object_lists const *)query);
	visible_entries_queue_marked_parts(group, mask, k_no_depth_group);
	if (!group)
	{
		if (g_current_game->game_mode != _game_mode_main_menu)
		{
			effects_submit_visible_parts();
			particle_systems_queue_for_view(false);
			transparent_queue_add_merged_groups();
			transparent_queue_add_overlay_groups(mask);
			placement_submit_visible();
		}
		else
		{
			effects_submit_for_menu();
			transparent_queue_add_merged_groups();
			transparent_queue_add_overlay_groups(mask);
			placement_submit_visible();
		}
	}
}

/* Room for the pixels of one character, in the format of the font bitmap */
enum
{
	k_character_pixel_limit = 4096,
	k_transparent_white = 0x0fff,  /* 4 bits of alpha and of each color */
};

// Caches a character in the font bitmap, line by line. Wrapping to the top clears
// the remaining entries. The character keeps its slot even if the lock returns no pixels.
// @retail 0x1f5c0
void __stdcall font_render_cache_add_character(long character_index)
{
	// On the console neither the decoder nor the row copy checks that the pixels fit.
	word pixels[k_character_pixel_limit];
	if (font_cache_character_render_index_get(character_index) != NONE)
		return;
	s_font_character_header *header = font_cache_character_get_header(character_index);
	// The port checks for missing or excess pixels first. The console assigns the slot unchecked.
	PORT_LEAVE_IF(!font_cache_character_copy_pixels(character_index, pixels));
	bool removed = false;
	// A new line when the character does not fit behind the last one
	if (header->width + g_glyph_cache.cursor.fields.x > k_glyph_bitmap_size)
	{
		g_glyph_cache.cursor.fields.x = 1;
		g_glyph_cache.y += g_glyph_cache.line_height;
		g_glyph_cache.line_height = 0;
	}
	// The top again when the line does not fit, without any of the remaining characters
	if (header->height + g_glyph_cache.y > k_glyph_bitmap_size)
	{
		g_glyph_cache.y = 1;
		g_glyph_cache.cursor.fields.x = 1;
		g_glyph_cache.line_height = 0;
		while (g_glyph_cache.oldest != g_glyph_cache.cursor.fields.next && font_render_entry_get(g_glyph_cache.oldest)->position.y > 0)
		{
			removed = true;
			font_render_entry_clear(g_glyph_cache.oldest);
			g_glyph_cache.oldest = (g_glyph_cache.oldest + 1) & k_glyph_entry_mask;
		}
	}
	// A higher line, without the characters that it reaches
	if (header->height + 1 > g_glyph_cache.line_height)
	{
		long old_end = g_glyph_cache.y + g_glyph_cache.line_height;
		long new_end = g_glyph_cache.y + header->height;
		while (g_glyph_cache.oldest != g_glyph_cache.cursor.fields.next
			&& font_render_entry_get(g_glyph_cache.oldest)->position.y >= old_end
			&& font_render_entry_get(g_glyph_cache.oldest)->position.y < new_end)
		{
			removed = true;
			font_render_entry_clear(g_glyph_cache.oldest);
			g_glyph_cache.oldest = (g_glyph_cache.oldest + 1) & k_glyph_entry_mask;
		}
		g_glyph_cache.line_height = header->height + 1;
	}
	// Take off the oldest character if need be to keep one entry free
	if ((short)((g_glyph_cache.cursor.fields.next + 1) & k_glyph_entry_mask) == g_glyph_cache.oldest)
	{
		removed = true;
		font_render_entry_clear(g_glyph_cache.oldest);
		g_glyph_cache.oldest = (g_glyph_cache.oldest + 1) & k_glyph_entry_mask;
	}
	// The new entry
	long slot = g_glyph_cache.cursor.fields.next;
	if (character_index != NONE)
		font_character_at_index(character_index)->render_index = slot;
	font_render_entry_get(slot)->character_index = character_index;
	font_render_entry_get(slot)->position.x = g_glyph_cache.cursor.fields.x;
	font_render_entry_get(slot)->position.y = g_glyph_cache.y;
	CONSOLE_ONLY(font_cache_character_copy_pixels(character_index, pixels);)
	// The device may still read the pixels of a character that was taken off, so wait for it in that case.
	long wait = 0;
	if (removed)
		wait = 1;
	long pitch;
	byte *destination = (byte *)bitmap_lock_pixels(g_glyph_cache.bitmap, wait, &pitch);
	if (destination)
	{
		// Clear the place of the character and its border to white without alpha, short of the last row and column.
		s_bitmap_element *bitmap = (s_bitmap_element *)g_glyph_cache.bitmap;
		short_rectangle2d clip;
		clip.left = (short)max(font_render_entry_get(slot)->position.x - 1, 0);
		clip.top = (short)max(font_render_entry_get(slot)->position.y - 1, 0);
		long right = (long)font_render_entry_get(slot)->position.x + header->width + 1;
		clip.right = (short)(right > bitmap->width - 1 ? bitmap->width - 1 : right);
		long bottom = (long)font_render_entry_get(slot)->position.y + header->height + 1;
		clip.bottom = (short)(bottom > bitmap->height - 1 ? bitmap->height - 1 : bottom);
		for (long y = clip.top; y < clip.bottom; y++)
			for (long x = clip.left; x < clip.right; x++)
				*(word *)(destination + y * pitch + x * (long)sizeof(word)) = k_transparent_white;
		// Copy its pixels.
		long source = 0;
		for (long y = 0; y < header->height; y++)
		{
			word *row = (word *)(destination + (font_render_entry_get(slot)->position.y + y) * pitch +
				font_render_entry_get(slot)->position.x * (long)sizeof(word));
			for (long x = 0; x < header->width; x++)
				row[x] = pixels[source + x];
			source += header->width;
		}
		bitmap_predict_inline((s_bitmap_predict_view *)g_glyph_cache.bitmap, k_bitmap_fetch_load_and_wait | k_bitmap_fetch_full_size_flag);
	}
	g_glyph_cache.cursor.fields.x += header->width + 1;
	g_glyph_cache.cursor.fields.next = (g_glyph_cache.cursor.fields.next + 1) & k_glyph_entry_mask;
}

void font_render_cache_clear();

// Invalidates cached glyph entries and forgets the map's global rendering data.
// @retail 0x226c0
void render_map_end()
{
	font_render_cache_clear();
	g_render_globals_definition = 0;
}

// Releases the frame buffers, small targets, placeholder textures, transparent queue, font bitmap,
// caches and device. If the timed effects exist, it clears them and marks the screen copy for
// release if the copy has memory and its release is not already pending.
// @retail 0x141c0
void render_device_dispose()
{
	if (g_timed_effect_globals)
	{
		memset(g_timed_effect_globals, 0, sizeof(s_timed_effect_globals));
		if (g_render_targets[_render_target_screen_copy].data && !g_render_targets[_render_target_screen_copy].is_pending_release)
			g_render_targets[_render_target_screen_copy].is_pending_release = 1;
	}
	frame_buffers_release();
	small_render_targets_dispose();
	placeholder_textures_dispose();
	transparent_queue_dispose();
	if (g_glyph_cache.active)
	{
		font_render_cache_clear();
		bitmap_release_texture_and_memory((s_bitmap_element *)g_glyph_cache.bitmap);
		g_glyph_cache.active = 0;
	}
	texture_cache_dispose();
	geometry_cache_dispose();
	if (g_render_device)
	{
		D3DDevice_Release();
		g_render_device = 0;
	}
	if (g_render_device_basic_creation_attempted)
		g_render_device_basic_creation_attempted = 0;
}

dword g_render_reverse_cull_mode;

// Makes a saved view the current one and resets the draw states. When the view asks for a clear, a running
// screen transition limits it to the color, in black.
// @retail 0x132d0
void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame)
{
	memcpy(g_frame_storage.data, frame, sizeof(*frame));
	switch (frame->mode)
	{
	case _view_mode_screen_copy:
		g_render_main_target_index = _render_target_screen_copy;
		break;
	default:  // Small views and unknown modes also use the frame buffer.
		do {} while (false);
	case _view_mode_screen:
		g_render_main_target_index = _render_target_frame_buffer;
		break;
	}
	render_state_set_stencil_mode(_stencil_mode_off);
	g_render_cull_mode = D3DCULL_CCW;
	g_render_reverse_cull_mode = D3DCULL_CW;
	render_view_set_constants(frame->scaled, frame->camera, (real const *)frame->projection, frame->mode);
	// The saved frame names the fields inside target_clear_settings.
	if (((s_saved_frame_view *)g_frame_storage.data)->clears_target)
	{
		dword color = 0;
		dword flags = k_clear_color;
		if (!g_screen_transition.state.running)
		{
			flags = k_clear_color | k_clear_depth | k_clear_stencil;
			color = pack_color3f((color3f const *)&((s_saved_frame_view *)g_frame_storage.data)->clear_color);
		}
		surface_select_with_viewport((short)g_render_main_target_index, 0, true);
		render_target_clear(flags, color, 1.0f, 0);
	}
	else
		surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	// Four fixed numbers in attribute 15 for draws that do not set it. No code here tells what reads them.
	D3DDevice_SetVertexData4f(15, 0.0f, 0.5f, 1.0f, 42.0f);
	device_state_write_cached(D3DRS_FILLMODE, D3DFILL_SOLID);
	g_render_shader_state_dirty = 1;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	if (frame->effects.sets_fog)
	{
		// fog_mode starts the active frame's copy of s_fog_state.
		memcpy(&g_frame_storage.fog_mode, frame->fog_state, sizeof(frame->fog_state));
		fog_set_shader_constants((byte const *)&g_frame_storage.fog_mode, &g_render_view_storage.camera.position, &g_render_view_storage.camera.forward);
	}
}

extern bool g_render_pass_before_lights_enabled, g_render_pass_after_lights_enabled, g_render_glow_pass_enabled;
extern long g_render_active_mode, g_render_mode_target;

// Sets up a render pass and returns true when the caller should draw and call render_mode_end.
// A disabled pass still sets the stencil mode but returns false.
// @retail 0x44370
bool __stdcall render_mode_begin_pass(long mode)
{
	return render_mode_begin(mode);
}

extern long g_render_view_stack_top;
struct s_render_camera_viewport;

// Removes the current view and restores the saved view below it if there is one.
// In split screen it clears alpha before removing the view.
// Both projection functions take views of the same restored s_camera_storage record.
// @retail 0x13c20
void view_stack_pop()
{
	if (g_render_player_view_count > 1)
		IDirect3DDevice8_Clear(NULL, 0, 0, k_device_clear_alpha, 0, 1.0f, 0);
	--g_render_view_stack_top;
	if (g_render_view_stack_top >= 0)
	{
		view_stack_activate_frame(&g_saved_frames_storage.frames[g_render_view_stack_top]);
		g_render_view_storage.view_context.view_index = g_saved_frames_storage.frames[g_render_view_stack_top].index;
		memcpy(g_render_view_storage.view_context.frame_records, g_saved_frames_storage.frames[g_render_view_stack_top].fog_state,
			sizeof(g_saved_frames_storage.frames[0].fog_state));
		memcpy(&g_render_view_storage.camera, g_saved_frames_storage.frames[g_render_view_stack_top].camera,
			sizeof(g_saved_frames_storage.frames[0].camera));
		real bounds[4];
		render_camera_get_clip_bounds((s_render_camera_viewport const *)&g_render_view_storage.camera, bounds);
		view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera,
			(box2f const *)bounds, (byte *)&g_render_view_storage.projection.camera);
	}
}

// This pragma and the one after the function keep its calls from being expanded, to match the original's
// code.
#pragma inline_depth(0)

// Runs the scene passes once or in two depth layers with separate blur strengths, far first.
// Two layers require full-screen depth blur, a positive split distance and a screen copy.
// Small views, skip_bloom_flares_and_depth_blur and modes that omit screen effects always give one pass.
// Scenario screen effects have separate checks in scenario_screen_effects_draw.
// @retail 0x13680
void render_view_draw_scene(bool skip_bloom_flares_and_depth_blur)
{
	shader_inputs_mark_view_changed();
	s_timed_effect_globals *effect = timed_effect_update(0);
	if (g_frame_storage.mode == _view_mode_small)
	{
		render_view_passes(_view_passes_world, true, false, false, _depth_layer_none, _depth_layer_none, 0.0f);
		return;
	}
	bool show_lens_flares = !skip_bloom_flares_and_depth_blur &&
		g_frame_parameters.mode != _frame_mode_without_lens_flares;
	bool draw_bloom = !skip_bloom_flares_and_depth_blur && g_frame_parameters.mode != _frame_mode_without_bloom &&
		render_view_is_full_screen();
	if (!frame_mode_omits_screen_effects() && !skip_bloom_flares_and_depth_blur && effect && effect->is_depth_blur_active &&
		effect->depth_split_distance > 0.0f && render_view_is_full_screen() && render_target_is_available(_render_target_screen_copy))
	{
		render_view_passes(_view_passes_world, true, false, draw_bloom, _depth_layer_far, _depth_layer_far, effect->depth_split_distance);
		g_visible_geometry.list.query = &g_visibility_camera_query;
		render_view_passes(_view_passes_world, true, false, draw_bloom, _depth_layer_near, _depth_layer_near, effect->depth_split_distance);
		render_filter_depth_of_field(effect->near_blur_strength, effect->far_blur_strength, effect->depth_split_distance);
	}
	else
		render_view_passes(_view_passes_world, true, show_lens_flares, draw_bloom, _depth_layer_none, _depth_layer_none, 0.0f);
}
#pragma inline_depth(255)

s_shader_input_state g_shader_input_state;

s_glyph_cache g_glyph_cache;

enum { k_bloom_settings_before_blending = 5 };
CHECK_LAYOUT(offsetof(s_bloom_overrides, source_blending_enabled) ==
	offsetof(s_bloom_overrides, blur_pass_count) + k_bloom_settings_before_blending * sizeof(real));

/* A field of g_bloom_overrides, found from its first byte to match the original's code */
#define BLOOM_OVERRIDE(type, field) (*(type *)((byte *)g_bloom_overrides + offsetof(s_bloom_overrides, field)))

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Selects the new map's rendering data and resets timed effects, glyphs and visibility tests.
// Selects game bloom and clears script overrides. Both bloom fades keep their timing
// and starting values but end at 0.5 for both strength and adjustment.
// @retail 0x22590
void render_map_begin()
{
	s_tag_header_globals *globals = g_globals_tag;
	g_render_globals_definition = globals->render_globals_count ? globals->render_settings : 0;
	font_render_cache_clear();
	s_timed_effect_globals *effects = g_timed_effect_globals;
	if (effects)
	{
		memset(effects, 0, sizeof(s_timed_effect_globals));
		effects->channel_scales[0] = 1.0f;
		effects->channel_scales[1] = 1.0f;
		effects->channel_scales[2] = 1.0f;
		effects->channel_scales[3] = 1.0f;
		effects->screen_gamma = 1.0f;
	}
	s_bloom_settings *settings = (s_bloom_settings *)g_bloom_settings;
	settings->is_cutscene_active = 0;
	for (long i = 0; i < 2; ++i)
	{
		settings->entries[i].base_strength[1] = 0.5f;
		settings->entries[i].strength_adjustment[1] = 0.5f;
	}
	// A script override of -1 leaves the incoming bloom value unchanged.
	// The five consecutive settings are blur_pass_count, brightness_threshold,
	// strength, falloff and brightness_weight.
	BLOOM_OVERRIDE(byte, is_enabled) = false;
	BLOOM_OVERRIDE(byte, reset_requested) = false;
	real *value = &BLOOM_OVERRIDE(real, blur_pass_count);
	for (long i = 0; i < k_bloom_settings_before_blending; ++i)
		value[i] = -1.0f;
	BLOOM_OVERRIDE(byte, source_blending_enabled) = true;
	BLOOM_OVERRIDE(byte, discards_destination) = false;
	BLOOM_OVERRIDE(real, composite_alpha) = -1.0f;
	BLOOM_OVERRIDE(real, blur_alpha_boost) = -1.0f;
	BLOOM_OVERRIDE(byte, unused_script_flag) = false;
	memset(&g_visibility_test_storage, 0, sizeof(g_visibility_test_storage));
	for (long i = 0; i < k_visibility_slot_count; ++i)
		visibility_slot_release(i);
	if (effects)
		effects->near_clip_distance = 0.0f;
	// The barrier is there to match the original's code.
	_ReadWriteBarrier();
	g_shader_input_context = 0;
}
#pragma function(_ReadWriteBarrier)

// The device counts vertical blanks (the gaps between screen refreshes) and frames presented.
struct s_device_blank_counts
{
	dword blanks;
	dword swaps;
};
CHECK_OFFSET(s_device_blank_counts, swaps, 4);

dword g_vblank_last_swap_count;

// Counts a vertical blank and returns zero if the device's swap count stays the same.
// When the swap count changes, returns the number of blanks since the previous observed change.
// The main loop waits on g_vertical_blank_counts.current (main_frame_timing.cpp).
// The callback runs outside the main thread. Only the blank count reads and increment are volatile.
// @retail 0x14280
long __fastcall render_device_count_vblanks(void const *vblank_data)
{
	long result = 0;
	// The shared counter stores a signed value. Blanks wrap as unsigned counts.
	++(volatile unsigned __int64 &)g_vertical_blank_counts.current.value;
	if (((s_device_blank_counts const *)vblank_data)->swaps != g_vblank_last_swap_count)
	{
		result = (long)((volatile unsigned __int64 &)g_vertical_blank_counts.current.value -
			(volatile unsigned __int64 &)g_vertical_blank_counts.previous.value);
		(unsigned __int64 &)g_vertical_blank_counts.previous.value =
			(volatile unsigned __int64 &)g_vertical_blank_counts.current.value;
		g_vblank_last_swap_count = ((s_device_blank_counts const *)vblank_data)->swaps;
	}
	return result;
}

// The initial s_render_device_settings request depth_format 0 (D24S8), interval_immediate_flag 0,
// a presentation interval of one refresh, flicker_filter_level 3 and soft_picture_filter on.
s_device_setup_storage g_device_setup_storage = {{{0, 0, 1, 0, 3, 0, 0, 0, 1, 0, 0, 0}}};

// Sets up the 256 by 256 font bitmap. Returns true if allocation and texture setup succeed.
// Without a device, texture setup succeeds with a null texture. Always clears all 512 entries.
// Only successful bitmap allocation resets the ring indices.
// @retail 0x1eff0
bool font_render_cache_initialize()
{
	bool result = true;
	byte *bitmap = (byte *)bitmap_allocate_at_run_time(k_glyph_bitmap_size, k_glyph_bitmap_size, 0, _bitmap_format_alpha_4_color_4, k_bitmap_without_pixels_flag | k_bitmap_linear_flag);
	if (bitmap)
	{
		memset(&g_glyph_cache, 0, sizeof(g_glyph_cache));
		if (bitmap_create_texture(bitmap))
		{
			g_glyph_cache.bitmap = (s_bitmap_view *)bitmap;
			g_glyph_cache.active = true;
			g_glyph_cache.cursor.fields.x = 1;
			g_glyph_cache.y = 1;
		}
		else
			result = false;
	}
	else
		result = false;
	s_font_render_entry *entry = g_glyph_cache.entries;
	long count = k_glyph_entry_count;
	do
	{
		memset(entry, 0, sizeof(*entry));
		entry->character_index = NONE;
		++entry;
	} while (--count);
	return result;
}

void __stdcall font_render_cache_add_character(long character);

#define k_pixel32_alpha_mask 0xff000000

// Loads and caches the character as needed, then draws the part of its glyph that starts at pixel source_x, source_y.
// A visible shadow goes first, shifted right and down by the scale.
// The callback can move the corners or return false to skip either draw.
// @retail 0x1f490
void __stdcall text_draw_with_shadow(long unused_iterator, long font, long character, long color, long shadow,
	real x, real y, real source_x, real source_y, real width, real height, real scale, long callback, long context)
{
	real positions[2];
	long index = font_cache_find_character(g_font_index_table[font], character);
	if (index == NONE)
	{
		s_font_cache_flags flags = { true, true };
		font_cache_get_character_header(font, character, flags);
		index = font_cache_find_character(g_font_index_table[font], character);
		if (index == NONE)
			return;
	}
	font_render_cache_add_character(index);
	if (index == NONE)
		return;
	long slot = font_cache_character_render_index_get(index);
	if (slot == NONE)
		return;
	s_font_render_entry *glyph = font_render_entry_get(slot);
	bool draw_shadow = ((dword)shadow & k_pixel32_alpha_mask) > 0;
	do
	{
		positions[0] = x + (draw_shadow ? scale : 0.0f);
		positions[1] = y + (draw_shadow ? scale : 0.0f);
		real const *position_values = (real const *)positions;
		text_draw_glyph_quad(glyph, position_values[0], position_values[1], (long)width, (long)height,
			(short)(long)source_x, (short)(long)source_y, scale, draw_shadow ? shadow : color,
			(t_glyph_quad_callback)callback, (void *)context);
		if (!draw_shadow)
			break;
		draw_shadow = false;
	} while (true);
}

#include "game_state_memory.h"
#include "crc.h"
bool render_targets_initialize();
// The renderer copies the origin here and never reads it.
point3f g_render_unused_origin;

__declspec(noinline) bool palette_create_from_colors(long index, void const *colors, D3DPalette **out);
__declspec(noinline) void render_globals_set_defaults();
__declspec(noinline) void render_set_screen_bounds(real scale, long horizontal_margin, long vertical_margin);

// Initializes the renderer unless the display is ready. Even if display setup fails,
// it initializes render memory, timed effects, caches, visibility tests and bloom storage.
// @retail 0x12560
void render_device_initialize()
{
	if (g_render_display_setup.is_ready)
		return;
	render_globals_set_defaults();
	// The margins that a television may cut off, narrower on one that shows progressive pictures
	short vertical_margin, horizontal_margin;
	if (g_video_480p_enabled && g_video_progressive_enabled)
	{
		horizontal_margin = 32;
		vertical_margin = 24;
	}
	else
	{
		horizontal_margin = 48;
		vertical_margin = 36;
	}
	render_set_screen_bounds(1.0f, horizontal_margin, vertical_margin);
	Direct3D_SetPushBufferSize(k_device_push_buffer_bytes, k_device_push_segment_bytes);  // 1 MB and 32 KB
	// All four texture stages share one default palette.
	bool success;
	if (!render_device_configure(&g_device_setup_storage.settings))
		success = false;
	else
	{
		g_render_shader_state_dirty = 1;
		shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
		stipple_patterns_build();
		vertex_shader_cache_initialize();
		success = palette_create_from_colors(k_palette_of_256_colors, g_bitmap_normal_palette_table, &g_default_palette.palette);
		if (success)
		{
			D3DDevice_SetPalette(0, (D3DPalette *)g_default_palette.palette);
			D3DDevice_SetPalette(1, (D3DPalette *)g_default_palette.palette);
			D3DDevice_SetPalette(2, (D3DPalette *)g_default_palette.palette);
			D3DDevice_SetPalette(3, (D3DPalette *)g_default_palette.palette);
		}
		memset(g_lightmap_device_palettes.palettes, 0, sizeof(g_lightmap_device_palettes.palettes));
		if (success)
		{
			D3DDevice_SetShaderConstantMode(D3DSCM_192CONSTANTS | D3DSCM_NORESERVEDCONSTANTS);
			D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
			D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
			D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
			D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
			D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
			D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
			D3DDevice_SetRenderState(D3DRS_DESTBLEND, k_blend_factor_zero);
			D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
			D3DDevice_SetRenderState(D3DRS_LIGHTING, 0);
			D3DDevice_SetRenderState(D3DRS_SPECULARENABLE, 1);
			D3DDevice_SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
			D3DDevice_SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
			D3DDevice_SetTextureStageState(2, D3DTSS_TEXCOORDINDEX, 2);
			D3DDevice_SetTextureStageState(3, D3DTSS_TEXCOORDINDEX, 3);
		}
	}
	// The memory of a frame, the targets, the built in textures, the transparent queue and the font
	render_memory_initialize();
	if (success && frame_buffers_create() && small_render_targets_create() && render_targets_initialize() && placeholder_textures_create() && transparent_queue_initialize())
	{
		g_render_builtin_vertex_shader_table[_built_in_vertex_shader_screen_quad].immediate_vertex_format = _vertex_layout_screen_quad;
		if (font_render_cache_initialize())
		{
			memcpy(&g_render_unused_origin, g_real_math_origin3d, sizeof(g_render_unused_origin));
			g_first_person_fallback_unit_index = NONE;
			success = true;
		}
		else
			success = false;
	}
	else
		success = false;
	// The screen effects, the caches and the visibility tests
	timed_effect_initialize();
	geometry_cache_initialize();
	texture_cache_initialize();
	memset(&g_visibility_test_storage, 0, sizeof(g_visibility_test_storage));
	for (long i = 0; i < k_visibility_slot_count; ++i)
		visibility_slot_release(i);
	// The bloom settings lie in the saved game state.
	byte *allocated = g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;
	g_game_state_globals.cpu_allocation_size += sizeof(s_bloom_settings);
	long size = sizeof(s_bloom_settings);
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &size, (long)sizeof(size));
	g_bloom_settings = allocated;
	bloom_overrides_allocate();
	if (success)
		g_render_display_setup.is_ready = 1;
}
