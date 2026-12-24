// @flags /O2 /arch:SSE /Ob1 /Gr
/* The render queues. The visible parts of models and of the level, placed objects and other surfaces are
   added to them with a material; each pass then collects the draw records of its stage, sorts them and
   draws them. The file also draws the water plane of a level, and it can ask for a bitmap's texture ahead
   of its use. */

#include "render_source_storage.h"
#include "placement_table.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "material_records_storage.h"
#include "material_shader_storage.h"
#include "material_constants_storage.h"
#include "shader_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "bitmap_texture_fetch.h"
#include <xtl.h>
#include "globals.h"
#include "geometry_cache.h"
#include "visible_geometry_frustums.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "projection_outline.h"

void water_set_ripple_matrices(byte const *state);
void water_set_vertex_constants(real const *state);

// Sets the ripple matrices and the vertex constants of the water plane.
// @retail 0x3bf00
bool water_set_shader_constants(byte const *state)
{
	water_set_ripple_matrices(state);
	water_set_vertex_constants((real const *)state);
	return true;
}

extern byte g_render_shader_state_dirty;
extern long g_render_main_target_index;
struct s_render_reset_state;
void shader_state_reset(s_render_reset_state *state);
void __stdcall render_target_copy_screen(long target, bool multiple);
void surface_select_with_viewport(short index, short element, bool use_depth);
byte g_water_refraction_captured;

// Copies the screen to render target 22, through which the water shows what lies behind it, if the level has
// a water plane. Only the first call for a view does so.
// @retail 0x3bea0
bool water_capture_refraction(void)
{
    if (!g_water_refraction_captured)
    {
        g_render_shader_state_dirty = true;
        shader_state_reset((s_render_reset_state *)g_reset_storage.data);
        if (*(long *)((byte *)g_loaded_level_section + 0x214) > 0)
        {
            long target = g_render_main_target_index;
            render_target_copy_screen(22, true);
            surface_select_with_viewport((short)target, 0, true);
        }
        g_water_refraction_captured = true;
        g_render_shader_state_dirty = true;
        shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    }
    return true;
}

#include <string.h>
struct s_view_frustum;
struct s_frustum_camera_view;
bool frustum_build_from_camera(s_frustum_camera_view const *camera, long identifier, box2f const *rectangle, s_view_frustum *result);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
real vector3f_normalize_get_length(vector3f *vector);

/* A camera for the visibility search. plane is its near plane, depth its far distance, and outline the
   corners of the view at distance 1. */
struct s_planar_camera
{
	bool disabled;
	byte unknown01[3];
	transform4x3f inverse;
	transform4x3f matrix;
	bool has_plane;
	byte unknown6d[3];
	real offset;
	plane3f plane;
	byte has_far_plane[4];
	real depth;
	bool valid;
	byte unknown8d[3];
	byte frustum[0x108];
	s_projection_outline outline;
};

/* The start of s_camera_storage under other names: normal is the forward vector, horizontal the up vector,
   and offset and depth are the near and the far distance. */
struct s_planar_camera_source
{
	point3f origin;
	vector3f normal;
	vector3f horizontal;
	byte unknown24[0x40 - 0x24];
	real offset;
	real depth;
};

PRIVATE inline void matrix_cross(vector3f const *a, vector3f const *b, vector3f *out);

// Builds the camera for the visibility search from a view's camera and its projection block, which has the
// clip rectangle at 0x68.
// @retail 0x441b0
void planar_camera_from_view(s_planar_camera_source const *source, s_planar_camera *state, byte const *view)
{
	memset(state, 0, sizeof(*state));
	state->disabled = false;
	state->matrix.left = source->horizontal;
	vector3f_normalize_get_length(&state->matrix.left);
	vector3f *up = &state->matrix.up;
	up->i = 0.0f - source->normal.i;
	up->j = 0.0f - source->normal.j;
	up->k = 0.0f - source->normal.k;
	vector3f_normalize_get_length(up);
	matrix_cross(&state->matrix.left, &state->matrix.up, &state->matrix.forward);
	vector3f_normalize_get_length(&state->matrix.forward);
	state->matrix.position = source->origin;
	state->matrix.scale = 1.0f;
	matrix4x3_invert(&state->matrix, &state->inverse);
	state->has_plane = true;
	state->offset = source->offset;
	vector3f const &normal = source->normal;
	state->plane.n = normal;
	state->plane.d = normal.k * source->origin.z + normal.j * source->origin.y + normal.i * source->origin.x + source->offset;
	*(bool *)state->has_far_plane = true;
	state->depth = source->depth;
	box2f const *rectangle = (box2f const *)(view + 0x68);
	rectangle_corners(rectangle, state->outline.points);
	state->outline.count = 4;
	state->valid = true;
	frustum_build_from_camera((s_frustum_camera_view *)state, 0, rectangle, (s_view_frustum *)state->frustum);
}

struct s_water_matrix
{
	real scale;
	vector3f forward, left, up;
	point3f position;
};

real vector3f_normalize_get_length(vector3f *vector);

PRIVATE inline void matrix_cross(vector3f const *a, vector3f const *b, vector3f *out)
{
	real k = b->j * a->i - b->i * a->j;
	real j = a->k * b->i - b->k * a->i;
	real i = b->k * a->j - a->k * b->j;
	out->i = i;
	out->j = j;
	out->k = k;
}

// Builds a matrix at the origin that keeps the up vector and squares the forward vector against it.
// @retail 0x3c9a0
void matrix4x3_from_up_and_forward(s_water_matrix *matrix, vector3f const *forward, vector3f const *up)
{
	matrix->scale = 1.0f;
	matrix->up = *up;
	matrix_cross(up, forward, &matrix->left);
	vector3f_normalize_get_length(&matrix->left);
	matrix_cross(&matrix->left, up, &matrix->forward);
	vector3f_normalize_get_length(&matrix->forward);
	matrix->position.x = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.z = 0.0f;
}

struct s_bitmap_view;
D3DTexture *fetch_bitmap_texture(s_bitmap_view *, dword, real);

// Asks the texture cache for the texture of a bitmap ahead of its use.
// @retail 0x3bcb0
D3DTexture *bitmap_predict_texture(s_bitmap_data *bitmap)
{
	return fetch_bitmap_texture((s_bitmap_view *)bitmap, 0xe, 0.0f);
}

/* What one source draws in one stage. index is the place of the source in its queue, key the low word of
   its material's tag index. shader_block is the address of the shader variant, and geometry_key tells the
   geometry. */
struct s_sort_record
{
	word index;
	word key;
	byte material_variant;
	byte group;
	word subkey;
	word vertex_shader_variant;
	word unknown0a;
	dword geometry_key;
	dword shader_block;
	dword unknown14;
};

/* A material in a render queue. fill makes its record for a stage, or returns false when there is nothing
   to draw; draw is the address of the function that draws the record. Bit n of flags is set when it draws
   in stage n. */
struct s_record_source
{
	bool (__stdcall *fill)(long, void *, long, long, long, void *, s_sort_record *);
	dword draw;
	long key;
	void *context;
	dword flags;
	byte stage_entry_index;
	byte pass_index;
	word unknown16;
};

class c_particle_tag_interface;
class c_particle_interface;
class c_particle_model_interface;
c_particle_tag_interface *particle_get_tag_interface(long tag_index);
extern c_particle_interface g_particle_tag_interface;
extern c_particle_model_interface g_particle_model_tag_interface;

/* The interface of a particle or particle model tag. Only the two named functions are called here. */
class c_record_reference_view
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
	virtual void slot6() = 0;
	virtual void slot7() = 0;
	virtual void slot8() = 0;
	virtual void slot9() = 0;
	virtual long *reference() = 0;
	virtual void slot11() = 0;
	virtual void slot12() = 0;
	virtual void slot13() = 0;
	virtual void slot14() = 0;
	virtual void slot15() = 0;
	virtual void slot16() = 0;
	virtual void slot17() = 0;
	virtual void slot18() = 0;
	virtual void slot19() = 0;
	virtual void initialize(long tag_index) = 0;
};

/* Gets the table of passes that a material draws in, from the tag that the material names. Particle models
   (PRTM) and particles (prt3) name it through their tag interface, other materials in their block at 0x24.
   The table has the number of passes at 0 and the passes at 4, 10 bytes each: a word whose low 9 bits are
   the index of the first stage word, the flags of the stages at 2 and the smallest size on the screen at
   6. The stage words, one for each stage, are at 0xc: the first entry in the low 9 bits, the number of
   entries above them. The entries are at 0x14, 10 bytes each, with the tag of the shader at 4. A stage has
   the number of the render mode that draws it. */
PRIVATE __forceinline byte *record_format_groups(long tag_index)
{
	long *reference;
	dword kind = *(dword *)g_tag_instances[(short)tag_index].group_and_index;
	if (kind == 0x5052544d || kind == 0x70727433)
	{
		c_record_reference_view *provider = (c_record_reference_view *)particle_get_tag_interface(tag_index);
		reference = provider->reference();
	}
	else
		reference = *(long **)(g_tag_instances[tag_index & 0xffff].bytes + 0x24);
	return *(byte **)(g_tag_instances[*reference & 0xffff].bytes + 0x5c);
}

long light_shadow_caster_pass_variant(bool a, bool b);
long light_shadow_receiver_pass_variant(bool a, bool b, bool c);
long light_color_pass_variant(bool a, bool b);
long light_second_color_pass_variant(bool a);
bool lightmap_matches_structure(void);

// Picks the shader variant a material uses in a stage, or -1 when it draws nothing there.
// @retail 0x15d70
long material_stage_choose_variant(long tag, long stage, long pass, bool first, bool second)
{
	byte *definition = g_tag_instances[tag & 0xffff].bytes;
	long result = 0;
	byte *groups = record_format_groups(tag);
	long group = *(word *)(*(byte **)(groups + 4) + pass * 10) & 0x1ff;
	long count = (*(word **)(groups + 0xc))[group + stage] >> 9;
	if (count > 0)
	{
		switch (stage)
		{
		case 10: result = light_shadow_caster_pass_variant(second, first); break;
		case 11: result = light_shadow_receiver_pass_variant(*(word *)(definition + 0x3e) != 0, true, second); break;
		case 12: result = light_color_pass_variant(*(word *)(definition + 0x3e) != 0, true); break;
		case 13: result = light_second_color_pass_variant(*(word *)(definition + 0x3e) != 0); break;
		case 3: result = lightmap_matches_structure() ? NONE : 3; break;
		}
	}
	else
		result = NONE;
	return result;
}

__declspec(noinline) long vertex_shader_has_variant(long tag_index, dword block_index);

/* Gets the shader block of an entry of a material's stage. The variants of a shader follow each other
   there, 0x132 bytes each, with the tag of the vertex shader at 0x100 and flags at 0x118. */
PRIVATE __forceinline byte *record_material(long tag, long pass, long stage, long entry)
{
	byte *groups = record_format_groups(tag);
	long group = *(word *)(*(byte **)(groups + 4) + pass * 10) & 0x1ff;
	long first = (*(word **)(groups + 0xc))[group + stage] & 0x1ff;
	long material = *(long *)(*(byte **)(groups + 0x14) + (first + entry) * 10 + 4);
	return *(byte **)(*(byte **)(g_tag_instances[material & 0xffff].bytes + 0x20) + 4);
}

// Fills the draw record of a batch of placed flat shapes (types 1 and 2) if its geometry is loaded. The
// handle holds the visible cell in the low 8 bits, the batch in the next 22 and the fade step in the top 2.
// The casts to void here and in the functions below are there to match the original's code.
// @retail 0x4dfa0
bool __stdcall placement_geometry_fill_record(long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out)
{
	(void)&tag; (void)&context; (void)&pass; (void)&stage;
	(void)&entry; (void)&handle; (void)&out;
	byte *table = placement_table_get();
	byte *record = *(byte **)(table + 0x1c) + (((dword)handle >> 8) & 0x3fffff) * 24;
	s_geometry_block_info *block = (s_geometry_block_info *)(*(byte **)(table + 0x14) + *(short *)(record + 6) * 0x2c);
	if (geometry_cache_block_acquire(block, 3) && *(word *)(record + 0xe) > 0)
	{
		out->geometry_key = handle;
		out->material_variant = 0;
		out->group = 4;
		out->subkey = 0xffff;
		byte *material = record_material(tag, pass, stage, entry);
		out->shader_block = (dword)material;
		out->vertex_shader_variant = 0;
		out->unknown14 = 0;
		// The function returns 0 or 1, so the low byte is the result. Written this way to match the
		// original's code.
		union { long value; bool ready; } result;
		result.value = vertex_shader_has_variant(*(long *)((byte *)out->shader_block + 0x100), 0);
		return result.ready;
	}
	return false;
}

// Fills the draw record of a batch of placed models (type 0) if the model and the batch are loaded. They draw
// nothing in stage 1.
// @retail 0x4de20
bool __stdcall placement_model_fill_record(long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out)
{
    bool final_value;
	(void)&tag; (void)&context; (void)&pass; (void)&stage;
	(void)&entry; (void)&handle; (void)&out;
	out->material_variant = 0;
	if (stage == 1) { final_value = false; goto complete; }
	byte *table = placement_table_get();
	byte *record = *(byte **)(table + 0x1c) + (((dword)handle >> 8) & 0x3fffff) * 24;
	long record_tag = (*(long **)((byte *)g_scenario + 0x37c))[(signed char)record[0] * 2 + 1];
	byte *definition = g_tag_instances[record_tag & 0xffff].bytes;
	s_geometry_block_info *block = (s_geometry_block_info *)(*(byte **)(table + 0x14) + *(short *)(record + 6) * 0x2c);
	if (geometry_cache_block_acquire((s_geometry_block_info *)(definition + 0x38), 3) && geometry_cache_block_acquire(block, 3))
	{
		dword index = out->material_variant;
		out->group = 1;
		out->subkey = 0xffff;
		out->geometry_key = handle;
		byte *material = record_material(tag, pass, stage, entry) + index * 0x132;
		out->shader_block = (dword)material;
		out->vertex_shader_variant = 1;
		out->unknown14 = 0;
		union { long value; bool ready; } availability;
		availability.value = vertex_shader_has_variant(*(long *)((byte *)out->shader_block + 0x100), 1);
		final_value = availability.ready;
		goto complete;
	}
	{ final_value = false; goto complete; }
complete:
    return final_value;
}

/* These two do the same as record_format_groups and record_material. They are written with references to
   match the original's code. */
static __forceinline byte *material_get_format_groups(long tag_index)
{
	long *reference;
	dword const *kind_pointer = (dword const *)g_tag_instances[(short)tag_index].group_and_index;
	dword const *const &kept_kind = kind_pointer;
	dword kind = *kept_kind;
	if (kind == 0x5052544d || kind == 0x70727433)
	{
		c_record_reference_view *provider = (c_record_reference_view *)particle_get_tag_interface(tag_index);
		reference = provider->reference();
	}
	else
	{
		byte *definition = g_tag_instances[tag_index & 0xffff].bytes;
		byte *const &kept_definition = definition;
		reference = *(long **)(kept_definition + 0x24);
	}
	byte *format = g_tag_instances[*reference & 0xffff].bytes;
	byte *const &kept_format = format;
	return *(byte **)(kept_format + 0x5c);
}

static __forceinline byte *material_stage_get_block(long tag, long pass, long stage, long entry)
{
	byte *groups = material_get_format_groups(tag);
	word const *group_pointer = (word const *)(*(byte **)(groups + 4) + pass * 10);
	word const *const &kept_group = group_pointer;
	long group = *kept_group & 0x1ff;
	word const *first_pointer = &(*(word **)(groups + 0xc))[group + stage];
	word const *const &kept_first = first_pointer;
	long first = *kept_first & 0x1ff;
	byte const *shader_entry = *(byte **)(groups + 0x14) + (first + entry) * 10;
	byte const *const &kept_entry = shader_entry;
	long material = *(long const *)(kept_entry + 4);
	byte *shader = g_tag_instances[material & 0xffff].bytes;
	byte *const &kept_shader = shader;
	byte *block = *(byte **)(kept_shader + 0x20);
	byte *const &kept_block = block;
	return *(byte **)(kept_block + 4);
}

// Fills the draw record of a batch of placed quads (types 3 to 5) if its geometry is loaded. The type chooses
// the vertex program.
// @retail 0x4e0d0
bool __stdcall placement_quads_fill_record(long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out)
{
	(void)&tag; (void)&context; (void)&pass; (void)&stage;
	(void)&entry; (void)&handle; (void)&out;
	byte *table = placement_table_get();
	byte *blocks = *(byte **)(table + 0x14);
	byte *record = *(byte **)(table + 0x1c) + (((dword)handle >> 8) & 0x3fffff) * 24;
	s_geometry_block_info *block = (s_geometry_block_info *)(blocks + *(short *)(record + 6) * 0x2c);
	long const *pair = &(*(long **)((byte *)g_scenario + 0x37c))[(signed char)record[0] * 2];
	long const *const &kept_pair = pair;
	long record_tag = kept_pair[1];
	byte *definition = g_tag_instances[record_tag & 0xffff].bytes;
	byte *part = *(byte **)(definition + 0x14) + record[1] * 20;
	if (geometry_cache_block_acquire(block, 3) && *(word *)(record + 0xe) > 0)
	{
		out->geometry_key = handle;
		out->material_variant = 0;
		out->group = 4;
		out->subkey = 0xffff;
		byte *material = material_stage_get_block(tag, pass, stage, entry);
		out->shader_block = (dword)material;
		switch (part[4])
		{
		case 3: out->vertex_shader_variant = 7; break;
		case 4: out->vertex_shader_variant = 8; break;
		default: out->vertex_shader_variant = 0; break;
		}
		out->unknown14 = 0;
		union { long value; bool ready; } availability;
		availability.value = vertex_shader_has_variant(*(long *)(material + 0x100), out->vertex_shader_variant);
		return availability.ready;
	}
	return false;
}

typedef bool (__stdcall *t_record_fill)(long, void *, long, long, long, void *, s_sort_record *);

// Adds a material to a render queue; false if the queue is full. It draws in the stages of its pass that
// and_mask lets through and in those of or_mask. value04 is the draw callback, value14 the entry to use in
// each stage.
// @retail 0x3b9d0
bool render_queue_add_source(s_record_sources *data, long tag_index, long pass, dword and_mask, dword or_mask,
	t_record_fill fill, dword value04, void *context, byte value14)
{
	bool result = false;
	if (data->count < (long)data->capacity)
	{
		byte *groups = record_format_groups(tag_index);
		dword flags = *(dword *)(*(byte **)(groups + 4) + pass * 10 + 2);
		s_record_source *source = &data->sources[data->count++];
		source->fill = fill;
		source->draw = value04;
		source->context = context;
		source->key = tag_index;
		source->stage_entry_index = value14;
		source->pass_index = (byte)pass;
		source->flags = (flags & and_mask) | or_mask;
		data->flags |= source->flags;
		result = true;
	}
	return result;
}

s_render_source_storage g_render_source_storage;

// Allocates the three render queues, for 2560, 1024 and 512 sources of 24 bytes.
// @retail 0x3b8a0
void render_queues_initialize(void)
{
	g_render_source_storage.groups[0].capacity = 0xa00;
	g_render_source_storage.groups[0].count = 0;
	void *buffer = VirtualAlloc(0, 0xf000, 0x101000, PAGE_READWRITE);
	if (!buffer) GetLastError();
	g_render_source_storage.groups[0].sources = (s_record_source *)buffer;
	g_render_source_storage.groups[1].capacity = 0x400;
	g_render_source_storage.groups[1].count = 0;
	buffer = VirtualAlloc(0, 0x6000, 0x101000, PAGE_READWRITE);
	if (!buffer) GetLastError();
	g_render_source_storage.groups[1].sources = (s_record_source *)buffer;
	g_render_source_storage.groups[2].capacity = 0x200;
	g_render_source_storage.groups[2].count = 0;
	buffer = VirtualAlloc(0, 0x3000, 0x101000, PAGE_READWRITE);
	if (!buffer) GetLastError();
	g_render_source_storage.groups[2].sources = (s_record_source *)buffer;
}

// Frees the memory of the three render queues.
// @retail 0x3b950
void render_queues_dispose(void)
{
	if (g_render_source_storage.groups[0].sources)
	{
		if (!VirtualFree(g_render_source_storage.groups[0].sources, 0, MEM_RELEASE)) GetLastError();
		g_render_source_storage.groups[0].sources = 0;
	}
	if (g_render_source_storage.groups[1].sources)
	{
		if (!VirtualFree(g_render_source_storage.groups[1].sources, 0, MEM_RELEASE)) GetLastError();
		g_render_source_storage.groups[1].sources = 0;
	}
	if (g_render_source_storage.groups[2].sources)
	{
		if (!VirtualFree(g_render_source_storage.groups[2].sources, 0, MEM_RELEASE)) GetLastError();
		g_render_source_storage.groups[2].sources = 0;
	}
}

// Tells whether no source of a queue draws in a stage.
// @retail 0x3ba90
bool render_queue_stage_is_empty(long bit, s_record_sources const *data)
{
	long result;
	/* Written this way to match the original's code. */
	s_record_sources const *const *reference = &data;
	result = 1 << bit;
	result &= (*reference)->flags;
	return !result;
}

// Orders two draw records by shader block first, then by material, group and vertex program.
// @retail 0x3bb80
bool __stdcall render_record_compare_shader(void const *a, void const *b, void const *context)
{
	s_sort_record const *left = (s_sort_record const *)a;
	s_sort_record const *right = (s_sort_record const *)b;
	if (left->shader_block > right->shader_block) return true;
	if (left->shader_block < right->shader_block) return false;
	if (left->key > right->key) return true;
	if (left->key < right->key) return false;
	if (left->group > right->group) return true;
	if (left->group < right->group) return false;
	if (left->vertex_shader_variant > right->vertex_shader_variant) return true;
	if (left->vertex_shader_variant < right->vertex_shader_variant) return false;
	return false;
}

// Orders two draw records by group first, then by shader block, material and geometry.
// @retail 0x3bbd0
bool __stdcall render_record_compare_group(void const *a, void const *b, void const *context)
{
	s_sort_record const *left = (s_sort_record const *)a;
	s_sort_record const *right = (s_sort_record const *)b;
	if (left->group > right->group) return true;
	if (left->group < right->group) return false;
	if (left->subkey > right->subkey) return true;
	if (left->subkey < right->subkey) return false;
	if (left->shader_block > right->shader_block) return true;
	if (left->shader_block < right->shader_block) return false;
	if (left->key > right->key) return true;
	if (left->key < right->key) return false;
	if (left->geometry_key > right->geometry_key) return true;
	if (left->geometry_key < right->geometry_key) return false;
	if (left->index > right->index) return true;
	if (left->index < right->index) return false;
	return false;
}

typedef bool (__stdcall *t_record_compare)(void const *, void const *, void const *);
typedef void (__stdcall *t_record_draw)(long, void *, long, long, long, void *, s_sort_record *);
void array_quicksort(void *elements, unsigned long count, unsigned long element_size, t_record_compare compare, void const *context);

// Asks each source of a queue that draws in a stage for its record, sorts the records and returns their
// number. They are sorted by shader, in stage 5 by group.
// @retail 0x3bab0
long render_queue_collect_records(s_record_sources *data, void *context, long mode, s_sort_record *out)
{
	/* Written this way to match the original's code. */
	(void)&data;
	(void)&context;
	(void)&mode;
	(void)&out;
	long count = 0;
	for (long i = data->first; i < data->count; ++i)
	{
		s_record_source *source = &data->sources[i];
		if (source->flags & (1 << mode))
		{
			long key = source->key;
			long value15 = source->pass_index;
			s_sort_record *record = &out[count++];
			record->index = (word)i;
			record->key = (word)source->key;
			if (!source->fill(key, context, value15, mode, source->stage_entry_index, source->context, record))
				--count;
		}
	}
	t_record_compare compare = render_record_compare_shader;
	if (mode == 5)
		compare = render_record_compare_group;
	array_quicksort(out, count, sizeof(s_sort_record), compare, data);
	return count;
}

// Collects the records of a stage in a render queue and calls the draw callback of each that has a vertex
// shader. The double counting of the loop is there to match the original's code.
// @retail 0x3bc30
void render_queue_draw_stage(void *context, s_record_sources *data, long mode)
{
    void *const *context_reference = &context;
    s_sort_record records[2560];
    long count = render_queue_collect_records(data, *context_reference, mode, records);
    if (count > 0)
    {
        s_sort_record *record = records;
        volatile long remaining = count;
        do
        {
            s_record_source *source = &data->sources[record->index];
            if (*(long *)((byte *)record->shader_block + 0x100) != NONE)
            {
                t_record_draw callback = (t_record_draw)source->draw;
                callback(source->key, *context_reference, source->pass_index, mode,
                    source->stage_entry_index, source->context, record);
            }
            count = remaining;
            ++record;
            remaining = --count;
        } while (count);
    }
}

#include "flexible_surface_calls.h"

/* A transparent item: the material and what its callbacks need to find the geometry. The two fields lie
   one after the other in s_depth_sorted_record as well. */
struct s_material_submission
{
	long tag;
	long context;
};

// Fills and draws at once each layer that a material has in stage 15, the transparent one. Only its first
// pass counts.
// @retail 0x40f60
void material_draw_transparent_layers(void *submission, surface_render_test fill, surface_render_draw submit)
{
	s_material_submission const *source = (s_material_submission const *)submission;
	(void)&fill;
	(void)&submit;
	byte *groups = record_format_groups(source->tag);
	long group = **(word **)(groups + 4) & 0x1ff;
	long count = (*(word **)(groups + 0xc))[group + 15] >> 9;
	for (long i = 0; i < count; ++i)
	{
		s_sort_record record;
		if (fill(source->tag, 0, 0, 15, i, source->context, &record))
			submit(source->tag, 0, 0, 15, i, source->context, &record);
	}
}

bool __stdcall visible_part_fill_record(long, long, long, long, long, long, void *);
void __stdcall visible_part_draw_record(long, long, long, long, long, long, void *);

// Draws the transparent layers of a visible part when its turn in the depth order comes.
// @retail 0x41020
void __stdcall visible_part_draw_transparent(void *submission)
{
	void *const *submission_reference = &submission;
	material_draw_transparent_layers(*submission_reference, visible_part_fill_record, visible_part_draw_record);
}

extern long g_render_active_mode;
void *g_render_active_mode_group = (void *)NONE;
s_record_sources *g_render_active_mode_sources;
long g_render_queue_drawn_mode;
byte g_transparent_objects_rendering, g_first_person_rendering;
extern byte g_render_shader_state_dirty;
struct s_render_reset_state;
void shader_state_reset(s_render_reset_state *state);

// Draws the queued materials of the current render mode after resetting the shader state. The mask has the
// modes that draw from a queue. Mode 16 also needs fog mode 3, or transparent or first-person objects being
// drawn.
// @retail 0x44550
void render_mode_draw_queue(void)
{
    g_render_queue_drawn_mode = g_render_active_mode;
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    long mode = g_render_active_mode;
    if (((1 << mode) & 0xbffdee) &&
        (mode != 16 || g_frame_storage.fog_mode == 3 || g_transparent_objects_rendering || g_first_person_rendering))
        render_queue_draw_stage(g_render_active_mode_group, g_render_active_mode_sources, mode);
    g_render_queue_drawn_mode = NONE;
}

extern real g_material_detail_scales[7];

// Picks the pass of a material that suits its size on the screen. Despite its name, distance is that size. It
// is scaled for the detail level, and the first pass whose limit is not above it is taken, or the last pass
// if there is none. Level 5 always takes the first pass. The result is always true.
// @retail 0x1bf50
bool material_choose_detail_pass(long level, long tag, real distance, long *out)
{
    long selected = 0;
    long const *tag_pointer = &tag;
    byte *groups = record_format_groups(*tag_pointer);
    long count = *(long *)groups;
    if (g_render_view_storage.uses_detail_override)
        distance *= 2.0f;
    if (level != 5)
    {
        real threshold = g_material_detail_scales[level] * distance;
        for (selected = 0; selected < count; ++selected)
        {
            long *reference;
            dword kind = *(dword *)g_tag_instances[(short)*tag_pointer].group_and_index;
            if (kind == 0x5052544d || kind == 0x70727433)
            {
                c_record_reference_view *provider = 0;
                switch (kind)
                {
                case 0x5052544d: provider = (c_record_reference_view *)&g_particle_model_tag_interface; break;
                case 0x70727433: provider = (c_record_reference_view *)&g_particle_tag_interface; break;
                }
                if (provider)
                    provider->initialize(*tag_pointer);
                reference = provider->reference();
            }
            else
                reference = *(long **)(g_tag_instances[*tag_pointer & 0xffff].bytes + 0x24);
            byte *groups = *(byte **)(g_tag_instances[*reference & 0xffff].bytes + 0x5c);
            byte *entries = *(byte **)(groups + 4);
            if (threshold >= *(real *)(entries + selected * 10 + 6))
                break;
        }
    }
    *out = selected;
    long result;
    if (selected < 0)
        result = 0;
    else
        result = selected > count - 1 ? count - 1 : selected;
    *out = result;
    return result < count;
}

void texture_stages_apply(void);

/* The parts of a geometry block that are read here: a part is a run of indices, and so is each of its
   subparts. */
struct s_draw_part
{
    byte unknown00[6];
    word first, count;
    short subpart, subpart_count;
};
struct s_draw_subpart
{
    word first, count;
    dword unknown04;
};
struct s_draw_geometry
{
    byte unknown00[0xc];
    s_draw_subpart *subparts;
    byte unknown10[0x14];
    word *indices;
};

// Draws a part whole or, when filtered, only the subparts that the mask marks as visible, and returns the
// number of indices. In a triangle list, visible subparts that follow each other are drawn in one call.
// @retail 0x4daa0
long geometry_part_draw_triangles(bool filtered, bool strip, s_draw_geometry const *geometry,
    s_draw_part const *part, dword const *mask)
{
    long result = 0;
    if (!filtered)
    {
        long count = part->count;
        word *indices = geometry->indices + part->first;
        texture_stages_apply();
        D3DDevice_DrawIndexedVertices(strip ? D3DPT_TRIANGLESTRIP : D3DPT_TRIANGLELIST, count, indices);
        result = count;
    }
    else if (strip)
    {
        for (long i = part->subpart; i < part->subpart + part->subpart_count; ++i)
        {
            if (mask[i >> 5] & (1 << (i & 31)))
            {
                s_draw_subpart const *subpart = &geometry->subparts[i];
                long count = subpart->count;
                result += count;
                word *indices = geometry->indices + subpart->first;
                texture_stages_apply();
                D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLESTRIP, count, indices);
            }
        }
    }
    else
    {
        long first = NONE;
        long last = NONE;
        for (long i = part->subpart; i < part->subpart + part->subpart_count; ++i)
        {
            if (mask[i >> 5] & (1 << (i & 31)))
            {
                s_draw_subpart const *subpart = &geometry->subparts[i];
                if (first == NONE)
                {
                    first = subpart->first;
                    last = first + subpart->count - 1;
                }
                else if (subpart->first != last + 1)
                {
                    word *indices = geometry->indices + first;
                    texture_stages_apply();
                    D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, last - first + 1, indices);
                    result += last - first + 1;
                    first = subpart->first;
                    last = first + subpart->count - 1;
                }
                else
                    last = subpart->first + subpart->count - 1;
            }
        }
        if (first != NONE)
        {
            word *indices = geometry->indices + first;
            texture_stages_apply();
            D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, last - first + 1, indices);
            result += last - first + 1;
        }
    }
    return result;
}

void render_queue_add_material(short group, long tag, real distance, long level, long kind,
    dword and_mask, dword or_mask, t_record_fill fill, dword value, void *context);

struct s_cache_record;
s_cache_record *transparent_queue_new_item(void);
long render_sort_type_from_flags(bool first, bool second);

typedef void (__stdcall *t_41490_callback)(void *);

/* An item of the transparent queue, whose items are drawn from back to front. */
struct s_depth_sorted_record
{
    long type;
    real depth;
    long flags;
    byte active;
    byte unknown0d[0x13];
    void (__stdcall *callback)(void *);
    long tag;
    void *context;
    byte unknown2c[0x38];
    point3f position;
};

/* The definition of a material. */
PRIVATE __forceinline byte *record_definition(long tag_index)
{
    long index = tag_index & 0xffff;
    return g_tag_instances[index].bytes;
}

/* The detail level of a material, which chooses the factor in material_choose_detail_pass. */
PRIVATE __forceinline word record_definition_level(byte const *definition)
{
    return *(word const *)(definition + 0x3c);
}

/* The stages in which a pass draws, one bit for each. */
PRIVATE __forceinline dword record_pass_flags(byte const *groups, long pass)
{
    byte const *passes = *(byte *const *)(groups + 4);
    byte const *entry = passes + pass * 10;
    return *(dword const *)(entry + 2);
}

/* The sort type of a material, from two of its flags. */
PRIVATE __forceinline long record_definition_sort_type(byte const *definition)
{
    bool first = (*(word const *)(definition + 0x16) & 1) != 0;
    bool second = ((*(word const *)(definition + 0x16) >> 1) & 1) != 0;
    return render_sort_type_from_flags(first, second);
}

/* Queues a surface that is not part of a visible model, such as a cloth or a ring on the ground: its
   material for stages 1, 2, 3, 5, 6 and 20 and, in the queue of the view, an item of the transparent queue
   for stage 15. Its depth is measured at position, along the forward axis of the camera. distance is the
   size on the screen. */
// @retail 0x41490
void render_queue_add_surface(short group, long tag, long kind, real distance, t_record_fill fill,
    dword value, t_41490_callback callback, void *context, point3f const *position)
{
    byte *definition = record_definition(tag);
    long pass;
    material_choose_detail_pass(record_definition_level(definition), tag, distance, &pass);
    byte *groups = record_format_groups(tag);
    dword flags = record_pass_flags(groups, pass);
    if (flags & 0x10006e)
        render_queue_add_material(group, tag, distance, record_definition_level(definition), kind,
            0xffffffff, 0, fill, value, context);
    if ((flags & 0x8000) && group == 0)
    {
        s_depth_sorted_record *record = (s_depth_sorted_record *)transparent_queue_new_item();
        if (record)
        {
            vector3f delta;
            vector3d_from_points3d(&g_frame_storage.camera.position, position, &delta);
            record->context = context;
            record->tag = tag;
            record->type = record_definition_sort_type(definition);
            record->flags = 0;
            record->callback = callback;
            real depth = dot3f_kij(&delta, &g_frame_storage.camera.forward);
            record->depth = 0.0f - depth;
            record->position = *position;
        }
    }
}

#include <math.h>
dword __cdecl pack_color3f(color3f const *color);

// Sets the vertex shader constants of the water plane: a direction from two angles, how it fades between two
// distances, its waves and its color. Its fog color is set as well.
// @retail 0x3d000
void water_set_vertex_constants(real const *state)
{
    real direction[4] = { 1.0f, -1.0f, -1.0f, 0.5f };
    D3DDevice_SetVertexShaderConstant(-75, direction, 1);
    direction[0] = (real)(cos(state[29]) * sin(state[30]));
    direction[1] = (real)(sin(state[29]) * sin(state[30]));
    direction[2] = (real)cos(state[30]);
    direction[3] = state[25];
    real mapped[4];
    mapped[0] = (real)((direction[0] + 1.0f) * 0.5f);
    mapped[1] = (real)((direction[1] + 1.0f) * 0.5f);
    mapped[2] = (real)((direction[2] + 1.0f) * 0.5f);
    mapped[3] = 0.4970000088214874f;
    D3DDevice_SetVertexShaderConstant(-73, mapped, 1);
    if (state[34] > 0.0001f && state[40] > 0.0001f && state[41] > 0.0001f &&
        state[41] - state[40] > 0.0001f)
    {
        real inverse = 1.0f / state[34];
        struct { real b, a; } local_low_high_record;
        local_low_high_record.a = (real)(inverse * state[40] * 16777215.0);
        local_low_high_record.b = (real)(inverse * state[41] * 16777215.0);
        real inverse_range = 1.0f / (local_low_high_record.b - local_low_high_record.a);
        direction[0] = inverse_range;
        direction[1] = 0.0f - inverse_range * local_low_high_record.a;
        direction[2] = 0.0f;
        direction[3] = 0.0f;
        D3DDevice_SetVertexShaderConstant(-72, direction, 1);
    }
    else
    {
        direction[0] = 0.0f;
        direction[1] = 0.0f;
        direction[2] = 0.0f;
        direction[3] = 0.0f;
        D3DDevice_SetVertexShaderConstant(-72, direction, 1);
    }
    D3DDevice_SetRenderState(D3DRS_FOGCOLOR, pack_color3f((color3f const *)(state + 22)));
    real parameters[4];
    memcpy(parameters, state + 36, sizeof(parameters));
    if (parameters[2] > 0.0001f)
        parameters[2] = 1.0f / parameters[2];
    if (parameters[3] > 0.0001f)
        parameters[3] = 1.0f / parameters[3];
    parameters[1] = 0.0f - state[37];
    D3DDevice_SetVertexShaderConstant(-74, parameters, 1);
    parameters[0] = state[13];
    parameters[1] = state[14];
    parameters[2] = state[15];
    parameters[3] = 1.0f;
    D3DDevice_SetVertexShaderConstant(-71, parameters, 1);
}


#include <string.h>
#include "visibility_slot.h"
#include "sampler_state.h"
struct s_shader_cache;
extern byte *g_render_globals_definition;
extern long g_render_main_target_index;
void vertex_shader_load(s_shader_cache *state, long tag, long index);
void __stdcall vertex_shader_apply(void *state);
void surface_select_with_viewport(short index, short element, bool use_depth);
void render_projection_set_constants(bool scaled, real const *projection, real *output);
dword vertex_shader_select_global_variant(long mode, dword index, long slot_index);
point3f g_water_mesh_corners[4];

// The pragma is there to match the original's code.
#pragma inline_depth(0)
PRIVATE __forceinline void submit_quad_vertices(void)
{
    D3DDevice_Begin(D3DPT_QUADLIST);
    D3DDevice_SetVertexDataColor(9, 0xffffffff);
    D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_water_mesh_corners[0].x, g_water_mesh_corners[0].y, g_water_mesh_corners[0].z, 1.0f);
    D3DDevice_SetVertexDataColor(9, 0xffffffff);
    D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_water_mesh_corners[3].x, g_water_mesh_corners[3].y, g_water_mesh_corners[3].z, 1.0f);
    D3DDevice_SetVertexDataColor(9, 0xffffffff);
    D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_water_mesh_corners[2].x, g_water_mesh_corners[2].y, g_water_mesh_corners[2].z, 1.0f);
    D3DDevice_SetVertexDataColor(9, 0xffffffff);
    D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_water_mesh_corners[1].x, g_water_mesh_corners[1].y, g_water_mesh_corners[1].z, 1.0f);
    D3DDevice_End();
}
#pragma inline_depth()

// Draws the water plane as a quad that writes no color, so that its visible pixels can be counted. Returns
// 640 * 480, the number of pixels that counts as fully visible.
// @retail 0x3bf20
long __stdcall water_draw_visibility_quad(s_slot *slot, byte *data)
{
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    vertex_shader_select_global_variant(0, 0, 2);
    vertex_shader_apply(g_shader_storage.binding_cache);
    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    D3DPIXELSHADERDEF program;
    memset(&program, 0, sizeof(program));
    program.PSRGBOutputs[0] = 0xc0;
    program.PSAlphaOutputs[0] = 0xc0;
    program.PSCombinerCount = 0x11101;
    program.PSTextureModes = 0;
    program.PSInputTexture = 0;
    program.PSDotMapping = 0;
    program.PSCompareMode = 0;
    program.PSRGBInputs[0] = 0xc4200000;
    program.PSAlphaInputs[0] = 0xd4301010;
    program.PSConstant0[0] = 0;
    program.PSConstant1[0] = 0;
    program.PSC0Mapping = 0xffffffff;
    program.PSC1Mapping = 0xffffffff;
    program.PSFinalCombinerConstants = 0x1ff;
    D3DDevice_SetPixelShaderProgram(&program);
    render_projection_set_constants(false, NULL, NULL);
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(3, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(3, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
    D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 1);
    D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
    D3DDevice_SetRenderState(D3DRS_STENCILREF, 0);
    D3DDevice_SetRenderState(D3DRS_STENCILMASK, 0xffffffff);
    D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 0xffffffff);
    D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
    D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
    D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
    D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    D3DDevice_SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    submit_quad_vertices();
    D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
    D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
    return 0x4b000;
}

#include <math.h>
s_water_matrix g_water_ripple_matrix;

PRIVATE __forceinline void set_bump_component(long stage, D3DTEXTURESTAGESTATETYPE component, real value)
{
    D3DDevice_SetTextureStageState(stage, component, *(dword *)&value);
}

// Turns the bump offsets of texture stages 1 to 3 by the heading of the camera and the angle of the waves.
// The water plane has a strength for each stage from 0x68 on; that of stage 2 works the other way round.
// @retail 0x3c650
void water_set_ripple_matrices(byte const *state)
{
    vector3f view_forward = g_render_view_storage.camera.forward;
    double offset = *(real const *)(state + 0x8c);
    double heading = atan2((double)view_forward.i, (double)view_forward.j);
    double angle = heading + offset;
    real sine = sinf(angle);
    real cosine = cosf(angle);
    vector3f const *axis = g_real_math_up3d;
    vector3f squares;
    squares.i = axis->i * axis->i;
    squares.j = axis->j * axis->j;
    squares.k = axis->k * axis->k;
    vector3f sine_axis;
    sine_axis.i = axis->i * sine;
    sine_axis.j = axis->j * sine;
    sine_axis.k = axis->k * sine;
    g_water_ripple_matrix.scale = 1.0f;
    g_water_ripple_matrix.forward.i = (1.0f - squares.i) * cosine + squares.i;
    real xy = ((1.0f - cosine) * axis->i) * axis->j;
    g_water_ripple_matrix.left.i = xy - sine_axis.k;
    g_water_ripple_matrix.forward.j = xy + sine_axis.k;
    g_water_ripple_matrix.left.j = (1.0f - squares.j) * cosine + squares.j;
    real xz = ((1.0f - cosine) * axis->i) * axis->k;
    g_water_ripple_matrix.up.i = xz + sine_axis.j;
    g_water_ripple_matrix.forward.k = xz - sine_axis.j;
    g_water_ripple_matrix.up.k = (1.0f - squares.k) * cosine + squares.k;
    real zy = ((1.0f - cosine) * axis->k) * axis->j;
    g_water_ripple_matrix.up.j = zy - sine_axis.i;
    g_water_ripple_matrix.left.k = zy + sine_axis.i;
    g_water_ripple_matrix.position.x = g_water_ripple_matrix.position.y = g_water_ripple_matrix.position.z = 0.0f;
    set_bump_component(1, D3DTSS_BUMPENVMAT00, *(real const *)(state + 0x68) * g_water_ripple_matrix.forward.i);
    set_bump_component(1, D3DTSS_BUMPENVMAT01, *(real const *)(state + 0x68) * g_water_ripple_matrix.forward.j);
    set_bump_component(1, D3DTSS_BUMPENVMAT10, *(real const *)(state + 0x68) * g_water_ripple_matrix.left.i);
    set_bump_component(1, D3DTSS_BUMPENVMAT11, *(real const *)(state + 0x68) * g_water_ripple_matrix.left.j);
    set_bump_component(2, D3DTSS_BUMPENVMAT00, 0.0f - *(real const *)(state + 0x6c) * g_water_ripple_matrix.forward.i);
    set_bump_component(2, D3DTSS_BUMPENVMAT01, 0.0f - *(real const *)(state + 0x6c) * g_water_ripple_matrix.forward.j);
    set_bump_component(2, D3DTSS_BUMPENVMAT10, 0.0f - *(real const *)(state + 0x6c) * g_water_ripple_matrix.left.i);
    set_bump_component(2, D3DTSS_BUMPENVMAT11, 0.0f - *(real const *)(state + 0x6c) * g_water_ripple_matrix.left.j);
    set_bump_component(3, D3DTSS_BUMPENVMAT00, *(real const *)(state + 0x70) * g_water_ripple_matrix.forward.i);
    set_bump_component(3, D3DTSS_BUMPENVMAT01, *(real const *)(state + 0x70) * g_water_ripple_matrix.forward.j);
    set_bump_component(3, D3DTSS_BUMPENVMAT10, *(real const *)(state + 0x70) * g_water_ripple_matrix.left.i);
    set_bump_component(3, D3DTSS_BUMPENVMAT11, *(real const *)(state + 0x70) * g_water_ripple_matrix.left.j);
}

byte render_is_widescreen();
s_water_matrix g_water_camera_matrix;

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

// Places the water mesh under the camera, turns it with the view and makes it wide enough to fill the view,
// then finds its four corners in the world. The size of the mesh grows with the camera's height above the
// water. The half angle of view counts as at most 44.7 degrees.
// @retail 0x3ca90
void water_update_transform(byte const *state)
{
	if (*(real const *)(state + 0x7c) == 0.0f) return;
	real height = *(real const *)(state + 0x84);
	real offset = *(real const *)(state + 0xa8);
	point3f camera = g_frame_storage.camera.position;
	real distance = camera.z - height;
	if (distance < 0.0f) distance = 0.0f - distance;
	if (distance < 0.0001f) distance = 0.0001f;
	matrix4x3_from_up_and_forward(&g_water_camera_matrix, (vector3f const *)&g_render_view_storage.camera.forward, g_real_math_up3d);
	g_water_camera_matrix.position.x = camera.x;
	g_water_camera_matrix.position.y = camera.y;
	g_water_camera_matrix.position.z = height - distance * offset;
	g_water_camera_matrix.scale = distance;
	real aspect = ((real)(short)g_frame_storage.right - (real)(short)g_frame_storage.left) / ((short)g_frame_storage.bottom - (short)g_frame_storage.top);
	real tangent = tanf(*(real const *)(state + 0x7c) * 0.5f) * *(real const *)(state + 0x80);
	if (render_is_widescreen())
		aspect *= 1.5f;
	real half_angle = MIN(g_frame_storage.camera.angle * 0.5f, 0.7806857824325562f);
	real view_tangent = tanf(half_angle) * aspect;
	real width_scale = MAX(view_tangent / tangent, 1.0f);
	if (1.0f < width_scale) width_scale *= 1.13f;
	width_scale *= distance;
	real (*matrix)[4] = g_material_constants_storage.matrix;
	matrix[0][0] = g_water_camera_matrix.forward.i * distance;
	matrix[0][1] = g_water_camera_matrix.left.i * width_scale;
	matrix[0][2] = g_water_camera_matrix.up.i;
	matrix[0][3] = g_water_camera_matrix.position.x;
	matrix[1][0] = g_water_camera_matrix.forward.j * distance;
	matrix[1][1] = g_water_camera_matrix.left.j * width_scale;
	matrix[1][2] = g_water_camera_matrix.up.j;
	matrix[1][3] = g_water_camera_matrix.position.y;
	matrix[2][0] = g_water_camera_matrix.forward.k * distance;
	matrix[2][1] = g_water_camera_matrix.left.k * width_scale;
	matrix[2][2] = g_water_camera_matrix.up.k;
	matrix[2][3] = g_water_camera_matrix.position.z;
	/* The two near corners, then the two far ones. */
	real corner_x = tanf(-12.0f * (*(real const *)(state + 0x7c) * 0.04f));
	real tangent2 = tanf(*(real const *)(state + 0x7c) * 0.5f) * *(real const *)(state + 0x80);
	real corner_y = sqrtf(corner_x * corner_x + 1.0f) * tangent2;
	g_water_mesh_corners[0].x = corner_x;
	g_water_mesh_corners[0].y = 0.0f - corner_y;
	g_water_mesh_corners[0].z = 0.0f;
	g_water_mesh_corners[1].x = corner_x;
	g_water_mesh_corners[1].y = corner_y;
	g_water_mesh_corners[1].z = 0.0f;
	corner_x = *(real const *)(state + 0x88);
	corner_y = sqrtf(corner_x * corner_x + 1.0f) * tangent2;
	g_water_mesh_corners[2].x = corner_x;
	g_water_mesh_corners[2].y = corner_y;
	g_water_mesh_corners[2].z = 0.0f;
	g_water_mesh_corners[3].x = corner_x;
	g_water_mesh_corners[3].y = 0.0f - corner_y;
	g_water_mesh_corners[3].z = 0.0f;
	/* The corners moved into the world. The order of the sums matches the original's code. */
	point3f corners[4];
	corners[0].x = g_material_constants_storage.matrix[0][0] * g_water_mesh_corners[0].x + g_material_constants_storage.matrix[0][1] * g_water_mesh_corners[0].y + g_material_constants_storage.matrix[0][2] * g_water_mesh_corners[0].z + g_material_constants_storage.matrix[0][3];
	corners[1].x = g_material_constants_storage.matrix[0][0] * g_water_mesh_corners[1].x + g_material_constants_storage.matrix[0][1] * g_water_mesh_corners[1].y + g_material_constants_storage.matrix[0][2] * g_water_mesh_corners[1].z + g_material_constants_storage.matrix[0][3];
	corners[2].x = g_material_constants_storage.matrix[0][0] * g_water_mesh_corners[2].x + g_material_constants_storage.matrix[0][1] * g_water_mesh_corners[2].y + g_material_constants_storage.matrix[0][2] * g_water_mesh_corners[2].z + g_material_constants_storage.matrix[0][3];
	corners[3].x = g_material_constants_storage.matrix[0][0] * g_water_mesh_corners[3].x + g_material_constants_storage.matrix[0][1] * g_water_mesh_corners[3].y + g_material_constants_storage.matrix[0][2] * g_water_mesh_corners[3].z + g_material_constants_storage.matrix[0][3];
	corners[0].y = g_material_constants_storage.matrix[1][0] * g_water_mesh_corners[0].x + g_material_constants_storage.matrix[1][1] * g_water_mesh_corners[0].y + g_material_constants_storage.matrix[1][2] * g_water_mesh_corners[0].z + g_material_constants_storage.matrix[1][3];
	corners[1].y = g_material_constants_storage.matrix[1][0] * g_water_mesh_corners[1].x + g_material_constants_storage.matrix[1][1] * g_water_mesh_corners[1].y + g_material_constants_storage.matrix[1][2] * g_water_mesh_corners[1].z + g_material_constants_storage.matrix[1][3];
	corners[2].y = g_material_constants_storage.matrix[1][0] * g_water_mesh_corners[2].x + (g_material_constants_storage.matrix[1][1] * g_water_mesh_corners[2].y + g_material_constants_storage.matrix[1][2] * g_water_mesh_corners[2].z) + g_material_constants_storage.matrix[1][3];
	corners[3].y = g_material_constants_storage.matrix[1][0] * g_water_mesh_corners[3].x + (g_material_constants_storage.matrix[1][1] * g_water_mesh_corners[3].y + g_material_constants_storage.matrix[1][2] * g_water_mesh_corners[3].z) + g_material_constants_storage.matrix[1][3];
	corners[0].z = g_material_constants_storage.matrix[2][0] * g_water_mesh_corners[0].x + g_material_constants_storage.matrix[2][1] * g_water_mesh_corners[0].y + g_material_constants_storage.matrix[2][2] * g_water_mesh_corners[0].z + g_material_constants_storage.matrix[2][3];
	corners[1].z = g_material_constants_storage.matrix[2][0] * g_water_mesh_corners[1].x + g_material_constants_storage.matrix[2][1] * g_water_mesh_corners[1].y + g_material_constants_storage.matrix[2][2] * g_water_mesh_corners[1].z + g_material_constants_storage.matrix[2][3];
	corners[2].z = g_material_constants_storage.matrix[2][0] * g_water_mesh_corners[2].x + g_material_constants_storage.matrix[2][1] * g_water_mesh_corners[2].y + g_material_constants_storage.matrix[2][2] * g_water_mesh_corners[2].z + g_material_constants_storage.matrix[2][3];
	corners[3].z = g_material_constants_storage.matrix[2][0] * g_water_mesh_corners[3].x + g_material_constants_storage.matrix[2][1] * g_water_mesh_corners[3].y + g_material_constants_storage.matrix[2][2] * g_water_mesh_corners[3].z + g_material_constants_storage.matrix[2][3];
	memcpy(g_water_mesh_corners, corners, sizeof(corners));
}

void *visible_geometry_get_section_info(short index, bool instance);
long vertex_shader_get_variant(long mode, dword index, long tag);
extern byte *g_render_globals_definition;
extern byte g_transparent_objects_rendering, g_first_person_rendering;

/* What visible_part_get_sort_info finds out about a visible part. If active, values is the plane it sorts
   by. */
struct s_render_part_context
{
    long material;
    point3f position;
    real radius;
    byte active;
    byte unknown15[3];
    real values[4];
    real priority;
};
extern real g_render_detail_scale;
long render_queue_choose(long index, bool first, bool second);

// Queues one visible part of a model or of the level: its material in a render queue and, in the view, an
// item of the transparent queue if it has a stage 15. weight is its size on the screen divided by 4. group is
// 0 for the view, other values for a light; in group 3 it casts no shadow. A part that is both lit and casts
// one goes to two queues.
// @retail 0x41040
void render_queue_add_visible_part(long index, long part_index, long group, byte weight,
    s_render_part_context const *context, long material_override, bool force,
    dword and_mask, dword or_mask)
{
    s_visible_geometry_entry const *entry = &g_material_records_storage.visible_geometry_entries[(short)index];
    byte const *geometry = visible_entry_geometry((short)index);
    byte const *part = *(byte **)(geometry + 4) + part_index * 0x48;
    dword handle = (((dword)weight << 16) | index) << 8 | part_index;
    real priority = weight * context->priority * g_render_detail_scale * 4.0f;
    long kind = *(word const *)part;
    if (kind == 0 || kind == 5 || context->material == NONE) return;
    long material = material_override;
    if (material == NONE) material = context->material;
    byte const *definition = record_definition(material);
    long pass;
    material_choose_detail_pass(record_definition_level(definition), material, priority, &pass);
    byte const *groups = record_format_groups(material);
    dword flags = record_pass_flags(groups, pass);
    if (material_override != NONE)
    {
        groups = record_format_groups(context->material);
        dword source_flags = record_pass_flags(groups, pass);
        groups = record_format_groups(material_override);
        /* The part is left out if its own material draws in stage 7 or 15 but not in 1 or 3, and the other
           one draws in stage 21. */
        if ((source_flags & 0x8080) && !(source_flags & 0xa) &&
            (*(dword const *)(*(byte **)(groups + 4) + 2) & 0x200000)) return;
    }
    if ((flags & 0xffff7fff) || force)
    {
        bool first = (entry->render_flags & 2) != 0;
        bool second = (entry->render_flags & 4) && group != 3;
        if (first && second && group != 0)
            render_queue_add_material(2, material, priority, record_definition_level(definition), *(word const *)part,
                and_mask, or_mask, (t_record_fill)visible_part_fill_record, (dword)visible_part_draw_record, (void *)handle);
        render_queue_add_material((short)render_queue_choose(group, first, second), material, priority,
            record_definition_level(definition), *(word const *)part, and_mask, or_mask,
            (t_record_fill)visible_part_fill_record, (dword)visible_part_draw_record, (void *)handle);
    }
    if ((flags & 0x8000) && !force && group == 0)
    {
        s_depth_sorted_record *record = (s_depth_sorted_record *)transparent_queue_new_item();
        if (record)
        {
            vector3f delta;
            vector3d_from_points3d(&g_frame_storage.camera.position, &context->position, &delta);
            record->tag = material;
            record->context = (void *)handle;
            record->type = record_definition_sort_type(definition);
            record->flags = 0;
            record->callback = visible_part_draw_transparent;
            real depth = dot3f(&delta, &g_frame_storage.camera.forward);
            record->depth = (0.0f - depth) - context->radius;
            record->position = context->position;
            record->active = context->active;
            if (record->active) memcpy((byte *)record + 0x10, context->values, sizeof(context->values));
        }
    }
}

// Fills the draw record of a visible part for a stage: the shader variant, the geometry key and the vertex
// program. The handle holds the part in the low 8 bits, the visible entry in the next 16 and the weight in
// the top 8. In stage 3 the variant is the kind of baked light. In stages 18 and 19 a material without flag 4
// is replaced by a default one of the render globals. Lookups are repeated and tests spelled out to match the
// original's code.
// @retail 0x4cbf0
bool __stdcall visible_part_fill_record(long tag, long context, long pass, long stage,
    long entry_index, long handle, void *record)
{
    bool result = false;
    s_sort_record *out = (s_sort_record *)record;
    short key = handle & 0xff;
    short index = (short)(handle >> 8);
    s_visible_geometry_entry *source = &g_material_records_storage.visible_geometry_entries[index];
    long mode = material_stage_choose_variant(tag, stage, pass, source->tag != NONE,
        (bool)((source->render_flags >> 10) & 1));
    switch (stage)
    {
    case 3:
        switch (source->render_flags >> 29)
        {
        case 0: mode = 0; break;
        case 1: mode = 1; break;
        case 2: mode = 2; break;
        case 3: mode = 3; break;
        case 4: mode = 4; break;
        default: mode = 3; break;
        }
        break;
    case 18:
    {
        byte *definition = g_tag_instances[tag & 0xffff].bytes;
        if (!(definition[0x16] & 4))
        {
            byte *groups = record_format_groups(tag);
            byte *pass_entry = *(byte **)(groups + 4) + pass * 10;
            tag = *(long *)(g_render_globals_definition + 0xd0);
            pass = 0;
            byte *object = *(byte **)source->draw_context;
            if (object)
            {
                if (!(*(dword *)(pass_entry + 2) & 0x8000)) mode = object[0x76] >= 0xff;
                else mode = 2;
            }
        }
        break;
    }
    case 19:
    {
        byte *definition = g_tag_instances[tag & 0xffff].bytes;
        if (!(definition[0x16] & 4))
        {
            tag = *(long *)(g_render_globals_definition + 0xd0);
            pass = 0;
            byte *object = *(byte **)source->draw_context;
            if (object && g_render_view_storage.view_context.fog_sheet_index != NONE && !g_render_view_storage.view_context.draws_sheets_early &&
                (g_render_view_storage.view_context.minimum_sheet_opacity > g_render_view_storage.view_context.maximum_sheet_opacity ? g_render_view_storage.view_context.minimum_sheet_opacity : g_render_view_storage.view_context.maximum_sheet_opacity) > 0.0f && object[0x76] < 0xff)
                mode = 0;
        }
        break;
    }
    case 16:
    {
        bool enabled = g_render_view_storage.view_context.uses_layered_planar_fog && !g_transparent_objects_rendering && !g_first_person_rendering;
        dword bits = source->render_flags;
        if ((bits >> 7) & 1)
        {
            if ((bits >> 8) & 1) mode = enabled ? NONE : 1;
            else mode = enabled ? 2 : 0;
        }
        else
            mode = NONE;
        break;
    }
    }
    out->material_variant = (byte)mode;
    if (mode != NONE)
    {
        if (source->flags >> 29)
        {
            if (source->flags >> 29 != 1)
            {
                out->group = 2;
                out->geometry_key = ((source->flags >> 9) & 0x1ff) | ((source->tag & 0xffff) << 11);
            }
            else
            {
                out->group = 1;
                out->geometry_key = ((source->flags >> 9) & 0x1ff) | ((source->tag & 0xffff) << 11);
            }
        }
        else
            out->group = 1;
        byte *section = (byte *)visible_geometry_get_section_info(index, (bool)((source->render_flags >> 12) & 1));
        byte *geometry;
        {
            s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
            if (entry->tag != NONE)
            {
                byte *definition = g_tag_instances[entry->tag & 0xffff].bytes;
                byte *sections = *(byte **)(definition + 0x28);
                geometry = *(byte **)(sections + ((entry->flags >> 9) & 0x1ff) * 0x5c + 0x34);
            }
            else
            {
                byte *structure = (byte *)g_loaded_level_section;
                if (!(bool)((source->render_flags >> 12) & 1))
                    geometry = *(byte **)(*(byte **)(structure + 0xa0) + ((entry->flags >> 9) & 0x1ff) * 0xb0 + 0x50);
                else
                {
                    short definition_index = *(short *)(*(byte **)(structure + 0x144) +
                        ((entry->flags >> 18) & 0x7ff) * 0x58 + 0x34);
                    geometry = *(byte **)(*(byte **)(structure + 0x13c) + definition_index * 0xc8 + 0x50);
                }
            }
        }
        byte *geometry_entry = *(byte **)(geometry + 4) + (short)key * 72;
        dword material_index = out->material_variant;
        out->shader_block = (dword)(record_material(tag, pass, stage, entry_index) + material_index * 0x132);
        word primitive = *(word *)geometry_entry;
        bool first;
        switch (primitive)
        {
        case 1:
        case 2:
        case 3:
            first = true;
            break;
        case 4:
        case 5:
            first = false;
            break;
        default:
            first = true;
            break;
        }
        byte selection = first ? section[0x10] : section[0x11];
        long shader = vertex_shader_get_variant(*(word *)(section + 0x14), (signed char)selection,
            *(long *)((byte *)out->shader_block + 0x100));
        out->vertex_shader_variant = (word)shader;
        out->unknown14 = *(dword *)source->draw_context;
        result = (byte)vertex_shader_has_variant(*(long *)((byte *)out->shader_block + 0x100), (word)shader) != 0;
        if (stage == 5)
            result = (bool)((source->render_flags >> 13) & 1);
    }
    return result;
}

bool __stdcall water_test_visibility(dword value);
dword vertex_shader_select_variant(long mode, dword index, long tag);
void vertex_constants_set_transform(real const *constants);
struct s_stream_description;
void vertex_stream_add_buffer(s_stream_description const *stream);
void shader_inputs_set_context(void *state);
void vertex_compression_set_constants(real const *bounds, long flags);
void shader_pass_set(long tag, long first, long second, long third, long fourth, real scale);
bool __stdcall geometry_draw_indexed(D3DPRIMITIVETYPE type, word const *indices, long count);
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil);
bool __stdcall render_sky_reflection(real height, dword color);

// Draws the first water plane of the level, with the copy of the screen and the reflection of the sky if bits
// 20 and 19 of its shader's flags ask for them, and asks for its textures ahead of their use. Without render
// it only does the last. clear is set when the pass of mode 6, which also clears the target, had nothing to
// draw.
// @retail 0x3c3c0
bool __stdcall water_render(bool render, bool clear)
{
    byte *structure = (byte *)g_loaded_level_section;
    if (*(long *)(structure + 0x214) > 0)
    {
        byte *state = *(byte **)(structure + 0x218);
        if (*(real *)(state + 0x7c) != 0.0f && render)
        {
            water_update_transform(state);
            long tag;
            if (water_test_visibility((dword)state) && geometry_cache_block_acquire((s_geometry_block_info *)(state + 0x10), 3) && (tag = *(long *)(state + 4)) != NONE)
            {
                s_tag_instance *instance = g_tag_instances + (short)tag;
                byte *material_reference;
                switch (*(dword *)instance->group_and_index)
                {
                case 0x5052544d:
                case 0x70727433:
                    material_reference = (byte *)((c_record_reference_view *)particle_get_tag_interface(tag))->reference();
                    break;
                default:
                    material_reference = *(byte **)(g_tag_instances[tag & 0xffff].bytes + 0x24);
                    break;
                }
                byte *material = g_tag_instances[*(long *)material_reference & 0xffff].bytes;
                byte *table = *(byte **)(material + 0x5c);
                long first = **(word **)(table + 4) & 0x1ff;
                long second = ((word *)(*(byte **)(table + 0xc) + 6))[first] & 0x1ff;
                long shader_tag = *(long *)(*(byte **)(table + 0x14) + second * 10 + 4);
                byte *shader = *(byte **)(*(byte **)(g_tag_instances[shader_tag & 0xffff].bytes + 0x20) + 4);
                long shader_index = *(long *)(shader + 0x100);
                dword flags = *(dword *)(shader + 0x118);
                render = (bool)((flags >> 19) & 1);
                if ((bool)((flags >> 20) & 1)) water_capture_refraction();
                if (render) render_sky_reflection(*(real *)(state + 0x84), pack_color3f((color3f const *)(state + 0x58)));
                if (clear) render_target_clear(0x10, 0xffffff, 0.0f, 0);
                byte *geometry = *(byte **)(state + 0xc);
                vertex_shader_select_variant(1, 1, shader_index);
                vertex_constants_set_transform((real const *)g_material_constants_storage.matrix);
                vertex_stream_add_buffer(*(s_stream_description const **)(geometry + 0x3c));
                vertex_shader_apply(g_shader_storage.binding_cache);
                memset(g_material_shader_storage.data, 0, 0x78);
                shader_inputs_set_context(g_material_shader_storage.data);
                vertex_compression_set_constants(0, 0);
                shader_pass_set(tag, 0, 3, 0, 0, 100000.0f);
                render_projection_set_constants(false, 0, 0);
                water_set_shader_constants(state);
                geometry_draw_indexed((D3DPRIMITIVETYPE)8, *(word const **)(geometry + 0x24), *(long *)(geometry + 0x20));
            }
            tag = *(long *)(state + 4);
            if (tag != NONE)
            {
                byte *references = *(byte **)(g_tag_instances[tag & 0xffff].bytes + 0x24);
                for (long i = 0; i < *(long *)(references + 4); ++i)
                {
                    byte *reference = *(byte **)(references + 8) + i * 12;
                    if (*(long *)reference == NONE) continue;
                    long bitmap_tag = *(long *)reference;
                    byte *definition = g_tag_instances[bitmap_tag & 0xffff].bytes;
                    for (long j = 0; j < *(long *)(definition + 0x44); ++j)
                    {
                        byte *bitmap = *(byte **)(definition + 0x48) + j * 0x74;
                        if (bitmap) bitmap_predict_texture((s_bitmap_data *)bitmap);
                    }
                }
            }
        }
    }
    return true;
}

// Adds a material to one of the three render queues, with the pass that suits its size on the screen
// (distance) and its detail level. A group of NONE adds nothing. The pass number shares its place with
// distance to match the original's code.
// @retail 0x40e30
void render_queue_add_material(short group, long tag, real distance, long level, long kind,
    dword and_mask, dword or_mask, t_record_fill fill, dword value, void *context)
{
    long const *level_reference = &level;
    long const *kind_reference = &kind;
    (void)*kind_reference;
    if (group != NONE && material_choose_detail_pass(*level_reference, tag, distance, (long *)&distance))
        render_queue_add_source(&g_render_source_storage.groups[group], tag, *(long *)&distance, and_mask, or_mask, fill, value, context, 0);
}

s_material_constants_storage g_material_constants_storage;

s_material_shader_storage g_material_shader_storage;

struct s_render_transform_record;
struct s_primitive_definition;
struct s_primitive_header;
struct s_light_transfer_definition;
struct s_vertex_buffer_view;
void shader_update_render_textures(long tag, long stage);
void visible_entry_set_transform(s_render_transform_record const *record);
void visible_geometry_set_vertex_bounds(dword const *record, word const *kind);
struct s_surface_size;
void light_transfer_set_shader_constants(long key, s_surface_size const *size, long index);
void *light_transfer_get_vertex_stream(long key, s_light_transfer_definition *definition, long entry);
s_primitive_header *lightmap_get_vertex_color_stream(s_primitive_definition *, long, bool, long);
void lightmap_palette_select(long stage, long index);
bool geometry_part_set_vertex_shader(long, byte const *, word const *, byte const *,
    s_vertex_buffer_view const *, s_vertex_buffer_view const *, s_vertex_buffer_view const *);
void visible_part_apply_shader(byte const *, long, byte, short, long, long, long, long);
void __stdcall visible_entry_begin_draw(short, long, bool);
void visible_entry_end_draw(short, long, bool);

/* Where the baked light of a piece of the level is: the bitmap and the palette, or NONE. */
struct s_lightmap_bitmap_mapping
{
    short bitmap;
    signed char texture;
    byte pad;
};

struct s_lightmap_buffer_storage
{
    byte pad00[4];
    long *mask_header;
};

struct s_lightmap_vertex_buffer
{
    byte flags;
    byte pad01[0x33];
    s_lightmap_buffer_storage *storage;
};

struct s_lightmap_vertex_group
{
    word unknown00;
    word buffer_index;
    dword unknown04;
    word *counts;
};

/* The parts of the level's baked light that are read here. The groups are for pieces of the level,
   groups_alt for models, with a vertex count for each of their sections. */
struct s_lightmap_geometry_view
{
    byte pad00[0x2c];
    s_lightmap_bitmap_mapping *section_mappings;
    byte pad30[0x14];
    s_lightmap_vertex_buffer *buffers;
    byte pad48[4];
    s_lightmap_bitmap_mapping *group_mappings;
    byte pad50[4];
    s_lightmap_vertex_group *groups;
    byte pad58[0xc];
    s_lightmap_vertex_group *groups_alt;
};

/* Gets the second vertex stream of the baked light, which buffers with flag 1 have, with 4 bytes for each
   vertex. first chooses between groups and groups_alt. The offset in the buffer is set as in
   lightmap_get_vertex_color_stream. */
PRIVATE inline void *primitive_mask_get(s_lightmap_geometry_view *data, long index, bool first, long element)
{
    void *result = NULL;
    s_lightmap_vertex_group *group;
    long size;
    if (first)
    {
        group = &data->groups[index];
        size = group->counts[0] * 4;
    }
    else
    {
        group = &data->groups_alt[index];
        size = group->counts[element] * 4;
    }
    s_lightmap_vertex_buffer *buffer = &data->buffers[group->buffer_index];
    if (buffer->flags & 1)
    {
        result = buffer->storage->mask_header;
        ((long *)result)[1] = size;
        ((long *)result)[2] = size;
    }
    return result;
}

// Draws a visible part from its record: baked light, vertex streams, shader state and triangles. packed is
// the handle that visible_part_fill_record explains. A material with bit 0 of its flags is a compound one: it
// gets no baked light, its bitmaps are asked for ahead, and it may need the copy of the screen.
// @retail 0x4d0b0
void __stdcall visible_part_draw_record(long tag, long first, long second, long mode,
    long fourth, long packed, void *record_address)
{
    byte *definition = g_tag_instances[tag & 0xffff].bytes;
    short part_index = (short)(packed & 0xff);
    short index = (short)(packed >> 8);
    byte value = (byte)(packed >> 24);
    *(long *)(g_reset_storage.data + 8) = tag;
    if ((mode == 18 || mode == 19) && !(definition[0x16] & 4))
    {
        tag = *(long *)(g_render_globals_definition + 0xd0);
        second = 0;
    }
    bool compound = (definition[0x16] & 1) != 0;
    long entry_index = index;
    dword entry_flags = g_material_records_storage.visible_geometry_entries[entry_index].render_flags;
    s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[entry_index];
    bool texture_applied = false;
    if ((entry_flags & 0x4000) && mode == 16) return;
    byte *geometry = visible_entry_geometry(entry, entry_flags);
    byte *part = *(byte **)(geometry + 4) + part_index * 0x48;
    shader_update_render_textures(tag, mode);
    visible_entry_set_transform((s_render_transform_record *)entry);
    visible_geometry_set_vertex_bounds((dword *)entry, (word *)part);
    byte const *selection = (byte const *)visible_geometry_get_section_info(index, (entry->render_flags & 0x1000) != 0);
    void *extra = 0;
    if (mode == 5 && entry->tag != NONE && !compound)
    {
        byte *model = g_tag_instances[entry->tag & 0xffff].bytes;
        if (*(long *)(model + 0x74) > 0)
        {
            s_light_transfer_definition *resource = *(s_light_transfer_definition **)(model + 0x78);
            long key = **(long **)entry->draw_context;
            light_transfer_set_shader_constants(key, (s_surface_size const *)resource, entry->flags & 15);
            extra = light_transfer_get_vertex_stream(key, resource, ((entry->flags >> 9) & 0x1ff));
        }
    }
    void *mask = 0, *stream = 0;
    if (mode == 3 && (entry->render_flags >> 29) != 3 && !compound)
    {
        long bitmap = NONE;
        long texture = NONE;
        if (((entry->flags >> 18) & 0x7ff) != 0x7ff)
        {
            if (entry->tag != NONE)
            {
                if ((entry->render_flags >> 29) != 2)
                {
                    s_lightmap_geometry_view *data = *(s_lightmap_geometry_view **)((byte *)g_level_baked_lighting + 0x84);
                    mask = primitive_mask_get(data, ((entry->flags >> 18) & 0x7ff), false, ((entry->flags >> 9) & 0x1ff));
                    stream = lightmap_get_vertex_color_stream((s_primitive_definition *)data, ((entry->flags >> 18) & 0x7ff), false, ((entry->flags >> 9) & 0x1ff));
                    bitmap = NONE;
                }
            }
            else
            {
                s_lightmap_geometry_view *data = *(s_lightmap_geometry_view **)((byte *)g_level_baked_lighting + 0x84);
                mask = primitive_mask_get(data, ((entry->flags >> 18) & 0x7ff), true, NONE);
                stream = lightmap_get_vertex_color_stream((s_primitive_definition *)data, ((entry->flags >> 18) & 0x7ff), true, NONE);
                s_lightmap_bitmap_mapping *mapping = &data->group_mappings[(entry->flags >> 18) & 0x7ff];
                texture = mapping->texture;
                bitmap = mapping->bitmap;
            }
        }
        else if (entry->tag == NONE)
        {
            s_lightmap_geometry_view *data = *(s_lightmap_geometry_view **)((byte *)g_level_baked_lighting + 0x84);
            s_lightmap_bitmap_mapping *mapping = &data->section_mappings[(entry->flags >> 9) & 0x1ff];
            texture = mapping->texture;
            bitmap = mapping->bitmap;
        }
        if (texture != NONE)
        {
            lightmap_palette_select(3, texture);
            texture_applied = true;
        }
        g_reset_storage.bitmap_index = bitmap;
    }
    for (short i = 0; i < *(long *)(geometry + 0x38); ++i)
        _mm_prefetch((char *)(geometry + 0x3c + i * 32), _MM_HINT_T0);
    _mm_prefetch((char *)selection, _MM_HINT_T0);
    _mm_prefetch((char *)part, _MM_HINT_T0);
    _mm_prefetch((char *)geometry, _MM_HINT_T0);
    _mm_prefetch((char *)extra, _MM_HINT_T0);
    _mm_prefetch((char *)mask, _MM_HINT_T0);
    _mm_prefetch((char *)stream, _MM_HINT_T0);
    byte *record = (byte *)record_address;
    if (compound)
    {
        byte *references = *(byte **)(definition + 0x24);
        for (long i = 0; i < *(long *)(references + 4); ++i)
        {
            long const &bitmap_tag = *(long *)(*(byte **)(references + 8) + i * 12);
            if (bitmap_tag == NONE) continue;
            byte *bitmap_definition = g_tag_instances[bitmap_tag & 0xffff].bytes;
            for (long j = 0; j < *(long *)(bitmap_definition + 0x44); ++j)
            {
                s_bitmap_predict_view *bitmap = (s_bitmap_predict_view *)(*(byte **)(bitmap_definition + 0x48) + j * 0x74);
                if (bitmap) bitmap_predict_inline(bitmap, 14);
            }
        }
        if ((bool)((*(dword *)(*(byte **)(record + 0x10) + 0x118) >> 20) & 1))
            water_capture_refraction();
    }
    if (geometry_part_set_vertex_shader(*(long *)(*(byte **)(record + 0x10) + 0x100), selection, (word *)part, geometry,
        (s_vertex_buffer_view *)extra, (s_vertex_buffer_view *)mask, (s_vertex_buffer_view *)stream))
    {
        visible_part_apply_shader(part, mode, value, entry_index, tag, second, fourth, record[4]);
        visible_entry_begin_draw(entry_index, mode, compound);
        bool strip = TEST_FIELD_BIT((entry->render_flags >> 9) & 1) && !(part[2] & 8);
        bool filtered = (entry->render_flags & 0x40) && *(long *)(entry->draw_context + 4) && *(long *)(geometry + 8);
        geometry_part_draw_triangles(filtered, strip, (s_draw_geometry *)geometry,
            (s_draw_part *)part, *(dword **)(entry->draw_context + 4));
        visible_entry_end_draw(entry_index, mode, texture_applied);
    }
}
