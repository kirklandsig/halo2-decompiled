// @flags /O2 /arch:SSE /Ob1 /Gr
/* The render queues hold visible parts of models and the level, placed objects and other surfaces with their
   materials. Drawing stages (e_render_mode) that use a queue collect, sort and draw their records.
   Start at render_queue_add_visible_part for what enters a queue and at render_mode_draw_queue for how a stage draws it.
   A separate queue holds transparent items. It sorts them by type, then by a sort plane or, without one, by depth
   (transparent_items_compare in render_device.cpp). visible_part_draw_transparent draws a part from it.
   A material's template has a group of shader passes for each level of detail, and in each group a list of passes for
   each stage. The parameter pass is the number of the group, entry the place in the list. The parameter group
   selects a queue (e_render_queue). In render_queue_add_visible_part it selects the view or a light.
   For a light, the entry's flags choose the queues. _render_queue_lit_only excludes shadow casters.
   In s_sort_record, pass is the address of a variant
   and group is a kind of geometry. A shader pass comes in variants, for example one for each kind of light. The variant's number selects fixed values in the template and a program in the
   tag of the pass.
   The file also builds the camera of the visibility search, requests textures ahead of use and draws the water plane
   (water_render, with the ripples and the visibility test further up). */

#include "tag_groups.h"
#include "bit_vector.h"
#include "bitmap_pixels.h"
#include "pixel_shader_words.h"
#include "render_model_tag.h"
#include "structure_geometry.h"
#include "shader_external_vector.h"
#include "vertex_inputs.h"
#include "render_modes.h"
#include "render_targets.h"
#include "render_state_cache.h"
#include "shader_pass_records.h"
#include "render_geometry.h"
#include "water_plane.h"
#include "geometry_materials.h"
#include "bitmap_sequences.h"
#include "render_queue_sources.h"
#include "lightmap_object_lookup.h"
#include "fog_state.h"
#include "visible_clusters.h"
#include "render_globals_definition.h"
#include "placement_table.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "shader_input_state.h"
#include "shader_pass_state.h"
#include "visible_geometry_list.h"
#include "object_drawing_state.h"
#include "shader_cache_block.h"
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

#include "render_queue.h"
#include "render_device.h"
#include "render_mode_pass.h"
#include "render_filters_and_visibility.h"
#include "fullscreen_passes.h"
#include "frustum_projection.h"
#include "matrix4x3.h"
#include "render_light_setup.h"
#include "particle_tag_interface.h"
#include "effects.h"
#include "array_sort.h"
#include "render_pass_states.h"
#include "render_sort_type.h"
#include "color_packing.h"
#include "shader_pass_parameters.h"
#include "render_visibility_lists.h"
#include "render_lights_shadows_sky.h"
#include "render_sky_reflection.h"
#include "texture_creation.h"
#include "vector_magnitudes.h"
#include "port_differences.h"

enum
{
	k_water_transform_rows = 3,
	k_water_transform_columns = 4
};

// The water renderer uses the same transform to place the mesh corners in the world and to position the
// vertices when it draws the water. Each row is one world coordinate. The last column holds the translation.
struct s_water_transform
{
	real matrix[k_water_transform_rows][k_water_transform_columns];
};

CHECK_OFFSET(s_water_transform, matrix, 0x0);
CHECK_SIZE(s_water_transform, 0x30);

extern s_water_transform g_water_transform;

// The water renderer clears this block and uses it as the shader input context when it sets up the water
// material.
struct s_water_shader_inputs
{
	byte data[sizeof(s_shader_input_context)];
};

CHECK_OFFSET(s_water_shader_inputs, data, 0x0);
CHECK_SIZE(s_water_shader_inputs, 0x78);

extern s_water_shader_inputs g_water_shader_inputs;

// Sets the water plane's ripple matrices and vertex constants and always returns true.
// @retail 0x3bf00
bool water_set_shader_constants(s_water_plane_view const *state)
{
	water_set_ripple_matrices(state);
	water_set_vertex_constants(state);
	return true;
}

byte g_water_refraction_capture_checked;

// Captures the screen for water refraction and always returns true, even when it skips the copy.
// Water uses this texture to show what lies behind it. Only the first call after the capture flag
// is reset checks for a water plane and copies the screen if one exists.
// @retail 0x3bea0
bool water_capture_refraction(void)
{
	if (!g_water_refraction_capture_checked)
	{
		g_render_shader_state_dirty = true;
		shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
		if (g_loaded_level_section->water_plane_count > 0)
		{
			long target = g_render_main_target_index;
			render_target_copy_screen(_render_target_water_refraction, true);
			surface_select_with_viewport((short)target, 0, true);
		}
		g_water_refraction_capture_checked = true;
		g_render_shader_state_dirty = true;
		shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	}
	return true;
}

#include <string.h>
struct s_view_frustum;

PRIVATE inline void matrix_cross(vector3f const *a, vector3f const *b, vector3f *out);

// Builds the camera and frustum of the visibility search from the view's camera and its projection, an
// s_projection_storage. The search has its own axes: in camera->matrix, forward points to the right of the view, left
// points up and up points backward, so the camera looks along negative z.
// Without a positive width and height of the projection's rectangle there is no frustum, but the camera still counts as
// valid.
// @retail 0x441b0
void planar_camera_from_view(s_planar_camera_source const *source, s_planar_camera *camera, byte const *projection)
{
	memset(camera, 0, sizeof(*camera));
	camera->is_orthogonal = false;
	camera->matrix.left = source->up;
	vector3f_normalize_get_length(&camera->matrix.left);
	vector3f *up = &camera->matrix.up;
	up->i = 0.0f - source->forward.i;
	up->j = 0.0f - source->forward.j;
	up->k = 0.0f - source->forward.k;
	vector3f_normalize_get_length(up);
	matrix_cross(&camera->matrix.left, &camera->matrix.up, &camera->matrix.forward);
	vector3f_normalize_get_length(&camera->matrix.forward);
	camera->matrix.position = source->position;
	camera->matrix.scale = 1.0f;
	matrix4x3_invert(&camera->matrix, &camera->inverse);
	camera->has_near_plane = true;
	camera->near_distance = source->near_distance;
	vector3f const &normal = source->forward;
	camera->near_plane.n = normal;
	camera->near_plane.d = normal.k * source->position.z + normal.j * source->position.y +
		normal.i * source->position.x + source->near_distance;
	camera->has_far_plane = true;
	camera->far_distance = source->far_distance;
	box2f const *rectangle = &((s_projection_storage const *)projection)->camera.rectangle;
	rectangle_corners(rectangle, camera->outline.points);
	camera->outline.count = k_projection_outline_capacity;
	camera->is_valid = true;
	// frustum_projection.cpp has its own views of the camera and the volume.
	frustum_build_from_camera((s_frustum_camera_view *)camera, 0, rectangle, (s_view_frustum *)&camera->volume);
}

/* A matrix of the water, with the layout of transform4x3f (real_math_types.h). */
struct s_water_matrix
{
	real scale;
	vector3f forward, left, up;
	point3f position;
};

// Computes the cross product of two vectors.
PRIVATE inline void matrix_cross(vector3f const *a, vector3f const *b, vector3f *out)
{
	real k = b->j * a->i - b->i * a->j;
	real j = a->k * b->i - b->k * a->i;
	real i = b->k * a->j - a->k * b->j;
	out->i = i;
	out->j = j;
	out->k = k;
}

// Builds a matrix at the origin that keeps the up vector and makes the forward vector perpendicular to it.
// Parallel inputs leave the left and forward vectors at zero.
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

// Requests the full-size bitmap ahead of its use, at raised priority and without asking to wait. Returns the texture,
// or NULL if it is not ready or the request fails.
// @retail 0x3bcb0
D3DTexture *bitmap_predict_texture(s_bitmap_data *bitmap)
{
	return fetch_bitmap_texture((s_bitmap_view *)bitmap, k_bitmap_fetch_load_flag | k_bitmap_fetch_full_size_flag | k_bitmap_fetch_raised_priority_flag, 0.0f);
}

/* A material in a render queue. Bit n of flags requests stage n. fill makes the record for that stage
   or returns false when there is nothing to draw. draw is the address of the function that draws the record.
   key is the material's tag. geometry_handle identifies what to draw. pass_index selects the group of
   passes and stage_entry_index the place in the list of each stage. */
struct s_record_source
{
	bool (__stdcall *fill)(long, void *, long, long, long, void *, s_sort_record *);
	dword draw;
	long key;
	void *geometry_handle;
	dword flags;
	byte stage_entry_index;
	byte pass_index;
	word unused16;
};

/* Returns the tables of shader passes in the template of a material. Particle models and particles name their
   template through their tag interface, other materials in their data. */
PRIVATE __forceinline s_shader_pass_tables *material_get_pass_tables(long tag_index)
{
	long *template_index;
	dword kind = g_tag_instances[(short)tag_index].group_tag;
	if (kind == _tag_code_particle_model || kind == _tag_code_particle)
	{
		c_particle_tag_interface *provider = particle_get_tag_interface(tag_index);
		template_index = (long *)provider->shader_reference();
	}
	else
		template_index = &((s_material_shader *)g_tag_instances[tag_index & k_tag_index_mask].bytes)->data->template_index;
	return ((s_material_shader_template *)g_tag_instances[*template_index & k_tag_index_mask].bytes)->tables;
}

// Returns the variant that a material uses in a stage by default, or NONE to skip the stage. The geometry can override
// either result. _lightmap_kind_none is no NONE: it is the variant that draws without a lightmap.
// @retail 0x15d70
long material_stage_choose_variant(long tag, long stage, long pass, bool is_model, bool for_first_person)
{
	s_material_shader *definition = (s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes;
	long result = 0;
	s_shader_pass_tables *tables = material_get_pass_tables(tag);
	s_shader_stage_group const *row = TABLE_ENTRY(s_shader_stage_group const, tables->groups, pass);
	long first_stage = SHADER_RANGE_FIRST(row->stage_range);
	long count = SHADER_RANGE_COUNT(tables->stage_ranges[first_stage + stage]);
	if (count > 0)
	{
		switch (stage)
		{
		case _render_mode_shadow_casters: result = light_shadow_caster_pass_variant(for_first_person, is_model); break;
		case _render_mode_shadow_receivers: result = light_shadow_receiver_pass_variant(definition->secondary_color_mode != 0, true, for_first_person); break;
		case _render_mode_light_color: result = light_color_pass_variant(definition->secondary_color_mode != 0, true); break;
		case _render_mode_light_second_color: result = light_second_color_pass_variant(definition->secondary_color_mode != 0); break;
		case _render_mode_lightmap: result = lightmap_matches_structure() ? NONE : _lightmap_kind_none; break;
		}
	}
	else
		result = NONE;
	return result;
}

/* Tells whether a vertex shader has a program for a variant. This declaration keeps the function out of line, to match
   the original's code. */
__declspec(noinline) long vertex_shader_has_variant(long tag_index, dword variant_index);

/* Returns the programs of a shader pass, an array with one for each variant. They lie in the tag of the pass. The
   template has an array named variants too, but that one holds fixed values.
   pass, stage and entry select the shader pass, as in t_record_fill. */
PRIVATE __forceinline s_shader_pass_variant *material_get_pass_variants(long tag, long pass, long stage, long entry)
{
	s_shader_pass_tables *tables = material_get_pass_tables(tag);
	s_shader_stage_group const *row = TABLE_ENTRY(s_shader_stage_group const, tables->groups, pass);
	long first_stage = SHADER_RANGE_FIRST(row->stage_range);
	long first = SHADER_RANGE_FIRST(tables->stage_ranges[first_stage + stage]);
	s_shader_pass_entry const *selected = TABLE_ENTRY(s_shader_pass_entry const, tables->passes, first + entry);
	long pass_tag = selected->pass_tag;
	return ((s_shader_pass_tag *)g_tag_instances[pass_tag & k_tag_index_mask].bytes)->definition->variants;
}

// Three callbacks build the draw records of what a level repeats in many places (placement_table.h): flat shapes, which
// are quads or triangles that lie on a surface, then models, then other quads. handle names the batch
// (PLACEMENT_HANDLE_BATCH). The batch's geometry page holds the vertices of quads and triangles. For models it holds
// each instance's position, direction, size, variant, distance, color and lighting. The model itself is in the
// placement definition, so both have to load.

// Builds the draw record of a batch of flat quads or triangles and returns true if the batch has loaded geometry,
// vertices and a vertex program. Flat shapes use vertex shader variant 0, which placement_draw_flat_shapes loads.
// It may wait for the geometry to load.
// The casts to void here and in the functions below are there to match the original's code.
// @retail 0x4dfa0
bool __stdcall placement_flat_shapes_fill_record(long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out)
{
	(void)&tag;
	(void)&context;
	(void)&pass;
	(void)&stage;
	(void)&entry;
	(void)&handle;
	(void)&out;
	s_placement_table_view const *table = placement_table_get();
	s_placement_batch const *batch = TABLE_ENTRY(s_placement_batch const, table->batches, PLACEMENT_HANDLE_BATCH((dword)handle));
	s_geometry_block_info *block = &TABLE_ENTRY(s_placement_block, table->pages, batch->page)->block;
	if (geometry_cache_block_acquire(block, k_geometry_block_read_and_wait) && batch->vertex_count > 0)
	{
		out->geometry_key = handle;
		out->material_variant = 0;
		out->group = _sort_group_placed_quads_and_triangles;
		out->subkey = k_no_sort_subkey;
		s_shader_pass_variant *variants = material_get_pass_variants(tag, pass, stage, entry);
		out->shader_block = (dword)variants;
		out->vertex_shader_variant = 0;
		out->object = 0;
		// The function returns 0 or 1, so the low byte is the result.
		union { long value; bool ready; } result;
		result.value = vertex_shader_has_variant(out->pass->vertex_shader_tag, 0);
		return result.ready;
	}
	return false;
}

// Builds a draw record for placed models and returns true when the stage can draw the batch.
// It skips the offscreen stage. Other stages require the model, the batch and the mesh vertex program.
// It may wait for the model and the batch to load.
// @retail 0x4de20
bool __stdcall placement_model_fill_record(long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out)
{
	bool keep_record;
	(void)&tag;
	(void)&context;
	(void)&pass;
	(void)&stage;
	(void)&entry;
	(void)&handle;
	(void)&out;
	out->material_variant = 0;
	if (stage == _render_mode_offscreen) { keep_record = false; goto complete; }
	s_placement_table_view const *table = placement_table_get();
	s_placement_batch const *batch = TABLE_ENTRY(s_placement_batch const, table->batches, PLACEMENT_HANDLE_BATCH((dword)handle));
	// The scenario's references are pairs of a tag group and a tag index.
	long definition_tag = g_scenario->placement_definitions[batch->tag_reference_index].tag_index;
	s_placement_definition *definition = (s_placement_definition *)g_tag_instances[definition_tag & k_tag_index_mask].bytes;
	s_geometry_block_info *block = &TABLE_ENTRY(s_placement_block, table->pages, batch->page)->block;
	if (geometry_cache_block_acquire(&definition->block, k_geometry_block_read_and_wait) && geometry_cache_block_acquire(block, k_geometry_block_read_and_wait))
	{
		dword index = out->material_variant;
		out->group = _sort_group_rigid;
		out->subkey = k_no_sort_subkey;
		out->geometry_key = handle;
		s_shader_pass_variant *variant = TABLE_ENTRY(s_shader_pass_variant, material_get_pass_variants(tag, pass, stage, entry), index);
		out->shader_block = (dword)variant;
		out->vertex_shader_variant = _vertex_shader_variant_mesh;
		out->object = 0;
		union { long value; bool ready; } availability;
		availability.value = vertex_shader_has_variant(out->pass->vertex_shader_tag, _vertex_shader_variant_mesh);
		keep_record = availability.ready;
		goto complete;
	}
	{ keep_record = false; goto complete; }
complete:
	return keep_record;
}

/* Returns the shader pass tables of a material, as material_get_pass_tables does.
   This function and the next use references to match the original's code. */
static __forceinline s_shader_pass_tables *material_get_pass_tables_by_reference(long tag_index)
{
	long *template_index;
	dword const *kind_pointer = &g_tag_instances[(short)tag_index].group_tag;
	dword const *const &kept_kind = kind_pointer;
	dword kind = *kept_kind;
	if (kind == _tag_code_particle_model || kind == _tag_code_particle)
	{
		c_particle_tag_interface *provider = particle_get_tag_interface(tag_index);
		template_index = (long *)provider->shader_reference();
	}
	else
	{
		s_material_shader *definition = (s_material_shader *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		s_material_shader *const &kept_definition = definition;
		template_index = &kept_definition->data->template_index;
	}
	s_material_shader_template *material_template = (s_material_shader_template *)g_tag_instances[*template_index & k_tag_index_mask].bytes;
	s_material_shader_template *const &kept_template = material_template;
	return kept_template->tables;
}

/* Returns the programs of a shader pass, as material_get_pass_variants does. */
static __forceinline s_shader_pass_variant *material_get_pass_variants_by_reference(long tag, long pass, long stage, long entry)
{
	s_shader_pass_tables *tables = material_get_pass_tables_by_reference(tag);
	s_shader_stage_group const *row = TABLE_ENTRY(s_shader_stage_group const, tables->groups, pass);
	word const *group_pointer = &row->stage_range;
	word const *const &kept_group = group_pointer;
	long first_stage = SHADER_RANGE_FIRST(*kept_group);
	word const *first_pointer = &tables->stage_ranges[first_stage + stage];
	word const *const &kept_first = first_pointer;
	long first = SHADER_RANGE_FIRST(*kept_first);
	s_shader_pass_entry const *shader_entry = TABLE_ENTRY(s_shader_pass_entry const, tables->passes, first + entry);
	s_shader_pass_entry const *const &kept_entry = shader_entry;
	long pass_tag = kept_entry->pass_tag;
	s_shader_pass_tag *shader = (s_shader_pass_tag *)g_tag_instances[pass_tag & k_tag_index_mask].bytes;
	s_shader_pass_tag *const &kept_shader = shader;
	s_shader_pass_contents *definition = kept_shader->definition;
	s_shader_pass_contents *const &kept_definition = definition;
	return kept_definition->variants;
}

// Builds a draw record for placed quads and returns true if the batch has loaded geometry, vertices
// and the vertex program for its type. It may wait for geometry.
// @retail 0x4e0d0
bool __stdcall placement_quads_fill_record(long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out)
{
	(void)&tag;
	(void)&context;
	(void)&pass;
	(void)&stage;
	(void)&entry;
	(void)&handle;
	(void)&out;
	s_placement_table_view const *table = placement_table_get();
	s_placement_block *blocks = table->pages;
	s_placement_batch const *batch = TABLE_ENTRY(s_placement_batch const, table->batches, PLACEMENT_HANDLE_BATCH((dword)handle));
	s_geometry_block_info *block = &TABLE_ENTRY(s_placement_block, blocks, batch->page)->block;
	// The scenario's tag reference names the placement definition. The C++ reference to the local is there to match the
	// original's code, as in the two lookups above.
	s_tag_reference const *definition_reference = &g_scenario->placement_definitions[batch->tag_reference_index];
	s_tag_reference const *const &kept_reference = definition_reference;
	long definition_tag = kept_reference->tag_index;
	s_placement_definition const *definition = (s_placement_definition const *)g_tag_instances[definition_tag & k_tag_index_mask].bytes;
	s_placement_group const *placement_group = TABLE_ENTRY(s_placement_group const, definition->groups, batch->group_index);
	if (geometry_cache_block_acquire(block, k_geometry_block_read_and_wait) && batch->vertex_count > 0)
	{
		out->geometry_key = handle;
		out->material_variant = 0;
		out->group = _sort_group_placed_quads_and_triangles;
		out->subkey = k_no_sort_subkey;
		s_shader_pass_variant *variants = material_get_pass_variants_by_reference(tag, pass, stage, entry);
		out->shader_block = (dword)variants;
		switch (placement_group->type)
		{
		case _placement_quads: out->vertex_shader_variant = _vertex_shader_variant_quad; break;
		case _placement_quads_second: out->vertex_shader_variant = _vertex_shader_variant_second_quad; break;
		default: out->vertex_shader_variant = 0; break;  // _placement_quads_third
		}
		out->object = 0;
		union { long value; bool ready; } availability;
		availability.value = vertex_shader_has_variant(variants->vertex_shader_tag, out->vertex_shader_variant);
		return availability.ready;
	}
	return false;
}


// Adds a material to a render queue and returns true if it enters the queue. Returns false if the queue is full.
// The source requests the stages of its group of passes that and_mask lets through and those in or_mask.
// The fill callback can still skip a requested stage. entry is the place of the shader pass in each stage's list.
// @retail 0x3b9d0
bool render_queue_add_source(s_record_sources *queue, long tag_index, long pass, dword and_mask, dword or_mask,
	t_record_fill fill, dword draw, void *geometry_handle, byte entry)
{
	bool result = false;
	if (queue->count < (long)queue->capacity)
	{
		s_shader_pass_tables *tables = material_get_pass_tables(tag_index);
		s_shader_stage_group const *row = TABLE_ENTRY(s_shader_stage_group const, tables->groups, pass);
		dword stage_mask = row->stage_mask;
		s_record_source *source = &queue->sources[queue->count++];
		source->fill = fill;
		source->draw = draw;
		source->geometry_handle = geometry_handle;
		source->key = tag_index;
		source->stage_entry_index = entry;
		source->pass_index = (byte)pass;
		source->flags = (stage_mask & and_mask) | or_mask;
		queue->flags |= source->flags;
		result = true;
	}
	return result;
}

s_render_queues g_render_queues;

enum
{
	k_view_queue_capacity = 2560,
	k_lit_queue_capacity = 1024,
	k_shadow_caster_queue_capacity = 512,
};
CHECK_SIZE(s_record_source, 24);

// Allocates and empties the three queues. A failed allocation goes unreported and leaves a null array with its
// capacity intact.
// @retail 0x3b8a0
void render_queues_initialize(void)
{
	g_render_queues.groups[_render_queue_view].capacity = k_view_queue_capacity;
	g_render_queues.groups[_render_queue_view].count = 0;
	void *buffer = VirtualAlloc(0, k_view_queue_capacity * sizeof(s_record_source), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!buffer)
		GetLastError();
	g_render_queues.groups[_render_queue_view].sources = (s_record_source *)buffer;
	g_render_queues.groups[_render_queue_lit].capacity = k_lit_queue_capacity;
	g_render_queues.groups[_render_queue_lit].count = 0;
	buffer = VirtualAlloc(0, k_lit_queue_capacity * sizeof(s_record_source), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!buffer)
		GetLastError();
	g_render_queues.groups[_render_queue_lit].sources = (s_record_source *)buffer;
	g_render_queues.groups[_render_queue_shadow_casters].capacity = k_shadow_caster_queue_capacity;
	g_render_queues.groups[_render_queue_shadow_casters].count = 0;
	buffer = VirtualAlloc(0, k_shadow_caster_queue_capacity * sizeof(s_record_source), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!buffer)
		GetLastError();
	g_render_queues.groups[_render_queue_shadow_casters].sources = (s_record_source *)buffer;
}

// Frees queue storage and clears pointers even on failure. Counts and capacities stay unchanged.
// @retail 0x3b950
void render_queues_dispose(void)
{
	if (g_render_queues.groups[_render_queue_view].sources)
	{
		if (!VirtualFree(g_render_queues.groups[_render_queue_view].sources, 0, MEM_RELEASE))
			GetLastError();
		g_render_queues.groups[_render_queue_view].sources = 0;
	}
	if (g_render_queues.groups[_render_queue_lit].sources)
	{
		if (!VirtualFree(g_render_queues.groups[_render_queue_lit].sources, 0, MEM_RELEASE))
			GetLastError();
		g_render_queues.groups[_render_queue_lit].sources = 0;
	}
	if (g_render_queues.groups[_render_queue_shadow_casters].sources)
	{
		if (!VirtualFree(g_render_queues.groups[_render_queue_shadow_casters].sources, 0, MEM_RELEASE))
			GetLastError();
		g_render_queues.groups[_render_queue_shadow_casters].sources = 0;
	}
}

// Returns true if the current stage mask has no bit set for the stage. The test reads only flags in s_record_sources.
// Restoring a saved mask can leave later sources in the queue whose stages the mask does not include.
// A source that requests the stage can still have nothing to draw when it fills its record.
// @retail 0x3ba90
bool render_queue_stage_is_empty(long stage, s_record_sources const *sources)
{
	long result;
	s_record_sources const *const *reference = &sources;
	result = RENDER_MODE_FLAG(stage);
	result &= (*reference)->flags;
	return !result;
}

// Returns true if the first record sorts after the second.
// Compares shader address, material index low word, group and vertex shader variant, in order.
// @retail 0x3bb80
bool __stdcall render_record_compare_shader(void const *a, void const *b, void const *context)
{
	s_sort_record const *left = (s_sort_record const *)a;
	s_sort_record const *right = (s_sort_record const *)b;
	if (left->shader_block > right->shader_block)
		return true;
	if (left->shader_block < right->shader_block)
		return false;
	if (left->key > right->key)
		return true;
	if (left->key < right->key)
		return false;
	if (left->group > right->group)
		return true;
	if (left->group < right->group)
		return false;
	if (left->vertex_shader_variant > right->vertex_shader_variant)
		return true;
	if (left->vertex_shader_variant < right->vertex_shader_variant)
		return false;
	return false;
}

// Returns true if the first record sorts after the second.
// Compares group, subkey, shader address, material index low word, geometry key and source index.
// @retail 0x3bbd0
bool __stdcall render_record_compare_group(void const *a, void const *b, void const *context)
{
	s_sort_record const *left = (s_sort_record const *)a;
	s_sort_record const *right = (s_sort_record const *)b;
	if (left->group > right->group)
		return true;
	if (left->group < right->group)
		return false;
	if (left->subkey > right->subkey)
		return true;
	if (left->subkey < right->subkey)
		return false;
	if (left->shader_block > right->shader_block)
		return true;
	if (left->shader_block < right->shader_block)
		return false;
	if (left->key > right->key)
		return true;
	if (left->key < right->key)
		return false;
	if (left->geometry_key > right->geometry_key)
		return true;
	if (left->geometry_key < right->geometry_key)
		return false;
	if (left->index > right->index)
		return true;
	if (left->index < right->index)
		return false;
	return false;
}

typedef bool (__stdcall *t_record_compare)(void const *, void const *, void const *);
/* The function that draws a source. It takes the arguments of t_record_fill (render_queue.h), with the record
   filled in. */
typedef void (__stdcall *t_record_draw)(long, void *, long, long, long, void *, s_sort_record *);

// Collects and sorts one stage's draw records from the current batch, the sources from queue->first on, and returns
// their count.
// context is the number of the queue (e_render_queue). It goes to every fill callback.
// Light transfer combines the model's vertex weights with the lighting of the object's region.
// It sorts by geometry group first. Other stages sort by shader block address first.
// @retail 0x3bab0
long render_queue_collect_records(s_record_sources *queue, void *context, long stage, s_sort_record *out)
{
	(void)&queue;
	(void)&context;
	(void)&stage;
	(void)&out;
	long count = 0;
	for (long i = queue->first; i < queue->count; ++i)
	{
		s_record_source *source = &queue->sources[i];
		if (source->flags & RENDER_MODE_FLAG(stage))
		{
			long key = source->key;
			long pass_index = source->pass_index;
			s_sort_record *record = &out[count++];
			record->index = (word)i;
			record->key = (word)source->key;
			if (!source->fill(key, context, pass_index, stage, source->stage_entry_index, source->geometry_handle, record))
				--count;
		}
	}
	t_record_compare compare = render_record_compare_shader;
	if (stage == _render_mode_light_transfer)
		compare = render_record_compare_group;
	array_quicksort(out, count, sizeof(s_sort_record), compare, queue);
	return count;
}

// Collects and sorts one stage's records and draws them in order, except those whose shader pass names no vertex shader
// (a tag of NONE).
// The loop counts twice to match the original's code.
// @retail 0x3bc30
void render_queue_draw_stage(void *context, s_record_sources *queue, long stage)
{
	void *const *context_reference = &context;
	s_sort_record records[k_view_queue_capacity];
	long count = render_queue_collect_records(queue, *context_reference, stage, records);
	if (count > 0)
	{
		s_sort_record *record = records;
		volatile long remaining = count;
		do
		{
			s_record_source *source = &queue->sources[record->index];
			if (record->pass->vertex_shader_tag != NONE)
			{
				t_record_draw callback = (t_record_draw)source->draw;
				callback(source->key, *context_reference, source->pass_index, stage,
					source->stage_entry_index, source->geometry_handle, record);
			}
			count = remaining;
			++record;
			remaining = --count;
		} while (count);
	}
}

#include "material_surface_passes.h"

/* What a surface or a visible part passes to its transparent draw callback: the tag of its material and its geometry
   handle. The two lie together in s_transparent_material_item, starting at tag. */
struct s_material_submission
{
	long tag;
	long geometry_handle;
};

// Builds and immediately draws a record for each transparent shader pass in the material's first
// group, which gives the best detail. It skips passes whose fill callback returns false.
// Transparent items belong to the view, so the callbacks get its queue as their context.
// @retail 0x40f60
void material_draw_transparent_layers(void *submission, surface_render_test fill, surface_render_draw submit)
{
	s_material_submission const *source = (s_material_submission const *)submission;
	(void)&fill;
	(void)&submit;
	s_shader_pass_tables *tables = material_get_pass_tables(source->tag);
	long first_stage = SHADER_RANGE_FIRST(tables->groups[0].stage_range);
	long count = SHADER_RANGE_COUNT(tables->stage_ranges[first_stage + _render_mode_transparent]);
	for (long i = 0; i < count; ++i)
	{
		s_sort_record record;
		if (fill(source->tag, _render_queue_view, 0, _render_mode_transparent, i, source->geometry_handle, &record))
			submit(source->tag, _render_queue_view, 0, _render_mode_transparent, i, source->geometry_handle, &record);
	}
}

bool __stdcall visible_part_fill_record(long, long, long, long, long, long, void *);
void __stdcall visible_part_draw_record(long, long, long, long, long, long, void *);

// Draws a visible part's transparent layers when the transparent queue reaches it.
// @retail 0x41020
void __stdcall visible_part_draw_transparent(void *submission)
{
	void *const *submission_reference = &submission;
	material_draw_transparent_layers(*submission_reference, visible_part_fill_record, visible_part_draw_record);
}

// render_mode_begin (render_mode_pass.h) sets the first two for the stage that is drawn next.
void *g_render_active_mode_group = (void *)NONE;
s_record_sources *g_render_active_mode_sources;
long g_render_queue_drawn_mode;
byte g_transparent_objects_rendering, g_first_person_rendering;

// Resets shader state and draws the current mode's queue if it has one. The fog stage draws only
// for a separate fog plane, transparent objects or first-person geometry.
// @retail 0x44550
void render_mode_draw_queue(void)
{
	g_render_queue_drawn_mode = g_render_active_mode;
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	long mode = g_render_active_mode;
	if ((RENDER_MODE_FLAG(mode) & k_render_modes_with_queue) &&
		(mode != _render_mode_fog || g_frame_storage.fog_mode == _fog_mode_plane ||
			g_transparent_objects_rendering || g_first_person_rendering))
		render_queue_draw_stage(g_render_active_mode_group, g_render_active_mode_sources, mode);
	g_render_queue_drawn_mode = NONE;
}

// Chooses a material's group of shader passes for its size on the screen in pixels and writes the group's number to
// out. Always returns true.
// level is an e_material_detail_level, whose factor scales the size. The choice is the first group whose threshold the
// scaled size reaches, or the last if it reaches none. _material_detail_always_best takes the first. With no groups, it
// writes -1.
// @retail 0x1bf50
bool material_choose_detail_pass(long level, long tag, real screen_size, long *out)
{
	long selected = 0;
	long const *tag_pointer = &tag;
	s_shader_pass_tables *tables = material_get_pass_tables(*tag_pointer);
	long count = tables->group_count;
	if (g_render_view_storage.uses_detail_override)
		screen_size *= 2.0f;
	if (level != _material_detail_always_best)
	{
		real scaled_screen_size = g_material_detail_scales[level] * screen_size;
		for (selected = 0; selected < count; ++selected)
		{
			// The lookup of material_get_pass_tables is written out here to match the original's code.
			long *template_index;
			dword kind = g_tag_instances[(short)*tag_pointer].group_tag;
			if (kind == _tag_code_particle_model || kind == _tag_code_particle)
			{
				c_particle_tag_interface *provider = 0;
				switch (kind)
				{
				case _tag_code_particle_model: provider = (c_particle_tag_interface *)&g_particle_model_tag_interface; break;
				case _tag_code_particle: provider = (c_particle_tag_interface *)&g_particle_tag_interface; break;
				}
				if (provider)
					provider->initialize(*tag_pointer);
				template_index = (long *)provider->shader_reference();
			}
			else
				template_index = &((s_material_shader *)g_tag_instances[*tag_pointer & k_tag_index_mask].bytes)->data->template_index;
			s_shader_pass_tables *tables = ((s_material_shader_template *)g_tag_instances[*template_index & k_tag_index_mask].bytes)->tables;
			s_shader_stage_group *entries = tables->groups;
			if (scaled_screen_size >= entries[selected].detail_threshold)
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

// Draws a part whole or, when filtered, only the subparts that the mask (a bit for each) marks as visible, and returns
// the number of indices. In a triangle list, contiguous runs of visible indices are drawn in one call.
// @retail 0x4daa0
long geometry_part_draw_triangles(bool filtered, bool strip, s_draw_geometry const *geometry,
	s_geometry_part_range const *part, dword const *mask)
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
		// Each visible subpart starts a fresh triangle strip.
		for (long i = part->first_subpart; i < part->first_subpart + part->subpart_count; ++i)
		{
			if (mask[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask)))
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
		// Adjacent triangle lists can share a draw call.
		long first = NONE;
		long last = NONE;
		for (long i = part->first_subpart; i < part->first_subpart + part->subpart_count; ++i)
		{
			if (mask[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask)))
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
		// The last run waits until the end of the part.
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

/* Returns a pointer to the material's shader definition for the given tag index. */
PRIVATE __forceinline s_material_shader *material_get_shader(long tag_index)
{
	long index = tag_index & k_tag_index_mask;
	return (s_material_shader *)g_tag_instances[index].bytes;
}

/* Returns the detail level that selects the scale factor in material_choose_detail_pass.
   _material_detail_always_best selects the first group without comparing sizes. */
PRIVATE __forceinline word material_shader_get_detail_level(s_material_shader const *definition)
{
	return definition->detail_level;
}

/* Returns the stage mask for a group of passes. Bit n means the group supports stage n. */
PRIVATE __forceinline dword pass_tables_get_stage_mask(s_shader_pass_tables const *tables, long pass)
{
	s_shader_stage_group const *groups = tables->groups;
	s_shader_stage_group const *group = TABLE_ENTRY(s_shader_stage_group const, groups, pass);
	return group->stage_mask;
}

/* Returns the transparent sort type from the material's two lowest flags. Lower types draw first. */
PRIVATE __forceinline long material_shader_get_sort_type(s_material_shader const *definition)
{
	bool is_compound = (definition->flags & k_material_is_compound_flag) != 0;
	bool has_second_sort_flag = ((definition->flags >> 1) & 1) != 0;
	return render_sort_type_from_flags(is_compound, has_second_sort_flag);
}

/* A surface enters the regular queue for these stages. One that has none of them can still enter the transparent
   queue. */
enum
{
	k_render_modes_of_queued_surface = RENDER_MODE_FLAG(_render_mode_offscreen) | RENDER_MODE_FLAG(_render_mode_after_lights) |
		RENDER_MODE_FLAG(_render_mode_lightmap) | RENDER_MODE_FLAG(_render_mode_light_transfer) |
		RENDER_MODE_FLAG(_render_mode_water) | RENDER_MODE_FLAG(_render_mode_second_before_lights),
};

/* Queues a surface made for the frame, such as cloth or a ring on the ground.
   If the detail group selected by its size has any stage listed above, the surface enters the regular queue that
   the parameter group names (e_render_queue), with all its stages. fill and draw are then its callbacks. NONE and a full queue skip it.
   In the view, a surface with a transparent stage also enters the transparent queue, at the depth of position, unless
   that queue is full. callback then draws it at best detail. */
// @retail 0x41490
void render_queue_add_surface(short group, long tag, long unused_part_type, real screen_size, t_record_fill fill,
	dword draw, t_transparent_draw_callback callback, void *geometry_handle, point3f const *position)
{
	s_material_shader *definition = material_get_shader(tag);
	long pass;
	material_choose_detail_pass(material_shader_get_detail_level(definition), tag, screen_size, &pass);
	s_shader_pass_tables *tables = material_get_pass_tables(tag);
	dword stage_mask = pass_tables_get_stage_mask(tables, pass);
	// The all-ones AND mask and zero OR mask keep every stage of the chosen group.
	// render_queue_add_material selects the first shader pass in each stage.
	if (stage_mask & k_render_modes_of_queued_surface)
		render_queue_add_material(group, tag, screen_size, material_shader_get_detail_level(definition), unused_part_type,
			(unsigned int)k_keep_all_pass_flags, k_add_no_pass_flags, fill, draw, geometry_handle);
	if ((stage_mask & RENDER_MODE_FLAG(_render_mode_transparent)) && group == _render_queue_view)
	{
		s_transparent_material_item *item = (s_transparent_material_item *)transparent_queue_new_item();
		if (item)
		{
			vector3f delta;
			vector3d_from_points3d(&g_frame_storage.camera.position, position, &delta);
			item->geometry_handle = geometry_handle;
			item->tag = tag;
			item->type = material_shader_get_sort_type(definition);
			item->flags = 0;
			item->callback = callback;
			real depth = dot3f_kij(&delta, &g_frame_storage.camera.forward);
			item->depth = 0.0f - depth;
			item->position = *position;
		}
	}
}

#include <math.h>

/* Vertex shader registers for the water plane. Each holds four numbers. */
enum
{
	k_water_constant_corner = -75,  /* always (1, -1, -1, 0.5) */
	k_water_constant_waves = -74,
	k_water_constant_direction = -73,
	k_water_constant_fade = -72,
	k_water_constant_color = -71,
};

#define k_water_direction_w 0.497f
#define k_water_near_step -12.0f
#define k_water_angle_step_fraction 0.04f
#define k_water_maximum_half_angle 0.7806858f
#define k_water_minimum_wave_divisor 0.0001f
#define k_water_widescreen_aspect_scale 1.5f
#define k_water_width_margin 1.13f
#define k_water_maximum_depth 16777215.0
#define k_water_vertex_mode 1
#define k_water_full_detail_scale 100000.0f

// Sets the vertex shader constants of the water plane: a direction from two angles, how it fades between two
// distances, its waves and its color. Its fog color is set as well.
// @retail 0x3d000
void water_set_vertex_constants(s_water_plane_view const *state)
{
	real constant_values[4] = { 1.0f, -1.0f, -1.0f, 0.5f };
	D3DDevice_SetVertexShaderConstant(k_water_constant_corner, constant_values, 1);
	// The shader expects direction components between zero and one.
	constant_values[0] = (real)(cos(state->azimuth) * sin(state->polar_angle));
	constant_values[1] = (real)(sin(state->azimuth) * sin(state->polar_angle));
	constant_values[2] = (real)cos(state->polar_angle);
	// Only the first three components reach mapped. The shader gets a fixed fourth component.
	constant_values[3] = state->direction_w;
	real mapped[4];
	mapped[0] = (real)((constant_values[0] + 1.0f) * 0.5f);
	mapped[1] = (real)((constant_values[1] + 1.0f) * 0.5f);
	mapped[2] = (real)((constant_values[2] + 1.0f) * 0.5f);
	mapped[3] = k_water_direction_w;
	D3DDevice_SetVertexShaderConstant(k_water_constant_direction, mapped, 1);
	// The first two constants turn a depth at the start of the fade into 0 and one at its end into 1. All four are zero
	// unless the three distances and the length of the fade are each above 0.0001.
	// The far depth is 16777215 (24 bits), stored as a double to match the original's code.
	if (state->far_distance > k_real_math_minimum_length && state->fade_start > k_real_math_minimum_length &&
		state->fade_end > k_real_math_minimum_length &&
		state->fade_end - state->fade_start > k_real_math_minimum_length)
	{
		real inverse = 1.0f / state->far_distance;
		struct { real end, start; } fade_depth;
		fade_depth.start = (real)(inverse * state->fade_start * k_water_maximum_depth);
		fade_depth.end = (real)(inverse * state->fade_end * k_water_maximum_depth);
		real inverse_range = 1.0f / (fade_depth.end - fade_depth.start);
		constant_values[0] = inverse_range;
		constant_values[1] = 0.0f - inverse_range * fade_depth.start;
		constant_values[2] = 0.0f;
		constant_values[3] = 0.0f;
		D3DDevice_SetVertexShaderConstant(k_water_constant_fade, constant_values, 1);
	}
	else
	{
		constant_values[0] = 0.0f;
		constant_values[1] = 0.0f;
		constant_values[2] = 0.0f;
		constant_values[3] = 0.0f;
		D3DDevice_SetVertexShaderConstant(k_water_constant_fade, constant_values, 1);
	}
	// Water has its own fog color and wave settings.
	D3DDevice_SetRenderState(D3DRS_FOGCOLOR, pack_color3f(&state->fog_color));
	real parameters[k_water_wave_parameter_count];
	memcpy(parameters, state->wave_parameters, sizeof(parameters));
	// The last two wave parameters become reciprocals only when safely above zero.
	if (parameters[2] > k_water_minimum_wave_divisor)
		parameters[2] = 1.0f / parameters[2];
	if (parameters[3] > k_water_minimum_wave_divisor)
		parameters[3] = 1.0f / parameters[3];
	parameters[1] = 0.0f - state->wave_parameters[1];
	D3DDevice_SetVertexShaderConstant(k_water_constant_waves, parameters, 1);
	parameters[0] = state->color[0];
	parameters[1] = state->color[1];
	parameters[2] = state->color[2];
	parameters[3] = 1.0f;
	D3DDevice_SetVertexShaderConstant(k_water_constant_color, parameters, 1);
}


#include "visibility_slot.h"
#include "sampler_state.h"
point3f g_water_mesh_corners[4];

// The pixel program of the visibility quad has one combiner stage. It multiplies the signed vertex color and alpha by
// one and puts this product alone in temporary register 0 (pixel_shader_words.h).
#define k_water_visibility_color_inputs 0xc4200000
#define k_water_visibility_alpha_inputs 0xd4301010
#define k_water_visibility_constant_mapping 0xffffffff
#define k_water_visibility_final_constants 0x1ff
#define k_water_visibility_vertex_white 0xffffffff
#define k_water_visibility_stencil_mask 0xffffffff

// Draws the four corners of the water's mesh as one quad. The pragma is there to match the original's code.
#pragma inline_depth(0)
PRIVATE __forceinline void submit_quad_vertices(void)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	D3DDevice_SetVertexDataColor(k_vertex_attribute_color, k_water_visibility_vertex_white);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_water_mesh_corners[0].x, g_water_mesh_corners[0].y, g_water_mesh_corners[0].z, 1.0f);
	D3DDevice_SetVertexDataColor(k_vertex_attribute_color, k_water_visibility_vertex_white);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_water_mesh_corners[3].x, g_water_mesh_corners[3].y, g_water_mesh_corners[3].z, 1.0f);
	D3DDevice_SetVertexDataColor(k_vertex_attribute_color, k_water_visibility_vertex_white);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_water_mesh_corners[2].x, g_water_mesh_corners[2].y, g_water_mesh_corners[2].z, 1.0f);
	D3DDevice_SetVertexDataColor(k_vertex_attribute_color, k_water_visibility_vertex_white);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_water_mesh_corners[1].x, g_water_mesh_corners[1].y, g_water_mesh_corners[1].z, 1.0f);
	D3DDevice_End();
}
#pragma inline_depth()

/* The pixels of the whole screen, before the visibility slot caps the count */
enum { k_screen_pixel_count = k_screen_width * k_screen_height };

// Draws a colorless quad to count visible water pixels. Returns the full screen pixel count.
// The visibility slot caps that count at 65535.
// @retail 0x3bf20
long __stdcall water_draw_visibility_quad(s_visibility_slot *slot, byte *data)
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	// Mode 0 selects vertex program 0 and ignores the variant index after it.
	vertex_shader_select_global_variant(0, 0, _global_vertex_shader_world_shapes);
	vertex_shader_apply(g_shader_cache.binding_cache);
	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	// The color and the opacity of the vertices, which nothing will show
	D3DPIXELSHADERDEF program;
	memset(&program, 0, sizeof(program));
	program.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
	program.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
	program.PSCombinerCount = 1 | k_combiner_constants_per_stage | k_combiner_choose_by_high_bit;
	program.PSTextureModes = 0;
	program.PSInputTexture = 0;
	program.PSDotMapping = 0;
	program.PSCompareMode = 0;
	program.PSRGBInputs[0] = k_water_visibility_color_inputs;
	program.PSAlphaInputs[0] = k_water_visibility_alpha_inputs;
	program.PSConstant0[0] = 0;
	program.PSConstant1[0] = 0;
	program.PSC0Mapping = k_water_visibility_constant_mapping;
	program.PSC1Mapping = k_water_visibility_constant_mapping;
	program.PSFinalCombinerConstants = k_water_visibility_final_constants;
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
	// Count pixels that pass the depth test and clear the stencil at those pixels. Leave color and depth alone.
	// The quad counts from either side.
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILMASK, k_water_visibility_stencil_mask);
	D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, k_water_visibility_stencil_mask);
	D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, _cull_mode_none);
	D3DDevice_SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
	submit_quad_vertices();
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, k_color_write_all);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	return k_screen_pixel_count;
}

s_water_matrix g_water_ripple_matrix;

// Sets one element of the matrix by which a texture stage scales and turns its bump offsets.
PRIVATE __forceinline void set_bump_component(long stage, D3DTEXTURESTAGESTATETYPE component, real value)
{
	// A texture stage takes the floating-point bits in a dword.
	D3DDevice_SetTextureStageState(stage, component, *(dword *)&value);
}

// Rotates the bump offsets of texture stages 1 to 3 by the camera heading plus the wave angle.
// Each stage uses its own ripple_strength. Stage 2 negates its strength.
// @retail 0x3c650
void water_set_ripple_matrices(s_water_plane_view const *state)
{
	vector3f view_forward = g_render_view_storage.camera.forward;
	double offset = state->ripple_angle;
	double heading = atan2((double)view_forward.i, (double)view_forward.j);
	double angle = heading + offset;
	real sine = sinf(angle);
	real cosine = cosf(angle);
	// The matrix turns by the angle about the world's up axis. The formula works for any unit axis.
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

	// Each ripple layer uses the horizontal part of this rotation at its own strength.
	set_bump_component(1, D3DTSS_BUMPENVMAT00, state->ripple_strength[0] * g_water_ripple_matrix.forward.i);
	set_bump_component(1, D3DTSS_BUMPENVMAT01, state->ripple_strength[0] * g_water_ripple_matrix.forward.j);
	set_bump_component(1, D3DTSS_BUMPENVMAT10, state->ripple_strength[0] * g_water_ripple_matrix.left.i);
	set_bump_component(1, D3DTSS_BUMPENVMAT11, state->ripple_strength[0] * g_water_ripple_matrix.left.j);
	set_bump_component(2, D3DTSS_BUMPENVMAT00, 0.0f - state->ripple_strength[1] * g_water_ripple_matrix.forward.i);
	set_bump_component(2, D3DTSS_BUMPENVMAT01, 0.0f - state->ripple_strength[1] * g_water_ripple_matrix.forward.j);
	set_bump_component(2, D3DTSS_BUMPENVMAT10, 0.0f - state->ripple_strength[1] * g_water_ripple_matrix.left.i);
	set_bump_component(2, D3DTSS_BUMPENVMAT11, 0.0f - state->ripple_strength[1] * g_water_ripple_matrix.left.j);
	set_bump_component(3, D3DTSS_BUMPENVMAT00, state->ripple_strength[2] * g_water_ripple_matrix.forward.i);
	set_bump_component(3, D3DTSS_BUMPENVMAT01, state->ripple_strength[2] * g_water_ripple_matrix.forward.j);
	set_bump_component(3, D3DTSS_BUMPENVMAT10, state->ripple_strength[2] * g_water_ripple_matrix.left.i);
	set_bump_component(3, D3DTSS_BUMPENVMAT11, state->ripple_strength[2] * g_water_ripple_matrix.left.j);
}

s_water_matrix g_water_camera_matrix;

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

// Builds the transform that places the water mesh in the world, and the mesh's corners in the world for the visibility
// test. A zero mesh angle leaves both unchanged.
// The mesh follows the camera horizontally and turns with it. Its scale is the camera's distance above or below the
// water, at least 0.0001. The width it has to reach comes from half the camera's angle, capped at about 44.7 degrees.
// @retail 0x3ca90
void water_update_transform(s_water_plane_view const *state)
{
	if (state->mesh_angle == 0.0f)
		return;
	real height = state->height;
	real offset = state->height_offset_scale;
	point3f camera = g_frame_storage.camera.position;
	real distance = camera.z - height;
	if (distance < 0.0f)
		distance = 0.0f - distance;
	if (distance < k_real_math_minimum_length)
		distance = k_real_math_minimum_length;
	matrix4x3_from_up_and_forward(&g_water_camera_matrix, &g_render_view_storage.camera.forward, g_real_math_up3d);
	g_water_camera_matrix.position.x = camera.x;
	g_water_camera_matrix.position.y = camera.y;
	g_water_camera_matrix.position.z = height - distance * offset;
	g_water_camera_matrix.scale = distance;
	real aspect = ((real)(short)g_frame_storage.right - (real)(short)g_frame_storage.left) / ((short)g_frame_storage.bottom - (short)g_frame_storage.top);
	real tangent = tanf(state->mesh_angle * 0.5f) * state->width_scale;
	if (render_is_widescreen())
		aspect *= k_water_widescreen_aspect_scale;
	real half_angle = MIN(g_frame_storage.camera.angle * 0.5f, k_water_maximum_half_angle);
	real view_tangent = tanf(half_angle) * aspect;
	// The width above leaves out the screen margins that a television hid and a PC display shows.
	// The PC port widens the mesh as needed to reach both edges of the view.
	PORT_SET(view_tangent, MAX(view_tangent, MAX(0.0f - g_frame_storage.view_left_edge, g_frame_storage.view_right_edge)));
	// A mesh that is too narrow for the view is widened to fit, plus 13 percent. A wide one keeps its width.
	real width_scale = MAX(view_tangent / tangent, 1.0f);
	if (1.0f < width_scale)
		width_scale *= k_water_width_margin;
	width_scale *= distance;

	// The forward and left axes carry the scale. The mesh is flat, so the up axis needs none.
	real (*matrix)[k_water_transform_columns] = g_water_transform.matrix;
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
	/* The two near corners, then the two far ones. The near edge uses an angle of
	   minus 12 steps of 0.04 times the mesh angle, or -0.48 times the mesh angle. */
	real corner_x = tanf(k_water_near_step * (state->mesh_angle * k_water_angle_step_fraction));
	real tangent2 = tanf(state->mesh_angle * 0.5f) * state->width_scale;
	real corner_y = sqrtf(corner_x * corner_x + 1.0f) * tangent2;
	g_water_mesh_corners[0].x = corner_x;
	g_water_mesh_corners[0].y = 0.0f - corner_y;
	g_water_mesh_corners[0].z = 0.0f;
	g_water_mesh_corners[1].x = corner_x;
	g_water_mesh_corners[1].y = corner_y;
	g_water_mesh_corners[1].z = 0.0f;
	corner_x = state->far_distance;
	corner_y = sqrtf(corner_x * corner_x + 1.0f) * tangent2;
	g_water_mesh_corners[2].x = corner_x;
	g_water_mesh_corners[2].y = corner_y;
	g_water_mesh_corners[2].z = 0.0f;
	g_water_mesh_corners[3].x = corner_x;
	g_water_mesh_corners[3].y = 0.0f - corner_y;
	g_water_mesh_corners[3].z = 0.0f;
	/* The corners moved into the world. The order of the sums matches the original's code. */
	point3f corners[4];
	corners[0].x = g_water_transform.matrix[0][0] * g_water_mesh_corners[0].x + g_water_transform.matrix[0][1] * g_water_mesh_corners[0].y + g_water_transform.matrix[0][2] * g_water_mesh_corners[0].z + g_water_transform.matrix[0][3];
	corners[1].x = g_water_transform.matrix[0][0] * g_water_mesh_corners[1].x + g_water_transform.matrix[0][1] * g_water_mesh_corners[1].y + g_water_transform.matrix[0][2] * g_water_mesh_corners[1].z + g_water_transform.matrix[0][3];
	corners[2].x = g_water_transform.matrix[0][0] * g_water_mesh_corners[2].x + g_water_transform.matrix[0][1] * g_water_mesh_corners[2].y + g_water_transform.matrix[0][2] * g_water_mesh_corners[2].z + g_water_transform.matrix[0][3];
	corners[3].x = g_water_transform.matrix[0][0] * g_water_mesh_corners[3].x + g_water_transform.matrix[0][1] * g_water_mesh_corners[3].y + g_water_transform.matrix[0][2] * g_water_mesh_corners[3].z + g_water_transform.matrix[0][3];
	corners[0].y = g_water_transform.matrix[1][0] * g_water_mesh_corners[0].x + g_water_transform.matrix[1][1] * g_water_mesh_corners[0].y + g_water_transform.matrix[1][2] * g_water_mesh_corners[0].z + g_water_transform.matrix[1][3];
	corners[1].y = g_water_transform.matrix[1][0] * g_water_mesh_corners[1].x + g_water_transform.matrix[1][1] * g_water_mesh_corners[1].y + g_water_transform.matrix[1][2] * g_water_mesh_corners[1].z + g_water_transform.matrix[1][3];
	corners[2].y = g_water_transform.matrix[1][0] * g_water_mesh_corners[2].x + (g_water_transform.matrix[1][1] * g_water_mesh_corners[2].y + g_water_transform.matrix[1][2] * g_water_mesh_corners[2].z) + g_water_transform.matrix[1][3];
	corners[3].y = g_water_transform.matrix[1][0] * g_water_mesh_corners[3].x + (g_water_transform.matrix[1][1] * g_water_mesh_corners[3].y + g_water_transform.matrix[1][2] * g_water_mesh_corners[3].z) + g_water_transform.matrix[1][3];
	corners[0].z = g_water_transform.matrix[2][0] * g_water_mesh_corners[0].x + g_water_transform.matrix[2][1] * g_water_mesh_corners[0].y + g_water_transform.matrix[2][2] * g_water_mesh_corners[0].z + g_water_transform.matrix[2][3];
	corners[1].z = g_water_transform.matrix[2][0] * g_water_mesh_corners[1].x + g_water_transform.matrix[2][1] * g_water_mesh_corners[1].y + g_water_transform.matrix[2][2] * g_water_mesh_corners[1].z + g_water_transform.matrix[2][3];
	corners[2].z = g_water_transform.matrix[2][0] * g_water_mesh_corners[2].x + g_water_transform.matrix[2][1] * g_water_mesh_corners[2].y + g_water_transform.matrix[2][2] * g_water_mesh_corners[2].z + g_water_transform.matrix[2][3];
	corners[3].z = g_water_transform.matrix[2][0] * g_water_mesh_corners[3].x + g_water_transform.matrix[2][1] * g_water_mesh_corners[3].y + g_water_transform.matrix[2][2] * g_water_mesh_corners[3].z + g_water_transform.matrix[2][3];
	memcpy(g_water_mesh_corners, corners, sizeof(corners));
}

extern byte g_transparent_objects_rendering, g_first_person_rendering;

/* A part whose own material draws in a late stage and in neither of the first ones gets no overlay
   (render_queue_add_visible_part). */
enum
{
	k_render_modes_drawn_first = RENDER_MODE_FLAG(_render_mode_offscreen) | RENDER_MODE_FLAG(_render_mode_lightmap),
	k_render_modes_drawn_late = RENDER_MODE_FLAG(_render_mode_last_before_lights) | RENDER_MODE_FLAG(_render_mode_transparent),
};

#define k_visible_part_index_bits 8
#define k_visible_part_index_mask 0xff
#define k_visible_part_entry_bits 16
#define k_visible_part_weight_shift 24

// Queues a visible part for the view or a light, with its own material or material_override.
// The regular queue takes a part whose material has a stage besides the transparent one. In the view the transparent
// stage also makes an item of the transparent queue. With force set, the regular queue accepts even purely
// transparent parts that pass the other tests. The transparent queue takes none. A full queue drops the part.
// A light can use the part as both receiver and caster. _render_queue_lit_only excludes casters.
// The handle packs the entry and part with the weight, a quarter of the adjusted screen size before the queue
// applies its detail scales.
// @retail 0x41040
void render_queue_add_visible_part(long index, long part_index, long group, byte weight,
	s_visible_part_sort_context const *context, long material_override, bool force,
	dword and_mask, dword or_mask)
{
	s_visible_geometry_entry const *entry = &g_visible_geometry.visible_geometry_entries[(short)index];
	s_draw_geometry const *geometry = visible_entry_geometry((short)index);
	s_geometry_part_range const *part = TABLE_ENTRY(s_geometry_part_range, geometry->parts, part_index);
	dword handle = (((dword)weight << k_visible_part_entry_bits) | index) << k_visible_part_index_bits | part_index;
	real scaled_screen_size = weight * context->detail_size_scale * g_render_detail_scale * k_pixels_per_screen_size_weight;
	long kind = part->type;
	if (kind == _geometry_part_not_drawn || kind == _geometry_part_not_drawn_without_lightmap || context->material == NONE)
		return;
	// Its group of passes, by the detail that its size on the screen asks for
	long material = material_override;
	if (material == NONE)
		material = context->material;
	s_material_shader const *definition = material_get_shader(material);
	long pass;
	material_choose_detail_pass(material_shader_get_detail_level(definition), material, scaled_screen_size, &pass);
	s_shader_pass_tables const *tables = material_get_pass_tables(material);
	dword stage_mask = pass_tables_get_stage_mask(tables, pass);
	if (material_override != NONE)
	{
		tables = material_get_pass_tables(context->material);
		dword own_stage_mask = pass_tables_get_stage_mask(tables, pass);
		tables = material_get_pass_tables(material_override);
		// An overlay, which has the object overlay stage in its first group, skips a part whose own material has a late
		// stage but neither the offscreen nor the lightmap stage. pass, the group chosen for the
		// override, selects the group of the own material as well.
		if ((own_stage_mask & k_render_modes_drawn_late) && !(own_stage_mask & k_render_modes_drawn_first) &&
			(tables->groups[0].stage_mask & RENDER_MODE_FLAG(_render_mode_object_overlay))) return;
	}
	// The regular queue can include the transparent stage as well.
	if ((stage_mask & ~RENDER_MODE_FLAG(_render_mode_transparent)) || force)
	{
		bool is_lit = (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_lit_bit)) != 0;
		bool casts_shadow = (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_casts_shadow_bit)) && group != _render_queue_lit_only;
		if (is_lit && casts_shadow && group != _render_queue_view)
			render_queue_add_material(_render_queue_shadow_casters, material, scaled_screen_size, material_shader_get_detail_level(definition), part->type,
				and_mask, or_mask, (t_record_fill)visible_part_fill_record, (dword)visible_part_draw_record, (void *)handle);
		render_queue_add_material((short)render_queue_choose(group, is_lit, casts_shadow), material, scaled_screen_size,
			material_shader_get_detail_level(definition), part->type, and_mask, or_mask,
			(t_record_fill)visible_part_fill_record, (dword)visible_part_draw_record, (void *)handle);
	}
	// Transparent items sort by type, then by plane or depth.
	if ((stage_mask & RENDER_MODE_FLAG(_render_mode_transparent)) && !force && group == _render_queue_view)
	{
		s_transparent_material_item *item = (s_transparent_material_item *)transparent_queue_new_item();
		if (item)
		{
			vector3f delta;
			vector3d_from_points3d(&g_frame_storage.camera.position, &context->position, &delta);
			item->tag = material;
			item->geometry_handle = (void *)handle;
			item->type = material_shader_get_sort_type(definition);
			item->flags = 0;
			item->callback = visible_part_draw_transparent;
			real depth = dot3f(&delta, &g_frame_storage.camera.forward);
			item->depth = (0.0f - depth) - context->sort_depth_bias;
			item->position = context->position;
			item->has_sort_plane = context->has_sort_plane;
			if (item->has_sort_plane)
				memcpy(&item->sort_plane, &context->plane, sizeof(context->plane));
		}
	}
}

/* The handle holds the part in the low 8 bits, the entry in the next 16 and the weight in the top 8.
   The weight is a quarter of the adjusted screen size in pixels, rounded down and clamped to a byte. */
#define VISIBLE_PART_HANDLE_PART(handle) ((handle) & k_visible_part_index_mask)
#define VISIBLE_PART_HANDLE_ENTRY(handle) ((handle) >> k_visible_part_index_bits)
#define VISIBLE_PART_HANDLE_WEIGHT(handle) ((handle) >> k_visible_part_weight_shift)

/* Variants that visible_part_fill_record gives the default material and a part inside planar fog. */
#define k_default_material_transparent_variant 2
#define k_planar_fog_with_layers_variant 2

// The geometry sort key holds the section in bits 0 through 8 and the model's tag index from bit 11 on. Bits 9 and 10
// stay clear.
#define k_geometry_key_model_shift 11

// Builds a draw record for a visible part of a model or the level and returns true if the caller should keep it.
// The part needs a material variant whose vertex program is available. In light transfer, the entry's light transfer
// flag counts in place of the program.
// In the lightmap stage the variant follows the kind of baked light.
// The stages for transparent objects use the default material from the render globals if the material does not
// draw transparent objects itself.
// @retail 0x4cbf0
bool __stdcall visible_part_fill_record(long tag, long context, long pass, long stage,
	long stage_entry_index, long handle, void *record)
{
	bool result = false;
	s_sort_record *out = (s_sort_record *)record;
	short part_index = VISIBLE_PART_HANDLE_PART(handle);
	short visible_entry_index = (short)VISIBLE_PART_HANDLE_ENTRY(handle);
	s_visible_geometry_entry *visible_entry = &g_visible_geometry.visible_geometry_entries[visible_entry_index];
	long variant = material_stage_choose_variant(tag, stage, pass, visible_entry->tag != NONE,
		(bool)((visible_entry->render_flags >> _visible_entry_is_first_person_bit) & 1));
	// These stages can override the material's choice of variant for this geometry entry. Lookups and tests
	// repeat to match the original's code. Kind 4 of the lightmap also has a variant of its own number, but
	// visible_geometry_get_lightmap_kind gives only the four named ones.
	switch (stage)
	{
	case _render_mode_lightmap:
		switch (visible_entry->render_flags >> k_visible_entry_lightmap_kind_shift)
		{
		case _lightmap_kind_bitmap: variant = _lightmap_kind_bitmap; break;
		case _lightmap_kind_vertex_colors: variant = _lightmap_kind_vertex_colors; break;
		case _lightmap_kind_object: variant = _lightmap_kind_object; break;
		case _lightmap_kind_none: variant = _lightmap_kind_none; break;
		case 4: variant = 4; break;
		default: variant = _lightmap_kind_none; break;
		}
		break;
	case _render_mode_transparent_object:
	{
		s_material_shader *definition = (s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes;
		if (!(definition->low_flags & k_material_draws_transparent_objects_flag))
		{
			s_shader_pass_tables *tables = material_get_pass_tables(tag);
			s_shader_stage_group *pass_entry = TABLE_ENTRY(s_shader_stage_group, tables->groups, pass);
			tag = render_globals_get()->default_material.tag_index;
			pass = 0;
			s_shader_input_context *shader_inputs = VISIBLE_ENTRY_OBJECT(visible_entry);
			if (shader_inputs)
			{
				// The default material uses variant 0 below full camouflage and 1 at full camouflage, unless the
				// original material has a transparent stage in its chosen group, which selects 2. A part without
				// shader inputs keeps the variant chosen above.
				if (!(pass_entry->stage_mask & RENDER_MODE_FLAG(_render_mode_transparent)))
					variant = shader_inputs->camouflage >= k_full_camouflage;
				else
					variant = k_default_material_transparent_variant;
			}
		}
		break;
	}
	case _render_mode_transparent_object_fog:
	{
		s_material_shader *definition = (s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes;
		if (!(definition->low_flags & k_material_draws_transparent_objects_flag))
		{
			tag = render_globals_get()->default_material.tag_index;
			pass = 0;
			s_shader_input_context *shader_inputs = VISIBLE_ENTRY_OBJECT(visible_entry);
			// Late fog sheets with a positive amount select variant 0 below full camouflage.
			if (shader_inputs && g_render_view_storage.view_context.sheets_tag_index != NONE &&
				!g_render_view_storage.view_context.draws_sheets_early &&
				(g_render_view_storage.view_context.minimum_sheet_amount >
					g_render_view_storage.view_context.maximum_sheet_amount ?
					g_render_view_storage.view_context.minimum_sheet_amount :
					g_render_view_storage.view_context.maximum_sheet_amount) > 0.0f &&
				shader_inputs->camouflage < k_full_camouflage)
				variant = 0;
		}
		break;
	}
	case _render_mode_fog:
	{
		// Two flags say on which sides of the fog plane the entry counts, and it can have both
		// (visibility_get_geometry_flags in visibility_query.cpp). Only an entry that counts as inside draws the fog.
		// Variant 0 is for an entry that counts as inside only, variant 1 for one that counts as both.
			// Drawing the layers with the plane gives the first kind variant 2 and skips the second,
			// except during transparent-object and first-person rendering.
		bool layers_with_plane = g_render_view_storage.view_context.draws_layers_with_plane && !g_transparent_objects_rendering && !g_first_person_rendering;
		dword bits = visible_entry->render_flags;
		if ((bits >> _visible_entry_is_in_planar_fog_bit) & 1)
		{
			if ((bits >> _visible_entry_is_outside_planar_fog_bit) & 1)
				variant = layers_with_plane ? NONE : 1;
			else
				variant = layers_with_plane ? k_planar_fog_with_layers_variant : 0;
		}
		else
			variant = NONE;
		break;
	}
	}
	// A part without a variant skips this stage.
	out->material_variant = (byte)variant;
	if (variant != NONE)
	{
		// Both sorts compare group. It comes from the vertex kind, which tells how the vertices follow the nodes of a
		// model. Only light transfer sorts by section and model as well.
		// Kinds 0 and 1 sort as rigid geometry. Higher kinds sort as skinned geometry.
		// Kind 1 follows a single model node. Only nonzero kinds get a geometry key here.
		if (VISIBLE_ENTRY_VERTEX_KIND(visible_entry->packed_indices))
		{
			if (VISIBLE_ENTRY_VERTEX_KIND(visible_entry->packed_indices) != 1)
			{
				out->group = _sort_group_skinned;
				out->geometry_key = VISIBLE_ENTRY_SECTION(visible_entry->packed_indices) | ((visible_entry->tag & k_tag_index_mask) << k_geometry_key_model_shift);
			}
			else
			{
				out->group = _sort_group_rigid;
				out->geometry_key = VISIBLE_ENTRY_SECTION(visible_entry->packed_indices) | ((visible_entry->tag & k_tag_index_mask) << k_geometry_key_model_shift);
			}
		}
		else
			out->group = _sort_group_rigid;
		// The section of the model, or the cluster or instance of the level: first what selects its vertex program, then
		// its geometry, as visible_entry_geometry finds it.
		s_geometry_part_summary *section = (s_geometry_part_summary *)visible_geometry_get_section_info(
			visible_entry_index, (bool)((visible_entry->render_flags >> _visible_entry_is_instance_bit) & 1));
		s_draw_geometry *geometry;
		{
			s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[visible_entry_index];
			if (entry->tag != NONE)
			{
				s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes;
				s_model_section_record *sections = definition->sections;
				geometry = TABLE_ENTRY(s_model_section_record, sections, VISIBLE_ENTRY_SECTION(entry->packed_indices))->geometry;
			}
			else
			{
				s_structure_bsp_tag *structure = g_loaded_level_section;
				if (!(bool)((visible_entry->render_flags >> _visible_entry_is_instance_bit) & 1))
					geometry = TABLE_ENTRY(s_level_cluster, structure->clusters, VISIBLE_ENTRY_SECTION(entry->packed_indices))->section.geometry;
				else
				{
					short definition_index = TABLE_ENTRY(s_structure_geometry_instance, structure->instances, VISIBLE_ENTRY_INSTANCE(entry->packed_indices))->definition_index;
					geometry = TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions, definition_index)->section.geometry;
				}
			}
		}
		s_geometry_part_range *part = TABLE_ENTRY(s_geometry_part_range, geometry->parts, (short)part_index);
		dword variant_index = out->material_variant;
		out->shader_block = (dword)TABLE_ENTRY(s_shader_pass_variant,
			material_get_pass_variants(tag, pass, stage, stage_entry_index), variant_index);
		// The part type selects the section's program index with or without a lightmap. Only vertex kind 3 uses that
		// index: its vertex shader variant is the index plus 2, or 0 if the shader has no such variant. Kinds 0 to 2 are
		// the number of their own variant (vertex_shader_get_variant).
		word part_type = part->type;
		bool use_lightmapped_program;
		switch (part_type)
		{
		case _geometry_part_lightmapped_first:
		case _geometry_part_lightmapped_second:
		case _geometry_part_lightmapped_third:
			use_lightmapped_program = true;
			break;
		case _geometry_part_without_lightmap:
		case _geometry_part_not_drawn_without_lightmap:
			use_lightmapped_program = false;
			break;
		default:
			use_lightmapped_program = true;
			break;
		}
		byte selection = use_lightmapped_program ? section->lightmapped_program : section->no_lightmap_program;
		long shader = vertex_shader_get_variant(section->vertex_kind, (signed char)selection,
			out->pass->vertex_shader_tag);
		out->vertex_shader_variant = (word)shader;
		out->object = (dword)VISIBLE_ENTRY_OBJECT(visible_entry);
		result = (byte)vertex_shader_has_variant(out->pass->vertex_shader_tag, (word)shader) != 0;
		// For light transfer, the entry's flag replaces the result of the vertex shader availability test.
		if (stage == _render_mode_light_transfer)
			result = (bool)((visible_entry->render_flags >> _visible_entry_has_light_transfer_bit) & 1);
	}
	return result;
}

bool __stdcall geometry_draw_indexed(D3DPRIMITIVETYPE type, word const *indices, long count);

// Tries to draw the level's first water plane and always returns true. Drawing needs loaded geometry, a material and
// a visibility test that does not hide the water (water_test_visibility). render is false when the view hides water.
// With render set and a nonzero mesh angle, it requests the material's textures even if the plane does not draw.
// Shader flags request the screen copy and sky reflection. The caller sets clear, to clear alpha before the draw, if no
// source in the view's queue requests the water stage.
// @retail 0x3c3c0
bool __stdcall water_render(bool render, bool clear)
{
	s_structure_bsp_tag *structure = g_loaded_level_section;
	if (structure->water_plane_count > 0)
	{
		s_water_plane_view *state = structure->water_planes;
		if (state->mesh_angle != 0.0f && render)
		{
			water_update_transform(state);
			long tag;
			// Test visibility before requesting the geometry or making the textures the shader reads.
			if (water_test_visibility((dword)state) &&
				geometry_cache_block_acquire(&state->block, k_geometry_block_read_and_wait) &&
				(tag = state->material_tag) != NONE)
			{
				s_tag_instance *instance = g_tag_instances + (short)tag;
				// The plane draws with the first shader pass of the lightmap stage, looked up directly in the first
				// group of the material template. The stage _render_mode_water is for materials in the queue, which
				// the renderer draws before it calls this function.
				long *template_index;
				switch (instance->group_tag)
				{
				case _tag_code_particle_model:
				case _tag_code_particle:
					template_index = (long *)particle_get_tag_interface(tag)->shader_reference();
					break;
				default:
					template_index = &((s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes)->data->template_index;
					break;
				}
				s_material_shader_template *material_template = (s_material_shader_template *)g_tag_instances[*template_index & k_tag_index_mask].bytes;
				s_shader_pass_tables *table = material_template->tables;
				long first_stage = SHADER_RANGE_FIRST(table->groups[0].stage_range);
				long first_pass = SHADER_RANGE_FIRST(table->stage_ranges[first_stage + _render_mode_lightmap]);
				long pass_tag = table->passes[first_pass].pass_tag;
				s_shader_pass_variant *variant = ((s_shader_pass_tag *)g_tag_instances[pass_tag & k_tag_index_mask].bytes)->definition->variants;
				long program_tag = variant->vertex_shader_tag;
				dword flags = variant->flags;
				// render serves again here, for whether the sky's reflection is needed.
				render = (bool)((flags >> _shader_variant_reads_sky_reflection_bit) & 1);
				if ((bool)((flags >> _shader_variant_reads_refraction_bit) & 1))
					water_capture_refraction();
				if (render)
					render_sky_reflection(state->height, pack_color3f(&state->fog_color));
				// Clear alpha to zero. This clear ignores the white RGB value. A scaled frame with the frame
				// buffer as main target clears to black first.
				if (clear)
					render_target_clear(k_clear_alpha, k_pixel32_rgb_mask, 0.0f, 0);
				s_draw_geometry *geometry = state->geometry;
				// Mode 1 always selects mesh program 1. vertex_shader_get_variant ignores the index in this mode.
				vertex_shader_select_variant(k_water_vertex_mode, _vertex_shader_variant_mesh, program_tag);
				vertex_constants_set_transform((real const *)g_water_transform.matrix);
				vertex_stream_add_buffer(&geometry->streams->description);
				vertex_shader_apply(g_shader_cache.binding_cache);
				memset(g_water_shader_inputs.data, 0, sizeof(g_water_shader_inputs.data));
				shader_inputs_set_context(g_water_shader_inputs.data);
				vertex_compression_set_constants(NULL, 0);
				shader_pass_set(tag, 0, _render_mode_lightmap, 0, 0, k_water_full_detail_scale);  // always in the best detail
				render_projection_set_constants(false, NULL, NULL);
				water_set_shader_constants(state);
				geometry_draw_indexed((D3DPRIMITIVETYPE)D3DPT_QUADLIST, geometry->indices, geometry->index_count);
			}
			// Request the material's textures even if the plane does not draw.
			tag = state->material_tag;
			if (tag != NONE)
			{
				s_material_shader_data *references = ((s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes)->data;
				for (long i = 0; i < references->bitmap_count; ++i)
				{
					s_material_bitmap *reference = &references->bitmaps[i];
					if (reference->bitmap_tag_index == NONE)
						continue;
					long bitmap_tag = reference->bitmap_tag_index;
					s_bitmap_tag *definition = g_tag_instances[bitmap_tag & k_tag_index_mask].bitmap;
					for (long j = 0; j < definition->bitmap_count; ++j)
					{
						s_bitmap_element *bitmap = definition->bitmaps + j;
						if (bitmap)
							bitmap_predict_texture((s_bitmap_data *)bitmap);
					}
				}
			}
		}
	}
	return true;
}

// Queues a material and its record callbacks. Skips queue NONE and full queues.
// The pass group selected by screen size replaces that size in the same word.
// @retail 0x40e30
void render_queue_add_material(short group, long tag, real screen_size_or_pass, long detail_level, long unused_part_type,
	dword and_mask, dword or_mask, t_record_fill fill, dword draw, void *geometry_handle)
{
	long const *level_reference = &detail_level;
	// Taking the address of the discarded part type matches the original code.
	long const *part_type_reference = &unused_part_type;
	(void)*part_type_reference;
	if (group != NONE && material_choose_detail_pass(*level_reference, tag, screen_size_or_pass, (long *)&screen_size_or_pass))
		render_queue_add_source(&g_render_queues.groups[group], tag, *(long *)&screen_size_or_pass,
			and_mask, or_mask, fill, draw, geometry_handle, 0);
}

s_water_transform g_water_transform;

s_water_shader_inputs g_water_shader_inputs;

struct s_render_transform_record;
struct s_light_transfer_definition;

#define k_lightmap_direction_bytes 4

/* Returns the shared stream of four-byte light directions, or NULL if the resource has none.
   index is an instance of level geometry or, with is_instance false, an object's entry in the lightmap.
   Each direction goes with a color from lightmap_get_vertex_color_stream. Either stream can be missing.
   The function moves both offsets of the stream to the first vertex. */
PRIVATE inline s_geometry_stream *lightmap_get_vertex_direction_stream(s_level_lightmap *lightmap, long index, bool is_instance, long section_index)
{
	s_geometry_stream *result = NULL;
	s_lightmap_vertex_run *run;
	long offset;
	if (is_instance)
	{
		run = &lightmap->instance_runs[index];
		offset = run->first_vertices[0] * k_lightmap_direction_bytes;
	}
	else
	{
		run = &lightmap->object_runs[index];
		offset = run->first_vertices[section_index] * k_lightmap_direction_bytes;
	}
	s_lightmap_vertex_resource *resource = &lightmap->resources[run->resource_index];
	if (resource->flags & k_lightmap_has_vertex_directions_flag)
	{
		result = resource->runtime->streams;
		result->description.data_offset = offset;
		result->description.offset = offset;
	}
	return result;
}

enum { k_lightmap_palette_stage = 3 };

// Draws a visible part in one stage from its record, if the geometry and the light have every vertex stream that the
// vertex program reads. handle is the one that render_queue_add_visible_part packed. Fog skips the sky.
// A compound material can look like water. It gets the first water plane's constants if the level section has one,
// requests its bitmaps ahead of use and may need a screen copy. It skips light transfer and lightmap setup.
// The original material supplies the compound flag even when the default material replaces it.
// The selected shader variant decides whether to request the screen copy.
// @retail 0x4d0b0
void __stdcall visible_part_draw_record(long tag, long unused_context, long pass, long stage,
	long stage_entry_index, long handle, void *record_address)
{
	s_material_shader *definition = (s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes;
	short part_index = (short)VISIBLE_PART_HANDLE_PART(handle);
	short index = (short)VISIBLE_PART_HANDLE_ENTRY(handle);
	byte screen_size_weight = (byte)VISIBLE_PART_HANDLE_WEIGHT(handle);
	// The default shader can still use the original material's bitmap.
	((s_shader_pass_state *)g_shader_input_state.data)->part_material_tag = tag;
	if ((stage == _render_mode_transparent_object || stage == _render_mode_transparent_object_fog) && !(definition->low_flags & k_material_draws_transparent_objects_flag))
	{
		tag = render_globals_get()->default_material.tag_index;
		pass = 0;
	}
	bool compound = (definition->low_flags & k_material_is_compound_flag) != 0;
	long entry_index = index;
	dword entry_flags = g_visible_geometry.visible_geometry_entries[entry_index].render_flags;
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[entry_index];
	bool palette_requested = false;
	if ((entry_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_in_sky_bit)) && stage == _render_mode_fog)
		return;
	s_draw_geometry *geometry = visible_entry_geometry(entry, entry_flags);
	// The second pointer to the same geometry matches the original's code.
	s_draw_geometry *draw_geometry = geometry;
	s_geometry_part_range *part = TABLE_ENTRY(s_geometry_part_range, geometry->parts, part_index);
	shader_update_render_textures(tag, stage);
	visible_entry_set_transform((s_render_transform_record *)entry);
	visible_geometry_set_vertex_bounds(entry, &part->type);
	byte const *section_info = (byte const *)visible_geometry_get_section_info(index, (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_instance_bit)) != 0);
	// The light of the vertices: that worked out for an object, or the baked one of the lightmap
	void *light_transfer = 0;
	if (stage == _render_mode_light_transfer && entry->tag != NONE && !compound)
	{
		s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes;
		if (model->light_transfer_count > 0)
		{
			s_light_transfer_definition *resource = model->light_transfer;
			long object_index = VISIBLE_ENTRY_OBJECT(entry)->object_index;
			// resource holds model->light_transfer. The cast reads it as model->coefficients,
			// the other member of the union, without reading the union twice.
			light_transfer_set_shader_constants(object_index, (s_coefficient_layout const *)resource, VISIBLE_ENTRY_REGION(entry->packed_indices));
			light_transfer = light_transfer_get_vertex_stream(object_index, resource, VISIBLE_ENTRY_SECTION(entry->packed_indices));
		}
	}
	s_geometry_stream *directions = 0, *colors = 0;
	if (stage == _render_mode_lightmap && (entry->render_flags >> k_visible_entry_lightmap_kind_shift) != _lightmap_kind_none && !compound)
	{
		long bitmap = NONE;
		long palette_index = NONE;
		// Objects and instances can carry baked lighting at each vertex.
		if (VISIBLE_ENTRY_INSTANCE(entry->packed_indices) != k_no_visible_instance)
		{
			if (entry->tag != NONE)
			{
				if ((entry->render_flags >> k_visible_entry_lightmap_kind_shift) != _lightmap_kind_object)
				{
					s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
					directions = lightmap_get_vertex_direction_stream(lightmap, VISIBLE_ENTRY_INSTANCE(entry->packed_indices), false, VISIBLE_ENTRY_SECTION(entry->packed_indices));
					colors = lightmap_get_vertex_color_stream(lightmap, VISIBLE_ENTRY_INSTANCE(entry->packed_indices), false, VISIBLE_ENTRY_SECTION(entry->packed_indices));
					bitmap = NONE;
				}
			}
			else
			{
				// An instance can also have a lightmap bitmap.
				s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
				directions = lightmap_get_vertex_direction_stream(lightmap, VISIBLE_ENTRY_INSTANCE(entry->packed_indices), true, NONE);
				colors = lightmap_get_vertex_color_stream(lightmap, VISIBLE_ENTRY_INSTANCE(entry->packed_indices), true, NONE);
				s_lightmap_bitmap_entry *mapping = &lightmap->instance_bitmaps[VISIBLE_ENTRY_INSTANCE(entry->packed_indices)];
				palette_index = mapping->palette_index;
				bitmap = mapping->bitmap_index;
			}
		}
		else if (entry->tag == NONE)
		{
			s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
			s_lightmap_bitmap_entry *mapping = &lightmap->cluster_bitmaps[VISIBLE_ENTRY_SECTION(entry->packed_indices)];
			palette_index = mapping->palette_index;
			bitmap = mapping->bitmap_index;
		}
		if (palette_index != NONE)
		{
			// Texture stage 3 uses the lightmap palette.
			lightmap_palette_select(k_lightmap_palette_stage, palette_index);
			palette_requested = true;
		}
		g_shader_input_state.bitmap_index = bitmap;
	}
	// Fetch into the cache what is needed next, and ask for the bitmaps of a compound material.
	// The prefetch starts at the address of the pointer field itself and steps by one stream.
	for (short i = 0; i < draw_geometry->stream_count; ++i)
		_mm_prefetch((char *)&geometry->streams + i * (long)sizeof(s_geometry_stream), _MM_HINT_T0);
	_mm_prefetch((char *)section_info, _MM_HINT_T0);
	_mm_prefetch((char *)part, _MM_HINT_T0);
	_mm_prefetch((char *)geometry, _MM_HINT_T0);
	_mm_prefetch((char *)light_transfer, _MM_HINT_T0);
	_mm_prefetch((char *)directions, _MM_HINT_T0);
	_mm_prefetch((char *)colors, _MM_HINT_T0);
	// Both queues pass an s_sort_record through the draw callback. The transparent queue builds a temporary one for
	// each shader pass.
	s_sort_record const *record = (s_sort_record const *)record_address;
	if (compound)
	{
		s_material_shader_data *references = definition->data;
		for (long i = 0; i < references->bitmap_count; ++i)
		{
			long const &bitmap_tag = references->bitmaps[i].bitmap_tag_index;
			if (bitmap_tag == NONE)
				continue;
			s_bitmap_tag *bitmap_definition = g_tag_instances[bitmap_tag & k_tag_index_mask].bitmap;
			for (long j = 0; j < bitmap_definition->bitmap_count; ++j)
			{
				s_bitmap_predict_view *bitmap = (s_bitmap_predict_view *)(bitmap_definition->bitmaps + j);
				if (bitmap)
					bitmap_predict_inline(bitmap, k_bitmap_fetch_load_flag | k_bitmap_fetch_full_size_flag | k_bitmap_fetch_raised_priority_flag);
			}
		}
		// Refraction uses the screen copy shared with water.
		if ((bool)((record->pass->flags >> _shader_variant_reads_refraction_bit) & 1))
			water_capture_refraction();
	}
	if (geometry_part_set_vertex_shader(record->pass->vertex_shader_tag, section_info, &part->type, (byte const *)geometry,
		(s_stream_description *)light_transfer, (s_stream_description *)directions, (s_stream_description *)colors))
	{
		// Set the shader pass and draw the part, or only its visible subparts.
		visible_part_apply_shader((byte const *)part, stage, screen_size_weight, entry_index, tag,
			pass, stage_entry_index, record->material_variant);
		visible_entry_begin_draw(entry_index, stage, compound);
		bool strip = TEST_FIELD_BIT((entry->render_flags >> _visible_entry_has_strips_bit) & 1) &&
			!(part->low_flags & k_geometry_part_is_list_flag);
		// The second test is of VISIBLE_ENTRY_SUBPARTS, read as a number to match the original's code.
		bool filtered = (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit)) &&
			*(long *)(entry->draw_context + k_visible_subparts_offset) && draw_geometry->subpart_count;
		geometry_part_draw_triangles(filtered, strip, draw_geometry,
			part, VISIBLE_ENTRY_SUBPARTS(entry));
		visible_entry_end_draw(entry_index, stage, palette_requested);
	}
}
