// @flags /O2 /arch:SSE /Gr
/* Draws the first-person models of a view, such as the weapon in the hands: after the rest of the world, with
   their own passes and with the light of the lights remembered for them. Also builds the list of everything
   that is visible from a camera. */

#include "render_source_storage.h"
#include "render_state_cache.h"
#include "timed_effect.h"
#include "material_records_storage.h"

#include "base_definitions.h"
#include "visibility_storage.h"
#include "view_context_storage.h"
#include "globals.h"
#include "index_cache_storage.h"
#include "render_pass_states.h"
#include "selected_source_pass.h"
#include "bit_vector.h"
#include "reset_storage.h"
#include <string.h>
#include <xtl.h>

struct s_planar_camera_source;
struct s_planar_camera;
struct s_timed_effect_globals;
void first_person_models_request_resources(void);
void planar_camera_from_view(s_planar_camera_source const *source, s_planar_camera *state, byte const *view);
s_timed_effect_globals *timed_effect_update(s_timed_effect_globals *result);
s_bit_vector_pool *visibility_query_run(long mode, long extra, byte const *camera, long pass,
	byte const *plane, real distance, void *filter, bool enabled, real offset, long identifier);
void __stdcall visible_geometry_collect(bool enabled);
void visible_entries_mark_parts(void);

// Works out what is visible from a camera and builds the visible geometry list. The given object, the
// viewer's own unit, is added even when the search does not find it. While the depth blur is on, the search
// also gets a plane at the distance that parts the near layer from the far one. identifier is not used.
// @retail 0x3f2c0
void visibility_build_for_camera(s_planar_camera_source const *source, byte const *view, long object_index, long identifier)
{
	long const *identifier_reference = &identifier;
	long identifier_copy = *identifier_reference;
	(void)identifier_copy;
	byte camera[0x1bc]; // an s_planar_camera: its position is at +0x60, its near distance at +0x70
	real offset = 0.0f;
	planar_camera_from_view(source, (s_planar_camera *)camera, view);
	byte *effect = (byte *)timed_effect_update(0);
	bool enabled = effect && effect[0x3c];
	if (enabled)
	{
		offset = *(real *)(effect + 0x40) - *(real *)(camera + 0x70);
	}
	first_person_models_request_resources();
	s_bit_vector_pool *data = visibility_query_run(0, 0, camera, 1,
		camera + 0x60, 1024.0f, NULL, enabled, offset, g_render_view_storage.view_context.cluster);
	if (object_index != NONE)
	{
		struct s_entry_list_view
		{
			long maximum;
			word count;
			short *shorts_b;
			long *longs_a;
			long *longs_c;
			short *shorts_d;
		};
		s_entry_list_view *list = (s_entry_list_view *)data->lists[2];
		bool found = false;
		for (long i = 0; i < (short)list->count && !found; ++i)
			found = list->longs_a[(short)i] == object_index;
		if (!found && list->count < list->maximum - 1)
		{
			list->longs_a[list->count] = object_index;
			list->shorts_b[list->count] = 0;
			list->longs_c[list->count] = 0;
			list->shorts_d[list->count] = NONE;
			++list->count;
		}
	}
	visible_geometry_collect(true);
	visible_entries_mark_parts();
}

struct s_record_source;
struct s_cache_record;
struct s_cache_record_state
{
    long count;
    dword first_draw_index;
    s_cache_record *records;
    void *buffer;
    byte unknown10;
    bool available;
    byte unknown12[2];
};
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
struct s_light_cone_ab { real values[5]; };
struct s_light_shape_ab
{
    long kind;
    union { struct { real radius_a, radius_b; } sphere; s_light_cone_ab cone; };
    bool ready;
    byte unknown19[3];
    vector3f left;
    real origin_offset;
    point3f origin;
    union
    {
        struct { real unused, radius_a, radius_b, radius; } sphere_render;
        struct
        {
            real unused;
            vector3f direction;
            real distance;
            real slope_x, slope_y, aspect;
            real width, height;
            real near_distance, far_distance;
            real far_width, far_height;
            point3f endpoint;
        } cone_render;
    };
};

extern s_cache_record_state g_transparent_queue;
extern s_record_pool *g_lights;

extern long g_first_person_geometry_count, g_first_person_light_count;
extern long g_render_active_mode, g_render_mode_target;
extern void *g_render_active_mode_group;
extern s_record_sources *g_render_active_mode_sources;
extern byte g_transparent_objects_rendering, g_first_person_rendering, g_light_pass_active;
extern long g_render_main_target_index;
extern real g_render_near_depth, g_render_far_depth;
extern bool g_render_pass_before_lights_enabled;

__declspec(noinline) void *visible_geometry_get_section_data(short index, bool instance, bool load);
bool visible_part_get_sort_info(short index, byte *out, short part, short transform_index);
bool visible_geometry_part_is_visible(dword const *mask, short index, long part_index);
void render_queue_add_visible_part(long index, long part_index, long group, byte weight,
    s_render_part_context const *context, long material_override, bool force,
    dword and_mask, dword or_mask);
void surface_select_with_viewport(short target, short element, bool depth);
void render_state_set_stipple_mode(short mode);
void render_state_set_stencil_mode(short mode);
void render_mode_draw_queue(void);
void render_mode_end(void);
void shadow_compare_states_begin(void);
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil);
bool __stdcall render_mode_begin_pass(long mode);
void __stdcall particle_systems_queue_for_view(bool enabled);
bool light_prepare_for_render(long light_index, s_light_shape_ab *shape, bool respect_engine);
void light_begin_rendering(long resource_index, s_view_source *source, s_view_camera *camera,
    s_view_flags *flags, real unused_scale, bool enabled, real scale);

/* Queues the first-person geometry that one remembered light reaches. The light's entries are copied behind
   those of the view in the visible geometry list, and their parts go to queue 1, the lit geometry. mode is
   the depth layer: 0 takes everything, 1 what lies beyond the split distance and 2 what lies before it. The
   repeated loop test and the pointer beside the counter are written this way to match the original's code. */
// @retail 0x402b0
void first_person_geometry_queue_lit(long cache_index, long mode)
{
    g_render_source_storage.groups[1].count = 0;
    g_render_source_storage.groups[1].first = 0;
    g_render_source_storage.groups[1].flags = 0;
    g_render_source_storage.groups[2].count = 0;
    g_render_source_storage.groups[2].first = 0;
    g_render_source_storage.groups[2].flags = 0;
    if (g_first_person_light_cache.records.blocks[cache_index + 1].count > 0)
    {
        long first = g_material_records_storage.positions.current = g_material_records_storage.positions.previous;
        memcpy(g_material_records_storage.visible_geometry_entries + g_material_records_storage.positions.current, g_first_person_light_cache.records.blocks[cache_index + 1].entries,
            g_first_person_light_cache.records.blocks[cache_index + 1].count * sizeof(s_visible_geometry_entry));
        g_material_records_storage.positions.current += g_first_person_light_cache.records.blocks[cache_index + 1].count;
        dword selection = !mode ? ~0UL : mode == 2 ? 0x10 : 0x20;

        long n = 0;
        if (n < g_first_person_light_cache.records.blocks[cache_index + 1].count)
        {
            for (s_visible_geometry_entry const *entry = g_first_person_light_cache.records.blocks[cache_index + 1].entries;
                n < g_first_person_light_cache.records.blocks[cache_index + 1].count; ++n, ++entry)
            {
                long index = first + n;
                if (entry->render_flags & selection & 0x1fffff &&
                    entry->render_flags & 1 && entry->draw_context[0xa] > 0 && (entry->flags & 0x1f0) == 0x1f0)
                {
                    byte weight = g_material_records_storage.positions.weights[index];
                    long shape = entry->flags & 0xf;
                    byte material_index = g_material_records_storage.positions.material_indices[(short)index];
                    long material = NONE;
                    if (material_index != 0xff)
                        material = g_material_records_storage.positions.materials[material_index];
                    byte *geometry = (byte *)visible_geometry_get_section_data((short)index, (bool)((entry->render_flags >> 12) & 1), false);
                    if (geometry)
                    {
                        for (long part = 0; part < *(long *)geometry; ++part)
                        {
                            s_render_part_context context;
                            if (visible_part_get_sort_info((short)index, (byte *)&context, (short)part, (short)shape) &&
                                visible_geometry_part_is_visible(*(dword const **)(entry->draw_context + 4), (short)index, part))
                            {
                                long chosen = context.material;
                                if (material != NONE)
                                    chosen = material;
                                if (chosen != NONE)
                                    render_queue_add_visible_part(index, part, 1, weight, &context, chosen, true, ~0UL, 0);
                            }
                        }
                    }
                }
            }
        }
    }
}

// Draws the light of each remembered light on the first-person geometry, without shadows. The walk up to the
// light's root object has no effect. The result is always true.
// @retail 0x404b0
bool first_person_geometry_draw_lights(long mode)
{
    for (long cache_index = 0; cache_index < g_first_person_light_count; ++cache_index)
    {
        if (((s_index_cache *)&g_first_person_light_cache.records.blocks[1].index)[cache_index].count <= 0) continue;
        long light_index = ((s_index_cache *)&g_first_person_light_cache.records.blocks[1].index)[cache_index].index;
        byte *light = g_lights->data + (light_index & 0xffff) * 0x110;
        byte *definition = g_tag_instances[*(long *)(light + 4) & 0xffff].bytes;
        s_light_shape_ab shape;
        light_prepare_for_render(light_index, &shape, true);
        if (*(short *)(light + 0x54) != NONE)
        {
            long parent = *(long *)(light + 0x4c);
            while (parent != NONE)
                parent = *(long *)(*(byte **)(g_object_headers->data + (parent & 0xffff) * 12 + 8) + 0x14);
        }
        first_person_geometry_queue_lit(cache_index, mode);
        light_begin_rendering(light_index, (s_view_source *)(light + 0x84), (s_view_camera *)&shape,
            (s_view_flags *)definition, 1024.0f, false, 1.0f);
        g_render_view_storage.is_rendering_light = true;
        dword flags = (short)shape.kind == 0 ? 1 : 0;
        bit_vector_set(&flags, 1, g_reset_storage.colors.second.i > 0.0f || g_reset_storage.colors.second.j > 0.0f || g_reset_storage.colors.second.k > 0.0f);
        g_render_view_storage.flags = flags & ~0x3cUL;
        draw_render_mode(11);
        draw_render_mode(14);
        draw_render_mode(12);
        if ((g_render_view_storage.flags & 1) && (bool)((g_render_view_storage.flags >> 1) & 1))
            draw_render_mode(13);
        g_light_pass_active = false; g_render_state_cache[_render_state_stencil_enabled] = 0;
        D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
        D3DDevice_SetScissors(0, FALSE, 0);
        D3DDevice_SetDepthClipPlanes(g_render_near_depth, g_render_far_depth, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
        surface_select_with_viewport((short)g_render_main_target_index, 0, true);
        g_render_view_storage.is_rendering_light = false; g_render_view_storage.flags = 0;
    }
    return true;
}

// Queues the visible first-person geometry and draws its passes, or only render mode 16 with single_pass set.
// A view calls it twice, before and after the lights. mode is the depth layer, as in
// first_person_geometry_queue_lit.
// @retail 0x3fdf0
bool first_person_geometry_draw(long mode, bool single_pass)
{
    g_transparent_queue.first_draw_index = g_transparent_queue.count;
    dword selection = !mode ? ~0UL : mode == 2 ? 0x10 : 0x20;
    g_render_source_storage.groups[0].saved_flags = g_render_source_storage.groups[0].flags;
    g_render_source_storage.groups[0].flags = 0;
    g_render_source_storage.groups[0].first = g_render_source_storage.groups[0].count;
    particle_systems_queue_for_view(true);
    for (long n = 0; n < g_first_person_geometry_count; ++n)
    {
        // The indices follow the last light block, where they read as the values of the eighth record.
        short index_bits = ((short const *)((s_index_cache *)&g_first_person_light_cache.records.blocks[1].index)[7].values)[n];
        if (index_bits == NONE) continue;
        long index = (short)index_bits;
        s_visible_geometry_entry const *entry = &g_material_records_storage.visible_geometry_entries[index];
        if (!((entry->render_flags & selection) & 0x1fffff) || !(entry->render_flags & 1) ||
            entry->draw_context[0xa] <= 0 || (entry->flags & 0x1f0) != 0x1f0) continue;
        byte weight = g_material_records_storage.positions.weights[index];
        long transform_index = entry->flags & 0xf;
        byte material_index = g_material_records_storage.positions.material_indices[index];
        long material = NONE;
        if (material_index != 0xff)
            material = g_material_records_storage.positions.materials[material_index];
        byte *geometry = (byte *)visible_geometry_get_section_data((short)index_bits, (bool)((entry->render_flags >> 12) & 1), false);
        if (!geometry) continue;
        for (long part = 0; part < *(long *)geometry; ++part)
        {
            s_render_part_context context;
            if (visible_part_get_sort_info((short)index_bits, (byte *)&context, (short)part, (short)transform_index) &&
                visible_geometry_part_is_visible(*(dword const **)(entry->draw_context + 4), index, part))
            {
                long chosen = context.material;
                if (material != NONE) chosen = material;
                if (chosen != NONE) render_queue_add_visible_part(index, part, 0, weight, &context, chosen, false, ~0UL, 0);
            }
        }
    }
    if (single_pass)
        draw_render_mode(16);
    else
    {
        draw_render_mode(1);
        draw_render_mode(3);
        draw_render_mode(8);
        draw_render_mode(20);
        draw_render_mode(7);
        if (render_mode_begin_pass(2)) { render_mode_draw_queue(); render_mode_end(); }
    }
    g_render_source_storage.groups[0].flags = g_render_source_storage.groups[0].saved_flags;
    g_render_source_storage.groups[0].first = 0;
    return true;
}
