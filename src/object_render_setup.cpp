// @flags /O2 /Gr /arch:SSE
/* Decides how an object is drawn in the current view: its detail level, and the overlay effects for shields,
   camouflage and object functions. */
#include "object_kinds.h"
#include "model_tag.h"
#include "render_model_tag.h"
#include "unit_record.h"
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "render_globals_definition.h"
#include "object_datum.h"
#include "globals.h"
#include "render_view_storage.h"
#include "object_render_setup.h"
#include "render_lights_shadows_sky.h"
#include "flexible_surface.h"
#include "object_queries.h"
#include "render_visibility_lists.h"
#include "geometry_cache.h"
#include "object_function_lookup.h"

struct s_render_object_header
{
    byte unknown00[8];
    long *object;
};

struct s_object_detail_flags
{
    dword : 19;
    dword uses_fixed_detail : 1;
    dword : 12;
};

struct s_object_distance_flags
{
    word : 2;
    word body_depleted : 1;
    word : 13;
};

struct s_geometry_block_info;
#include "target_cache_storage.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))

// Returns the number of models to draw, or zero when hidden. force bypasses the cached first-person
// models. With override, camouflage is the only possible overlay and vertex lighting is not requested.
// The overlay materials start at 0x170 and their strengths at 0x180.
// @retail 0x4bcc0
short object_render_batch_setup(byte *output, long object_index, real distance, long override,
    bool *cached, bool force, signed char *level)
{
    s_object_render_batch *batch = (s_object_render_batch *)output;
    short result = 0;
    // Batch flags 1 and 0x20 select the shield hit and overcharge overlays. Flag 0x80 selects an overlay
    // driven by an object function. Flag 0x40 means the model's vertex lighting data is loaded.
    batch->flags = 0;
    bool eligible = false;
    bool current = false;
    if (!object_or_parent_hidden(object_index))
    {
        eligible = true;
        current = object_index == g_target_cache_storage.object_index;
    }
    if (cached) *cached = current;
    if (eligible)
    {
        s_object_common_datum *object = (s_object_common_datum *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
        if (force) *cached = false;
        long model_index = definition->model_tag_index;
        if (model_index != NONE)
        {
            s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
            result = object_get_render_model_count(object_index, *cached);
            if (result > 0)
            {
                if (!override)
                {
                    long geometry = model->render_model_index;
                    if (geometry != NONE)
                    {
                        s_render_model_tag_view *geometry_definition = (s_render_model_tag_view *)g_tag_instances[geometry & 0xffff].bytes;
                        if (geometry_definition->light_transfer_count > 0)
                        {
                            s_light_transfer_definition *blocks = geometry_definition->light_transfer;
                            if (geometry_cache_block_acquire(&blocks->block, 3))
                                batch->flags |= 0x40;
                        }
                    }
                }
                // First-person models use level 4. Other models use fixed level 5 or a distance that
                // shrinks for a view with a detail override and grows for an object with depleted health.
                *level = *cached ? 4 : -1;
                if (!*cached)
                {
                    bool fixed_level = TEST_FIELD_BIT(((s_object_detail_flags const *)((byte *)object + 4))->uses_fixed_detail);
                    s_object_definition *object_definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
                    byte *level_definition = g_tag_instances[object_definition->model_tag_index & 0xffff].bytes;
                    if (g_render_view_storage.uses_detail_override) distance *= 0.3f;
                    if (!fixed_level)
                    {
                        if (TEST_FIELD_BIT(((s_object_distance_flags const *)((byte *)object + 0x10a))->body_depleted)) distance *= 1.7f;
                        real fraction;
                        *level = (signed char)object_choose_detail_level(object_index, distance, (real const *)(level_definition + 0x28), &fraction);
                        long maximum = (batch->flags & 0x40) ? 4 : g_render_object_detail_level_limit;
                        *level = (signed char)PIN(*level, 0, maximum);
                    }
                    else
                        *level = 5;
                }
                if (*level != -1)
                {
                    // Flag 2 selects camouflage and 4 marks models that always use it. Flags 8 and 0x10
                    // make its screen bounds unbounded or empty, respectively.
                    bool transparent = false;
                    if (model->camouflage_flags & 1)
                    {
                        batch->flags |= 6;
                        batch->overlays.camouflage_material = render_globals_get()->default_material.tag_index;
                        batch->overlays.camouflage_strength = 0.99f;
                        transparent = true;
                    }
                    else
                    {
                        s_unit_record *current_object = (s_unit_record *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
                        if (((1 << current_object->object_type) & k_object_unit_mask) && current_object->camouflage_strength > 0.0f)
                        {
                            batch->flags |= 2;
                            batch->overlays.camouflage_material = render_globals_get()->default_material.tag_index;
                            batch->overlays.camouflage_strength = current_object->camouflage_strength;
                            transparent = true;
                        }
                    }
                    if (transparent)
                    {
                        bool flag2 = (bool)((model->camouflage_flags >> 2) & 1);
                        bool flag1 = (bool)((model->camouflage_flags >> 1) & 1);
                        if (*cached) { flag2 = true; flag1 = false; }
                        if (flag2) batch->flags |= 8;
                        else batch->flags &= ~8;
                        if (flag1) batch->flags |= 0x10;
                        else batch->flags &= ~0x10;
                    }
                    if (!override)
                    {
                        if (object->recent_shield_damage > 0.0f && model->damage_info_count > 0)
                        {
                            s_model_damage_materials_view *materials = model->damage_info;
                            long tag = *cached ? materials->first_person_shield_hit_material : materials->shield_hit_material;
                            if (tag != NONE)
                            {
                                batch->flags |= 1;
                                batch->overlays.shield_hit_material = tag;
                                batch->overlays.shield_hit_strength = object->shield_vitality;
                            }
                        }
                        if (object->shield_vitality > 1.0f && model->damage_info_count > 0)
                        {
                            s_model_damage_materials_view *materials = model->damage_info;
                            long tag = *cached ? materials->first_person_overcharge_material : materials->overcharge_material;
                            if (tag != NONE)
                            {
                                batch->flags |= 0x20;
                                batch->overlays.overcharge_material = tag;
                                batch->overlays.overcharge_strength = 1.0f - object->shield_vitality;
                            }
                        }
                        if (model->function_overlay_material != NONE)
                        {
                            real value = 0.0f;
                            if (object_find_named_value(object_index, model->overlay_function_name, &value) && value > 0.0f)
                            {
                                batch->flags |= 0x80;
                                batch->overlays.function_material = model->function_overlay_material;
                                batch->overlays.function_strength = value;
                            }
                        }
                    }
                }
                else
                    result = 0;
            }
            object_get_variant_sort_levels(object_index, (s_object_render_batch *)output, result);
        }
    }
    return result;
}
