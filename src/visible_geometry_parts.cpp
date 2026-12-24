// @flags /O2 /arch:SSE /Gr
/* Marks which parts of the entries in the visible geometry list can be seen, or reached by a light, and puts
   these parts in the render queues. */

#include "cluster_mask_storage.h"
#include "material_records_storage.h"
#include "target_cache_storage.h"
#include "shader_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "visibility_storage.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "globals.h"
#include "visible_geometry_frustums.h"
#include "index_cache_storage.h"
#include "physical_memory.h"
#include <string.h>
#include <xtl.h>
#include "render_view_records.h"

struct s_word_bit_iterator
{
	short count;
	short index;
	dword remaining;
	dword const *words;
};

struct s_render_part_context;
bool visible_part_get_sort_info(short index, byte *out, short part, short transform_index);
void render_queue_add_visible_part(long index, long part_index, long group, byte weight,
    s_render_part_context const *context, long material_override, bool force,
    dword and_mask, dword or_mask);

template<long N> struct s_visibility_query_storage
{
    s_visibility_query_list list;
    dword indices[N];
};

transform4x3f *object_nodes_get(long object_index, long *node_count);
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
struct s_visibility_sphere_query
{
    point3f center;
    real radius;
};
void __cdecl havok_tree_collect_in_sphere(void *data, s_visibility_sphere_query const *query,
    s_visibility_query_list *second, s_visibility_query_list *first);

bool word_bit_iterator_next(s_word_bit_iterator *iterator, long *out);
void __stdcall visible_entry_mark_parts_in_frustums(short entry_index, short section_index);
void visible_geometry_mark_subparts(short index, bool ranges, s_geometry_visibility_list const *first, s_geometry_visibility_list const *second);
void visible_entry_mark_parts_in_sphere(short entry_index, point3f const *center, real radius);

// Marks the visible parts of each entry that asks for it (flag 0x40 without flag 1): of the view's entries,
// or of those that a light or shadow added after them. A query that went by its sphere tests the parts
// against the sphere, which is moved into the space of an instance first; its radius is not scaled with it.
// Other queries use the view volumes of the entry's cluster, or for an instance (flag 8) those of each
// cluster in its mask.
// @retail 0x44720
void visible_entries_mark_parts(void)
{
    s_visible_geometry_pass *state = g_material_records_storage.positions.state;
    long end = g_material_records_storage.positions.previous;
    if (state->active) end = g_material_records_storage.positions.current;
    end = (word)end;
    word index = (word)(state->active ? g_material_records_storage.positions.previous : 0);
    while (index < end)
    {
        dword entry_flags = g_material_records_storage.visible_geometry_entries[(short)index].render_flags;
        if (!(entry_flags & 1) && (entry_flags & 0x40))
        {
            s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[(short)index];
            if (*(long *)((byte *)state + 0x2a7c) == 1)
            {
                point3f center = *(point3f *)((byte *)state + 0x2a68);
                transform4x3f const *transform = *(transform4x3f **)(entry->draw_context + 0xc);
                if (transform)
                {
                    if (transform->scale != 0.0f)
                    {
                        point3f local;
                        local.x = center.x - transform->position.x;
                        local.y = center.y - transform->position.y;
                        local.z = center.z - transform->position.z;
                        if (transform->scale != 1.0f)
                        {
                            real inverse = 1.0f / transform->scale;
                            local.x *= inverse; local.y *= inverse; local.z *= inverse;
                        }
                        center.x = transform->forward.k * local.z + transform->forward.j * local.y + transform->forward.i * local.x;
                        center.y = transform->left.k * local.z + transform->left.j * local.y + transform->left.i * local.x;
                        center.z = transform->up.k * local.z + transform->up.j * local.y + transform->up.i * local.x;
                    }
                    else
                    {
                        center.x = 0.0f;
                        center.y = 0.0f;
                        center.z = 0.0f;
                    }
                }
                visible_entry_mark_parts_in_sphere((short)index, &center, *(real *)((byte *)state + 0x2a74));
            }
            else if (entry_flags & 8)
            {
                long section = *(short *)(entry->draw_context + 8);
                dword const *words = (dword const *)((byte *)g_material_records_storage.positions.state + (section + 0xa6) * 16);
                s_word_bit_iterator iterator = { 4, 0, words[0], words };
                long visible;
                while (word_bit_iterator_next(&iterator, &visible))
                    visible_entry_mark_parts_in_frustums((short)index, (short)visible);
            }
            else
                visible_entry_mark_parts_in_frustums((short)index, *(short *)(entry->draw_context + 8));
        }
        ++index;
    }
}

/* Puts the visible parts of the view's entries (group 0) or of a light's entries in the render queues. Only
   entries with a flag of selection_mask in the depth group level, or 31 for none, are taken. force draws them
   with the material that replaces those of the model. The masks change the stages that the parts are drawn
   in. Once an object with full camouflage comes up, the fallback masks hold for it and for all entries after
   it. */
// @retail 0x44c90
void __stdcall visible_entries_queue_parts(long group, dword selection_mask, long level,
    dword and_mask, dword or_mask, dword fallback_and_mask, dword fallback_or_mask, bool force)
{
    long end = (word)(!group ? g_material_records_storage.positions.previous : g_material_records_storage.positions.current);
    long begin = !group ? 0 : (word)g_material_records_storage.positions.previous;
    for (long index = begin; index < end; ++index)
    {
        dword entry_flags = g_material_records_storage.visible_geometry_entries[(short)index].render_flags;
        s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[(short)index];
        if (!((entry_flags & selection_mask) & 0x1fffff) ||
            ((entry->flags >> 4) & 0x1f) != level || !(entry_flags & 1) || entry->draw_context[0xa] <= 0) continue;
        byte weight = g_material_records_storage.positions.weights[index];
        long transform_index = entry->flags & 0xf;
        byte material_index = g_material_records_storage.positions.material_indices[(short)index];
        long material = NONE;
        if (material_index != 0xff)
            material = g_material_records_storage.positions.materials[material_index];
        byte *geometry = visible_entry_geometry(&g_material_records_storage.visible_geometry_entries[(short)index], entry_flags);
        if (!geometry) continue;
        if ((*(byte **)(entry->draw_context))[0x76] == 0xff)
        {
            and_mask = fallback_and_mask;
            or_mask = fallback_or_mask;
        }
        for (long part = 0; part < *(long *)geometry; ++part)
        {
            byte context[0x2c];
            if (visible_part_get_sort_info((short)index, context, (short)part, (short)transform_index))
            {
                long selected = force || (entry->render_flags & 0x8000) ? material : NONE;
                render_queue_add_visible_part(index, part, group, weight, (s_render_part_context *)context,
                    selected, level != 31, and_mask, or_mask);
            }
        }
    }
}

/* Marks the parts of an entry that a sphere touches: through the tree of the geometry when it has one,
   otherwise by the bounding sphere of each part, for which the center is moved into the space of the part's
   node. */
// @retail 0x45560
void visible_entry_mark_parts_in_sphere(short entry_index, point3f const *center, real radius)
{
    long index = entry_index;
    byte *geometry = visible_entry_geometry(&g_material_records_storage.visible_geometry_entries[index], g_material_records_storage.visible_geometry_entries[index].render_flags);
    s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
    point3f point = *center;
    if (geometry)
    {
        if (*(long *)(geometry + 0x30) > 0)
        {
            __declspec(align(16)) s_visibility_query_storage<512> first, second;
            s_visibility_sphere_query query;
            second.list.indices = second.indices;
            second.list.count = 0;
            second.list.capacity = (long)0x80000200;
            first.list.indices = first.indices;
            first.list.count = 0;
            first.list.capacity = (long)0x80000200;
            point3f query_center;
            query_center.x = center->x;
            query_center.y = center->y;
            query_center.z = center->z;
            void *const &tree = *(byte **)(geometry + 0x2c);
            query.center.x = query_center.x;
            query.center.y = query_center.y;
            query.center.z = query_center.z;
            query.radius = radius;
            havok_tree_collect_in_sphere(tree, &query, &first.list, &second.list);
            visible_geometry_mark_subparts((short)index, true, (s_geometry_visibility_list *)&second.list,
                (s_geometry_visibility_list *)&first.list);
            release_visibility_list(&first.list);
            release_visibility_list(&second.list);
        }
        else
        {
            dword *visible = *(dword **)(entry->draw_context + 4);
            long cached_node = NONE;
            for (long i = 0; i < *(long *)(geometry + 8); ++i)
            {
                if (!(visible[i >> 5] & (1 << (i & 31))))
                {
                    byte *element = *(byte **)(geometry + 0xc) + i * 8;
                    bool intersects = true;
                    if (*(word *)(element + 4) != 0xffff)
                    {
                        byte *bound = *(byte **)(geometry + 0x14) + *(word *)(element + 4) * 20;
                        point3f position = *(point3f *)bound;
                        long tag = entry->tag;
                        if (tag != NONE)
                        {
                            long object_index = **(long **)entry->draw_context;
                            /* The node is a byte and never NONE, so that test does nothing; the original has
                               it. */
                            if (object_index != NONE && bound[0x10] != NONE && bound[0x10] != cached_node)
                            {
                                long count = 0;
                                transform4x3f *nodes = object_nodes_get(object_index, &count);
                                if (count)
                                {
                                    transform4x3f transform;
                                    byte *definition = g_tag_instances[tag & 0xffff].bytes;
                                    matrix4x3_concatenate(&nodes[bound[0x10]], (transform4x3f *)(*(byte **)(definition + 0x4c) + bound[0x10] * 0x60 + 0x28), &transform);
                                    matrix4x3_unapply_point(&transform, center, &point);
                                    cached_node = bound[0x10];
                                }
                            }
                        }
                        real combined_radius = *(real *)(bound + 0xc) + radius;
                        real dx = point.x - position.x;
                        real dy = point.y - position.y;
                        real dz = point.z - position.z;
                        intersects = dx * dx + dy * dy + dz * dz <= combined_radius * combined_radius;
                    }
                    if (intersects)
                    {
                        entry->render_flags |= 1;
                        visible[i >> 5] |= 1 << (i & 31);
                    }
                }
            }
        }
    }
}
