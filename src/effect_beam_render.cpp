// @flags /O2 /arch:SSE /Gr
/* Effect beams are flat quads that extend from an effect location along a direction.
   Each view can queue up to 64 beams. A beam can draw through either queue or both. */

#include "tag_groups.h"
#include "angles.h"
#include "shader_pass_records.h"
#include "base_definitions.h"
#include "particle_tag_views.h"
#include "render_state_cache.h"
#include "frame_storage.h"
#include "globals.h"
#include "effects.h"
#include <xtl.h>
#include <d3d8.h>

#include "function_context_storage.h"
#include "shader_cache.h"
#include "real_math_types.h"
#include "effect_beam_render.h"
#include "tag_function.h"
#include "color_conversion.h"
#include "color_packing.h"
#include "shader_pass_parameters.h"
#include "render_device.h"
#include "render_queue.h"
#include "camera_director_and_spectator.h"
#include "matrix_products.h"
#include "record_pool.h"

/* A queued beam. value is the progress of its effect event from 0 to 1, which effect_beam_on_shader_input
   also gives to the shaders. */
struct s_effect_beam_render_entry
{
	s_effect_beam *definition;
	point3f position;
	vector3f forward;
	real value;
};

/* The draw record that the render queue has filled in for a pass. */
struct s_effect_beam_material_record
{
	long index;
	byte kind;
	byte mode;
	word subkey;
	short count;
	short unknowna;
	long geometry_key;
	s_shader_pass_program_view *definition;
	void *state;
};

/* The beams of the current view. render_world_view empties the queue. */
s_effect_beam_render_entry g_effect_beam_queue[64];
long g_effect_beam_queue_count;

struct s_shader_cache;
struct s_transparent_queue_item;
struct s_sort_record;



typedef bool (__stdcall *t_record_fill)(long, void *, long, long, long, void *, s_sort_record *);
void render_queue_add_material(short group, long tag, real screen_size_or_pass, long level, long kind,
	dword and_mask, dword or_mask, t_record_fill fill, dword value, void *context);

void __stdcall effect_beam_draw_pass(byte *definition, point3f const *position, vector3f const *forward,
	real value, long row, long column, long element, long entry);

// Returns a pointer to the shader template index. 'PRTM' and 'prt3' tags supply it through their
// interface. Other tags store the pointer at +0x24.
static __forceinline long const *effect_beam_get_material_reference(long tag)
{
	dword group = *(dword *)g_tag_instances[(short)tag].group_and_index;
	if (group == _tag_code_particle_model || group == _tag_code_particle)
		return particle_get_tag_interface(tag)->shader_reference();
	byte *definition = *(byte **)((byte *)g_tag_instances + (tag & 0xffff) * 16 + 8);
	return *(long const **)(definition + 0x24);
}

// The render queue calls this for passes accepted by effect_beam_fill_material_record.
// The entry parameter selects the queued beam.
// @retail 0x156fe0
void __stdcall effect_beam_on_material_draw(long unused0, long unused1, long row, long column,
	long element, long entry, void *unused6)
{
	s_effect_beam_render_entry *render = &g_effect_beam_queue[entry];
	effect_beam_draw_pass((byte *)render->definition, &render->position, &render->forward, render->value,
		row, column, element, entry);
}

// Fills the draw record and returns 1 only if the pass has a vertex shader for beam vertex type 8.
// Each template row lists stages and each stage lists passes. The low 9 bits give the first index
// and the upper bits give the count.
// @retail 0x156ed0
long __stdcall effect_beam_fill_material_record(long tag, long unused1, long row, long column,
	long element, long unused5, s_effect_beam_material_record *material)
{
	long model = *effect_beam_get_material_reference(tag);
	byte *model_tag_bytes = *(byte **)((byte *)g_tag_instances + (model & 0xffff) * 16 + 8);
	s_shader_pass_tables *tables = *(s_shader_pass_tables **)(model_tag_bytes + 0x5c);
	s_shader_stage_group *rows = tables->groups;
	word *columns = tables->stage_ranges;
	s_shader_pass_entry *elements = tables->passes;
	long column_index = (rows[row].stage_range & 0x1ff) + column;
	long element_index = (columns[column_index] & 0x1ff) + element;
	s_shader_pass_entry const *pass = (s_shader_pass_entry const *)((byte *)elements + element_index * 10);
	long selected = pass->pass_tag;
	byte *selected_definition = *(byte **)((byte *)g_tag_instances + (selected & 0xffff) * 16 + 8);
	s_shader_pass_program_view *definition = *(s_shader_pass_program_view **)(*(byte **)(selected_definition + 0x20) + 4);
	material->definition = definition;
	material->mode = 3;
	material->kind = 0;
	material->count = 8;
	material->state = &g_function_context_storage.entry;
	material->subkey = NONE;
	material->geometry_key = NONE;
	long dependency = material->definition->program;
	if (dependency != NONE)
	{
		s_shader_tag *dependency_definition = *(s_shader_tag **)((byte *)g_tag_instances + (dependency & 0xffff) * 16 + 8);
		if (dependency_definition->entry_count > 8)
		{
			s_shader_entry *data = dependency_definition->entries;
			if ((dword)(data[8].byte_count >> 4) > 0)
				return 1;
		}
	}
	return 0;
}

// The transparent queue passes a pointer to the beam index. Draws all passes of stage 15 in row 0.
// @retail 0x156e10
void __stdcall effect_beam_on_transparent_draw(long const *entry)
{
	s_effect_beam_render_entry *render = &g_effect_beam_queue[*entry];
	long model = *effect_beam_get_material_reference(render->definition->material_tag);
	byte *definition = *(byte **)((byte *)g_tag_instances + (model & 0xffff) * 16 + 8);
	s_shader_pass_tables *tables = *(s_shader_pass_tables **)(definition + 0x5c);
	s_shader_stage_group *rows = tables->groups;
	word *columns = tables->stage_ranges;
	long count = columns[(rows[0].stage_range & 0x1ff) + 15] >> 9;
	for (long i = 0; i < count; ++i)
		effect_beam_draw_pass((byte *)render->definition, &render->position, &render->forward,
			render->value, 0, 15, i, *entry);
}

// Scales a value from 0 to 1 to the output bounds of a tag function. A function that gives a color (the high
// four bits of its flags) has none, and the value stays as it is.
PRIVATE real effect_beam_map_curve_range(s_tag_data const *curve, real value)
{
	s_function_header *data = (s_function_header *)curve->address;
	if (!(data->flags & 0xf0))
	{
		real lower = data->minimum;
		real upper = data->maximum;
		real fraction = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
		return (upper - lower) * fraction + lower;
	}
	return value;
}

PRIVATE real effect_beam_evaluate_curve(s_tag_data const *curve, real input)
{
	return effect_beam_map_curve_range(curve, tag_function_evaluate_fraction(curve, input, 0.0f));
}

PRIVATE void effect_beam_clamp_color_component(real *value)
{
	if (*value < 0.0f) *value = 0.0f;
	else if (*value > 1.0f) *value = 1.0f;
}

// Draws a pass of a beam. Its color, opacity, width and length are functions of the progress (value) in the
// beam's definition. The quad starts at position, is as long as the beam and has half of the width on each
// side.
// @retail 0x157020
void __stdcall effect_beam_draw_pass(byte *definition, point3f const *position, vector3f const *forward,
	real value, long row, long column, long element, long entry)
{
	long model = *effect_beam_get_material_reference(((s_effect_beam *)definition)->material_tag);
	byte *model_tag_bytes = *(byte **)((byte *)g_tag_instances + (model & 0xffff) * 16 + 8);
	s_shader_pass_tables *tables = *(s_shader_pass_tables **)(model_tag_bytes + 0x5c);
	s_shader_stage_group *rows = tables->groups;
	word *columns = tables->stage_ranges;
	s_shader_pass_entry *elements = tables->passes;
	long column_index = (rows[row].stage_range & 0x1ff) + column;
	long element_index = (columns[column_index] & 0x1ff) + element;
	s_shader_pass_entry const *pass = (s_shader_pass_entry const *)((byte *)elements + element_index * 10);
	long selected = pass->pass_tag;
	byte *selected_definition = *(byte **)((byte *)g_tag_instances + (selected & 0xffff) * 16 + 8);
	s_shader_pass_program_view *material = *(s_shader_pass_program_view **)(*(byte **)(selected_definition + 0x20) + 4);
	s_tag_data const *width_curve = &((s_effect_beam *)definition)->width;
	real width = tag_function_evaluate_fraction(width_curve, value, 0.0f);
	s_tag_data const *length_curve = &((s_effect_beam *)definition)->length;
	real length = tag_function_evaluate_fraction(length_curve, value, 0.0f);
	width = effect_beam_map_curve_range(width_curve, width);
	length = effect_beam_map_curve_range(length_curve, length);
	s_tag_data *color_curve = &((s_effect_beam *)definition)->color;
	real color_value = tag_function_evaluate_fraction(color_curve, value, 0.0f);
	color4f color;
	if (color_curve->address && color_curve->size > 0)
		unpack_color3f(tag_function_get_packed_color(color_curve, color_value), (color3f *)&color.red);
	else
		*(color3f *)&color.red = *(color3f const *)&g_color_argb_white->red;
	color.alpha = effect_beam_evaluate_curve(&((s_effect_beam *)definition)->opacity, value);
	effect_beam_clamp_color_component(&color.alpha);
	effect_beam_clamp_color_component(&color.red);
	effect_beam_clamp_color_component(&color.green);
	effect_beam_clamp_color_component(&color.blue);
	real attributes[8] = {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, width * -0.5f, length, width};
	g_render_state_cache[_render_state_stipple_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	real matrix[12] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
	D3DDevice_SetVertexShaderConstant(0x4e, matrix, 3);
	g_function_context_storage.entry = entry;
	shader_inputs_set_context(&g_function_context_storage.entry);
	shader_pass_set(((s_effect_beam *)definition)->material_tag, row, column, element, 0, 10000.0f);
	texture_stages_apply();
	vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, material->program, 8);
	vertex_streams_reset(g_shader_storage.binding_cache);
	*(byte const **)(g_shader_storage.binding_cache + 0x8c) = g_vertex_stream_descriptor_table[43];
	if (*(byte const **)(g_shader_storage.binding_cache + 0xcc) != g_vertex_stream_descriptor_table[43])
		g_shader_storage.binding_cache[0x20c] = 1;
	vertex_shader_apply(g_shader_storage.binding_cache);
	effect_sprite_upload_shader_constants();
	effect_sprite_set_attribute_slots();
	effect_sprite_draw_quad((point3f *)position, (point3f *)forward, 1.0f, 0.0f, pack_color4f(&color), 0.0f,
		attributes, attributes, attributes + 4);
}

// Queues up to 64 beams per view at the supplied transforms. The yaw and pitch curves give angles
// in degrees that rotate the forward axis as the event progresses. Bit 15 requests a transparent
// draw. Any other set bit also sends the material to the render queue.
// @retail 0x156b60
void effect_beam_queue_draw(s_effect_beam *definition, real progress, transform4x3f const *matrix)
{
	if (definition->material_tag == NONE || g_effect_beam_queue_count >= 64)
		return;
	long model = *effect_beam_get_material_reference(definition->material_tag);
	byte *model_tag_bytes = *(byte **)((byte *)g_tag_instances + (model & 0xffff) * 16 + 8);
	s_shader_pass_tables *tables = *(s_shader_pass_tables **)(model_tag_bytes + 0x5c);
	dword flags = tables->groups[0].stage_mask;
	s_effect_beam_render_entry *entry = &g_effect_beam_queue[g_effect_beam_queue_count];
	real yaw = effect_beam_evaluate_curve(&definition->yaw, progress) * k_radians_per_degree;
	real pitch = effect_beam_evaluate_curve(&definition->pitch, progress) * k_radians_per_degree;
	entry->definition = definition;
	entry->position = matrix->position;
	entry->forward = matrix->forward;
	entry->value = progress;
	if (!(fabs(pitch) < 0.0001f && fabs(yaw) < 0.0001f))
	{
		matrix3x3 rotation;
		matrix3x3_from_euler_angles(yaw, pitch, 0.0f, &rotation);
		matrix3x3_apply_to_vector(&rotation, &entry->forward, &entry->forward);
	}
	if (flags & 0x8000)
	{
		s_transparent_material_item *record = (s_transparent_material_item *)transparent_queue_new_item();
		if (record)
		{
			record->beam_index = g_effect_beam_queue_count;
			vector3f delta;

			vector3d_from_points3d(&g_frame_storage.camera.position, &entry->position, &delta);
			record->type = 3;
			record->material_tag = definition->material_tag;
			record->draw_beam = effect_beam_on_transparent_draw;
			record->depth = 0.0f - dot3f(&delta, &g_frame_storage.camera.forward);
			record->position = entry->position;
		}
	}
	if (flags & 0xffff7fff)
		render_queue_add_material(0, definition->material_tag, 10000.0f, 5, NONE, 0xffffffff, 0,
			(t_record_fill)effect_beam_fill_material_record, (dword)effect_beam_on_material_draw, (void *)g_effect_beam_queue_count);
	++g_effect_beam_queue_count;
}

s_function_context_storage g_function_context_storage;
