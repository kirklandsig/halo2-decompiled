// @flags /O2 /Gr
#include "cluster_mask_storage.h"
#include "placement_table.h"
#include "render_state_cache.h"
#include "material_records_storage.h"
#include "target_cache_storage.h"
#include "shader_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
/* RENDER_VISIBILITY_LISTS.CPP: visibility lists, resource prediction and index caches */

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

void *g_placement_visible_node_count;

__declspec(noinline) void decal_vertex_cache_new_frame(void);

// Starts a new frame in the decal vertex cache, so that blocks used from now on count as recent.
// @retail 0x43990
void decal_vertex_cache_new_frame(void)
{
	physical_memory_new_frame((s_physical_object *)g_decal_vertex_cache);
}

extern D3DResource *g_decal_vertex_buffer;

// Returns the vertex memory of a decal cache block, marked as just used, for writing.
// @retail 0x439d0
void *decal_vertex_cache_get_vertices(long index)
{
    s_physical_object *manager = (s_physical_object *)g_decal_vertex_cache;
    s_physical_block *block = &((s_physical_block *)((s_physical_object *)g_decal_vertex_cache)->blocks->data)[index & 0xffff];
    D3DResource *resource = g_decal_vertex_buffer;
    long offset = block->offset << manager->page_shift;
    block->time = manager->time;
    D3DDevice_FlushVertexCache();
    return (void *)((resource->Data | 0x80000000) + offset);
}

void vertex_compression_set_constants(real const *bounds, long flags);
bool geometry_part_skips_lightmap(long type);

// Gives the vertex shader the bounds that unpack the compressed vertices of the entry's model, if it has one.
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

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
extern byte g_cutscene_object_shadows_enabled;

__declspec(noinline)
// Tells whether object shadows are drawn: always, but by a script setting while a scripted scene runs.
// @retail 0x335c0
byte object_shadows_are_enabled(void)
{
	if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5])
		return g_cutscene_object_shadows_enabled;
	return true;
}

// Returns the allocator the physics library takes its memory from.
// @retail 0x46220
c_allocator *havok_get_memory_allocator(void)
{
	return g_havok_memory_allocator;
}


// Returns how many models draw the object: its first-person models, or one if its model tag has geometry.
// @retail 0x3d3e0
short object_get_render_model_count(long object_index, bool cached)
{
	if (cached)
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

// Empties the list of visible tree nodes of placed objects when a new level part becomes active.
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
	short *shorts_b;
	long *longs_a;
	long *longs_c;
	short *shorts_d;
};




struct s_parent_render_object
{
	byte unknown00[0x14];
	long parent;
	byte unknown18[0x92];
	byte attached;
};

// Adds the object that carries the light to the light's object list, as lit and maybe as shadow casting.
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

// Returns the render queue to use: 0 for the view, 1 for lit and 2 for shadow-casting geometry, or -1.
// @retail 0x40de0
long render_queue_choose(long index, bool first, bool second)
{
	/* Retail receives both boolean arguments on the stack. */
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

bool predicted_resources_request(s_predicted_resource_block const *block, short mode);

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

// Asks for the geometry of a cluster and of the unseen clusters that adjoin the ones seen this frame.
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

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

// Tells how the geometry gets its baked light: as a cluster, per vertex, as a moving object, or not at all.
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

struct s_decal_globals;
extern s_decal_globals *g_decal_globals;
extern long g_render_world_view_count;
bool g_decal_color_pending;
byte g_decal_current_color[4];
long g_decal_current_bitmap_index, g_decal_current_bitmap_tag_index;
long g_decal_current_layer;
void texture_stage_bind_typed_bitmap(short stage, long fallback, long tag, short fallback_index, short index, real priority);
void texture_stages_apply(void);

// Draws the decals of one layer that lie in a cluster, each only once per view.
// @retail 0x44040
void __stdcall decals_draw_cluster(long cell, short mask)
{
    long handle = ((long *)g_decal_globals)[((short)g_decal_current_layer << 9) + (short)cell];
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
                s_physical_block *block = (s_physical_block *)((s_physical_object *)g_decal_vertex_cache)->blocks->data + block_index;
                dword first_vertex = ((dword)block->offset << ((s_physical_object *)g_decal_vertex_cache)->page_shift) >> 4;
                D3DDevice_DrawVertices(D3DPT_QUADLIST, first_vertex, vertex_count);
            }
            handle = *(long *)(entry + 0x34);
        }
        while (handle != NONE);
    }
}


// Returns a whole-number shader input by its number: the light's kind, its settings, or a yes or no.
// @retail 0x34060
long shader_external_index_get(long mode, dword flags)
{
    switch (mode)
    {
    case 0: return g_reset_storage.color_halvings;
    case 1: return g_reset_storage.color_halvings;
    case 2: return *(short *)(g_reset_storage.shader + 0x8a);
    case 3: return *(short *)(g_reset_storage.shader + 0x80);
    case 4: return g_reset_storage.secondary_color_mode;
    case 5: return g_reset_storage.material_switch;
    case 6:
        if (!(*g_reset_storage.shader & 2) && (bool)((g_render_view_storage.flags >> 1) & 1) && (flags & 0x2000))
            return 1;
        return 0;
    case 7: return !((*(dword *)g_reset_storage.shader >> 1) & 1);
    default: __assume(0);
    }
}

struct s_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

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

// Finds the leaf and cluster that hold a point; outside the level the last valid ones are kept.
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

long object_get_root(long object_index);
long camera_get_view_type(long index);
long player_get_index(long local_player_index);

struct s_inactive_object_header
{
    byte unknown00[3];
    byte inactive;
    byte unknown04[4];
    byte *object;
};

// Tells whether the object is carried by the player through whose eyes the current view is drawn.
// @retail 0x3e9c0
bool object_is_in_first_person_view(long object_index)
{
    bool result = false;
    if (object_index != NONE)
    {
        if (g_render_view_storage.view_context.local_user != NONE && !camera_get_view_type(g_render_view_storage.view_context.local_user))
        {
            long parent = object_get_root(object_index);
            s_inactive_object_header *header = &((s_inactive_object_header *)g_object_headers->data)[parent & 0xffff];
            if (!header->inactive)
            {
                byte *object = header->object;
                if (player_get_index(g_render_view_storage.view_context.local_user) == *(long *)(object + 0x13c))
                    result = true;
            }
        }
    }
    return result;
}

extern s_record_pool *g_lights;

struct s_render_entry_110
{
    long unknown00;
    long tag;
    byte unknown08[0x4c - 8];
    long object;
    long unknown50;
    short index;
    byte unknown56[0x110 - 0x56];
};

// Tells whether the light may show, by its settings to hide in first person or outside of it.
// @retail 0x31520
bool light_allowed_in_view_mode(long index)
{
    bool result = false;
    if (index != NONE)
    {
        s_render_entry_110 *entry = &((s_render_entry_110 *)g_lights->data)[index & 0xffff];
        byte *tag = g_tag_instances[entry->tag & 0xffff].bytes;
        bool active = false;
        if (entry->index != NONE)
            active = object_is_in_first_person_view(entry->object);
        dword flags = *(dword *)tag;
        if ((!(flags & 0x20) || active) && (!(flags & 0x40) || !active))
            result = true;
    }
    return result;
}

// Fills in one value for each region from the object's model variant, or zeros without a variant.
// @retail 0x4c0d0
void object_get_variant_region_values(long object_index, byte *output, long mode)
{
    byte *object = (byte *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
    byte *model = g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
    if ((signed char)object[0xb1] != -1 && mode == 1)
    {
        for (long i = 0; i < *(long *)(model + 0x70); ++i)
        {
            byte *variant = *(byte **)(model + 0x54) + (signed char)object[0xb1] * 0x38;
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
void object_render_state_pool_create(void);
extern dword g_render_frame_number;
long g_render_world_view_count, g_render_layer_identifier;
long g_render_last_cluster_indices[4], g_render_last_leaf_indices[4];
struct s_fade_record;
extern s_fade_record *g_weather_fade_record;
void render_queues_initialize(void);
void shader_inputs_build_change_masks(void);

// Sets up the renderer: frame counters, last known view positions, draw lists and object render states.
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





// Empties the visible geometry list, or for a light or shadow goes back to the end of the view's own part.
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
		// Retail's forward copy propagates the cleared first entry through the array.
		memcpy(g_material_records_storage.positions.entries + 1, g_material_records_storage.positions.entries, sizeof(g_material_records_storage.positions.entries) - sizeof(g_material_records_storage.positions.entries[0]));
		g_material_records_storage.positions.entry_count = 0;
	}
	else
		g_material_records_storage.positions.current = g_material_records_storage.positions.previous;
}



// Returns the section record of an entry: of its model, of a cluster or of an instanced piece.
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

// Returns the mesh of an entry; when asked, only if it is loaded, and requests it otherwise.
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


struct s_render_part_context;
bool visible_part_get_sort_info(short index, byte *out, short part, short transform_index);
void render_queue_add_visible_part(long index, long part_index, long group, byte weight,
    s_render_part_context const *context, long material_override, bool force,
    dword and_mask, dword or_mask);

// Marks the subparts found by the visibility queries as visible in the entry's mask.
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
	byte *part = *(byte **)(geometry + 4) + index * 0x48;
	for (long bit = *(short *)(part + 0xa); bit < *(short *)(part + 0xa) + *(short *)(part + 0xc); ++bit)
		mask[bit >> 5] |= 1 << (bit & 31);
}

// Marks all subparts of the parts found by the visibility queries as visible in the entry's mask.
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




void first_person_models_request_resources(void);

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
struct s_timed_effect_globals;
void planar_camera_from_view(s_planar_camera_source const *source, s_planar_camera *state, byte const *view);
s_timed_effect_globals *timed_effect_update(s_timed_effect_globals *result);
s_bit_vector_pool *visibility_query_run(long mode, long extra, byte const *camera, long pass,
	byte const *plane, real distance, void *filter, bool enabled, real offset, long identifier);
void visibility_submit_clusters(s_bit_vector_pool const *data);
void __stdcall visibility_submit_instances(s_bit_vector_pool *data);
void visibility_submit_objects(s_bit_vector_pool *data, bool enabled);
void visible_entries_mark_parts(void);
void visible_geometry_reset(void);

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

void visibility_build_for_camera(s_planar_camera_source const *source, byte const *view, long object_index, long identifier);

extern byte g_render_placements_enabled;
void __stdcall placement_octree_find_visible(byte const *tree, point3f const *center);
long camera_get_view_type(long index);
void visible_clusters_mark_seen(void);

// Finds everything visible in the current view, including the viewer's unit and the placed objects.
// @retail 0x2b990
void render_view_build_visibility(long local_player_index)
{
	byte const *tree = placement_table_get();
	long object_index;
	long player_index = player_get_index(local_player_index);
	if (player_index != NONE && !camera_get_view_type(local_player_index))
		object_index = *(long *)((byte *)g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c);
	else
		object_index = NONE;
	visibility_build_for_camera((s_planar_camera_source const *)&g_render_view_storage.camera, (byte const *)&g_render_view_storage.projection, object_index, g_render_view_storage.view_context.cluster);
	visible_clusters_mark_seen();
	if (g_render_placements_enabled)
		placement_octree_find_visible(tree, &g_render_view_storage.camera.position);
}

// Gives the tag, node matrices and node count of one model of the object, in first person or outside of it.
// @retail 0x3d4f0
void object_get_render_model(bool cached, short cache_index, long *flags,
	long *source_object, long *tag, transform4x3f **transforms, dword *count, long object_index)
{
	short const *cache_reference = &cache_index;
	dword *const *count_reference = &count;
	if (cached)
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
		byte *object = *(byte **)(offset + (dword)g_object_headers->data + 8);
		byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
		byte *model = g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
		long model_tag = *(long *)(model + 4);
		byte *geometry = g_tag_instances[model_tag & 0xffff].bytes;
		*tag = model_tag;
		object = *(byte **)(offset + (dword)g_object_headers->data + 8);
		**count_reference = (dword)(long)*(short *)(object + 0x114) / sizeof(transform4x3f);
		*transforms = (transform4x3f *)(object + *(short *)(object + 0x116));
		**count_reference = *(dword *)(geometry + 0x48);
		*flags = 0;
		*source_object = object_index;
	}
}

// Tells whether any subpart of the part is marked visible; true for entries without a mask.
// @retail 0x460d0
bool visible_geometry_part_is_visible(dword const *mask, short index, long part_index)
{
	// The render-entry index is passed on the stack in retail.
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
		byte *part = *(byte **)(data + 4) + part_index * 0x48;
		long first = *(short *)(part + 0xa);
		long count = *(short *)(part + 0xc);
		for (long i = first; i < first + count && !result; ++i)
			result = (mask[i >> 5] & (1 << (i & 31))) != 0;
	}
	return result;
}

/* the render model sections, groups and variants, as read here */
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

// Picks a section for each region at a detail level: the wanted one if loaded, else the one shown last.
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

struct s_light_shape_ab;
bool light_is_bright_enough(long index);
bool light_prepare_for_render(long light_index, s_light_shape_ab *shape, bool respect_engine);

// Tells whether the light must be drawn in the current view, and gives its shape.
// @retail 0x31590
bool light_should_draw(long index, s_light_shape_ab *shape)
{
    volatile bool enabled = false;
    bool result = false;
    bool *result_reference = &result;
    if (index != NONE && light_is_bright_enough(index))
    {
        s_render_entry_110 *entry = &((s_render_entry_110 *)g_lights->data)[index & 0xffff];
        byte *definition = g_tag_instances[entry->tag & 0xffff].bytes;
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
struct s_tag_data;
real arccosine_clamped(real cosine);
real tag_function_evaluate(s_tag_data const *function, real input, real range);
bool render_project_displacement(vector3f const *d, point3f const *a, s_camera const *camera,
    point2f const *scale, bool perspective, bool negate, point2f *out);

void beam_get_facing_stretch(byte const *definition, byte const *state, bool facing, real time, real cosine, real *strength, real *horizontal, real *vertical, real *out);


/* the permutation of each of a model's regions, as render_model_get_shown_sections chooses them */
struct s_model_permutations
{
    signed char indices[16];

    long build_node_matrices(long model_index, byte lod, transform4x3f const *nodes, long *node_count, long extra_bytes);
};

struct s_render_model_matrix_set;
long render_model_count_matrices(long model_index, long lod, byte const *permutations);
void render_model_build_matrix_set(long object_index, long model_index, transform4x3f const *nodes,
    byte const *permutations, long lod, bool alternate, s_render_model_matrix_set *result);

#include "render_memory.h"
#include "object_render_cache.h"

/* "standard": retail's build_node_matrices is a plain thiscall: this in ecx, five stack arguments, `ret 0x14`.
   1. The body matches byte for byte only with this convention; without the marker LTCG moves this to
      eax (`mov ebx, eax`, one difference).
   2. Retail holds no reference to its address (the address appears as a dword in no section). Its only
      caller, render_model_draw_with_nodes, is LTCG code that pushes the five arguments and loads this into ecx.
   3. Tried without the marker, all still eax: the pointer as a parameter in each of the six positions,
      with the default convention, __stdcall and __cdecl; parameters read through their addresses; a
      result, count, bytes or output local declared first; the callee's parameters reordered; other
      parameter types; other flag sets (/Ob1, /Oy-, without /Gr). The pointer leaves eax only when
      another parameter takes eax, which changes `ret 0x14`. */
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

struct s_bit_vector_pool;
dword *visibility_allocate_bit_vector(long bit_count, s_bit_vector_pool *data);
long real_floored_to_long(real value);
void render_sphere_get_screen_bounds(point3f const *point, s_view const *view, s_camera const *camera, real radius, box2f *bounds);
byte g_visible_geometry_force_unbounded, g_visible_geometry_force_empty_bounds;


void __stdcall visible_entry_mark_parts_in_frustums(short entry_index, short section_index);


transform4x3f *object_nodes_get(long object_index, long *node_count);
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
struct s_visibility_sphere_query
{
    point3f center;
    real radius;
};
void __cdecl havok_tree_collect_in_sphere(void *data, s_visibility_sphere_query const *query,
    s_visibility_query_list *second, s_visibility_query_list *first);

signed char *object_render_state_get_permutations(long object_index);
__declspec(noinline) void object_render_state_set_detail_level(long object_index, signed char value);

extern long g_render_object_detail_level_limit;
extern byte *g_render_globals_definition;
bool object_or_parent_hidden(long object_index);
bool __stdcall object_find_named_value(long object_index, long name, real *value);

long object_choose_detail_level(long object_index, real distance, real const *definition, real *fraction);

short object_render_batch_setup(byte *output, long object_index, real distance, long override,
    bool *cached, bool force, signed char *level);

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
        byte *object = (byte *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        *count = *(short *)(object + 0x118);
        byte const *object_wanted = object + *(short *)(object + 0x11a);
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

extern byte g_render_shader_state_dirty;
extern long g_render_main_target_index;
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
extern D3DResource *g_decal_vertex_buffer;
struct s_render_reset_state;
struct s_shader_cache;
struct s_coefficient_layout;
struct s_lighting_record;
bool __stdcall light_transfer_light_object(s_coefficient_layout const *layout, long order, long object_index,
    s_render_model_matrix_set const *vertices, long count, byte const *indices, long tag, point3f const *center);
bool sky_object_transform_nodes(long object_index, long count, transform4x3f const *matrices, transform4x3f *out);
void object_render_state_update_colors(long object_index, bool force);
s_lighting_record *object_lighting_for_drawing(long object_index, real priority);

/* the frame and view a cache record was last built for */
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
    bool cached;
    byte unknown169[3];
    dword flags;
};

typedef char batch_layout_check[
    offsetof(s_object_render_batch, sections) == 0x71 &&
    offsetof(s_object_render_batch, count) == 0x162 &&
    offsetof(s_object_render_batch, cached) == 0x168 &&
    offsetof(s_object_render_batch, flags) == 0x16c ? 1 : -1];

/* an object's cached batch, NULL without a cache record */
PRIVATE inline s_object_batch_cache *batch_cache_get(long object_index)
{
    s_object_batch_cache *cache = NULL;
    long cache_index = object_cached_state_acquire(object_index);
    if (cache_index != NONE)
        cache = (s_object_batch_cache *)(cache_record_get(cache_index) + 0x44);
    return cache;
}

/* the stamp of the current frame and view */
PRIVATE inline u_view_stamp view_stamp_get()
{
    u_view_stamp stamp;
    stamp.frame = g_render_frame_number;
    stamp.view = g_render_cache_view_index;
    return stamp;
}

/* the active view's control entry when it has an index, else NULL */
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
/* prepares an object's render batch: a column per drawn part, each part's vertices built again or
   reused from its cache record while the record's frame and view stamp still hold */
// @retail 0x4b5d0
void object_render_batch_prepare(bool force, long override, long object_index, real distance, real priority,
    s_object_render_request *record, point3f const *center, bool project_nodes)
{
    s_object_render_batch *batch = (s_object_render_batch *)record;
    transform4x3f projected[255];
    long failed = 0;
    signed char initial_level = -1;
    long entries = object_render_batch_setup((byte *)batch, object_index, distance, override,
        &batch->cached, force, &initial_level);
    batch->level = initial_level;
    if (batch->cached && active_view_entry_get())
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
        object_get_render_model(batch->cached, (short)index, &flags, &batch->objects[slot],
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
        bool built = object_choose_loaded_detail_level(&batch->counts[slot], object_index, batch->cached, batch->tags[slot],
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
        if (!reuse || batch->cached)
        {
            long bytes = 0;
            if (total > 0)
                bytes = total * 48 + 0x44;
            batch->handles[slot] = render_memory_allocate(bytes);
            if (batch->handles[slot] != NONE)
            {
                if (batch->caches[slot] && !batch->cached && !fallback && !level_changed)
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
                    batch->level, batch->cached, result);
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
        else if (reuse && success && !batch->cached && g_render_cache_view_index != NONE)
            batch->handles[slot] = batch->caches[slot]->handle;
        if (success)
        {
            ++batch->count;
            byte *object = (byte *)((s_render_object_header *)g_object_headers->data)[batch->objects[slot] & 0xffff].object;
            if (*(long *)(object + 0xcc) != NONE)
            {
                byte *cache = cache_record_get(*(long *)(object + 0xcc));
                if (*(long *)(cache + 4) == batch->objects[slot]) *(dword *)(cache + 0xc) = g_render_frame_number;
            }
        }
        else ++failed;
    }
}
struct s_bitmap_element;
void shader_state_reset(s_render_reset_state *state);
s_bitmap_element *bitmap_tag_get_bitmap(long tag, short bitmap);
bool texture_stage_bind_bitmap(short stage, s_bitmap_element *bitmap, real priority);
void surface_select_with_viewport(short target, short element, bool depth);
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);
bool pixel_shader_apply(D3DPIXELSHADERDEF const *program);
dword vertex_shader_select_global(long index);
void vertex_stream_add(s_shader_cache *state, long a, long b, long c, byte const *descriptor);
void __stdcall vertex_shader_apply(void *state);

void __stdcall decal_layer_set_render_state(long mode);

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
