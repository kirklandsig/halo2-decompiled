#include "base_definitions.h"
#include "render_state_cache.h"
#include "frame_storage.h"
#include "globals.h"
#include "effects.h"
#include <xtl.h>
#include <d3d8.h>

// @flags /O2 /arch:SSE /Gr
#include "function_context_storage.h"
#include "shader_cache.h"
#include "real_math_types.h"

struct s_effect_beam_render_entry
{
	byte *definition;
	point3f position;
	vector3f forward;
	real value;
};

struct s_effect_beam_material_record
{
	long index;
	byte kind;
	byte mode;
	word subkey;
	short count;
	short unknowna;
	long geometry_key;
	byte *definition;
	void *state;
};

s_effect_beam_render_entry g_effect_beam_queue[64];
long g_effect_beam_queue_count;

struct s_tag_data { long size; byte *address; };
struct s_shader_cache;
struct s_cache_record;
struct s_sort_record;

#if !GAME_BUILD // an entry of the render state table in the whole game (render_state_cache.h)
extern dword g_render_state_stipple_enabled;
#endif

real tag_function_evaluate_fraction(void const *function, real input, real range);
dword tag_function_get_packed_color(s_tag_data const *function, real input);
color3f *unpack_color3f(dword pixel, color3f *color);
dword __cdecl pack_color4f(color4f const *color);
void shader_inputs_set_context(void *state);
void shader_pass_set(long tag, long first, long second, long third, long fourth, real scale);
void texture_stages_apply();
void vertex_shader_load(s_shader_cache *state, long tag, long index);
void vertex_streams_reset(void *state);
void __stdcall vertex_shader_apply(void *state);
void effect_sprite_upload_shader_constants();
void effect_sprite_set_attribute_slots();
void effect_sprite_draw_quad(point3f *a, point3f *b, real c, real d, dword color, real e, real *f, real *h, real *g);
s_cache_record *transparent_queue_new_item();
matrix3x3 *matrix3x3_from_euler_angles(real yaw, real pitch, real roll, matrix3x3 *out);
vector3f *matrix3x3_apply_to_vector(matrix3x3 const *m, vector3f const *v, vector3f *out);
typedef bool (__stdcall *t_record_fill)(long, void *, long, long, long, void *, s_sort_record *);
void render_queue_add_material(short group, long tag, real distance, long level, long kind,
	dword and_mask, dword or_mask, t_record_fill fill, dword value, void *context);

void __stdcall effect_beam_draw_pass(byte *definition, point3f const *position, vector3f const *forward,
	real value, long row, long column, long element, long entry);

static __forceinline long const *effect_beam_get_material_reference(long tag)
{
	dword group = *(dword *)((byte *)g_tag_instances + (short)tag * 16);
	if (group == 'PRTM' || group == 'prt3')
		return particle_get_tag_interface(tag)->particle_get_material_parameters();
	byte *definition = *(byte **)((byte *)g_tag_instances + (tag & 0xffff) * 16 + 8);
	return *(long const **)(definition + 0x24);
}

// Retrieves a queued beam and draws the pass selected by the render queue.
// @retail 0x156fe0
void __stdcall effect_beam_on_material_draw(long unused0, long unused1, long row, long column,
	long element, long entry, void *unused6)
{
	s_effect_beam_render_entry *render = &g_effect_beam_queue[entry];
	effect_beam_draw_pass(render->definition, &render->position, &render->forward, render->value,
		row, column, element, entry);
}

// Fills a beam render record and reports whether the selected pass has the required vertex program.
// @retail 0x156ed0
long __stdcall effect_beam_fill_material_record(long tag, long unused1, long row, long column,
	long element, long unused5, s_effect_beam_material_record *material)
{
	long model = *effect_beam_get_material_reference(tag);
	byte *model_tag_bytes = *(byte **)((byte *)g_tag_instances + (model & 0xffff) * 16 + 8);
	byte *tables = *(byte **)(model_tag_bytes + 0x5c);
	word *rows = *(word **)(tables + 4);
	word *columns = *(word **)(tables + 0xc);
	byte *elements = *(byte **)(tables + 0x14);
	long column_index = (rows[row * 5] & 0x1ff) + column;
	long element_index = (columns[column_index] & 0x1ff) + element;
	long selected = *(long *)(elements + element_index * 10 + 4);
	byte *selected_definition = *(byte **)((byte *)g_tag_instances + (selected & 0xffff) * 16 + 8);
	byte *definition = *(byte **)(*(byte **)(selected_definition + 0x20) + 4);
	material->definition = definition;
	material->mode = 3;
	material->kind = 0;
	material->count = 8;
	material->state = &g_function_context_storage.entry;
	material->subkey = NONE;
	material->geometry_key = NONE;
	long dependency = *(long *)(material->definition + 0x100);
	if (dependency != NONE)
	{
		byte *dependency_definition = *(byte **)((byte *)g_tag_instances + (dependency & 0xffff) * 16 + 8);
		if (*(dword *)(dependency_definition + 4) > 8)
		{
			byte *data = *(byte **)(dependency_definition + 8);
			if ((dword)(*(long *)(data + 0xec) >> 4) > 0)
				return 1;
		}
	}
	return 0;
}

// Draws every pass of the transparent stage for a queued beam.
// @retail 0x156e10
void __stdcall effect_beam_on_transparent_draw(long const *entry)
{
	s_effect_beam_render_entry *render = &g_effect_beam_queue[*entry];
	long model = *effect_beam_get_material_reference(*(long *)(render->definition + 4));
	byte *definition = *(byte **)((byte *)g_tag_instances + (model & 0xffff) * 16 + 8);
	byte *tables = *(byte **)(definition + 0x5c);
	word *rows = *(word **)(tables + 4);
	word *columns = *(word **)(tables + 0xc);
	long count = columns[(rows[0] & 0x1ff) + 15] >> 9;
	for (long i = 0; i < count; ++i)
		effect_beam_draw_pass(render->definition, &render->position, &render->forward,
			render->value, 0, 15, i, *entry);
}

PRIVATE real effect_beam_map_curve_range(s_tag_data const *curve, real value)
{
	byte *data = curve->address;
	if (!(data[1] & 0xf0))
	{
		real lower = *(real *)(data + 4);
		real upper = *(real *)(data + 8);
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

// Evaluates beam dimensions, color and opacity, binds the shader and draws a single pass.
// @retail 0x157020
void __stdcall effect_beam_draw_pass(byte *definition, point3f const *position, vector3f const *forward,
	real value, long row, long column, long element, long entry)
{
	long model = *effect_beam_get_material_reference(*(long *)(definition + 4));
	byte *model_tag_bytes = *(byte **)((byte *)g_tag_instances + (model & 0xffff) * 16 + 8);
	byte *tables = *(byte **)(model_tag_bytes + 0x5c);
	word *rows = *(word **)(tables + 4);
	word *columns = *(word **)(tables + 0xc);
	byte *elements = *(byte **)(tables + 0x14);
	long column_index = (rows[row * 5] & 0x1ff) + column;
	long element_index = (columns[column_index] & 0x1ff) + element;
	long selected = *(long *)(elements + element_index * 10 + 4);
	byte *selected_definition = *(byte **)((byte *)g_tag_instances + (selected & 0xffff) * 16 + 8);
	byte *material = *(byte **)(*(byte **)(selected_definition + 0x20) + 4);
	s_tag_data const *width_curve = (s_tag_data *)(definition + 0x1c);
	real width = tag_function_evaluate_fraction(width_curve, value, 0.0f);
	s_tag_data const *length_curve = (s_tag_data *)(definition + 0x24);
	real length = tag_function_evaluate_fraction(length_curve, value, 0.0f);
	width = effect_beam_map_curve_range(width_curve, width);
	length = effect_beam_map_curve_range(length_curve, length);
	s_tag_data *color_curve = (s_tag_data *)(definition + 0xc);
	real color_value = tag_function_evaluate_fraction(color_curve, value, 0.0f);
	color4f color;
	if (color_curve->address && color_curve->size > 0)
		unpack_color3f(tag_function_get_packed_color(color_curve, color_value), (color3f *)&color.red);
	else
		*(color3f *)&color.red = *(color3f const *)&g_color_argb_white->red;
	color.alpha = effect_beam_evaluate_curve((s_tag_data *)(definition + 0x14), value);
	effect_beam_clamp_color_component(&color.alpha);
	effect_beam_clamp_color_component(&color.red);
	effect_beam_clamp_color_component(&color.green);
	effect_beam_clamp_color_component(&color.blue);
	real attributes[8] = {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, width * -0.5f, length, width};
	g_render_state_stipple_enabled = 0;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	real matrix[12] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
	D3DDevice_SetVertexShaderConstant(0x4e, matrix, 3);
	g_function_context_storage.entry = entry;
	shader_inputs_set_context(&g_function_context_storage.entry);
	shader_pass_set(*(long *)(definition + 4), row, column, element, 0, 10000.0f);
	texture_stages_apply();
	vertex_shader_load((s_shader_cache *)g_shader_storage.data, *(long *)(material + 0x100), 8);
	vertex_streams_reset(g_shader_storage.data);
	*(byte const **)(g_shader_storage.data + 0x8c) = g_vertex_stream_descriptor_table[43];
	if (*(byte const **)(g_shader_storage.data + 0xcc) != g_vertex_stream_descriptor_table[43])
		g_shader_storage.data[0x20c] = 1;
	vertex_shader_apply(g_shader_storage.data);
	effect_sprite_upload_shader_constants();
	effect_sprite_set_attribute_slots();
	effect_sprite_draw_quad((point3f *)position, (point3f *)forward, 1.0f, 0.0f, pack_color4f(&color), 0.0f,
		attributes, attributes, attributes + 4);
}

// Applies yaw and pitch curves and queues the beam for transparent or material passes as needed.
// @retail 0x156b60
void effect_beam_queue_draw(s_effect_beam *beam, real progress, transform4x3f const *matrix)
{
	byte *definition = (byte *)beam;
	if (*(long *)(definition + 4) == NONE || g_effect_beam_queue_count >= 64)
		return;
	long model = *effect_beam_get_material_reference(*(long *)(definition + 4));
	byte *model_tag_bytes = *(byte **)((byte *)g_tag_instances + (model & 0xffff) * 16 + 8);
	byte *tables = *(byte **)(model_tag_bytes + 0x5c);
	dword flags = *(dword *)(*(byte **)(tables + 4) + 2);
	s_effect_beam_render_entry *entry = &g_effect_beam_queue[g_effect_beam_queue_count];
	real yaw = effect_beam_evaluate_curve((s_tag_data *)(definition + 0x2c), progress) * 0.01745329238474369f;
	real pitch = effect_beam_evaluate_curve((s_tag_data *)(definition + 0x34), progress) * 0.01745329238474369f;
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
		byte *record = (byte *)transparent_queue_new_item();
		if (record)
		{
			*(long *)(record + 0x24) = g_effect_beam_queue_count;
			vector3f delta;

			vector3d_from_points3d(&g_frame_storage.camera.position, &entry->position, &delta);
			*(long *)record = 3;
			*(long *)(record + 8) = *(long *)(definition + 4);
			*(void (__stdcall **)(long const *))(record + 0x20) = effect_beam_on_transparent_draw;
			*(real *)(record + 4) = 0.0f - dot3f(&delta, &g_frame_storage.camera.forward);
			*(point3f *)(record + 0x64) = entry->position;
		}
	}
	if (flags & 0xffff7fff)
		render_queue_add_material(0, *(long *)(definition + 4), 10000.0f, 5, NONE, 0xffffffff, 0,
			(t_record_fill)effect_beam_fill_material_record, (dword)effect_beam_on_material_draw, (void *)g_effect_beam_queue_count);
	++g_effect_beam_queue_count;
}

s_function_context_storage g_function_context_storage;
