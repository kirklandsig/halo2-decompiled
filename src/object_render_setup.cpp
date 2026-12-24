// @flags /O2 /Gr /arch:SSE
/* Decides how an object is drawn in the current view: its detail level, and the overlay effects for shields,
   camouflage and object functions. */
#include "base_definitions.h"
#include "globals.h"
#include "render_view_storage.h"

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
    word is_body_depleted : 1;
    word : 13;
};

struct s_geometry_block_info;
#include "target_cache_storage.h"
extern long g_render_object_detail_level_limit;
extern byte *g_render_globals_definition;
bool object_or_parent_hidden(long object_index);
short object_get_render_model_count(long object_index, bool cached);
bool geometry_cache_block_acquire(s_geometry_block_info *info, dword flags);
long object_choose_detail_level(long object_index, real distance, real const *definition, real *fraction);
bool __stdcall object_find_named_value(long object_index, long name, real *value);
void object_get_variant_region_values(long object_index, byte *output, long mode);

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))

// Returns the number of models to draw, or zero when hidden. force bypasses the cached first-person
// models. With override, camouflage is the only possible overlay and vertex lighting is not requested.
// The overlay materials start at 0x170 and their strengths at 0x180.
// @retail 0x4bcc0
short object_render_batch_setup(byte *output, long object_index, real distance, long override,
    bool *cached, bool force, signed char *level)
{
    short result = 0;
    // Batch flags 1 and 0x20 select the shield hit and overcharge overlays. Flag 0x80 selects an overlay
    // driven by an object function. Flag 0x40 means the model's vertex lighting data is loaded.
    *(dword *)(output + 0x16c) = 0;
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
        byte *object = (byte *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
        if (force) *cached = false;
        long model_index = *(long *)(definition + 0x38);
        if (model_index != NONE)
        {
            byte *model = g_tag_instances[model_index & 0xffff].bytes;
            result = object_get_render_model_count(object_index, *cached);
            if (result > 0)
            {
                if (!override)
                {
                    long geometry = *(long *)(model + 4);
                    if (geometry != NONE)
                    {
                        byte *geometry_definition = g_tag_instances[geometry & 0xffff].bytes;
                        if (*(long *)(geometry_definition + 0x74) > 0)
                        {
                            byte *blocks = *(byte **)(geometry_definition + 0x78);
                            if (geometry_cache_block_acquire((s_geometry_block_info *)(blocks + 0x34), 3))
                                *(dword *)(output + 0x16c) |= 0x40;
                        }
                    }
                }
                // First-person models use level 4. Other models use fixed level 5 or a distance that
                // shrinks for a view with a detail override and grows for an object with depleted health.
                *level = *cached ? 4 : -1;
                if (!*cached)
                {
                    bool fixed_level = TEST_FIELD_BIT(((s_object_detail_flags const *)(object + 4))->uses_fixed_detail);
                    byte *object_definition = g_tag_instances[*(long *)object & 0xffff].bytes;
                    byte *level_definition = g_tag_instances[*(long *)(object_definition + 0x38) & 0xffff].bytes;
                    if (g_render_view_storage.uses_detail_override) distance *= 0.3f;
                    if (!fixed_level)
                    {
                        if (TEST_FIELD_BIT(((s_object_distance_flags const *)(object + 0x10a))->is_body_depleted)) distance *= 1.7f;
                        real fraction;
                        *level = (signed char)object_choose_detail_level(object_index, distance, (real const *)(level_definition + 0x28), &fraction);
                        long maximum = (*(dword *)(output + 0x16c) & 0x40) ? 4 : g_render_object_detail_level_limit;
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
                    if (*(dword *)(model + 0x9c) & 1)
                    {
                        *(dword *)(output + 0x16c) |= 6;
                        *(long *)(output + 0x174) = *(long *)(g_render_globals_definition + 0xd0);
                        *(real *)(output + 0x184) = 0.99f;
                        transparent = true;
                    }
                    else
                    {
                        byte *current_object = (byte *)((s_render_object_header *)g_object_headers->data)[object_index & 0xffff].object;
                        if (((1 << current_object[0xaa]) & 3) && *(real *)(current_object + 0x2b0) > 0.0f)
                        {
                            *(dword *)(output + 0x16c) |= 2;
                            *(long *)(output + 0x174) = *(long *)(g_render_globals_definition + 0xd0);
                            *(real *)(output + 0x184) = *(real *)(current_object + 0x2b0);
                            transparent = true;
                        }
                    }
                    if (transparent)
                    {
                        bool flag2 = (bool)((*(dword *)(model + 0x9c) >> 2) & 1);
                        bool flag1 = (bool)((*(dword *)(model + 0x9c) >> 1) & 1);
                        if (*cached) { flag2 = true; flag1 = false; }
                        if (flag2) *(dword *)(output + 0x16c) |= 8;
                        else *(dword *)(output + 0x16c) &= ~8;
                        if (flag1) *(dword *)(output + 0x16c) |= 0x10;
                        else *(dword *)(output + 0x16c) &= ~0x10;
                    }
                    if (!override)
                    {
                        if (*(real *)(object + 0xf4) > 0.0f && *(long *)(model + 0x60) > 0)
                        {
                            byte *materials = *(byte **)(model + 0x64);
                            long tag = *cached ? *(long *)(materials + 0x80) : *(long *)(materials + 0x88);
                            if (tag != NONE)
                            {
                                *(dword *)(output + 0x16c) |= 1;
                                *(long *)(output + 0x170) = tag;
                                *(real *)(output + 0x180) = *(real *)(object + 0xf0);
                            }
                        }
                        if (*(real *)(object + 0xf0) > 1.0f && *(long *)(model + 0x60) > 0)
                        {
                            byte *materials = *(byte **)(model + 0x64);
                            long tag = *cached ? *(long *)(materials + 0xec) : *(long *)(materials + 0xf4);
                            if (tag != NONE)
                            {
                                *(dword *)(output + 0x16c) |= 0x20;
                                *(long *)(output + 0x178) = tag;
                                *(real *)(output + 0x188) = 1.0f - *(real *)(object + 0xf0);
                            }
                        }
                        if (*(long *)(model + 0xf4) != NONE)
                        {
                            real value = 0.0f;
                            if (object_find_named_value(object_index, *(long *)(model + 0xf8), &value) && value > 0.0f)
                            {
                                *(dword *)(output + 0x16c) |= 0x80;
                                *(long *)(output + 0x17c) = *(long *)(model + 0xf4);
                                *(real *)(output + 0x18c) = value;
                            }
                        }
                    }
                }
                else
                    result = 0;
            }
            object_get_variant_region_values(object_index, output, result);
        }
    }
    return result;
}
