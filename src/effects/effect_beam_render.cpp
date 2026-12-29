// @flags /O2 /arch:SSE /Gr
/* Queues and draws effect beams as flat quads that extend from an effect location along a direction.
   Each quad has four corners and carries a texture. Start at effect_beam_queue_draw.
   The material's stages select the transparent queue, the render queue or both.
   Both queues use effect_beam_draw_pass to draw the beam.
   Each pass group lists drawing stages for one level of detail. Beams use group zero, the highest
   level of detail, in both queues. Within a stage, entry selects one pass. */

#include "tag_groups.h"
#include "angles.h"
#include "layout_checks.h"
#include "shader_pass_records.h"
#include "shader_pass_state.h"
#include "base_definitions.h"
#include "particle_tag_views.h"
#include "render_state_cache.h"
#include "frame_storage.h"
#include "globals.h"
#include "effects.h"
#include <xtl.h>
#include <d3d8.h>

#include "beam_shader_inputs.h"
#include "shader_cache.h"
#include "real_math_types.h"
#include "effect_beam_render.h"
#include "tag_function.h"
#include "color_conversion.h"
#include "color_packing.h"
#include "shader_pass_parameters.h"
#include "render_device.h"
#include "render_queue.h"
#include "render_queue_sources.h"
#include "render_modes.h"
#include "render_pass_states.h"
#include "geometry_materials.h"
#include "vertex_inputs.h"
#include "tag_function_data.h"
#include "particle_tag_interface.h"
#include "effect_sprite_drawing.h"
#include "matrix_products.h"

/* The beams of the current view. render_world_view empties the queue. */
s_effect_beam_render_entry g_effect_beam_queue[k_effect_beam_queue_limit];
long g_effect_beam_queue_count;

void __stdcall effect_beam_draw_pass(s_effect_beam *definition, point3f const *position, vector3f const *forward,
	real progress, long pass_group_index, long stage, long entry, long beam_index);

/* The data of a tag, by its offset to match the original's code */
#define BEAM_TAG_BYTES(tag) \
	(*(byte **)((byte *)g_tag_instances + ((tag) & k_tag_index_mask) * (long)sizeof(s_tag_instance) + offsetof(s_tag_instance, bytes)))

// Returns the address of the template index of a beam's material, which can be a material shader or a particle.
// A material shader holds the index in its data. Particles and particle models give its address through their
// tag interface.
static __forceinline long const *effect_beam_get_template_index_address(long tag)
{
	// The group lookup uses the low half of the tag index as a signed slot.
	dword group = g_tag_instances[(short)tag].group_tag;
	if (group == _tag_code_particle_model || group == _tag_code_particle)
		return particle_get_tag_interface(tag)->shader_reference();
	s_material_shader *definition = (s_material_shader *)BEAM_TAG_BYTES(tag);
	return &definition->data->template_index;
}

// Draws a beam for a draw record that effect_beam_fill_material_record has made.
// @retail 0x156fe0
void __stdcall effect_beam_on_material_draw(long tag, long context, long pass_group_index, long stage,
	long entry, long beam_index, void *record)
{
	s_effect_beam_render_entry *beam = &g_effect_beam_queue[beam_index];
	effect_beam_draw_pass(beam->definition, &beam->position, &beam->forward, beam->progress,
		pass_group_index, stage, entry, beam_index);
}

// Fills the draw record of a beam for one pass. Returns 1 if the beam's vertex program has at least one
// 16-byte instruction, or 0 to skip the pass. Beams use the first material variant. Within its vertex
// shader, they use the second of the two programs for drawing quads. The record's object field gets the
// address of the shader inputs that all beams share.
// @retail 0x156ed0
long __stdcall effect_beam_fill_material_record(long tag, long context, long pass_group_index, long stage,
	long entry, long beam_index, s_sort_record *record)
{
	long template_index = *effect_beam_get_template_index_address(tag);
	s_material_shader_template *material_template = (s_material_shader_template *)BEAM_TAG_BYTES(template_index);
	s_shader_pass_tables *tables = material_template->tables;
	s_shader_stage_group *groups = tables->groups;
	word *stage_ranges = tables->stage_ranges;
	s_shader_pass_entry *passes = tables->passes;
	long stage_index = SHADER_RANGE_FIRST(groups[pass_group_index].stage_range) + stage;
	long entry_index = SHADER_RANGE_FIRST(stage_ranges[stage_index]) + entry;
	long pass_tag = TABLE_ENTRY(s_shader_pass_entry const, passes, entry_index)->pass_tag;
	s_shader_pass_tag *pass_definition = (s_shader_pass_tag *)BEAM_TAG_BYTES(pass_tag);
	s_shader_pass_variant *variant = pass_definition->definition->variants;
	record->pass = variant;
	record->group = _sort_group_effects;
	record->material_variant = 0;
	record->vertex_shader_variant = _vertex_shader_variant_second_quad;
	record->object = (dword)&g_beam_shader_inputs.beam_index;
	record->subkey = k_no_sort_subkey;
	record->geometry_key = NONE;
	long program = record->pass->vertex_shader_tag;
	if (program != NONE)
	{
		s_vertex_shader_tag *vertex_shader = (s_vertex_shader_tag *)BEAM_TAG_BYTES(program);
		if (vertex_shader->entry_count > _vertex_shader_variant_second_quad)
		{
			s_vertex_shader_entry *entries = vertex_shader->entries;
			if ((dword)(entries[_vertex_shader_variant_second_quad].byte_count >> k_vertex_instruction_size_shift) > 0)
				return 1;
		}
	}
	return 0;
}

// Draws a beam of the transparent queue, whose item holds its index.
// @retail 0x156e10
void __stdcall effect_beam_on_transparent_draw(long const *beam_index)
{
	s_effect_beam_render_entry *beam = &g_effect_beam_queue[*beam_index];
	long template_index = *effect_beam_get_template_index_address(beam->definition->material_tag);
	s_material_shader_template *material_template = (s_material_shader_template *)BEAM_TAG_BYTES(template_index);
	s_shader_pass_tables *tables = material_template->tables;
	s_shader_stage_group *groups = tables->groups;
	word *stage_ranges = tables->stage_ranges;
	long count = SHADER_RANGE_COUNT(stage_ranges[SHADER_RANGE_FIRST(groups[0].stage_range) + _render_mode_transparent]);
	for (long i = 0; i < count; ++i)
		effect_beam_draw_pass(beam->definition, &beam->position, &beam->forward,
			beam->progress, 0, _render_mode_transparent, i, *beam_index);
}

// Scales a value from 0 to 1 to the output bounds of a tag function. A function that gives a color has none, and the
// value stays as it is.
PRIVATE real effect_beam_map_curve_range(s_tag_data const *curve, real value)
{
	// In a curve's tag data the address points to the header before the curve parameters.
	s_function_header const *data = ((s_function_data const *)curve)->header;
	if (!(data->flags & k_function_output_kind_mask))
	{
		real lower = data->minimum;
		real upper = data->maximum;
		real fraction = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
		return (upper - lower) * fraction + lower;
	}
	return value;
}

// Returns the value of a beam curve at the given event progress.
PRIVATE real effect_beam_evaluate_curve(s_tag_data const *curve, real progress)
{
	return effect_beam_map_curve_range(curve, tag_function_evaluate_fraction(curve, progress, 0.0f));
}

// Limits a color or opacity channel to the range from zero to one.
PRIVATE void effect_beam_clamp_color_component(real *value)
{
	if (*value < 0.0f)
		*value = 0.0f;
	else if (*value > 1.0f)
		*value = 1.0f;
}

// Draws a pass of a beam. Its color, opacity, width and length change with the progress of the event. The quad starts at
// position, is as long as the beam and has half of the width on each side.
// @retail 0x157020
void __stdcall effect_beam_draw_pass(s_effect_beam *definition, point3f const *position, vector3f const *forward,
	real progress, long pass_group_index, long stage, long entry, long beam_index)
{
	long template_index = *effect_beam_get_template_index_address(definition->material_tag);
	s_material_shader_template *material_template = (s_material_shader_template *)BEAM_TAG_BYTES(template_index);
	s_shader_pass_tables *tables = material_template->tables;
	s_shader_stage_group *groups = tables->groups;
	word *stage_ranges = tables->stage_ranges;
	s_shader_pass_entry *passes = tables->passes;
	long stage_index = SHADER_RANGE_FIRST(groups[pass_group_index].stage_range) + stage;
	long entry_index = SHADER_RANGE_FIRST(stage_ranges[stage_index]) + entry;
	long pass_tag = TABLE_ENTRY(s_shader_pass_entry const, passes, entry_index)->pass_tag;
	s_shader_pass_tag *pass_definition = (s_shader_pass_tag *)BEAM_TAG_BYTES(pass_tag);
	s_shader_pass_variant *variant = pass_definition->definition->variants;
	// The size and the color
	s_tag_data const *width_curve = &definition->width;
	real width = tag_function_evaluate_fraction(width_curve, progress, 0.0f);
	s_tag_data const *length_curve = &definition->length;
	real length = tag_function_evaluate_fraction(length_curve, progress, 0.0f);
	width = effect_beam_map_curve_range(width_curve, width);
	length = effect_beam_map_curve_range(length_curve, length);
	s_tag_data *color_curve = &definition->color;
	real color_value = tag_function_evaluate_fraction(color_curve, progress, 0.0f);
	color4f color;
	if (color_curve->address && color_curve->size > 0)
		unpack_color3f(tag_function_get_packed_color(color_curve, color_value), &color.rgb);
	else
		color.rgb = g_color_argb_white->rgb;
	color.alpha = effect_beam_evaluate_curve(&definition->opacity, progress);
	effect_beam_clamp_color_component(&color.alpha);
	effect_beam_clamp_color_component(&color.red);
	effect_beam_clamp_color_component(&color.green);
	effect_beam_clamp_color_component(&color.blue);
	// The corner and the size of the texture coordinates, then those of the quad
	real rectangles[2 * k_sprite_rectangle_component_count] =
		{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, width * -0.5f, length, width};
	g_render_state_cache[_render_state_stipple_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	// Three rows of the identity matrix suffice because position and direction are in world space.
	real matrix[k_real_axis_count * k_shader_vertex_slot_components] =
	{
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f
	};
	D3DDevice_SetVertexShaderConstant(_vertex_constant_shape_transform, matrix, k_real_axis_count);

	// The shader asks effect_beam_on_shader_input for this beam's event progress as its system age.
	g_beam_shader_inputs.beam_index = beam_index;
	shader_inputs_set_context(&g_beam_shader_inputs.beam_index);
	shader_pass_set(definition->material_tag, pass_group_index, stage, entry, 0, k_shader_scale_for_full_detail);
	texture_stages_apply();
	// The binding cache stores the shader and its vertex stream descriptors as one s_shader_cache.
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, variant->vertex_shader_tag, _vertex_shader_variant_second_quad);
	select_immediate_descriptor(_vertex_layout_effect_sprite);
	effect_sprite_upload_shader_constants();
	effect_sprite_set_attribute_slots();
	// The bounds and forward vector already set the size and direction. Use unit scale, no extra
	// rotation and no blend between texture frames.
	effect_sprite_draw_quad(position, forward, 1.0f, 0.0f, pack_color4f(&color), 0.0f,
		rectangles, rectangles, rectangles + k_sprite_rectangle_component_count);
}

#define k_beam_keep_all_material_stages 0xffffffff
enum { k_beam_add_no_stages = 0 };
#define k_beam_minimum_rotation 0.0001f

// Queues a beam for the view, if there is room. It starts at the place of the transform and goes along its forward axis,
// turned by the yaw and the pitch of the definition. The transparent stage of its material has a queue of its own.
// @retail 0x156b60
void effect_beam_queue_draw(s_effect_beam *definition, real progress, transform4x3f const *matrix)
{
	if (definition->material_tag == NONE || g_effect_beam_queue_count >= k_effect_beam_queue_limit)
		return;
	long template_index = *effect_beam_get_template_index_address(definition->material_tag);
	s_material_shader_template *material_template = (s_material_shader_template *)BEAM_TAG_BYTES(template_index);
	s_shader_pass_tables *tables = material_template->tables;
	dword stage_mask = tables->groups[0].stage_mask;
	s_effect_beam_render_entry *entry = &g_effect_beam_queue[g_effect_beam_queue_count];
	real yaw = effect_beam_evaluate_curve(&definition->yaw, progress) * k_radians_per_degree;
	real pitch = effect_beam_evaluate_curve(&definition->pitch, progress) * k_radians_per_degree;
	entry->definition = definition;
	entry->position = matrix->position;
	entry->forward = matrix->forward;
	entry->progress = progress;
	if (!(fabs(pitch) < k_beam_minimum_rotation && fabs(yaw) < k_beam_minimum_rotation))
	{
		matrix3x3 rotation;
		matrix3x3_from_euler_angles(yaw, pitch, 0.0f, &rotation);
		matrix3x3_apply_to_vector(&rotation, &entry->forward, &entry->forward);
	}
	// The transparent queue sorts beams by depth along the camera axis.
	if (stage_mask & RENDER_MODE_FLAG(_render_mode_transparent))
	{
		// The material view of the queue item gives the draw callback a pointer to beam_index.
		s_transparent_material_item *record = (s_transparent_material_item *)transparent_queue_new_item();
		if (record)
		{
			record->beam_index = g_effect_beam_queue_count;
			vector3f delta;

			vector3d_from_points3d(&g_frame_storage.camera.position, &entry->position, &delta);
			record->type = k_transparent_type_usual;
			record->material_tag = definition->material_tag;
			record->draw_beam = effect_beam_on_transparent_draw;
			record->depth = 0.0f - dot3f(&delta, &g_frame_storage.camera.forward);
			record->position = entry->position;
		}
	}
	// The material queue saves the beam index and passes it back as beam_index to both callbacks.
	// Their context argument identifies the render queue.
	if (stage_mask & ~RENDER_MODE_FLAG(_render_mode_transparent))
		render_queue_add_material(_render_queue_view, definition->material_tag, k_shader_scale_for_full_detail,
			_material_detail_always_best, NONE, k_beam_keep_all_material_stages, k_beam_add_no_stages,
			(t_record_fill)effect_beam_fill_material_record, (dword)effect_beam_on_material_draw, (void *)g_effect_beam_queue_count);
	++g_effect_beam_queue_count;
}

// What the shaders ask for while a beam is drawn (beam_shader_inputs.h).
s_beam_shader_inputs g_beam_shader_inputs;
