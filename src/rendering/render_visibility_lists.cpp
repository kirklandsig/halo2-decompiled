// @flags /O2 /Gr
// Builds geometry lists for the current view, lights and shadows. Also finds the camera's cluster (a region of the
// level), requests the resources of clusters, decides which lights to draw, prepares object models and draws decals.
// Smaller functions set up the renderer's counters, step through bit masks, unpack the positions of placements, and
// tell where geometry gets its light and which variants of the pixel shaders a light needs.
// Start at render_view_build_visibility for what the camera sees, visible_geometry_collect for the lists and
// object_render_batch_prepare near the end for the models.
// An instance is one copy of a piece of level geometry that can stand in several places. A placement is a small
// model, quad or triangle that the level repeats in large numbers (placement_table.h). A section is a block of
// geometry that loads as one: a cluster, an instance's shape, or a region of a model at one detail level. It has
// parts by material, and a part has subparts, the smallest runs of triangles that are tested for visibility.
// A decal is an image drawn on a surface, such as a mark left by a shot.
// Locals named ..._reference hold the address of a parameter or another local.
// Taking a parameter's address keeps it on the stack as in the original's code.

#include "bit_vector.h"
#include "model_tag.h"
#include "object_datum.h"
#include "scenery_animation.h"
#include <limits.h>
#include "object_kinds.h"
#include "object_tag_definitions.h"
#include "bitmap_sequences.h"
#include "render_modes.h"
#include "vertex_inputs.h"
#include "render_model_tag.h"
#include "structure_geometry.h"
#include "render_queue_sources.h"
#include "visible_cluster_mask.h"
#include "player_datum.h"
#include "unit_record.h"
#include "placement_table.h"
#include "render_state_cache.h"
#include "visible_geometry_list.h"
#include "first_person_render_models.h"
#include "object_regions.h"
#include "view_context_storage.h"
#include "layout_checks.h"

#include "base_definitions.h"
#include "visible_geometry_frustums.h"
#include "visibility_query_record.h"
#include "visible_clusters.h"
#include "frame_storage.h"
#include "shader_input_state.h"
#include "render_pass_states.h"
#include "globals.h"
#include "lightmap_object_lookup.h"
#include "visible_geometry_entries.h"
#include "depth_groups_layout_checks.h"
#include "physical_memory.h"
#include <string.h>
#include <xtl.h>
#include "physical_memory_stages.h"

#include "render_visibility_lists.h"
#include "render_device.h"
#include "geometry_materials.h"
#include "cutscene_state.h"
#include "hs_game_evaluators.h"
#include "resource_requests.h"
#include "object_queries.h"
#include "decal_records.h"
#include "decal_quad_creation.h"
#include "structure_cluster_portals.h"
#include "camera_modes.h"
#include "local_player_lookup.h"
#include "dynamic_lights.h"
#include "render_queue.h"
#include "shader_pass_parameters.h"
#include "visibility_query.h"
#include "visible_object_submit.h"
#include "render_first_person_geometry.h"
#include "render_lights_shadows_sky.h"
#include "render_model_matrices.h"
#include "render_model_matrix_set.h"
#include "object_render_setup.h"
#include "fullscreen_passes.h"
#include "object_lighting_cache.h"
#include "decal_render_state.h"
#include "animation_graph_lookups.h"
#include "port_differences.h"

#define k_decal_vertex_size_shift 4  // Each s_decal_quad_vertex occupies 16 bytes.

long g_placement_visible_node_count;

__declspec(noinline) void decal_vertex_cache_new_frame(void);

// Starts a new frame for the cache of decal vertices: advances its clock and clears failed request sizes.
// Drawing a decal does not refresh its block's timestamp. Getting the block for writing does.
// @retail 0x43990
void decal_vertex_cache_new_frame(void)
{
	physical_memory_new_frame((s_page_cache_allocator *)g_decal_vertex_cache);
}

extern D3DResource *g_decal_vertex_buffer;

// Returns the vertex memory of a decal cache block, marked as just used, for writing.
// @retail 0x439d0
void *decal_vertex_cache_get_vertices(long index)
{
	// The cache starts with the page allocator. The repeated lookup matches the original code.
	s_page_cache_allocator *manager = (s_page_cache_allocator *)g_decal_vertex_cache;
	s_physical_block *block = &((s_physical_block *)((s_page_cache_allocator *)g_decal_vertex_cache)->blocks->data)
		[index & k_record_pool_index_mask];
	D3DResource *resource = g_decal_vertex_buffer;
	long offset = block->offset << manager->page_shift;
	block->time = manager->time;
	D3DDevice_FlushVertexCache();
	return (void *)((resource->Data | k_physical_address_flag) + offset);  // the processor's address of the device's memory
}

// Supplies the bounds the vertex shader uses to unpack compressed model vertices.
// Level geometry and models without bounds get constants that leave the vertices as they are.
// @retail 0x4d7c0
void visible_geometry_set_vertex_bounds(s_visible_geometry_entry const *source, word const *part_type)
{
	long tag_index = source->tag;
	if (tag_index != NONE)
	{
		s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		if (model->vertex_bounds_count > 0)
		{
			s_model_section_record *sections = model->sections;
			long flags = TABLE_ENTRY(s_model_section_record, sections, VISIBLE_ENTRY_SECTION(source->packed_indices))->info.compression_flags;
			real const *bounds = model->vertex_bounds;
			// Positions in a part without a lightmap are unpacked whatever the section's flags say.
			if (geometry_part_skips_lightmap(*part_type))
				flags |= k_compressed_positions_flag;
			vertex_compression_set_constants(bounds, flags);
			return;
		}
	}
	vertex_compression_set_constants(NULL, 0);
}

__declspec(noinline) byte object_shadows_are_enabled(void);

// Returns true when object shadows are enabled. They are always enabled outside cutscenes.
// During a cutscene the script setting decides.
// @retail 0x335c0
byte object_shadows_are_enabled(void)
{
	if (g_cutscene_globals && g_cutscene_globals->is_playing)
		return g_cutscene_object_shadows_enabled;
	return true;
}

// Returns the cached first-person model count, or 1 if the object's model tag names a render model
// and 0 otherwise. The second case requires a model tag.
// @retail 0x3d3e0
short object_get_render_model_count(long object_index, bool uses_first_person_models)
{
	if (uses_first_person_models)
		return g_first_person_render_models.model_count;
	long definition_index = OBJECT_DATUM_AT(object_index)->definition_index;
	long model_index = ((s_object_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes)->model_tag_index;
	return ((s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes)->render_model_index != NONE;
}

// Returns the number of the lowest set bit. The mask must be nonzero.
// The original sets ecx to -1 first, but bsf leaves the result undefined for zero.
PRIVATE __forceinline long first_set_bit(dword mask)
{
	long result;
	__asm
	{
		mov ecx, -1
		bsf ecx, mask
		mov result, ecx
	}
	return result;
}

// Writes the next set bit's index and returns true if it finds one.
// At the end it returns false and leaves bit_index unchanged.
// @retail 0x44690
bool word_bit_iterator_next(s_word_bit_iterator *iterator, long *bit_index)
{
	while (!iterator->remaining)
	{
		if (++iterator->index >= iterator->count)
			break;
		iterator->remaining = iterator->words[iterator->index];
	}
	if (iterator->index < iterator->count)
	{
		long bit = first_set_bit(iterator->remaining);
		*bit_index = iterator->index * k_bit_vector_dword_bits + bit;
		iterator->remaining &= ~(1 << bit);
		return true;
	}
	return false;
}

// Forgets which cells of the placement tree were in view when a new section of the level becomes active.
// @retail 0x3f2b0
void placement_visible_nodes_clear(void)
{
	g_placement_visible_node_count = 0;
}

// Adds the light's carrier to the query as a lit object and, if casts_shadow is set, a shadow caster.
// The search follows parents from object_index to the first biped or object without a parent. NONE adds nothing.
// @retail 0x31c20
void visibility_object_lists_add_light_carrier(s_visibility_query *query, bool casts_shadow, long object_index)
{
	// The query uses its stack address to match the original code.
	s_visibility_query *const *reference = &query;
	long flags = casts_shadow ? k_visible_item_is_lit_flag | k_visible_item_casts_shadow_flag : k_visible_item_is_lit_flag;
	if (object_index != NONE)
	{
		bool again;
		do
		{
			again = false;
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			if (object->object_type != _object_kind_biped && object->parent_index != NONE)
			{
				object_index = object->parent_index;
				again = true;
			}
		} while (again);
		// Without a cluster mask (NONE), every part of the object counts as visible.
		(*reference)->lists[_visibility_list_objects]->add(object_index, flags, 0, NONE);
	}
}

// Adds the clusters visible in the current view to the mask of clusters seen by any view this frame.
// @retail 0x3f3f0
void visible_clusters_mark_seen(void)
{
	s_visible_cluster_collection *list = g_visibility_camera_query.found_clusters;
	for (long i = 0; i < list->cluster_count; ++i)
	{
		long index = list->clusters[i].index;
		g_visible_cluster_mask.bits[index >> k_bit_vector_dword_shift] |= 1 << (index & k_bit_vector_dword_mask);
	}
}

long g_first_person_geometry_count;
long g_first_person_light_count;

// Clears first-person geometry and its cached lights for a new view.
// @retail 0x3fd70
void first_person_geometry_reset(void)
{
	long j = 0;
	g_first_person_geometry_count = j;
	// The view's list of geometry indices (g_first_person_light_cache.records.indices) lies where the values of the last
	// light record start. Each long clears two of the indices.
	for (long i = 0; i < k_first_person_geometry_limit / 2; ++i)
		FIRST_PERSON_LIGHT_RECORDS[k_first_person_light_limit - 1].values[i] = NONE;
	for (; j < k_first_person_light_limit; ++j)
	{
		FIRST_PERSON_LIGHT_RECORDS[j].light_index = NONE;
		FIRST_PERSON_LIGHT_RECORDS[j].count = 0;
	}
	g_first_person_light_count = 0;
}

// Chooses the render queue for a visible part, or returns NONE to skip it. The view has its own queue.
// For a light, lit geometry takes precedence over shadow casters. The caller queues a lit caster's
// shadow separately unless the group is _render_queue_lit_only, when it clears casts_shadow.
// @retail 0x40de0
long render_queue_choose(long group, bool is_lit, bool casts_shadow)
{
	/* Both flags use stack addresses to match the original's code. */
	bool const *is_lit_reference = &is_lit;
	bool const *casts_shadow_reference = &casts_shadow;
	long result = NONE;
	if (group == _render_queue_view)
		result = _render_queue_view;
	else if (*is_lit_reference)
		result = _render_queue_lit;
	else if (*casts_shadow_reference)
		result = _render_queue_shadow_casters;
	return result;
}

// Requests predicted resources for the cluster and all clusters potentially visible from it.
// @retail 0x3f450
void cluster_predict_visible_resources(long cluster_index)
{
	if (cluster_index != NONE)
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		// The level stores one row of bits for each cluster, rounded up to whole dwords.
		dword const *visible = structure->cluster_visibility +
			((structure->cluster_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * (short)cluster_index;
		predicted_resources_request(&structure->clusters[cluster_index].expected_resources, _predicted_resources_all);
		for (long i = 0; i < structure->cluster_count; ++i)
		{
			if (visible[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask)))
				predicted_resources_request(&structure->clusters[i].expected_resources, _predicted_resources_all);
		}
	}
}

// Requests resources other than bitmaps for the given cluster and unseen clusters potentially visible from it.
// Each search starts at a cluster seen this frame. After a request, j continues in the neighbor's portal list,
// but the choice of portal side still uses the starting cluster i, as in the original. The rest of the starting
// cluster's portals are left out, so the search can miss other unseen neighbors.
// @retail 0x3f500
void cluster_predict_adjacent_resources(long cluster_index)
{
	if (cluster_index != NONE)
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		dword const *visible = structure->cluster_visibility +
			((structure->cluster_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * (short)cluster_index;
		predicted_resources_request(&structure->clusters[cluster_index].expected_resources, _predicted_resources_without_bitmaps);
		for (long i = 0; i < structure->cluster_count; ++i)
		{
			if (g_visible_cluster_mask.bits[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask)))
			{
				s_level_cluster *cluster = &structure->clusters[i];
				for (long j = 0; j < cluster->portal_count; ++j)
				{
					s_structure_portal *portal = &structure->portals[cluster->portal_indices[j]];
					short adjacent = portal->back_cluster_index == i ? portal->front_cluster_index : portal->back_cluster_index;
					if ((visible[adjacent >> k_bit_vector_dword_shift] & (1 << (adjacent & k_bit_vector_dword_mask))) &&
						!(g_visible_cluster_mask.bits[adjacent >> k_bit_vector_dword_shift] & (1 << (adjacent & k_bit_vector_dword_mask))))
					{
						cluster = &structure->clusters[adjacent];
						predicted_resources_request(&cluster->expected_resources, _predicted_resources_without_bitmaps);
					}
				}
			}
		}
	}
}

#include "geometry_cache.h"

// Returns the source of the geometry's light (e_lightmap_kind), or _lightmap_kind_none if none qualifies.
// With a render model tag, instance is the object's lightmap entry. With tag NONE, instance names
// an instance of level geometry or, for k_no_visible_instance, a cluster.
// The vertex lighting of an entry or an instance is requested here. Until it is loaded, the result is none.
// @retail 0x2d000
long visible_geometry_get_lightmap_kind(long object_index, long tag, long instance)
{
	long result = _lightmap_kind_none;
	s_structure_bsp_tag *structure;
	s_level_lightmap *lightmap;
	// The lightmap must match the current section of the level.
	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 &&
		(structure = g_loaded_level_section) != NULL &&
		(lightmap = g_level_baked_lighting->lighting,
		lightmap->bitmap_tag_index != NONE &&
		lightmap->checksum == structure->checksum))
	{
		if (tag != NONE)
		{
			if (instance == k_no_visible_instance)
				result = _lightmap_kind_object;
			else
			{
				// Baked vertex colors only fit the model they came from. A different checksum gives no lightmap.
				s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[tag & k_tag_index_mask].bytes;
				s_lightmap_object_entry *objects = lightmap->objects;
				if (model->checksum == TABLE_ENTRY(s_lightmap_object_entry, objects, instance)->model_checksum)
				{
					s_lightmap_vertex_run *runs = lightmap->object_runs;
					long resource_index = TABLE_ENTRY(s_lightmap_vertex_run, runs, instance)->resource_index;
					s_lightmap_vertex_resource *resources = lightmap->resources;
					s_lightmap_vertex_resource *resource = &resources[resource_index];
					if (geometry_cache_block_acquire(&resource->block, k_geometry_block_read_and_wait))
						result = _lightmap_kind_vertex_colors;
				}
			}
		}
		else if (instance != k_no_visible_instance)
		{
			// Even a bitmap needs the instance's vertex lighting block.
			s_lightmap_vertex_run *runs = lightmap->instance_runs;
			long resource_index = TABLE_ENTRY(s_lightmap_vertex_run, runs, instance)->resource_index;
			s_lightmap_vertex_resource *resources = lightmap->resources;
			s_lightmap_vertex_resource *resource = &resources[resource_index];
			if (geometry_cache_block_acquire(&resource->block, k_geometry_block_read_and_wait))
			{
				s_structure_geometry_instance *instances = g_loaded_level_section->instances;
				// The test gives 0 for _lightmap_kind_bitmap or 1 for _lightmap_kind_vertex_colors.
				result = TABLE_ENTRY(s_structure_geometry_instance, instances, instance)->uses_vertex_lightmap != 0;
			}
		}
		else
			result = _lightmap_kind_bitmap;
	}
	else if (tag != NONE && object_index != NONE)
	{
		// Scripts can light objects even without a matching lightmap.
		s_object *object = object_try_get(object_index, NONE);
		if (object && OBJECT_IS_LIT_BY_SCRIPT(object))
			result = _lightmap_kind_object;
	}
	return result;
}

// Requests the chosen model sections and returns true if all are loaded.
// The cache normally skips the requested wait because g_geometry_cache_wait_disabled is set.
// It still waits for urgent reads on the last frame of the loading countdown.
// @retail 0x3e320
bool render_model_sections_are_loaded(long tag, byte const *section_indices)
{
	s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[tag & k_tag_index_mask].bytes;
	bool result = true;
	for (long i = 0; i < definition->region_count; ++i)
	{
		long index = section_indices[i];
		if (index != k_no_render_model_section)
		{
			s_model_section_record *section = TABLE_ENTRY(s_model_section_record, definition->sections, index);
			if (geometry_cache_block_acquire(&section->block, k_geometry_block_read_and_wait) == false)
				result = false;
		}
	}
	return result;
}

// The color, bitmap and layer that the device is set up for. decal_layer_set_render_state starts anew for each layer.
bool g_decal_color_pending;
byte g_decal_current_color[sizeof(dword)];
long g_decal_current_bitmap_index, g_decal_current_bitmap_tag_index;
long g_decal_current_layer;

// Draws the current layer's decals in a cluster, each group at most once per view. Ignores mask.
// A group is a decal and its copies in neighboring clusters. Its first decal records the last view that drew it.
// Nonnegative bitmap indices wrap. Missing or unsuitable images fall back to bitmap 1
// of the default flat bitmap tag. If that bitmap is missing, the stage keeps its previous texture request.
// If the bitmap exists but its texture lookup returns NULL, the stage gets NULL.
// @retail 0x44040
void __stdcall decals_draw_cluster(long cluster_index, short mask)
{
	// This is layer_cluster_heads[layer][cluster_index], the table that the decal globals begin with. It is read as one
	// long row to match the original's code.
	long handle = ((long *)g_decal_globals)[(short)g_decal_current_layer * k_decal_cluster_limit + (short)cluster_index];
	if (handle != NONE)
	{
		do
		{
			s_decal_datum *entry = (s_decal_datum *)(g_decals->data +
				(handle & k_record_pool_index_mask) * (long)sizeof(s_decal_datum));
			s_decal_datum *group_head = (s_decal_datum *)(g_decals->data +
				(entry->first_index & k_record_pool_index_mask) * (long)sizeof(s_decal_datum));
			if (group_head->last_view_index != (short)g_render_world_view_count)
			{
				// Reads s_decal_tag_settings::bitmap_tag_index through a pointer into the middle of the tag
				// to match the original's code.
				s_decal_texture_settings *texture_settings = (s_decal_texture_settings *)(
					g_tag_instances[entry->tag_index & k_tag_index_mask].bytes + k_decal_texture_settings_offset);
				group_head->last_view_index = (short)g_render_world_view_count;
				if (g_decal_current_bitmap_tag_index != texture_settings->bitmap_tag_index || g_decal_current_bitmap_index != entry->signed_bitmap_index)
				{
					g_decal_current_bitmap_tag_index = texture_settings->bitmap_tag_index;
					g_decal_current_bitmap_index = entry->signed_bitmap_index;
					texture_stage_bind_typed_bitmap(0, _bitmap_type_flat, g_decal_current_bitmap_tag_index,
						k_default_flat_bitmap_index, (short)g_decal_current_bitmap_index, 0.0f);
					texture_stages_apply();
				}
				// The color is packed as blue, green, red, alpha. The casts compare and copy all four bytes at once.
				if (*(dword *)g_decal_current_color != entry->color || g_decal_color_pending)
				{
					*(dword *)g_decal_current_color = entry->color;
					g_decal_color_pending = false;
					// The vertex attribute takes red first. The two pragmas match the original's code.
					#pragma inline_depth(0)
					D3DDevice_SetVertexData4ub(k_vertex_attribute_decal_color, g_decal_current_color[2], g_decal_current_color[1], g_decal_current_color[0], g_decal_current_color[3]);
					#pragma inline_depth()
					D3DDevice_SetVertexDataColor(k_vertex_attribute_decal_second_color, 0);
				}
				long block_index = entry->vertex_block_index & k_record_pool_index_mask;
				long vertex_count = entry->quad_count * (int)k_decal_quad_corner_count;
				s_physical_block *block = (s_physical_block *)((s_page_cache_allocator *)g_decal_vertex_cache)->blocks->data + block_index;
				dword first_vertex = ((dword)block->offset << ((s_page_cache_allocator *)g_decal_vertex_cache)->page_shift)
					>> k_decal_vertex_size_shift;
				D3DDevice_DrawVertices(D3DPT_QUADLIST, first_vertex, vertex_count);
			}
			handle = entry->next_index;
		}
		while (handle != NONE);
	}
}

// Returns a switch value that selects part of the pixel shader program. switch_index must be 0 through 7.
// Switches 0 and 1 count light color halvings. Switches 2 through 5 select light and material settings.
// Switch 7 tests whether the light permits a second color. Switch 6 also requires it in the view and its stage in
// stage_mask.
// @retail 0x34060
long shader_external_index_get(long switch_index, dword stage_mask)
{
	switch (switch_index)
	{
	case 0: return g_shader_input_state.color_halvings;
	case 1: return g_shader_input_state.color_halvings;
	case 2: return g_shader_input_state.light_projection_tag->shader_switch_2;
	case 3: return g_shader_input_state.light_projection_tag->shader_switch_3;
	case 4: return g_shader_input_state.secondary_color_mode;
	case 5: return g_shader_input_state.shader_switch_5;
	case 6:
		if (!(g_shader_input_state.light_projection_tag->flags_low & k_light_without_second_color_flag) &&
			(bool)((g_render_view_storage.flags >> _view_light_has_second_color_bit) & 1) && (stage_mask & RENDER_MODE_FLAG(_render_mode_light_second_color)))
			return 1;
		return 0;
	case 7: return !((g_shader_input_state.light_projection_tag->flags >> _light_without_second_color_bit) & 1);
	default: __assume(0);
	}
}

// Finds the leaf that contains the point, writes its leaf and cluster indices and returns true. A leaf is one of the
// spaces into which a tree of planes divides the level.
// On a miss it returns false and keeps the previous pair if both indices are in range. Otherwise it sets both to NONE.
// @retail 0x2b720
bool camera_find_cluster(point3f *point, long *cluster, long *leaf)
{
	long *const *cluster_reference = &cluster;
	s_structure_bsp_tag *structure = g_loaded_level_section;
	bool result = false;
	long index = bsp3d_find_leaf(structure->bsp, 0 /* root */, point);
	if (index != NONE)
	{
		*leaf = index;
		**cluster_reference = structure->leaves[index].cluster_index;
		result = true;
	}
	else if (*leaf < 0 || *leaf >= structure->leaf_count || **cluster_reference < 0 || **cluster_reference >= structure->cluster_count)
	{
		*leaf = NONE;
		**cluster_reference = NONE;
	}
	return result;
}

// Returns true if the local user is in first person and the biped at the root of the object's
// attachment chain has a controlling player index equal to the user's. Two NONE indices count as equal.
// @retail 0x3e9c0
bool object_is_in_first_person_view(long object_index)
{
	bool result = false;
	if (object_index != NONE)
	{
		if (g_render_view_storage.view_context.local_user != NONE &&
			camera_get_view_type(g_render_view_storage.view_context.local_user) == _camera_view_first_person)
		{
			long root_index = object_get_root(object_index);
			s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[root_index & k_object_pool_index_mask];
			if (header->type == _object_kind_biped)
			{
				s_unit_record *object = (s_unit_record *)header->object;
				if (player_get_index(g_render_view_storage.view_context.local_user) == object->controlling_player)
					result = true;
			}
		}
	}
	return result;
}

#include "light_datum.h"

// Returns true if the light passes the first-person and third-person restrictions for this view.
// An attached light counts as first-person if its owner passes object_is_in_first_person_view.
// A light without an attachment counts as third-person. NONE returns false.
// @retail 0x31520
bool light_allowed_in_view_mode(long index)
{
	bool result = false;
	if (index != NONE)
	{
		s_light_datum *entry = &((s_light_datum *)g_lights->data)[index & k_record_pool_index_mask];
		s_light_settings *tag = (s_light_settings *)g_tag_instances[entry->tag_index & k_tag_index_mask].bytes;
		bool in_first_person = false;
		if (entry->attachment_index != NONE)
			in_first_person = object_is_in_first_person_view(entry->owner_index);
		dword flags = tag->flags;
		if ((!(flags & k_light_in_first_person_flag) || in_first_person) && (!(flags & k_light_in_third_person_flag) || !in_first_person))
			result = true;
	}
	return result;
}

// Sets the sort depth adjustment for transparent parts in each model region.
// A single model uses the object's variant. Missing regions get zero.
// Without a variant or with several models, all levels are zero.
// @retail 0x4c0d0
void object_get_variant_sort_levels(long object_index, s_object_render_batch *batch, long model_count)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
	if ((signed char)object->variant_index != NONE && model_count == 1)
	{
		for (long i = 0; i < model->region_count; ++i)
		{
			s_model_variant *variant = TABLE_ENTRY(s_model_variant, model->variants, (signed char)object->variant_index);
			signed char index = (signed char)variant->region_indices[i];
			if (index != NONE)
				batch->sort_levels[0][i] = variant->regions[index].transparent_sort_level;
			else
				batch->sort_levels[0][i] = 0;
		}
	}
	else
		memset(batch->sort_levels, 0, sizeof(batch->sort_levels));
}

#include "game_state_memory.h"

extern double g_render_time;
extern dword g_render_frame_number;
long g_render_world_view_count, g_render_layer_identifier;
// The cluster and the leaf in which the camera of each player view was last found
long g_render_last_cluster_indices[k_render_view_limit], g_render_last_leaf_indices[k_render_view_limit];

// Initializes renderer counters, draw queues, object render states and shader input masks.
// Sets saved clusters and leaves to NONE and reserves the weather fade record.
// @retail 0x2b4a0
void render_globals_setup(void)
{
	g_render_frame_number = 0;
	g_render_time = 0.0;
	g_render_world_view_count = 0;
	g_render_layer_identifier = 0;
	memset(g_render_last_cluster_indices, 0xff, sizeof(g_render_last_cluster_indices));
	memset(g_render_last_leaf_indices, 0xff, sizeof(g_render_last_leaf_indices));
	render_queues_initialize();
	object_render_state_pool_create();
	shader_inputs_build_change_masks();
	g_weather_fade_record = (s_fade_record *)game_state_reserve_block(0, 0, (long)sizeof(s_fade_record));
}

extern real g_placement_unpack_xy_scale, g_placement_unpack_z_scale;  // turn the largest packed value into 1

// Writes and returns the position of a placement within its 8-unit cell. X and Y each use 10 bits, Z uses the
// remaining 12.
// @retail 0x3f220
point3f *placement_unpack_position(dword packed_x, dword packed_y, dword packed_z, point3f *out)
{
	dword const *reference = &packed_z;
	point3f value;
	real x, y, z;
	x = (real)packed_x * k_placement_cell_width;
	value.x = x * g_placement_unpack_xy_scale;
	y = (real)packed_y * k_placement_cell_width;
	value.y = y * g_placement_unpack_xy_scale;
	z = (real)*reference * k_placement_cell_width;
	value.z = z * g_placement_unpack_z_scale;
	*out = value;
	return out;
}

// Starts a new geometry list for the view. Light and shadow passes preserve the view entries.
// @retail 0x2cb30
void visible_geometry_reset(void)
{
	if (g_visible_geometry.list.query->mode == _visibility_query_camera)
	{
		s_transparent_depth_group empty = {};
		g_visible_geometry.list.camera_entry_count = 0;
		g_visible_geometry.list.entry_count = 0;
		g_visible_geometry.list.replacement_material_count = 0;
		g_visible_geometry.list.depth_groups[0] = empty;
		// The forward copy propagates the cleared first entry through the array.
		memcpy(g_visible_geometry.list.depth_groups + 1, g_visible_geometry.list.depth_groups,
			sizeof(g_visible_geometry.list.depth_groups) -
			sizeof(g_visible_geometry.list.depth_groups[0]));
		g_visible_geometry.list.depth_group_count = 0;
	}
	else
		g_visible_geometry.list.entry_count = g_visible_geometry.list.camera_entry_count;
}

// Returns a pointer to the s_geometry_part_summary of a visible entry's section: that of a model or, with a tag of
// NONE, of an instance of level geometry or a cluster.
// @retail 0x44940
void *visible_geometry_get_section_info(short index, bool is_instance)
{
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[index];
	if (entry->tag != NONE)
	{
		s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes;
		s_model_section_record *sections = definition->sections;
		return &TABLE_ENTRY(s_model_section_record, sections, VISIBLE_ENTRY_SECTION(entry->packed_indices))->info;
	}
	s_structure_bsp_tag *structure = g_loaded_level_section;
	if (!is_instance)
		return &TABLE_ENTRY(s_level_cluster, structure->clusters, VISIBLE_ENTRY_SECTION(entry->packed_indices))->section.info;
	s_structure_geometry_instance *instances = structure->instances;
	short definition_index = TABLE_ENTRY(s_structure_geometry_instance, instances, VISIBLE_ENTRY_INSTANCE(entry->packed_indices))->definition_index;
	return &TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions, definition_index)->section.info;
}

__declspec(noinline) void *visible_geometry_get_section_data(short index, bool is_instance, bool load);

// Returns the draw geometry (s_draw_geometry) of a visible entry: a model section, cluster or instance. With load
// set, requests it from the cache first and returns NULL if it is still unavailable. The cache can skip the wait.
// @retail 0x449e0
void *visible_geometry_get_section_data(short index, bool is_instance, bool load)
{
	bool const *is_instance_reference = &is_instance;
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[index];
	void *result = NULL;
	if (entry->tag != NONE)
	{
		s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes;
		s_model_section_record *section = TABLE_ENTRY(s_model_section_record, definition->sections, VISIBLE_ENTRY_SECTION(entry->packed_indices));
		if (!load || geometry_cache_block_acquire(&section->block, k_geometry_block_read_and_wait))
			result = section->geometry;
	}
	else
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		if (!*is_instance_reference)
		{
			s_structure_section *cluster = &TABLE_ENTRY(s_level_cluster, structure->clusters, VISIBLE_ENTRY_SECTION(entry->packed_indices))->section;
			if (!load || geometry_cache_block_acquire(&cluster->block, k_geometry_block_read_and_wait))
				result = cluster->geometry;
		}
		else
		{
			s_structure_geometry_instance *instances = structure->instances;
			short definition_index = TABLE_ENTRY(s_structure_geometry_instance, instances, VISIBLE_ENTRY_INSTANCE(entry->packed_indices))->definition_index;
			s_structure_section *definition = &TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions, definition_index)->section;
			if (!load || geometry_cache_block_acquire(&definition->block, k_geometry_block_read_and_wait))
				result = definition->geometry;
		}
	}
	return result;
}

// Marks the subparts of an entry that a search of its visibility tree found. leaf_indices holds subpart numbers, and
// without ranges so does enclosed. Every caller sets ranges. Then enclosed holds the runs that lie wholly inside the
// searched space: each pair of numbers gives the ends of an inclusive run in tree order, the order of the visibility
// tree.
// The first subpart_count entries of tree_indices give the subparts in that order. The next subpart_count entries
// turn each end of a run into a place in it.
// @retail 0x458d0
void visible_geometry_mark_subparts(short index, bool ranges,
	s_geometry_visibility_list const *enclosed, s_geometry_visibility_list const *leaf_indices)
{
	short const *index_reference = &index;
	s_draw_geometry *geometry = visible_entry_geometry(*index_reference);
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[*index_reference];
	dword *mask = VISIBLE_ENTRY_SUBPARTS(entry);
	if (enclosed->count > 0 || leaf_indices->count > 0)
		entry->render_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
	for (long i = 0; i < enclosed->count; ++i)
	{
		if (!ranges)
		{
			dword bit = (word)enclosed->indices[i];
			mask[bit >> k_bit_vector_dword_shift] |= 1 << (bit & k_bit_vector_dword_mask);
		}
		else
		{
			word end = geometry->tree_indices[(short)enclosed->indices[i + 1] + geometry->subpart_count];
			for (long j = geometry->tree_indices[(short)enclosed->indices[i] + geometry->subpart_count]; j <= end; ++j)
			{
				dword bit = geometry->tree_indices[(short)j];
				mask[bit >> k_bit_vector_dword_shift] |= 1 << (bit & k_bit_vector_dword_mask);
			}
			++i;
		}
	}
	for (long i = 0; i < leaf_indices->count; ++i)
	{
		dword bit = (word)leaf_indices->indices[i];
		mask[bit >> k_bit_vector_dword_shift] |= 1 << (bit & k_bit_vector_dword_mask);
	}
}

// Marks all subparts of one part as visible in the mask.
PRIVATE __forceinline void mark_visible_part(s_draw_geometry *geometry, long index, dword *mask)
{
	s_geometry_part_range *part = TABLE_ENTRY(s_geometry_part_range, geometry->parts, index);
	for (long bit = part->first_subpart; bit < part->first_subpart + part->subpart_count; ++bit)
		mask[bit >> k_bit_vector_dword_shift] |= 1 << (bit & k_bit_vector_dword_mask);
}

// Marks all subparts of the parts in both lists. leaf_indices names single parts, and without ranges so does enclosed.
// The only caller sets ranges. Then each pair in enclosed names the first and last parts of an inclusive run in tree
// order.
// In tree_indices, two subpart lists precede the parts in tree order and the table of each part's position.
// @retail 0x45a80
void visible_geometry_mark_parts(short index, bool ranges, s_geometry_visibility_list const *enclosed,
	s_geometry_visibility_list const *leaf_indices)
{
	short const *index_reference = &index;
	s_draw_geometry *geometry = visible_entry_geometry(*index_reference);
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[*index_reference];
	dword *mask = VISIBLE_ENTRY_SUBPARTS(entry);
	if (enclosed->count > 0 || leaf_indices->count > 0)
		entry->render_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
	for (long i = 0; i < enclosed->count; ++i)
	{
		if (!ranges)
			mark_visible_part(geometry, (word)enclosed->indices[i], mask);
		else
		{
			word end = geometry->tree_indices[(short)enclosed->indices[i + 1]
				+ geometry->part_count + 2 * geometry->subpart_count];
			for (long j = geometry->tree_indices[(short)enclosed->indices[i]
				+ geometry->part_count + 2 * geometry->subpart_count]; j <= end; ++j)
			{
				long part = geometry->tree_indices[(short)j + 2 * geometry->subpart_count];
				mark_visible_part(geometry, part, mask);
			}
			++i;
		}
	}
	for (long i = 0; i < leaf_indices->count; ++i)
		mark_visible_part(geometry, leaf_indices->indices[i], mask);
}

// Builds the visible geometry list from the visible clusters, instances and objects. With includes_children set,
// the renderer also visits attachments of objects it submits with ordinary models.
// @retail 0x2cbc0
void __stdcall visible_geometry_collect(bool includes_children)
{
	s_visibility_query *current = g_visible_geometry.list.query;
	visible_geometry_reset();
	visibility_submit_clusters(current);
	visibility_submit_instances(current);
	visibility_submit_objects(current, includes_children);
}

void visible_clusters_mark_seen(void);

// Builds visibility for the current camera and records the clusters it sees.
// In first person the query adds the viewer's unit if the search misses it and
// the object list has room before its last slot.
// The placements of the level have a separate visibility test when enabled.
// @retail 0x2b990
void render_view_build_visibility(long local_user_index)
{
	s_placement_table_view const *tree = placement_table_get();
	long object_index;
	long player_index = player_get_index(local_user_index);
	if (player_index != NONE && camera_get_view_type(local_user_index) == _camera_view_first_person)
		object_index = PLAYER_DATUM_AT(player_index)->unit_index;
	else
		object_index = NONE;
	visibility_build_for_camera((s_planar_camera_source const *)&g_render_view_storage.camera,
		(byte const *)&g_render_view_storage.projection, object_index, g_render_view_storage.view_context.cluster);
	visible_clusters_mark_seen();
	if (g_render_placements_enabled)
		placement_octree_find_visible(tree, &g_render_view_storage.camera.position);
}

// Finds one render model of an object: writes its tag, the object it belongs to, its flags and its node matrices.
// With uses_first_person_models set, first_person_model_index chooses one of the cached first-person models, which
// have up to 64 nodes. Otherwise it is the object's own model, with the object's matrices and the tag's node count.
// @retail 0x3d4f0
void object_get_render_model(bool uses_first_person_models, short first_person_model_index, long *flags,
	long *source_object, long *tag, transform4x3f **transforms, dword *count, long object_index)
{
	short const *first_person_model_index_reference = &first_person_model_index;
	dword *const *count_reference = &count;
	if (uses_first_person_models)
	{
		s_first_person_model *entry = &g_first_person_render_models.models[*first_person_model_index_reference];
		s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[entry->render_model_index & k_tag_index_mask].bytes;
		*tag = entry->render_model_index;
		*transforms = entry->nodes;
		dword node_count = definition->unsigned_node_count;
		if (node_count > MAXIMUM_FIRST_PERSON_NODES)
			node_count = MAXIMUM_FIRST_PERSON_NODES;
		**count_reference = node_count;
		*flags = entry->render_flags;
		*source_object = entry->object_index;
	}
	else
	{
		long offset = (object_index & k_object_pool_index_mask) * sizeof(s_object_header_datum);
		s_object_common_datum *object = ((s_object_header_datum *)(g_object_headers->data + offset))->object;
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		long render_model_index = model->render_model_index;
		s_render_model_tag_view *render_model = (s_render_model_tag_view *)g_tag_instances[render_model_index & k_tag_index_mask].bytes;
		*tag = render_model_index;
		// The repeated lookup and the overwritten count match the original code.
		object = ((s_object_header_datum *)(g_object_headers->data + offset))->object;
		**count_reference = (dword)(long)object->node_matrices_size / sizeof(transform4x3f);
		*transforms = (transform4x3f *)((byte *)object + object->node_matrices_offset);
		**count_reference = render_model->unsigned_node_count;
		*flags = 0;
		*source_object = object_index;
	}
}

// Returns true if a part of a visible entry is visible. If the entry tests individual parts, at least one of the
// part's subparts must be marked in the mask. Otherwise every part is visible.
// @retail 0x460d0
bool visible_geometry_part_is_visible(dword const *mask, short index, long part_index)
{
	// The entry index uses a stack address to match the original's code.
	short const *index_reference = &index;
	dword flags = g_visible_geometry.visible_geometry_entries[*index_reference].render_flags;
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[*index_reference];
	bool result = true;
	if (flags & VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit))
	{
		s_draw_geometry *geometry;
		result = false;
		if (entry->tag != NONE)
		{
			s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes;
			s_model_section_record *section = TABLE_ENTRY(s_model_section_record, definition->sections, VISIBLE_ENTRY_SECTION(entry->packed_indices));
			geometry = section->geometry;
		}
		else
		{
			s_structure_bsp_tag *structure = g_loaded_level_section;
			if (!((byte)(flags >> _visible_entry_is_instance_bit) & 1))
			{
				s_structure_section *cluster = &TABLE_ENTRY(s_level_cluster, structure->clusters, VISIBLE_ENTRY_SECTION(entry->packed_indices))->section;
				geometry = cluster->geometry;
			}
			else
			{
				s_structure_geometry_instance *instances = structure->instances;
				short definition_index = TABLE_ENTRY(s_structure_geometry_instance, instances, VISIBLE_ENTRY_INSTANCE(entry->packed_indices))->definition_index;
				geometry = TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions, definition_index)->section.geometry;
			}
		}
		s_geometry_part_range *part = TABLE_ENTRY(s_geometry_part_range, geometry->parts, part_index);
		long first = part->first_subpart;
		long count = part->subpart_count;
		for (long i = first; i < first + count && !result; ++i)
			result = (mask[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask))) != 0;
	}
	return result;
}

// Chooses the section that each region of the model draws at the given detail level and writes its index to sections.
// Returns true if every region is settled. A region has several versions of its geometry (permutations). wanted holds
// the version that each region should show. current holds the cached choices. Each available choice updates
// current even if another region makes the function return false.
// A region whose wanted section is not loaded keeps its last version or, if it had none, is left out. Either sets
// fallback. If the last version is not loaded, the function returns false.
// With request set, the cache tries to load missing wanted sections. Otherwise it starts no new reads and does
// not wait for pending reads.
// @retail 0x4c2b0
bool render_model_choose_loaded_sections(long tag, byte const *wanted, signed char *current, long level,
	bool request, signed char *sections, bool *fallback)
{
	s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[tag & k_tag_index_mask].bytes;
	*fallback = false;
	word available = 0;
	bool result = true;
	// available gets a bit for each region whose wanted section is loaded.
	for (long i = 0; i < definition->region_count; ++i)
	{
		s_render_model_region_sections *region = &definition->regions[i];
		// A byte is never NONE. The test against permutation_count rejects k_region_permutation_none.
		long selection = wanted[i];
		if (selection != NONE && selection < region->permutation_count)
		{
			s_model_section_record *section = &definition->sections[region->permutations[selection].section_indices[level]];
			if (request)
			{
				if (geometry_cache_block_acquire(&section->block, k_geometry_block_read_and_wait))
					available |= 1 << i;
			}
			else
			{
				if (geometry_cache_block_acquire(&section->block, k_geometry_block_resident_only))
					available |= 1 << i;
			}
		}
	}
	// Each marked region switches to its requested permutation.
	for (long i = 0; i < definition->region_count; ++i)
	{
		s_render_model_region_sections *region = &definition->regions[i];
		if (available & (1 << i))
		{
			sections[i] = (signed char)region->permutations[(signed char)wanted[i]].section_indices[level];
			current[i] = wanted[i];
		}
		else if (wanted[i] != k_region_permutation_none)
		{
			if (current[i] != NONE PORT_AND((byte)current[i] < region->permutation_count))
			{
				// Falling back never starts another read.
				s_render_model_permutation_sections *permutation = &region->permutations[current[i]];
				s_model_section_record *section = &definition->sections[permutation->section_indices[level]];
				if (geometry_cache_block_acquire(&section->block, k_geometry_block_resident_only))
				{
					sections[i] = (signed char)permutation->section_indices[level];
					*fallback = true;
				}
				else
					result = false;
			}
			else
			{
				*fallback = true;
				sections[i] = NONE;
			}
		}
		else
			sections[i] = NONE;
	}
	return result;
}

// Returns true if the light should be drawn and its shape is ready.
// A light bright enough and allowed in this view must pass shape preparation.
// It must also lie in a cluster unless its tag sets both the first-person and camera-following flags.
// A light for small views is left out of all others. After false, shape can be untouched or filled in: the last two
// tests come after the preparation, which itself fills in the shape before it tests the size.
// @retail 0x31590
bool light_should_draw(long index, s_light_shape *shape)
{
	// The volatile false and the redundant &= true below match the original's code.
	volatile bool visible_when_view_mode_disallows_light = false;
	bool result = false;
	bool *result_reference = &result;
	if (index != NONE && light_is_bright_enough(index))
	{
		s_light_datum *light = &((s_light_datum *)g_lights->data)[index & k_record_pool_index_mask];
		s_light_settings *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
		bool visible;
		if (light_allowed_in_view_mode(index))
		{
			*result_reference = light_prepare_for_render(index, shape, true);
			visible = true;
			if ((definition->flags & k_light_in_small_views_flag) && g_frame_storage.mode != _view_mode_small)
				visible = false;
		}
		else
			visible = visible_when_view_mode_disallows_light;
		*result_reference &= visible;
		*result_reference &= true;
		*result_reference &= light->location.cluster_index != NONE ||
			((definition->flags & k_light_in_first_person_flag) && (definition->flags & k_light_follows_camera_flag));
	}
	else
		return false;
	return *result_reference;
}

#include <math.h>

#include "render_memory.h"
#include "object_render_cache.h"

/* Builds the matrix set for the selected sections and returns its handle, or NONE if there is no room for it.
   The set lies in render memory, which starts empty in each frame, with extra_bytes reserved after it.
   The selected sections must already be loaded. The calling convention matches the original's code. */
// @retail 0x3e380 standard
long s_model_region_sections::build_node_matrices(long render_model_index, byte detail_level, transform4x3f const *nodes, long *matrix_count, long extra_bytes)
{
	long count = render_model_count_matrices(render_model_index, detail_level, (byte const *)section_indices);
	*matrix_count = count;
	long bytes = 0;
	if (count > 0)
		bytes = RENDER_MODEL_MATRIX_SET_SIZE(count);
	long result = render_memory_allocate(bytes + extra_bytes);
	if (result != NONE)
	{
		s_render_model_matrix_set *matrix_set = NULL;
		if (render_memory_handle_valid(result))
			matrix_set = (s_render_model_matrix_set *)(g_render_memory_arena.workspace.data + (result & k_render_memory_handle_offset_mask));
		render_model_build_matrix_set(NONE, render_model_index, nodes, (byte const *)section_indices, detail_level, false, matrix_set);
	}
	return result;
}

// For a depth group with a material override, these flags force unbounded or empty screen bounds.
// Unbounded bounds take precedence. Nothing sets these flags.
byte g_visible_geometry_force_unbounded, g_visible_geometry_force_empty_bounds;

__declspec(noinline) void object_render_state_set_detail_level(long object_index, signed char detail_level);

// Selects loaded model sections and returns true if it finds a usable detail level, which it writes to level.
// At the requested level, regions may keep their previous geometry. On failure it tries the view's cached
// previous_level unless it is NONE. The retry starts no new reads. First-person models use the first permutation
// of every region.
// Writes the number of regions to region_count.
// @retail 0x4c190
bool object_choose_loaded_detail_level(long *region_count, long object_index, bool uses_first_person_models, long tag,
	short *level, signed char previous_level, signed char *sections, bool *fallback)
{
	s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[tag & k_tag_index_mask].bytes;
	byte first_permutations[k_model_region_limit];
	byte const *wanted;
	signed char *current;
	if (!uses_first_person_models)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		// The size covers all three arrays that have an entry for each region (object_regions.h).
		*region_count = object->region_permutations_size;
		byte const *object_wanted = (byte *)object + object->region_permutations_offset;
		*region_count = *region_count / (long)k_region_permutation_bytes;
		// An object can have more regions than are drawn. The console draws those from sections that nothing has set.
		PORT_SET_IF(*region_count > definition->region_count, *region_count, definition->region_count);
		wanted = object_wanted;
		current = object_render_state_get_permutations(object_index);
	}
	else
	{
		memset(first_permutations, 0, sizeof(first_permutations));
		*region_count = definition->region_count;
		current = (signed char *)first_permutations;
		wanted = first_permutations;
	}
	bool result = render_model_choose_loaded_sections(tag, wanted, current, *level, true, sections, fallback);
	if (!result && previous_level != NONE)
	{
		result = render_model_choose_loaded_sections(tag, wanted, current, previous_level, false, sections, fallback);
		if (result)
			*level = previous_level;
	}
	else
		object_render_state_set_detail_level(object_index, (signed char)(byte)*level);
	if (!result)
		object_render_state_set_detail_level(object_index, NONE);
	return result;
}

/* Returns a pointer to the shader inputs in the object's render state.
   Returns NULL if it cannot acquire the state. */
PRIVATE inline s_shader_input_context *object_shader_inputs_get(long object_index)
{
	s_shader_input_context *inputs = NULL;
	long cache_index = object_cached_state_acquire(object_index);
	if (cache_index != NONE)
		inputs = &object_drawing_state_get(cache_index)->inputs;
	return inputs;
}

/* Returns the stamp of the current frame and player view, which marks node matrices that can be used again. */
PRIVATE inline u_view_stamp view_stamp_get()
{
	u_view_stamp stamp;
	stamp.frame = g_render_frame_number;
	stamp.view = g_render_cache_view_index;
	return stamp;
}

/* Returns the controls of the local user whose view this is, if they request zoom, or null. */
PRIVATE inline s_player_control_view *zoom_requesting_player_controls_get()
{
	if (g_render_view_storage.view_context.local_user != NONE)
	{
		s_player_control_view *entry = &g_player_control_globals->entries[g_render_view_storage.view_context.local_user];
		if (entry->desired_zoom_level != NONE)
			return entry;
	}
	return NULL;
}

/* Prepares an object's models for drawing. Models that can be drawn go into consecutive slots of the batch with their
   sections, matrices and lighting.
   An ordinary model can cache its matrices in the object's shader inputs for this frame and view. Reuse requires
   a matching stamp, a cached detail level and matrix handle, the initial detail level and no region fallback.
   First-person models always get fresh matrices but can reuse the lighting. */
// @retail 0x4b5d0
void object_render_batch_prepare(bool ignores_first_person, long query_mode, long object_index, real distance, real screen_size,
	s_object_render_batch *record, point3f const *center, bool is_in_sky)
{
	s_object_render_batch *batch = record;
	transform4x3f sky_nodes[k_maximum_model_nodes];
	long failed = 0;
	signed char initial_level = NONE;
	// How many models there are, their detail level and the overlays
	long model_count = object_render_batch_setup((byte *)batch, object_index, distance, query_mode,
		&batch->uses_first_person_models, ignores_first_person, &initial_level);
	batch->detail_level = initial_level;
	if (batch->uses_first_person_models && zoom_requesting_player_controls_get())
		model_count = 0;
	batch->model_count = 0;
	short lightmap_index = NONE;
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	if (header->type == _object_kind_scenery)
		// The batch reads only the signed low half of the scenery's 32-bit lightmap index.
		lightmap_index = *(short const *)&((s_scenery_object_datum *)header->object)->lightmap_entry_index;
	batch->scenery_lightmap_index = lightmap_index;
	for (long index = 0; index < model_count; ++index)
	{
		// The model, the object that it belongs to and what the drawing cache keeps for that object
		long slot = index - failed;
		long flags;
		transform4x3f *nodes;
		dword node_count;
		bool success = true;
		object_get_render_model(batch->uses_first_person_models, (short)index, &flags, &batch->object_indices[slot],
			&batch->render_model_indices[slot], &nodes, &node_count, object_index);
		signed char previous_level = cached_level_get(batch->object_indices[slot]);
		object_render_state_get_permutations(batch->object_indices[slot]);
		s_shader_input_context *inputs = object_shader_inputs_get(batch->object_indices[slot]);
		batch->shader_inputs[slot] = inputs;
		batch->is_first_person_foreground[slot] = (byte)(flags & k_arms_and_weapon_render_flags);
		// The stamp says whether the kept matrices belong to this frame and view.
		bool can_reuse_cached_inputs = previous_level != NONE && batch->shader_inputs[slot] &&
			batch->shader_inputs[slot]->node_matrices_index != NONE &&
			batch->shader_inputs[slot]->node_matrices_stamp.value == view_stamp_get().value;
		if (can_reuse_cached_inputs)
			batch->detail_level = previous_level;
		// Only the first input model may use a detail level other than the one initially requested.
		bool fallback;
		signed char *sections = batch->sections[slot];
		bool has_usable_level = object_choose_loaded_detail_level(&batch->region_counts[slot], object_index,
			batch->uses_first_person_models, batch->render_model_indices[slot],
			&batch->detail_level, previous_level, sections, &fallback);
		can_reuse_cached_inputs &= !fallback;
		bool level_changed = batch->detail_level != initial_level;
		if (can_reuse_cached_inputs && level_changed)
			can_reuse_cached_inputs = false;
		if ((index > 0 && batch->detail_level != initial_level) || !has_usable_level)
		{
			++failed;
			continue;
		}
		long matrix_count = render_model_count_matrices(batch->render_model_indices[slot], batch->detail_level, (byte const *)sections);
		batch->matrix_counts[slot] = (byte)matrix_count;
		batch->matrix_sets[slot] = NONE;
		if (!can_reuse_cached_inputs || batch->uses_first_person_models)
		{
			long bytes = 0;
			if (matrix_count > 0)
				bytes = RENDER_MODEL_MATRIX_SET_SIZE(matrix_count);
			batch->matrix_sets[slot] = render_memory_allocate(bytes);
			if (batch->matrix_sets[slot] != NONE)
			{
				if (batch->shader_inputs[slot] && !batch->uses_first_person_models && !fallback && !level_changed)
				{
					// The stamp of view_stamp_get, put together by hand to match the original's code.
					// The high two bits identify the player view.
					batch->shader_inputs[slot]->node_matrices_stamp.value =
						(g_render_frame_number & k_view_stamp_frame_mask) |
						((dword)g_render_cache_view_index << k_view_stamp_frame_bits);
					batch->shader_inputs[slot]->node_matrices_index = batch->matrix_sets[slot];
				}
				if (is_in_sky)
				{
					// Without a sky model this leaves sky_nodes unset, as in the original.
					sky_object_transform_nodes(object_index, node_count, nodes, sky_nodes);
					nodes = sky_nodes;
				}
				s_render_model_matrix_set *matrix_set = NULL;
				if (render_memory_handle_valid(batch->matrix_sets[slot]))
					matrix_set = (s_render_model_matrix_set *)(g_render_memory_arena.workspace.data + (batch->matrix_sets[slot] & k_render_memory_handle_offset_mask));
				render_model_build_matrix_set(object_index, batch->render_model_indices[slot], nodes, (byte const *)sections,
					batch->detail_level, batch->uses_first_person_models, matrix_set);
			}
			else
				success = false;
		}
		// Light transfer caches each region's lighting in node coordinates before the tint and lighting updates.
		if (!can_reuse_cached_inputs && success)
		{
			if (batch->flags & k_render_batch_light_transfer_flag)
			{
				s_render_model_tag_view *definition =
					(s_render_model_tag_view *)g_tag_instances[batch->render_model_indices[slot] & k_tag_index_mask].bytes;
				s_coefficient_layout const *layout = definition->coefficients;
				s_render_model_matrix_set const *matrix_set = NULL;
				if (render_memory_handle_valid(batch->matrix_sets[slot]))
					matrix_set = (s_render_model_matrix_set const *)(g_render_memory_arena.workspace.data + (batch->matrix_sets[slot] & k_render_memory_handle_offset_mask));
				success = light_transfer_light_object(layout, batch->detail_level, batch->object_indices[slot],
					matrix_set, batch->region_counts[slot], (byte const *)sections, batch->render_model_indices[slot], center);
			}
			object_render_state_update_colors(batch->object_indices[slot], false);
			if (batch->shader_inputs[slot])
				memcpy(&batch->shader_inputs[slot]->lighting, object_lighting_for_drawing(batch->object_indices[slot], screen_size), sizeof(s_lighting_record));
		}
		else if (can_reuse_cached_inputs && success && !batch->uses_first_person_models && g_render_cache_view_index != NONE)
			batch->matrix_sets[slot] = batch->shader_inputs[slot]->node_matrices_index;
		if (success)
		{
			++batch->model_count;
			s_object_common_datum *object = OBJECT_DATUM_AT(batch->object_indices[slot]);
			if (object->lighting_cache_index != NONE)
			{
				s_object_drawing_state *state = object_drawing_state_get(object->lighting_cache_index);
				if (state->object_index == batch->object_indices[slot])
					state->last_drawn_frame = g_render_frame_number;
			}
		}
		else
			++failed;
	}
}

// masked_list_iterate calls proc for each item of the list whose flags share a bit with mask.
typedef void (__stdcall *masked_list_proc)(long cluster_index, short mask);

void masked_list_iterate(s_masked_list const *list, long mask, masked_list_proc proc);

// Draws the decals of one layer in all visible clusters, each group of copies at most once per view.
// @retail 0x2c370
void decals_draw_layer(long layer)
{
	decal_layer_set_render_state(layer);
	// All 16 bits set also select clusters with no flags.
	masked_list_iterate(g_visibility_camera_query.masked_lists.clusters, (int)USHRT_MAX, decals_draw_cluster);
	// The layer's setup can offset the decals from the surfaces they lie on. Later drawing goes without.
	g_render_state_cache[_render_state_solid_offset_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
}

s_first_person_render_models g_first_person_render_models;

s_visible_geometry g_visible_geometry;
