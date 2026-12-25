// @flags /O2 /Gr /arch:SSE
/* Finds the parts of an entry of the visible geometry list that lie in the view volumes of the current
   visibility query. */
#include "visible_geometry_frustums.h"
#include "object_datum.h"
#include "normalize3d.h"
#include "matrix_products.h"
#include "frustum_set.h"

/* the bounding sphere of a part, in the space of the model node transform_index */
struct s_visibility_bound_record
{
    point3f center;
    real radius;
    byte transform_index;
    byte padding[3];
};

// Marks subparts visible through any view volume of the cluster at section_index.
// In the camera pass an instance uses a second tree of whole parts if the index list has more than
// two entries per subpart. A hit then marks every subpart of that part.
// @retail 0x44e90
void __stdcall visible_entry_mark_parts_in_frustums(short entry_index, short section_index)
{
    long index = entry_index;
    s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
    byte *geometry = visible_entry_geometry(index);
    byte *views = *(byte **)g_material_records_storage.positions.state->visibility_query_state;
    byte *view_ranges = views + section_index * 0x1a + 0xa6e;
    if (*(long *)(geometry + 0x30) > 0)
    {
        bool parts = !g_material_records_storage.positions.state->active && (entry->render_flags & 0x1000) &&
            *(long *)(geometry + 0x30) > 2 * *(long *)(geometry + 8);
        byte *const &tree = *(byte **)(geometry + 0x2c);
        byte *query_data;
        if (!parts)
            query_data = tree;
        else
            query_data = tree + ((*(long *)(tree + 0x20) + 15) & ~15);
        __declspec(align(16)) plane3f planes[6];
        s_visibility_plane_query query;
        s_visibility_plane_storage<1024> all_parts, visible_parts;
        // The two scratch lists stay empty; the original has them too.
        s_visibility_plane_storage<2048> scratch_b, scratch_a;
        all_parts.list.indices = all_parts.indices;
        all_parts.list.capacity = (long)0x80000400;
        visible_parts.list.indices = visible_parts.indices;
        visible_parts.list.capacity = (long)0x80000400;
        scratch_b.list.indices = scratch_b.indices;
        scratch_b.list.capacity = (long)0x80000800;
        scratch_a.list.indices = scratch_a.indices;
        scratch_a.list.capacity = (long)0x80000800;
        query.planes = planes;
        all_parts.list.count = 0;
        visible_parts.list.count = 0;
        scratch_b.list.count = 0;
        scratch_a.list.count = 0;
        query.count = 6;
        for (long camera_index = 0; camera_index < *(short *)views; ++camera_index)
        {
            for (long range_index = 0; range_index < ((short *)view_ranges)[camera_index + 1]; ++range_index)
            {
                byte const *frustum = views + 0x1974 + (*(short *)(view_ranges + 0xe + camera_index * 2) + range_index) * 0x108;
                transform4x3f const *transform = *(transform4x3f **)(entry->draw_context + 0xc);
                long j = 0;
                do
                {
                    plane3f p = ((plane3f const *)(frustum + 0x78))[j];
                    if (transform)
                        matrix4x3_unapply_plane(transform, &p, &p);
                    real pi = p.i;
                    real pk = p.k;
                    real pj = p.j;
                    vector3f_assign(&planes[j].n, pi, pj, pk);
                    planes[j].d = -p.d;
                    ++j;
                } while (j < 6);
                havok_tree_collect_in_planes(query_data, &query, &visible_parts.list, &all_parts.list);
            }
            if (!parts)
                visible_geometry_mark_subparts((short)index, true, (s_geometry_visibility_list *)&all_parts.list,
                    (s_geometry_visibility_list *)&visible_parts.list);
            else
                visible_geometry_mark_parts((short)index, true, (s_geometry_visibility_list *)&all_parts.list,
                    (s_geometry_visibility_list *)&visible_parts.list);
        }
        release_visibility_list(&scratch_a.list);
        release_visibility_list(&scratch_b.list);
        release_visibility_list(&visible_parts.list);
        release_visibility_list(&all_parts.list);
    }
    else
    {
        // Without a tree, move each unmarked subpart's sphere center with its model node.
        // The radius stays unchanged even when the node scales the center.
        transform4x3f transforms[255];
        byte *tag = g_tag_instances[entry->tag & 0xffff].bytes;
        dword *visible_bits = *(dword **)(entry->draw_context + 4);
        long object_index = **(long **)entry->draw_context;
        s_object_common_datum *object = (s_object_common_datum *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        long node_count = object->node_matrices_size / sizeof(transform4x3f);
        transform4x3f const *nodes = (transform4x3f *)((byte *)object + object->node_matrices_offset);
        for (long i = 0; i < node_count; ++i)
            matrix4x3_concatenate(&nodes[i], (transform4x3f *)(*(byte **)(tag + 0x4c) + i * 0x60 + 0x28), &transforms[i]);
        for (long part = 0; part < *(long *)(geometry + 8); ++part)
        {
            if (!(visible_bits[part >> 5] & (1 << (part & 31))))
            {
                bool contained = false;
                word bound_index = *(word *)(*(byte **)(geometry + 0xc) + part * 8 + 4);
                s_visibility_bound_record const *bound = (s_visibility_bound_record const *)*(byte **)(geometry + 0x14) + bound_index;
                transform4x3f const *transform = &transforms[bound->transform_index];
                real x = bound->center.x;
                real y = bound->center.y;
                real z = bound->center.z;
                if (transform->scale != 1.0f)
                {
                    x = transform->scale * x;
                    y = transform->scale * y;
                    z = transform->scale * z;
                }
                point3f center;
                center.x = transform->up.i * z + transform->left.i * y + transform->forward.i * x + transform->position.x;
                center.y = transform->up.j * z + transform->left.j * y + transform->forward.j * x + transform->position.y;
                center.z = transform->up.k * z + transform->left.k * y + transform->forward.k * x + transform->position.z;
                if (frustum_set_test_sphere((s_frustum_set_view *)views, section_index, &center, bound->radius, &contained))
                {
                    entry->render_flags |= 1;
                    visible_bits[part >> 5] |= 1 << (part & 31);
                }
            }
        }
    }
}
