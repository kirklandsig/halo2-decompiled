// @flags /O2 /arch:SSE /Gr
/* Builds the renderer's list of visible geometry in g_material_records_storage.visible_geometry_entries.
   An entry is a cluster or a geometry instance of the level, or a section of an object's model. */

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
#include "index_cache_storage.h"
#include "depth_groups_storage.h"
#include "physical_memory.h"
#include <string.h>
#include <xtl.h>
#include "render_view_records.h"
#include "floor_to_long.h"

struct s_bit_vector_pool;
dword *visibility_allocate_bit_vector(long bit_count, s_bit_vector_pool *data);
long real_floored_to_long(real value);
void render_sphere_get_screen_bounds(point3f const *point, s_view const *view, s_camera const *camera, real radius, box2f *bounds);
extern byte g_visible_geometry_force_unbounded, g_visible_geometry_force_empty_bounds;

void *visible_geometry_get_section_info(short index, bool instance);
long visible_geometry_get_lightmap_kind(long object_tag, long tag, long index);
__declspec(noinline) void *visible_geometry_get_section_data(short index, bool instance, bool load);

// Returns the entry index or NONE if geometry is NONE, section data is unavailable or all 850 slots are full.
// For a model, geometry selects a section of tag, key selects its matrices and category gives the node count.
// material selects the model region and object points to its cached state. Level geometry uses NONE for tag.
// @retail 0x2cbf0
short visible_geometry_add(long geometry, dword flags,
    long tag, dword key, long category, short instance, long material, byte *object, short mask, byte mode,
    void *context, long object_index, real intensity, long group, long group_type,
    bool outside, bool whole, bool first_component, real first_opacity,
    real second_opacity, real depth, word level, point3f const *position, real radius)
{
    long index = g_material_records_storage.positions.current++;
    if (index >= 850 || geometry == NONE)
    {
        index = NONE;
        --g_material_records_storage.positions.current;
    }
    else
    {
        s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[(short)index];
        entry->tag = tag;
        entry->transform_table_handle = key;
        entry->render_flags = (entry->render_flags & 0xe0000000) | (flags & 0x1fffff) | (((dword)category & 0xff) << 21);
        *(byte **)entry->draw_context = object;
        entry->draw_context[10] = mode;
        *(void **)(entry->draw_context + 12) = context;
        entry->flags = (entry->flags & 0xe0000000) |
            (((((instance & 0x7ff) << 9) | (geometry & 0x1ff)) << 5) | (group & 0x1f)) << 4 |
            (material & 0xf);
        entry->draw_context[11] = (entry->draw_context[11] & 0xf0) | (level & 15);
        // A depth group orders transparent draws. Group 31 means no group. Only a material override sets
        // the bounds, normally the projected sphere. outside makes them unbounded and whole makes them empty.
        long group_index = (entry->flags >> 4) & 31;
        if (group_index != 31)
        {
            if ((dword)g_material_records_storage.positions.entry_count <= (dword)(group_index + 1))
                g_material_records_storage.positions.entry_count = group_index + 1;
            ((s_transparent_depth_group *)g_material_records_storage.positions.entries)[(entry->flags >> 4) & 31].type = group_type;
        }
        group_index = (entry->flags >> 4) & 31;
        if (group_index != 31 && object_index != NONE)
        {
            s_transparent_depth_group *group_entry = &((s_transparent_depth_group *)g_material_records_storage.positions.entries)[group_index];
            group_entry->depth = depth;
            group_entry->position = *position;
            group_entry->type = group_type;
            if (outside || g_visible_geometry_force_unbounded)
            {
                ((box2f *)group_entry->projected_rectangle)->x0 = -3.4028234663852886e+38f;
                ((box2f *)group_entry->projected_rectangle)->y0 = -3.4028234663852886e+38f;
                ((box2f *)group_entry->projected_rectangle)->x1 = 3.4028234663852886e+38f;
                ((box2f *)group_entry->projected_rectangle)->y1 = 3.4028234663852886e+38f;
            }
            else if (whole || g_visible_geometry_force_empty_bounds)
            {
                ((box2f *)group_entry->projected_rectangle)->x0 = 3.4028234663852886e+38f;
                ((box2f *)group_entry->projected_rectangle)->y0 = 3.4028234663852886e+38f;
                ((box2f *)group_entry->projected_rectangle)->x1 = -3.4028234663852886e+38f;
                ((box2f *)group_entry->projected_rectangle)->y1 = -3.4028234663852886e+38f;
            }
            else
                render_sphere_get_screen_bounds(position, (s_view const *)&g_render_view_storage.camera.position, &g_render_view_storage.projection.camera, radius, (box2f *)group_entry->projected_rectangle);
        }
        // mask indexes the cluster mask or, for a cluster, its place in the query. mode holds opacity.
        *(short *)(entry->draw_context + 8) = mask;
        // object_index names a replacement material. Only the first 192 overrides fit.
        g_material_records_storage.positions.weights_and_materials[850 + index] = 0xff;
        if (object_index != NONE && g_material_records_storage.positions.count < 192)
        {
            g_material_records_storage.positions.weights_and_materials[850 + index] = (byte)g_material_records_storage.positions.count;
            ((long *)(g_material_records_storage.positions.weights_and_materials + 1700))[g_material_records_storage.positions.count] = object_index;
            ++g_material_records_storage.positions.count;
        }
        // The weight is a quarter of the projected diameter in pixels, clamped to a byte.
        real scaled = intensity * 0.25f;
        long value;
        // The mix of floor_to_long_inline and real_floored_to_long matches the original's code.
        if (floor_to_long_inline(scaled) < 0) value = 0;
        else if (floor_to_long_inline(scaled) > 255) value = 255;
        else value = real_floored_to_long(scaled);
        g_material_records_storage.positions.weights_and_materials[index] = (byte)value;
        byte *target = *(byte **)entry->draw_context;
        // first_component selects camouflage strength (first_opacity) or overlay strength (second_opacity).
        if (target && object_index != NONE)
        {
            if (first_component)
            {
                long amount = (long)(first_opacity * 256.0f);
                if (amount < 0) amount = 0;
                else if (amount > 255) amount = 255;
                target[0x76] = (byte)amount;
            }
            else
            {
                long amount = (long)(second_opacity * 256.0f);
                if (amount < 0) amount = 0;
                else if (amount > 255) amount = 255;
                target[0x77] = (byte)amount;
            }
        }
        byte *section = (byte *)visible_geometry_get_section_info((short)index, (bool)((flags >> 12) & 1));
        entry->flags = (entry->flags & 0x1fffffff) | ((dword)*(word *)(section + 0x14) << 29);
        long object_tag = *(byte **)entry->draw_context ? **(long **)entry->draw_context : NONE;
        long kind = visible_geometry_get_lightmap_kind(object_tag, entry->tag, (entry->flags >> 18) & 0x7ff);
        entry->render_flags = (entry->render_flags & 0x1fffffff) | ((dword)kind << 29);
        void *added = visible_geometry_get_section_data((short)index, (bool)((entry->render_flags >> 12) & 1), entry->tag == NONE);
        if (added)
        {
            if (!g_material_records_storage.positions.state->active)
                ++g_material_records_storage.positions.previous;
            // Flag 0x40 asks for a test of each part. Without room for the bits of the parts, all count as
            // visible.
            if (entry->render_flags & 0x40)
            {
                section = (byte *)visible_geometry_get_section_info((short)index, (bool)((entry->render_flags >> 12) & 1));
                s_bit_vector_pool *pool = (s_bit_vector_pool *)g_material_records_storage.positions.state;
                *(void **)(entry->draw_context + 4) = NULL;
                word bits = *(word *)(section + 0x24);
                if (bits > 0)
                    *(void **)(entry->draw_context + 4) = visibility_allocate_bit_vector(bits, pool);
                if (!*(void **)(entry->draw_context + 4))
                    entry->render_flags = (entry->render_flags & ~0x40) | 1;
            }
        }
        else
        {
            index = NONE;
            --g_material_records_storage.positions.current;
        }
    }
    return (short)index;
}
