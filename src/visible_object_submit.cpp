// @flags /O2 /arch:SSE /Gr
#include "projection_storage.h"
#include "base_definitions.h"
#include "visibility_storage.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_queries.h"
#include <math.h>

class c_entry_list;




struct s_object_render_request
{
	long object_index;
	long field_4[4];
	byte field_14[4];
	long field_18[4];
	byte field_28[4];
	byte field_2c[4];
	byte field_30[0x18];
	byte *field_48[4];
	byte field_58[4];
	long field_5c[4];
	byte field_6c[4];
	byte field_70[4];
	byte field_74;
	byte field_75[4][16];
	byte field_b5[0xc6 - 0xb5];
	word field_c6[4][16];
	byte field_146[0x166 - 0x146];
	short model_count;
	byte field_168[2];
	short field_16a;
	bool uses_first_person_models;
	byte field_16d[3];
	dword batch_flags;
	byte field_174[0x194 - 0x174];
	point3f bounds_center;
	real bounds_radius;
	byte sky_projection_options[8];
	dword geometry_flags;
	dword part_visibility_flags;
	real projected_diameter;
	byte camera_distance[4];
	byte distance_opacity;
	byte field_1bd;
	short cluster_mask_index;
	long depth_group_index;
	long depth_group_type;
	byte depth_group_counter[4];
	bool has_depth_group;
	byte field_1cd[3];
	long override_material_index;
	bool is_camouflage_pass;
	byte field_1d5[3];
	real camouflage_strength;
	real overlay_opacity;
	real group_depth;
};

typedef char t_object_render_request_size_check[sizeof(s_object_render_request) == 0x1e4 ? 1 : -1];


struct s_visible_item_list_view
{
    long field_0;
    short object_count;
    byte field_6[2];
    short *flags;
    long *object_indices;
    long *field_10;
    short *cluster_mask_indices;
};

struct s_visible_object_view
{
    long definition_index;
    byte field_4[8];
    long next_sibling_index;
    long first_child_index;
    byte field_14[0x30-0x14];
    point3f center;
    real radius;
    byte field_40[0xaa-0x40];
    byte object_kind;
};

struct s_visible_object_header_view
{
    byte field_0[8];
    s_visible_object_view *instance;
};

extern real g_render_object_screen_size_scale;
void visibility_move_lit_models_first(s_bit_vector_pool *arg_1);
dword visibility_get_geometry_flags(s_bit_vector_pool const *arg_1, word arg_2);
void object_render_request_submit(s_object_render_request const *arg_1, bool arg_2);
void object_get_distance_fades(long arg_1, real arg_2, byte *arg_3, byte *arg_4);
void object_render_batch_prepare(bool, long, long, real, real, s_object_render_request *, point3f const *, bool);
bool visibility_submit_object(s_bit_vector_pool *arg_1, short arg_2, bool arg_3, long *arg_4, long arg_5, bool arg_6);

PRIVATE __forceinline real visible_object_get_distance(point3f const *arg_1, point3f const *arg_2)
{
    double local_1 = (double)arg_1->x - arg_2->x;
    double local_2 = (double)arg_1->y - arg_2->y;
    double local_3 = (double)arg_1->z - arg_2->z;
    return (real)sqrt(local_3 * local_3 + local_2 * local_2 + local_1 * local_1);
}

#pragma inline_depth(0)
// Adds every found object to the visible geometry list, some in two passes for a light or shadow query.
// @retail 0x133720
void visibility_submit_objects(s_bit_vector_pool *arg_1, bool arg_2)
{
    visibility_move_lit_models_first(arg_1);
    long local_1 = 0;
    bool local_2 = false;
    long local_3 = 0;
    while (local_3 < ((s_visible_item_list_view *)arg_1->lists[2])->object_count)
    {
        bool local_4 = visibility_submit_object(arg_1, (short)local_3, local_2, &local_1, NONE, arg_2);
        local_2 = false;
        if (local_4 && arg_1->mode == 1)
        {
            local_2 = true;
            local_3--;
        }
        local_3++;
    }
}
#pragma inline_depth(255)

// Prepares one found object with its size, distance, fade and flags, and adds its models for drawing.
// @retail 0x133790
bool visibility_submit_object(s_bit_vector_pool *arg_1, short arg_2, bool arg_3, long *arg_4, long arg_5, bool arg_6)
{
    bool local_1 = arg_1->mode == 2 || arg_3;
    s_visible_item_list_view *local_2 = (s_visible_item_list_view *)arg_1->lists[2];
    long local_11 = arg_2;
    long local_3 = local_2->object_indices[local_11];
    s_visible_object_view const *local_4 = ((s_visible_object_header_view *)g_object_headers->data)[local_3 & 0xffff].instance;
    s_object_render_request local_5;
    local_5.object_index = local_3;
    local_5.bounds_center = local_4->center;
    local_5.bounds_radius = local_4->radius;
    // retail does these in SSE single precision: every product and sum is rounded to float
    point3f const *local_16 = &local_5.bounds_center;
    real local_13 = local_16->y * g_render_view_storage.projection.camera.up.k;
    real local_6 = local_16->z * g_render_view_storage.projection.camera.forward.k;
    local_6 += local_13;
    real local_14 = local_16->x * g_render_view_storage.projection.camera.right.k;
    local_6 += local_14;
    local_6 += g_render_view_storage.projection.camera.position.z;
    if (!(local_6 >= 0.0f)) local_6 = 0.0f - local_6;
    if (!(local_6 > 0.1f)) local_6 = 0.1f;
    real local_7 = g_render_view_storage.projection.scale.y / local_6;
    real local_8 = local_7 * local_5.bounds_radius;
    local_5.projected_diameter = g_render_object_screen_size_scale * (local_8 * 2.0f);
    *(real *)local_5.camera_distance = visible_object_get_distance(&local_5.bounds_center, &g_render_view_storage.camera.position) * g_render_view_storage.camera.scale;
    byte local_15;
    object_get_distance_fades(local_3, *(real *)local_5.camera_distance, &local_5.distance_opacity, &local_15);
    local_2 = (s_visible_item_list_view *)arg_1->lists[2];
    long local_12 = local_2->flags[local_11];
    local_5.geometry_flags = visibility_get_geometry_flags(arg_1, local_12);
    *(bool *)(local_5.sky_projection_options + 4) = (local_12 & 0x200) != 0;
    local_5.group_depth = 0.0f;
    local_5.has_depth_group = false;
    *(long **)local_5.depth_group_counter = arg_4;
    local_5.depth_group_index = arg_5;
    local_5.override_material_index = NONE;
#if GAME_BUILD
    /* retail sets the kind only for an object that fades or is hidden, but tests it for every object, so the others
       read what the stack held: this is what object_render_request_submit gives an object without one */
    local_5.depth_group_type = NONE;
#endif
    local_5.is_camouflage_pass = false;
    local_5.camouflage_strength = 0.0f;
    local_5.overlay_opacity = 0.0f;
    *(long *)local_5.sky_projection_options = 0;
    local_5.cluster_mask_index = NONE;
    short marker = local_12 & 0x800 ? NONE : local_2->cluster_mask_indices[local_11];
    if (marker != NONE)
    {
        local_5.part_visibility_flags = 0x40;
        local_5.cluster_mask_index = marker;
    }
    else
        local_5.part_visibility_flags = 1;
    object_render_batch_prepare(local_1, arg_1->mode, local_5.object_index, *(real *)local_5.camera_distance,
        local_5.projected_diameter, (s_object_render_request *)((byte *)&local_5 + 4), &local_5.bounds_center, *(bool *)(local_5.sky_projection_options + 4));
    local_5.part_visibility_flags |= 0x208;
    if (arg_3)
    {
        local_5.uses_first_person_models = false;
        local_5.geometry_flags = (local_5.geometry_flags & ~2) | 4;
    }
    else if (local_5.uses_first_person_models && arg_1->mode == 1)
        local_5.geometry_flags &= ~4;
    bool local_18 = local_5.uses_first_person_models;
    if (local_5.distance_opacity > 0)
    {
        if (!(local_5.batch_flags & 2) || arg_1->mode == 0)
        {
            arg_1->submit_object_with_children(&local_5, arg_6, false, local_1);
            local_18 = local_5.uses_first_person_models;
        }
    }
    else ((s_visible_item_list_view *)arg_1->lists[2])->flags[local_11] |= 1;
    return local_18;
}

// Adds the models of an object, extra copies for its overlay effects, and then its attached objects.
// @retail 0x133ab0
void s_bit_vector_pool::submit_object_with_children(s_object_render_request *arg_2, bool arg_3, bool arg_4, bool arg_5)
{
    long local_7;
    if (arg_2->model_count > 0)
    {
        bool local_1 = false;
        if (!arg_4)
        {
            if (arg_2->batch_flags & 0x80)
            {
                vector3f delta;
                vector3d_from_points3d(&this->center, &arg_2->bounds_center, &delta);
                arg_2->group_depth = dot3f(&delta, &g_render_view_storage.camera.forward);
                local_1 = false;
                if (!arg_2->has_depth_group)
                {
                    long *counter = *(long **)arg_2->depth_group_counter;
                    arg_2->has_depth_group = true;
                    arg_2->depth_group_index = (*counter)++;
                    arg_2->depth_group_type = 3;
                }
                s_object_render_request local_2 = *arg_2;
                local_2.geometry_flags = local_2.part_visibility_flags;
                local_2.part_visibility_flags = 0;
                local_2.override_material_index = *(long *)((byte *)&local_2 + 0x180);
                local_2.overlay_opacity = *(real *)((byte *)&local_2 + 0x190);
                submit_object_with_children(&local_2, true, true, arg_5);
            }
            if (arg_2->batch_flags & 2)
            {
                vector3f delta;
                vector3d_from_points3d(&this->center, &arg_2->bounds_center, &delta);
                real local_3 = dot3f(&delta, &g_render_view_storage.camera.forward);
                local_1 = true;
                if (!arg_2->has_depth_group)
                {
                    long *counter = *(long **)arg_2->depth_group_counter;
                    arg_2->has_depth_group = true;
                    arg_2->depth_group_index = (*counter)++;
                    arg_2->depth_group_type = 1;
                }
                s_object_render_request local_4 = *arg_2;
                local_4.geometry_flags = arg_2->part_visibility_flags;
                local_4.part_visibility_flags = 0;
                local_4.override_material_index = *(long *)((byte *)&local_4 + 0x178);
                local_4.is_camouflage_pass = true;
                local_4.camouflage_strength = *(real *)((byte *)&local_4 + 0x188);
                local_4.group_depth = local_3;
                submit_object_with_children(&local_4, true, true, arg_5);
            }
            dword entry_flags = arg_2->batch_flags;
            if (entry_flags & 1)
            {
                entry_flags &= ~1;
                s_object_render_request local_5 = *arg_2;
                local_5.geometry_flags |= 0x8000;
                local_5.override_material_index = *(long *)((byte *)&local_5 + 0x174);
                local_5.overlay_opacity = *(real *)((byte *)&local_5 + 0x184);
                arg_2->batch_flags = entry_flags;
                local_1 = (bool)((entry_flags >> 1) & 1);
                submit_object_with_children(&local_5, false, true, arg_5);
            }
            dword entry_flags_2 = arg_2->batch_flags;
            if (entry_flags_2 & 0x20)
            {
                entry_flags_2 &= ~0x20;
                s_object_render_request local_6 = *arg_2;
                local_6.geometry_flags |= 0x8000;
                local_6.override_material_index = *(long *)((byte *)&local_6 + 0x17c);
                local_6.overlay_opacity = *(real *)((byte *)&local_6 + 0x18c);
                arg_2->batch_flags = entry_flags_2;
                local_1 = (bool)((entry_flags_2 >> 1) & 1);
                submit_object_with_children(&local_6, false, true, arg_5);
            }
        }
        if (arg_4 || !local_1)
            object_render_request_submit(arg_2, !arg_3);
    }
    if (arg_3 && !arg_2->uses_first_person_models)
    {
        local_7 = ((s_visible_object_header_view *)g_object_headers->data)[arg_2->object_index & 0xffff].instance->first_child_index;
        while (local_7 != NONE)
        {
            s_object_render_request local_8 = *arg_2;
            local_8.object_index = local_7;
            if (local_8.depth_group_type == 1)
            {
                s_visible_object_view const *local_9 = ((s_visible_object_header_view *)g_object_headers->data)[local_7 & 0xffff].instance;
                if (local_9->object_kind == 2 ? (bool)*(short *)(g_tag_instances[local_9->definition_index & 0xffff].bytes + 0x290) : false)
                {
                    local_8.has_depth_group = false;
                    local_8.depth_group_index = 0x1f;
                    local_8.depth_group_type = NONE;
                    local_8.override_material_index = NONE;
                    local_8.is_camouflage_pass = false;
                    local_8.camouflage_strength = 0.0f;
                }
            }
            local_8.part_visibility_flags = (local_8.part_visibility_flags & ~0x40) | 1;
            local_8.cluster_mask_index = NONE;
            object_render_batch_prepare(arg_5, this->mode, local_7, *(real *)local_8.camera_distance,
                local_8.projected_diameter, (s_object_render_request *)((byte *)&local_8 + 4), &local_8.bounds_center, *(bool *)(local_8.sky_projection_options + 4));
            submit_object_with_children(&local_8, true, arg_4, arg_5);
            local_7 = ((s_visible_object_header_view *)g_object_headers->data)[local_7 & 0xffff].instance->next_sibling_index;
        }
    }
}
