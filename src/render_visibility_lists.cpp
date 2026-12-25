// @flags /O2 /Gr
// Builds geometry lists for the current view, lights and shadows. Cluster visibility guides
// resource requests, and the frame and view identify which model matrices can be reused.

#include "cluster_mask_storage.h"
#include "player_datum.h"
#include "unit_record.h"
#include "placement_table.h"
#include "render_state_cache.h"
#include "material_records_storage.h"
#include "target_cache_storage.h"
#include "shader_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "layout_checks.h"

#include "base_definitions.h"
#include "visible_geometry_frustums.h"
#include "visibility_storage.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "globals.h"
#include "index_cache_storage.h"
#include "depth_groups_storage.h"
#include "physical_memory.h"
#include <string.h>
#include <xtl.h>
#include "render_view_records.h"

#include "render_visibility_lists.h"
#include "render_device.h"
#include "geometry_materials.h"
#include "cutscene_state.h"
#include "hs_game_evaluators.h"
#include "resource_requests.h"
#include "object_queries.h"
#include "decal_records.h"
#include "structure_cluster_portals.h"
#include "camera_modes.h"
#include "local_player_lookup.h"
#include "dynamic_lights.h"
#include "render_queue.h"
#include "shader_pass_parameters.h"
#include "first_person_model_request.h"
#include "timed_effects.h"
#include "visibility_query.h"
#include "visible_object_submit.h"
#include "visible_geometry_parts.h"
#include "render_first_person_geometry.h"
#include "render_lights_shadows_sky.h"
#include "clamped_arccosine.h"
#include "tag_function.h"
#include "render_light_setup.h"
#include "render_model_matrices.h"
#include "render_model_matrix_set.h"
#include "object_nodes_access.h"
#include "matrix_products.h"
#include "havok_tree_visibility.h"
#include "flexible_surface.h"
#include "object_function_lookup.h"
#include "object_render_setup.h"
#include "selected_source_pass.h"
#include "fullscreen_passes.h"
#include "object_lighting_cache.h"
#include "render_filters_and_visibility.h"
#include "bitmap_tag_lookups.h"
#include "decal_render_state.h"

void *g_placement_visible_node_count;

__declspec(noinline) void decal_vertex_cache_new_frame(void);

// Starts a new frame in the decal vertex cache, so that blocks used from now on count as recent.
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
    s_page_cache_allocator *manager = (s_page_cache_allocator *)g_decal_vertex_cache;
    s_physical_block *block = &((s_physical_block *)((s_page_cache_allocator *)g_decal_vertex_cache)->blocks->data)[index & 0xffff];
    D3DResource *resource = g_decal_vertex_buffer;
    long offset = block->offset << manager->page_shift;
    block->time = manager->time;
    D3DDevice_FlushVertexCache();
    return (void *)((resource->Data | 0x80000000) + offset);
}

// Supplies the bounds the vertex shader uses to unpack compressed model vertices.
// @retail 0x4d7c0
void visible_geometry_set_vertex_bounds(dword const *source, word const *type)
{
    long index = source[1];
    if (index != NONE)
    {
        byte *tag = g_tag_instances[index & 0xffff].bytes;
        if (*(long *)(tag + 0x14) > 0)
        {
            byte *entries = *(byte **)(tag + 0x28);
            long flags = *(word *)(entries + ((source[3] >> 9) & 0x1ff) * 0x5c + 0x1a);
            real const *bounds = *(real **)(tag + 0x18);
            if (geometry_part_skips_lightmap(*type))
                flags |= 1;
            vertex_compression_set_constants(bounds, flags);
            return;
        }
    }
    vertex_compression_set_constants(0, 0);
}

__declspec(noinline)
// Object shadows stay enabled outside cutscenes. During a cutscene the script setting decides.
// @retail 0x335c0
byte object_shadows_are_enabled(void)
{
	if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5])
		return g_cutscene_object_shadows_enabled;
	return true;
}

// @retail 0x46220
c_havok_block_release_view *havok_get_memory_allocator(void)
{
	return g_havok_memory_allocator;
}

// Returns the cached first-person model count, or checks for a render model on the object.
// @retail 0x3d3e0
short object_get_render_model_count(long object_index, bool uses_first_person_models)
{
	if (uses_first_person_models)
		return g_target_cache_storage.model_count;
	long tag = ((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object[0];
	long next = *(long *)(g_tag_instances[tag & 0xffff].bytes + 0x38);
	return *(long *)(g_tag_instances[next & 0xffff].bytes + 4) != NONE;
}

struct s_word_bit_iterator
{
	short count;
	short index;
	dword remaining;
	dword const *words;
};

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

// Gives the number of the next set bit in an array of words, or false at the end.
// @retail 0x44690
bool word_bit_iterator_next(s_word_bit_iterator *iterator, long *out)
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
		*out = iterator->index * 32 + bit;
		iterator->remaining &= ~(1 << bit);
		return true;
	}
	return false;
}

// Clears the visible nodes of placed objects when a new level section becomes active.
// @retail 0x3f2b0
void placement_visible_nodes_clear(void)
{
	g_placement_visible_node_count = 0;
}

struct s_visible_index
{
	short index;
	byte unknown02[0x18];
};

struct s_visible_index_list
{
	byte unknown00[0xa6c];
	short count;
	s_visible_index entries[1];
};

class c_entry_list
{
public:
	c_entry_list(long maximum_count);
	bool add(long a, short b, long c, short d);
	short find(long a);
	void swap(short index0, short index1);

private:
	long maximum_count;
	word count;
	short *entry_flags;
	long *item_indices;
	long *longs_c;
	short *cluster_mask_indices;
};

struct s_parent_render_object
{
	byte unknown00[0x14];
	long parent;
	byte unknown18[0x92];
	byte attached;
};

// Follows attachments up to the object to light. The alternate flag also marks it as a shadow caster.
// @retail 0x31c20
void visibility_object_lists_add_light_carrier(s_bit_vector_pool *data, bool alternate, long object_index)
{
	s_bit_vector_pool *const *reference = &data;
	long flags = alternate ? 0x3000 : 0x1000;
	if (object_index != NONE)
	{
		bool again;
		do
		{
			again = false;
			s_parent_render_object *object = (s_parent_render_object *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
			if (object->attached && object->parent != NONE)
			{
				object_index = object->parent;
				again = true;
			}
		} while (again);
		(*reference)->lists[2]->add(object_index, flags, 0, NONE);
	}
}

// Adds the clusters visible in the current view to the mask of clusters seen by any view this frame.
// @retail 0x3f3f0
void visible_clusters_mark_seen(void)
{
	s_visible_index_list *list = (s_visible_index_list *)g_visibility_camera_query.context;
	for (long i = 0; i < list->count; ++i)
	{
		long index = list->entries[i].index;
		(*(dword (*)[64])g_cluster_mask_storage.bits)[index >> 5] |= 1 << (index & 31);
	}
}

long g_first_person_geometry_count;
long g_first_person_light_count;

// Empties the lists of first-person geometry and of the lights that fall on it, for a new view.
// @retail 0x3fd70
void first_person_geometry_reset(void)
{
	long j = 0;
	g_first_person_geometry_count = j;
	for (long i = 0; i < 16; ++i)
		((s_index_cache *)&g_first_person_light_cache.records.blocks[1].index)[7].values[i] = NONE;
	for (; j < 8; ++j)
	{
		((s_index_cache *)&g_first_person_light_cache.records.blocks[1].index)[j].index = NONE;
		((s_index_cache *)&g_first_person_light_cache.records.blocks[1].index)[j].count = 0;
	}
	g_first_person_light_count = 0;
}

// Selects queue 0 for the view, 1 for lit geometry or 2 for shadow casters. NONE skips the entry.
// @retail 0x40de0
long render_queue_choose(long index, bool first, bool second)
{
	/* Both flags use stack addresses to match the original's code. */
	bool const *first_reference = &first;
	bool const *second_reference = &second;
	long result = NONE;
	if (!index)
		result = 0;
	else if (*first_reference)
		result = 1;
	else if (*second_reference)
		result = 2;
	return result;
}

struct s_predicted_resource;
struct s_predicted_resource_block
{
	long count;
	s_predicted_resource *resources;
};

struct s_cluster_resources
{
	byte unknown00[0x84];
	s_predicted_resource_block resources;
	long link_count;
	short *links;
	byte unknown94[0x1c];
};

struct s_cluster_link
{
	short a;
	short b;
	byte unknown04[0x20];
};

struct s_cluster_resource_map
{
	byte unknown00[0x58];
	dword *visibility;
	byte unknown5c[4];
	s_cluster_link *links;
	byte unknown64[0x38];
	long count;
	s_cluster_resources *clusters;
};

// Asks for the resources of a cluster and of every cluster that may be seen from it.
// @retail 0x3f450
void cluster_predict_visible_resources(long cluster_index)
{
	if (cluster_index != NONE)
	{
		s_cluster_resource_map *map = (s_cluster_resource_map *)g_loaded_level_section;
		dword const *visible = map->visibility + ((map->count + 31) >> 5) * (short)cluster_index;
		predicted_resources_request(&map->clusters[cluster_index].resources, 0);
		for (long i = 0; i < map->count; ++i)
		{
			if (visible[i >> 5] & (1 << (i & 31)))
				predicted_resources_request(&map->clusters[i].resources, 0);
		}
	}
}

// Requests resources for the given cluster and for unseen neighbors potentially visible from it.
// Each search starts at a seen cluster. After a request, the loop uses the new neighbor's links
// but keeps the running link index and compares endpoints with the starting cluster.
// @retail 0x3f500
void cluster_predict_adjacent_resources(long cluster_index)
{
	if (cluster_index != NONE)
	{
		s_cluster_resource_map *map = (s_cluster_resource_map *)g_loaded_level_section;
		dword const *visible = map->visibility + ((map->count + 31) >> 5) * (short)cluster_index;
		predicted_resources_request(&map->clusters[cluster_index].resources, 1);
		for (long i = 0; i < map->count; ++i)
		{
			if ((*(dword (*)[64])g_cluster_mask_storage.bits)[i >> 5] & (1 << (i & 31)))
			{
				s_cluster_resources *cluster = &map->clusters[i];
				for (long j = 0; j < cluster->link_count; ++j)
				{
					s_cluster_link *link = &map->links[cluster->links[j]];
					short adjacent = link->a == i ? link->b : link->a;
					if ((visible[adjacent >> 5] & (1 << (adjacent & 31))) &&
						!((*(dword (*)[64])g_cluster_mask_storage.bits)[adjacent >> 5] & (1 << (adjacent & 31))))
					{
						cluster = &map->clusters[adjacent];
						predicted_resources_request(&cluster->resources, 1);
					}
				}
			}
		}
	}
}

#include "geometry_cache.h"

// Selects baked lighting for a cluster, individual vertices or an object, or disables it.
// @retail 0x2d000
long visible_geometry_get_lightmap_kind(long object_index, long tag, long instance)
{
	long result = 3;
	byte *map;
    byte *definition;
    if (g_level_baked_lighting && g_level_baked_lighting->count > 0 &&
        (map = (byte *)g_loaded_level_section) != NULL &&
        (definition = (byte *)g_level_baked_lighting->bsp,
		*(long *)(definition + 0x1c) != NONE &&
		*(long *)(definition + 4) == *(long *)(map + 8)))
	{
		if (tag != NONE)
		{
			if (instance == 0x7ff)
				result = 2;
			else
			{
				byte *data = g_tag_instances[tag & 0xffff].bytes;
				byte *tags = *(byte **)(definition + 0x5c);
				if (*(long *)(data + 8) == *(long *)(tags + instance * 12 + 8))
				{
					byte *mappings = *(byte **)(definition + 0x64);
					long section = *(word *)(mappings + instance * 12 + 2);
					byte *sections = *(byte **)(definition + 0x44);
					byte *section_record = sections + section * 0x38;
					if (geometry_cache_block_acquire((s_geometry_block_info *)(section_record + 0xc), 3))
						result = 1;
				}
			}
		}
		else if (instance != 0x7ff)
		{
			byte *mappings = *(byte **)(definition + 0x54);
			long section = *(word *)(mappings + instance * 12 + 2);
			byte *sections = *(byte **)(definition + 0x44);
			byte *section_record = sections + section * 0x38;
			if (geometry_cache_block_acquire((s_geometry_block_info *)(section_record + 0xc), 3))
			{
				byte *instances = *(byte **)((byte *)g_loaded_level_section + 0x144);
				result = *(short *)(instances + instance * 0x58 + 0x56) != 0;
			}
		}
        else
            result = 0;
	}
	else if (tag != NONE && object_index != NONE)
	{
		byte *object = (byte *)object_try_get(object_index, NONE);
		if (object && (object[7] & 1))
			result = 2;
	}
	return result;
}

struct s_geometry_section
{
    byte unknown00[0x38];
    s_geometry_block_info block;
};

struct s_geometry_sections
{
    byte unknown00[0x1c];
    long count;
    byte unknown20[8];
    s_geometry_section *sections;
};

// Asks for the geometry of the chosen sections of a model and tells whether all of it is loaded.
// @retail 0x3e320
bool render_model_sections_are_loaded(long tag, byte const *indices)
{
    s_geometry_sections *data = (s_geometry_sections *)g_tag_instances[tag & 0xffff].bytes;
    bool result = true;
    for (long i = 0; i < data->count; ++i)
    {
        long index = indices[i];
        if (index != 255)
        {
            byte *section = (byte *)data->sections + index * sizeof(s_geometry_section);
            if (geometry_cache_block_acquire((s_geometry_block_info *)(section + 0x38), 3) == false)
                result = false;
        }
    }
    return result;
}

bool g_decal_color_pending;
byte g_decal_current_color[4];
long g_decal_current_bitmap_index, g_decal_current_bitmap_tag_index;
long g_decal_current_layer;

// Draws one layer of decals in a cluster. The view stamp limits each decal group to one draw per view.
// @retail 0x44040
void __stdcall decals_draw_cluster(long cluster_index, short mask)
{
    long handle = ((long *)g_decal_globals)[((short)g_decal_current_layer << 9) + (short)cluster_index];
    if (handle != NONE)
    {
        do
        {
            byte *entry = (byte *)g_decals->data + (handle & 0xffff) * 0x40;
            byte *group = (byte *)g_decals->data + (*(long *)(entry + 0x38) & 0xffff) * 0x40;
            if (*(short *)(group + 8) != (short)g_render_world_view_count)
            {
                byte *definition = g_tag_instances[*(long *)(entry + 0x2c) & 0xffff].bytes + 0x6c;
                *(short *)(group + 8) = (short)g_render_world_view_count;
                if (g_decal_current_bitmap_tag_index != *(long *)(definition + 0x20) || g_decal_current_bitmap_index != *(signed char *)(entry + 0x29))
                {
                    g_decal_current_bitmap_tag_index = *(long *)(definition + 0x20);
                    g_decal_current_bitmap_index = *(signed char *)(entry + 0x29);
                    texture_stage_bind_typed_bitmap(0, 0, g_decal_current_bitmap_tag_index, 1, (short)g_decal_current_bitmap_index, 0.0f);
                    texture_stages_apply();
                }
                if (*(dword *)g_decal_current_color != *(dword *)(entry + 0x24) || g_decal_color_pending)
                {
                    *(dword *)g_decal_current_color = *(dword *)(entry + 0x24);
                    g_decal_color_pending = false;
                    #pragma inline_depth(0)
                    D3DDevice_SetVertexData4ub(10, g_decal_current_color[2], g_decal_current_color[1], g_decal_current_color[0], g_decal_current_color[3]);
                    #pragma inline_depth()
                    D3DDevice_SetVertexDataColor(11, 0);
                }
                long block_index = *(long *)(entry + 4) & 0xffff;
                long vertex_count = *(short *)(entry + 0x2a) * 4;
                s_physical_block *block = (s_physical_block *)((s_page_cache_allocator *)g_decal_vertex_cache)->blocks->data + block_index;
                dword first_vertex = ((dword)block->offset << ((s_page_cache_allocator *)g_decal_vertex_cache)->page_shift) >> 4;
                D3DDevice_DrawVertices(D3DPT_QUADLIST, first_vertex, vertex_count);
            }
            handle = *(long *)(entry + 0x34);
        }
        while (handle != NONE);
    }
}

// Selects an integer shader input. Modes 0 and 1 both return the number of light color halvings.
// @retail 0x34060
long shader_external_index_get(long mode, dword flags)
{
    switch (mode)
    {
    case 0: return g_reset_storage.color_halvings;
    case 1: return g_reset_storage.color_halvings;
    case 2: return *(short *)(g_reset_storage.light_definition + 0x8a);
    case 3: return *(short *)(g_reset_storage.light_definition + 0x80);
    case 4: return g_reset_storage.secondary_color_mode;
    case 5: return g_reset_storage.material_switch;
    case 6:
        if (!(*g_reset_storage.light_definition & 2) && (bool)((g_render_view_storage.flags >> 1) & 1) && (flags & 0x2000))
            return 1;
        return 0;
    case 7: return !((*(dword *)g_reset_storage.light_definition >> 1) & 1);
    default: __assume(0);
    }
}

struct s_leaf_cluster
{
    short cluster;
    byte unknown02[6];
};

struct s_leaf_cluster_map
{
    byte unknown00[0x18];
    s_bsp3d *bsp;
    byte unknown1c[0x10];
    long leaf_count;
    s_leaf_cluster *leaves;
    byte unknown34[0x68];
    long cluster_count;
};

// Finds the leaf and cluster containing the point. A miss preserves the previous pair if both are valid.
// @retail 0x2b720
bool camera_find_cluster(point3f *point, long *cluster, long *leaf)
{
    long *const *cluster_reference = &cluster;
    s_leaf_cluster_map *map = (s_leaf_cluster_map *)g_loaded_level_section;
    bool result = false;
    long index = bsp3d_find_leaf(map->bsp, 0, point);
    if (index != NONE)
    {
        *leaf = index;
        **cluster_reference = map->leaves[index].cluster;
        result = true;
    }
    else if (*leaf < 0 || *leaf >= map->leaf_count || **cluster_reference < 0 || **cluster_reference >= map->cluster_count)
    {
        *leaf = NONE;
        **cluster_reference = NONE;
    }
    return result;
}

struct s_visibility_parent_header
{
    byte unknown00[3];
    byte object_type;
    byte unknown04[4];
    byte *object;
};

// Checks whether the root object belongs to the local player in first-person view.
// @retail 0x3e9c0
bool object_is_in_first_person_view(long object_index)
{
    bool result = false;
    if (object_index != NONE)
    {
        if (g_render_view_storage.view_context.local_user != NONE && !camera_get_view_type(g_render_view_storage.view_context.local_user))
        {
            long parent = object_get_root(object_index);
            s_visibility_parent_header *header = &((s_visibility_parent_header *)g_object_headers->data)[parent & 0xffff];
            if (!header->object_type)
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

// Flag 0x20 requires the attached object to be in first-person view. Flag 0x40 excludes that view.
// @retail 0x31520
bool light_allowed_in_view_mode(long index)
{
    bool result = false;
    if (index != NONE)
    {
        s_light_datum *entry = &((s_light_datum *)g_lights->data)[index & 0xffff];
        byte *tag = g_tag_instances[entry->tag_index & 0xffff].bytes;
        bool active = false;
        if (entry->marker_index != NONE)
            active = object_is_in_first_person_view(entry->owner_index);
        dword flags = *(dword *)tag;
        if ((!(flags & 0x20) || active) && (!(flags & 0x40) || !active))
            result = true;
    }
    return result;
}

// Mode 1 copies a value for each model region, using zero for missing entries.
// Other modes and objects without a variant get all zeros.
// @retail 0x4c0d0
void object_get_variant_region_values(long object_index, byte *output, long mode)
{
    s_object_common_datum *object = (s_object_common_datum *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
    byte *model = g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
    if ((signed char)((byte *)object)[0xb1] != -1 && mode == 1)
    {
        for (long i = 0; i < *(long *)(model + 0x70); ++i)
        {
            byte *variant = *(byte **)(model + 0x54) + (signed char)((byte *)object)[0xb1] * 0x38;
            signed char index = (signed char)variant[i + 4];
            if (index != -1)
                ((short *)(output + 0xc2))[i] = *(short *)(*(byte **)(variant + 0x18) + index * 20 + 0x10);
            else
                ((short *)(output + 0xc2))[i] = 0;
        }
    }
    else
        memset(output + 0xc2, 0, 0xa0);
}

#include "game_state_memory.h"

extern double g_render_time;
extern dword g_render_frame_number;
long g_render_world_view_count, g_render_layer_identifier;
long g_render_last_cluster_indices[4], g_render_last_leaf_indices[4];

// Resets frame counters and each view's last cluster and leaf.
// Initializes draw lists and object render states.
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
    g_weather_fade_record = (s_fade_record *)game_state_reserve_block(0, 0, 0x18);
}

extern real g_placement_unpack_xy_scale, g_placement_unpack_z_scale;

// Turns the packed whole-number position of a placed object into its place within an 8-unit cell.
// @retail 0x3f220
point3f *placement_unpack_position(dword a, dword b, dword c, point3f *out)
{
    dword const *reference = &c;
    point3f value;
    real x, y, z;
    x = (real)a * 8.0f;
    value.x = x * g_placement_unpack_xy_scale;
    y = (real)b * 8.0f;
    value.y = y * g_placement_unpack_xy_scale;
    z = (real)*reference * 8.0f;
    value.z = z * g_placement_unpack_z_scale;
    *out = value;
    return out;
}

// Starts a new geometry list for the view. Light and shadow passes preserve the view entries.
// @retail 0x2cb30
void visible_geometry_reset(void)
{
	if (!g_material_records_storage.positions.state->active)
	{
		s_visible_geometry_depth_group empty = {};
		g_material_records_storage.positions.previous = 0;
		g_material_records_storage.positions.current = 0;
		g_material_records_storage.positions.count = 0;
		g_material_records_storage.positions.entries[0] = empty;
		// The forward copy propagates the cleared first entry through the array.
		memcpy(g_material_records_storage.positions.entries + 1, g_material_records_storage.positions.entries, sizeof(g_material_records_storage.positions.entries) - sizeof(g_material_records_storage.positions.entries[0]));
		g_material_records_storage.positions.entry_count = 0;
	}
	else
		g_material_records_storage.positions.current = g_material_records_storage.positions.previous;
}

// Locates the section for a model, a cluster or an instance of level geometry.
// @retail 0x44940
void *visible_geometry_get_section_info(short index, bool instance)
{
	s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
	if (entry->tag != NONE)
	{
		byte *definition = g_tag_instances[entry->tag & 0xffff].bytes;
		byte *sections = *(byte **)(definition + 0x28);
		return sections + ((entry->flags >> 9) & 0x1ff) * 0x5c + 4;
	}
	byte *structure = (byte *)g_loaded_level_section;
	if (!instance)
		return *(byte **)(structure + 0xa0) + ((entry->flags >> 9) & 0x1ff) * 0xb0;
	byte *instances = *(byte **)(structure + 0x144);
	short definition_index = *(short *)(instances + ((entry->flags >> 18) & 0x7ff) * 0x58 + 0x34);
	return *(byte **)(structure + 0x13c) + definition_index * 0xc8;
}

__declspec(noinline) void *visible_geometry_get_section_data(short index, bool instance, bool load);

// Returns the mesh. When residency is required, requests a missing mesh and returns no mesh.
// @retail 0x449e0
void *visible_geometry_get_section_data(short index, bool instance, bool load)
{
	bool const *instance_reference = &instance;
	s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
	void *result = NULL;
	if (entry->tag != NONE)
	{
		byte *definition = g_tag_instances[entry->tag & 0xffff].bytes;
		byte *section = *(byte **)(definition + 0x28) + ((entry->flags >> 9) & 0x1ff) * 0x5c;
		if (!load || geometry_cache_block_acquire((s_geometry_block_info *)(section + 0x38), 3))
			result = *(void **)(section + 0x34);
	}
	else
	{
		byte *structure = (byte *)g_loaded_level_section;
		if (!*instance_reference)
		{
			byte *section = *(byte **)(structure + 0xa0) + ((entry->flags >> 9) & 0x1ff) * 0xb0;
			if (!load || geometry_cache_block_acquire((s_geometry_block_info *)(section + 0x28), 3))
				result = *(void **)(section + 0x50);
		}
		else
		{
			byte *instances = *(byte **)(structure + 0x144);
			short definition_index = *(short *)(instances + ((entry->flags >> 18) & 0x7ff) * 0x58 + 0x34);
			byte *section = *(byte **)(structure + 0x13c) + definition_index * 0xc8;
			if (!load || geometry_cache_block_acquire((s_geometry_block_info *)(section + 0x28), 3))
				result = *(void **)(section + 0x50);
		}
	}
	return result;
}

// Marks visible subparts. Only the first list can use pairs of indices to specify inclusive ranges.
// @retail 0x458d0
void visible_geometry_mark_subparts(short index, bool ranges, s_geometry_visibility_list const *first, s_geometry_visibility_list const *second)
{
	short const *index_reference = &index;
	byte *geometry = visible_entry_geometry(*index_reference);
	s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[*index_reference];
	dword *mask = *(dword **)(entry->draw_context + 4);
	if (first->count > 0 || second->count > 0)
		entry->render_flags |= 1;
	for (long i = 0; i < first->count; ++i)
	{
		if (!ranges)
		{
			dword bit = (word)first->indices[i];
			mask[bit >> 5] |= 1 << (bit & 31);
		}
		else
		{
			word end = (*(word **)(geometry + 0x34))[(short)first->indices[i + 1] + *(long *)(geometry + 8)];
			for (long j = (*(word **)(geometry + 0x34))[(short)first->indices[i] + *(long *)(geometry + 8)]; j <= end; ++j)
			{
				dword bit = (*(word **)(geometry + 0x34))[(short)j];
				mask[bit >> 5] |= 1 << (bit & 31);
			}
			++i;
		}
	}
	for (long i = 0; i < second->count; ++i)
	{
		dword bit = (word)second->indices[i];
		mask[bit >> 5] |= 1 << (bit & 31);
	}
}

PRIVATE __forceinline void mark_visible_part(byte *geometry, long index, dword *mask)
{
	s_geometry_part_range *part = (s_geometry_part_range *)(*(byte **)(geometry + 4) + index * 0x48);
	for (long bit = part->first_subpart; bit < part->first_subpart + part->subpart_count; ++bit)
		mask[bit >> 5] |= 1 << (bit & 31);
}

// Marks all subparts of each visible part. Only the first list can specify inclusive ranges.
// @retail 0x45a80
void visible_geometry_mark_parts(short index, bool ranges, s_geometry_visibility_list const *first, s_geometry_visibility_list const *second)
{
	short const *index_reference = &index;
	byte *geometry = visible_entry_geometry(*index_reference);
	s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[*index_reference];
	dword *mask = *(dword **)(entry->draw_context + 4);
	if (first->count > 0 || second->count > 0)
		entry->render_flags |= 1;
	for (long i = 0; i < first->count; ++i)
	{
		if (!ranges)
			mark_visible_part(geometry, (word)first->indices[i], mask);
		else
		{
			word end = (*(word **)(geometry + 0x34))[(short)first->indices[i + 1] + *(long *)geometry + 2 * *(long *)(geometry + 8)];
			for (long j = (*(word **)(geometry + 0x34))[(short)first->indices[i] + *(long *)geometry + 2 * *(long *)(geometry + 8)]; j <= end; ++j)
			{
				long part = (*(word **)(geometry + 0x34))[(short)j + 2 * *(long *)(geometry + 8)];
				mark_visible_part(geometry, part, mask);
			}
			++i;
		}
	}
	for (long i = 0; i < second->count; ++i)
		mark_visible_part(geometry, second->indices[i], mask);
}

struct s_planar_camera_source
{
	point3f origin;
	vector3f normal;
	vector3f horizontal;
	byte unknown24[0x40 - 0x24];
	real offset;
	real depth;
};
struct s_planar_camera;

// Builds the visible geometry list from the visible clusters, instanced pieces and objects.
// @retail 0x2cbc0
void __stdcall visible_geometry_collect(bool enabled)
{
	s_bit_vector_pool *current = (s_bit_vector_pool *)g_material_records_storage.positions.state;
	visible_geometry_reset();
	visibility_submit_clusters(current);
	visibility_submit_instances(current);
	visibility_submit_objects(current, enabled);
}

void visible_clusters_mark_seen(void);

// Includes the viewer's unit in the first-person camera query and records the clusters seen.
// Placed objects have a separate visibility test when enabled.
// @retail 0x2b990
void render_view_build_visibility(long local_player_index)
{
	byte const *tree = placement_table_get();
	long object_index;
	long player_index = player_get_index(local_player_index);
	if (player_index != NONE && !camera_get_view_type(local_player_index))
		object_index = PLAYER_DATUM_AT(player_index)->unit_index;
	else
		object_index = NONE;
	visibility_build_for_camera((s_planar_camera_source const *)&g_render_view_storage.camera, (byte const *)&g_render_view_storage.projection, object_index, g_render_view_storage.view_context.cluster);
	visible_clusters_mark_seen();
	if (g_render_placements_enabled)
		placement_octree_find_visible(tree, &g_render_view_storage.camera.position);
}

// Returns the model tag and node matrices. First-person models use at most 64 nodes.
// For other models the tag's node count replaces the count calculated from the object's storage.
// @retail 0x3d4f0
void object_get_render_model(bool uses_first_person_models, short cache_index, long *flags,
	long *source_object, long *tag, transform4x3f **transforms, dword *count, long object_index)
{
	short const *cache_reference = &cache_index;
	dword *const *count_reference = &count;
	if (uses_first_person_models)
	{
		s_render_model_cache_entry *entry = &g_target_cache_storage.models[*cache_reference];
		byte *definition = g_tag_instances[entry->tag & 0xffff].bytes;
		*tag = entry->tag;
		*transforms = entry->transforms;
		dword n = *(dword *)(definition + 0x48);
		if (n > 64) n = 64;
		**count_reference = n;
		*flags = entry->flags;
		*source_object = entry->object_index;
	}
	else
	{
		long offset = (object_index & 0xffff) * sizeof(s_render_object_header);
		s_object_common_datum *object = (s_object_common_datum *)(*(byte **)(offset + (dword)g_object_headers->data + 8));
		byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
		byte *model = g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
		long model_tag = *(long *)(model + 4);
		byte *geometry = g_tag_instances[model_tag & 0xffff].bytes;
		*tag = model_tag;
		object = (s_object_common_datum *)(*(byte **)(offset + (dword)g_object_headers->data + 8));
		**count_reference = (dword)(long)object->node_matrices_size / sizeof(transform4x3f);
		*transforms = (transform4x3f *)((byte *)object + object->node_matrices_offset);
		**count_reference = *(dword *)(geometry + 0x48);
		*flags = 0;
		*source_object = object_index;
	}
}

// With render flag 0x40, a part needs at least one marked subpart. Otherwise it is always visible.
// @retail 0x460d0
bool visible_geometry_part_is_visible(dword const *mask, short index, long part_index)
{
	// The entry index uses a stack address to match the original's code.
	short const *index_reference = &index;
	dword flags = g_material_records_storage.visible_geometry_entries[*index_reference].render_flags;
	s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[*index_reference];
	bool result = true;
	if (flags & 0x40)
	{
		byte *data;
		result = false;
		if (entry->tag != NONE)
		{
			byte *definition = g_tag_instances[entry->tag & 0xffff].bytes;
			byte *section = *(byte **)(definition + 0x28) + ((entry->flags >> 9) & 0x1ff) * 0x5c;
			data = *(byte **)(section + 0x34);
		}
		else
		{
			byte *structure = (byte *)g_loaded_level_section;
			if (!((byte)(flags >> 12) & 1))
			{
				byte *section = *(byte **)(structure + 0xa0) + ((entry->flags >> 9) & 0x1ff) * 0xb0;
				data = *(byte **)(section + 0x50);
			}
			else
			{
				byte *instances = *(byte **)(structure + 0x144);
				short definition_index = *(short *)(instances + ((entry->flags >> 18) & 0x7ff) * 0x58 + 0x34);
				data = (byte *)*(dword const *)(*(byte **)(structure + 0x13c) + definition_index * 0xc8 + 0x50);
			}
		}
		s_geometry_part_range *part = (s_geometry_part_range *)(*(byte **)(data + 4) + part_index * 0x48);
		long first = part->first_subpart;
		long count = part->subpart_count;
		for (long i = first; i < first + count && !result; ++i)
			result = (mask[i >> 5] & (1 << (i & 31))) != 0;
	}
	return result;
}

struct s_render_model_section_geometry_view
{
    byte unknown00[0x38];
    s_geometry_block_info block;
};

struct s_render_model_permutation_sections
{
    byte unknown00[4];
    short section_indices[6];
};

struct s_render_model_region_permutations
{
    byte unknown00[8];
    long variant_count;
    s_render_model_permutation_sections *variants;
};

struct s_render_model_regions_view
{
    byte unknown00[0x1c];
    long group_count;
    s_render_model_region_permutations *groups;
    long section_count;
    s_render_model_section_geometry_view *sections;
};

// Tries the previous permutation at the same detail level if a requested section is unavailable.
// If the previous section is also unavailable, the call fails. Without a previous permutation,
// the region is omitted instead.
// @retail 0x4c2b0
bool render_model_choose_loaded_sections(long tag, byte const *wanted, signed char *current, long level,
    bool request, signed char *sections, bool *fallback)
{
    s_render_model_regions_view *definition = (s_render_model_regions_view *)g_tag_instances[tag & 0xffff].bytes;
    *fallback = false;
    word available = 0;
    bool result = true;
    for (long i = 0; i < definition->group_count; ++i)
    {
        s_render_model_region_permutations *group = &definition->groups[i];
        long selection = wanted[i];
        if (selection != NONE && selection < group->variant_count)
        {
            s_render_model_section_geometry_view *section = &definition->sections[group->variants[selection].section_indices[level]];
            if (request)
            {
                if (geometry_cache_block_acquire(&section->block, 3)) available |= 1 << i;
            }
            else
            {
                if (geometry_cache_block_acquire(&section->block, 0)) available |= 1 << i;
            }
        }
    }
    for (long i = 0; i < definition->group_count; ++i)
    {
        s_render_model_region_permutations *group = &definition->groups[i];
        if (available & (1 << i))
        {
            sections[i] = (signed char)group->variants[(signed char)wanted[i]].section_indices[level];
            current[i] = wanted[i];
        }
        else if (wanted[i] != 0xff)
        {
            if (current[i] != -1)
            {
                s_render_model_permutation_sections *variant = &group->variants[current[i]];
                s_render_model_section_geometry_view *section = &definition->sections[variant->section_indices[level]];
                if (geometry_cache_block_acquire(&section->block, 0))
                {
                    sections[i] = (signed char)variant->section_indices[level];
                    *fallback = true;
                }
                else result = false;
            }
            else
            {
                *fallback = true;
                sections[i] = -1;
            }
        }
        else sections[i] = -1;
    }
    return result;
}

// Checks brightness and view restrictions before preparing the light's shape.
// A light with flag 0x400 can only draw in frame mode 2.
// @retail 0x31590
bool light_should_draw(long index, s_light_shape *shape)
{
    volatile bool enabled = false;
    bool result = false;
    bool *result_reference = &result;
    if (index != NONE && light_is_bright_enough(index))
    {
        s_light_datum *entry = &((s_light_datum *)g_lights->data)[index & 0xffff];
        byte *definition = g_tag_instances[entry->tag_index & 0xffff].bytes;
        bool visible;
        if (light_allowed_in_view_mode(index))
        {
            *result_reference = light_prepare_for_render(index, shape, true);
            visible = true;
            if ((*(dword *)definition & 0x400) && g_frame_storage.mode != 2)
                visible = false;
        }
        else
            visible = enabled;
        *result_reference &= visible;
        *result_reference &= true;
        *result_reference &= *(short *)((byte *)entry + 0x48) != NONE ||
            ((*(dword *)definition & 0x20) && (*(dword *)definition & 0x40000));
    }
    else
        return false;
    return *result_reference;
}

#include <math.h>
struct s_camera;

/* Each index selects a permutation for one model region. */
struct s_model_permutations
{
    signed char indices[16];

    long build_node_matrices(long model_index, byte lod, transform4x3f const *nodes, long *node_count, long extra_bytes);
};

#include "render_memory.h"
#include "object_render_cache.h"

/* Allocates space for the selected node matrices and any extra bytes requested by the caller.
   Returns the render memory handle or NONE. The calling convention matches the original's code. */
// @retail 0x3e380 standard
long s_model_permutations::build_node_matrices(long model_index, byte lod, transform4x3f const *nodes, long *node_count, long extra_bytes)
{
    long count = render_model_count_matrices(model_index, lod, (byte const *)indices);
    *node_count = count;
    long bytes = 0;
    if (count > 0)
        bytes = count * 48 + 0x44;
    long result = render_memory_allocate(bytes + extra_bytes);
    if (result != NONE)
    {
        s_render_model_matrix_set *out = NULL;
        if (render_memory_handle_valid(result))
            out = (s_render_model_matrix_set *)(g_render_memory_arena.workspace.data + (result & 0x0fffffff));
        render_model_build_matrix_set(NONE, model_index, nodes, (byte const *)indices, lod, false, out);
    }
    return result;
}

#include "render_view_records.h"

byte g_visible_geometry_force_unbounded, g_visible_geometry_force_empty_bounds;

struct s_visibility_sphere_query
{
    point3f center;
    real radius;
};

__declspec(noinline) void object_render_state_set_detail_level(long object_index, signed char value);

// Picks the object's sections at the wanted detail level, or at the last one shown while loading.
// @retail 0x4c190
bool object_choose_loaded_detail_level(long *count, long object_index, bool defaults, long tag,
    short *level, signed char fallback_level, signed char *sections, bool *fallback)
{
    byte *definition = g_tag_instances[tag & 0xffff].bytes;
    byte zero[16];
    byte const *wanted;
    signed char *current;
    if (!defaults)
    {
        s_object_common_datum *object = (s_object_common_datum *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        *count = object->region_permutations_size;
        byte const *object_wanted = (byte *)object + object->region_permutations_offset;
        *count = *count / 10;
        wanted = object_wanted;
        current = object_render_state_get_permutations(object_index);
    }
    else
    {
        memset(zero, 0, sizeof(zero));
        *count = *(long *)(definition + 0x1c);
        current = (signed char *)zero;
        wanted = zero;
    }
    bool result = render_model_choose_loaded_sections(tag, wanted, current, *level, true, sections, fallback);
    if (!result && fallback_level != -1)
    {
        result = render_model_choose_loaded_sections(tag, wanted, current, fallback_level, false, sections, fallback);
        if (result) *level = fallback_level;
    }
    else
        object_render_state_set_detail_level(object_index, (signed char)(byte)*level);
    if (!result)
        object_render_state_set_detail_level(object_index, -1);
    return result;
}

extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
extern D3DResource *g_decal_vertex_buffer;
struct s_render_reset_state;
struct s_shader_cache;
struct s_coefficient_layout;

/* A cache entry is valid for one frame and one of four views. */
union u_view_stamp
{
    struct
    {
        dword frame : 30;
        dword view : 2;
    };
    dword value;
};

struct s_object_batch_cache
{
    byte unknown00[8];
    long handle;
    u_view_stamp stamp;
    byte lighting[0x54];
};

struct s_object_render_batch
{
    long handles[4];
    byte unknown10[4];
    long counts[4];
    byte unknown24[4];
    byte totals[4];
    byte unknown2c[4];
    long objects[4];
    byte unknown40[4];
    s_object_batch_cache *caches[4];
    byte unknown54[4];
    long tags[4];
    byte unknown68[4];
    byte per_object[4];
    byte unknown70;
    signed char sections[4][16];
    byte unknownb1[0x162 - 0xb1];
    short count;
    short level;
    short type;
    bool uses_first_person_models;
    byte unknown169[3];
    dword flags;
};

CHECK_LAYOUT(offsetof(s_object_render_batch, sections) == 0x71 &&
    offsetof(s_object_render_batch, count) == 0x162 &&
    offsetof(s_object_render_batch, uses_first_person_models) == 0x168 &&
    offsetof(s_object_render_batch, flags) == 0x16c);

/* Returns NULL if the object has no cache record. */
PRIVATE inline s_object_batch_cache *batch_cache_get(long object_index)
{
    s_object_batch_cache *cache = NULL;
    long cache_index = object_cached_state_acquire(object_index);
    if (cache_index != NONE)
        cache = (s_object_batch_cache *)(cache_record_get(cache_index) + 0x44);
    return cache;
}

PRIVATE inline u_view_stamp view_stamp_get()
{
    u_view_stamp stamp;
    stamp.frame = g_render_frame_number;
    stamp.view = g_render_cache_view_index;
    return stamp;
}

/* Only a local user with a valid control index supplies a control entry. */
PRIVATE inline s_player_control_view *active_view_entry_get()
{
    if (g_render_view_storage.view_context.local_user != NONE)
    {
        s_player_control_view *entry = &g_player_control_globals->entries[g_render_view_storage.view_context.local_user];
        if (entry->index != NONE) return entry;
    }
    return NULL;
}

struct s_object_render_request;
/* Builds one batch slot per model. Cached matrices can be reused only for the same frame,
   view and detail level, with no fallback to other sections. */
// @retail 0x4b5d0
void object_render_batch_prepare(bool force, long override, long object_index, real distance, real priority,
    s_object_render_request *record, point3f const *center, bool project_nodes)
{
    s_object_render_batch *batch = (s_object_render_batch *)record;
    transform4x3f projected[255];
    long failed = 0;
    signed char initial_level = -1;
    long entries = object_render_batch_setup((byte *)batch, object_index, distance, override,
        &batch->uses_first_person_models, force, &initial_level);
    batch->level = initial_level;
    if (batch->uses_first_person_models && active_view_entry_get())
        entries = 0;
    batch->count = 0;
    short type = NONE;
    s_render_object_header *header = &((s_render_object_header *)g_object_headers->data)[object_index & 0xffff];
    if (header->identity_and_flags[3] == 6) type = *(short *)((byte *)header->object + 0x134);
    batch->type = type;
    for (long index = 0; index < entries; ++index)
    {
        long slot = index - failed;
        long flags;
        transform4x3f *nodes;
        dword node_count;
        bool success = true;
        object_get_render_model(batch->uses_first_person_models, (short)index, &flags, &batch->objects[slot],
            &batch->tags[slot], &nodes, &node_count, object_index);
        signed char previous = cached_level_get(batch->objects[slot]);
        object_render_state_get_permutations(batch->objects[slot]);
        s_object_batch_cache *cache = batch_cache_get(batch->objects[slot]);
        batch->caches[slot] = cache;
        batch->per_object[slot] = (byte)(flags & 1);
        bool reuse = previous != -1 && batch->caches[slot] && batch->caches[slot]->handle != NONE &&
            batch->caches[slot]->stamp.value == view_stamp_get().value;
        if (reuse)
            batch->level = previous;
        bool fallback;
        signed char *sections = batch->sections[slot];
        bool built = object_choose_loaded_detail_level(&batch->counts[slot], object_index, batch->uses_first_person_models, batch->tags[slot],
            &batch->level, previous, sections, &fallback);
        reuse &= !fallback;
        bool level_changed = batch->level != initial_level;
        if (reuse && level_changed) reuse = false;
        if ((index > 0 && batch->level != initial_level) || !built)
        {
            ++failed;
            continue;
        }
        long total = render_model_count_matrices(batch->tags[slot], batch->level, (byte const *)sections);
        batch->totals[slot] = (byte)total;
        batch->handles[slot] = NONE;
        if (!reuse || batch->uses_first_person_models)
        {
            long bytes = 0;
            if (total > 0)
                bytes = total * 48 + 0x44;
            batch->handles[slot] = render_memory_allocate(bytes);
            if (batch->handles[slot] != NONE)
            {
                if (batch->caches[slot] && !batch->uses_first_person_models && !fallback && !level_changed)
                {
                    batch->caches[slot]->stamp.value = (g_render_frame_number & 0x3fffffff) | ((dword)g_render_cache_view_index << 30);
                    batch->caches[slot]->handle = batch->handles[slot];
                }
                if (project_nodes)
                {
                    sky_object_transform_nodes(object_index, node_count, nodes, projected);
                    nodes = projected;
                }
                s_render_model_matrix_set *result = NULL;
                if (render_memory_handle_valid(batch->handles[slot]))
                    result = (s_render_model_matrix_set *)(g_render_memory_arena.workspace.data + (batch->handles[slot] & 0x0fffffff));
                render_model_build_matrix_set(object_index, batch->tags[slot], nodes, (byte const *)sections,
                    batch->level, batch->uses_first_person_models, result);
            }
            else
                success = false;
        }
        if (!reuse && success)
        {
            if (batch->flags & 0x40)
            {
                byte *definition = g_tag_instances[batch->tags[slot] & 0xffff].bytes;
                s_coefficient_layout const *layout = *(s_coefficient_layout **)(definition + 0x78);
                s_render_model_matrix_set const *vertices = NULL;
                if (render_memory_handle_valid(batch->handles[slot]))
                    vertices = (s_render_model_matrix_set const *)(g_render_memory_arena.workspace.data + (batch->handles[slot] & 0x0fffffff));
                success = light_transfer_light_object(layout, batch->level, batch->objects[slot],
                    vertices, batch->counts[slot], (byte const *)sections, batch->tags[slot], center);
            }
            object_render_state_update_colors(batch->objects[slot], false);
            if (batch->caches[slot])
                memcpy(batch->caches[slot]->lighting, object_lighting_for_drawing(batch->objects[slot], priority), 0x54);
        }
        else if (reuse && success && !batch->uses_first_person_models && g_render_cache_view_index != NONE)
            batch->handles[slot] = batch->caches[slot]->handle;
        if (success)
        {
            ++batch->count;
            s_object_common_datum *object = (s_object_common_datum *)((s_render_object_header *)g_object_headers->data)[batch->objects[slot] & 0xffff].object;
            if (object->lighting_cache_index != NONE)
            {
                byte *cache = cache_record_get(object->lighting_cache_index);
                if (*(long *)(cache + 4) == batch->objects[slot]) *(dword *)(cache + 0xc) = g_render_frame_number;
            }
        }
        else ++failed;
    }
}
bool pixel_shader_apply(D3DPIXELSHADERDEF const *program);

struct s_masked_list;
typedef void (__stdcall *masked_list_proc)(long value, short mask);

void masked_list_iterate(s_masked_list const *list, long mask, masked_list_proc proc);

// Draws the decals of one layer in all visible clusters.
// @retail 0x2c370
void decals_draw_layer(long mode)
{
    decal_layer_set_render_state(mode);
    masked_list_iterate(g_visibility_camera_query.legacy_lists.visible, 0xffff, decals_draw_cluster);
    g_render_state_cache[_render_state_solid_offset_enabled] = 0;
    D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
}

s_target_cache_storage g_target_cache_storage;

s_material_records_storage g_material_records_storage;
