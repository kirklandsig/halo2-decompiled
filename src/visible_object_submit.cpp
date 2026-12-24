// @flags /O2 /arch:SSE /Gr
/* Prepares the objects that a visibility query found for drawing: their size on the screen, their fade and
   their overlays for shields and camouflage. The models of an object and of what is attached to it then go to
   the list of visible geometry. */
#include "projection_storage.h"
#include "base_definitions.h"
#include "visibility_storage.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_queries.h"
#include <math.h>

class c_entry_list;

/* What object_render_request_submit needs to add the models of an object. The part from field_4 to field_174
   is the batch that object_render_batch_prepare fills in; batch_flags are explained at
   object_render_batch_setup. From byte 0x174 it holds the materials of the four overlays, for a shield hit,
   camouflage, a shield above full and an object function, and from byte 0x184 the strength of each. */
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

/* a list of a query (c_entry_list); flags are those of visibility_pack_entry_flags */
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
void visibility_move_lit_models_first(s_bit_vector_pool *data);
dword visibility_get_geometry_flags(s_bit_vector_pool const *data, word flags);
void object_render_request_submit(s_object_render_request const *record, bool first_object_only);
void object_get_distance_fades(long object_index, real distance, byte *first, byte *second);
void object_render_batch_prepare(bool, long, long, real, real, s_object_render_request *, point3f const *, bool);
bool visibility_submit_object(s_bit_vector_pool *query, short list_index, bool only_casts_shadow, long *group_counter, long group_index, bool includes_children);

PRIVATE __forceinline real visible_object_get_distance(point3f const *first_point, point3f const *second_point)
{
    double delta_x = (double)first_point->x - second_point->x;
    double delta_y = (double)first_point->y - second_point->y;
    double delta_z = (double)first_point->z - second_point->z;
    return (real)sqrt(delta_z * delta_z + delta_y * delta_y + delta_x * delta_x);
}

// The two pragmas around the function match the original's code.
#pragma inline_depth(0)
// Adds every found object to the visible geometry list. For a light, an object that is drawn with first
// person models is added twice: those models are lit but cast no shadow, and its ordinary model only casts
// one.
// @retail 0x133720
void visibility_submit_objects(s_bit_vector_pool *query, bool includes_children)
{
    visibility_move_lit_models_first(query);
    long group_counter = 0;
    bool only_casts_shadow = false;
    long list_index = 0;
    while (list_index < ((s_visible_item_list_view *)query->lists[2])->object_count)
    {
        bool used_first_person = visibility_submit_object(query, (short)list_index, only_casts_shadow, &group_counter, NONE, includes_children);
        only_casts_shadow = false;
        if (used_first_person && query->mode == 1)
        {
            only_casts_shadow = true;
            list_index--;
        }
        list_index++;
    }
}
#pragma inline_depth(255)

// Prepares one found object with its size, distance, fade and flags, and adds its models for drawing. Returns
// whether it was drawn with first person models. An object that has faded out gets the flag 1 in the list,
// and one with camouflage is left out for a light or shadow. group_counter counts the depth groups in use.
// @retail 0x133790
bool visibility_submit_object(s_bit_vector_pool *query, short list_index, bool only_casts_shadow, long *group_counter, long group_index, bool includes_children)
{
    bool ignores_first_person = query->mode == 2 || only_casts_shadow;
    s_visible_item_list_view *object_list = (s_visible_item_list_view *)query->lists[2];
    long list_offset = list_index;
    long source_object_index = object_list->object_indices[list_offset];
    s_visible_object_view const *object = ((s_visible_object_header_view *)g_object_headers->data)[source_object_index & 0xffff].instance;
    s_object_render_request request;
    request.object_index = source_object_index;
    request.bounds_center = object->center;
    request.bounds_radius = object->radius;
    // One operation in each statement, so that every product and sum is rounded as in the original.
    point3f const *sphere_center = &request.bounds_center;
    real depth_from_y = sphere_center->y * g_render_view_storage.projection.camera.up.k;
    real view_depth = sphere_center->z * g_render_view_storage.projection.camera.forward.k;
    view_depth += depth_from_y;
    real depth_from_x = sphere_center->x * g_render_view_storage.projection.camera.right.k;
    view_depth += depth_from_x;
    view_depth += g_render_view_storage.projection.camera.position.z;
    if (!(view_depth >= 0.0f)) view_depth = 0.0f - view_depth;
    if (!(view_depth > 0.1f)) view_depth = 0.1f;
    real pixels_per_unit = g_render_view_storage.projection.scale.y / view_depth;
    real projected_radius = pixels_per_unit * request.bounds_radius;
    request.projected_diameter = g_render_object_screen_size_scale * (projected_radius * 2.0f);
    *(real *)request.camera_distance = visible_object_get_distance(&request.bounds_center, &g_render_view_storage.camera.position) * g_render_view_storage.camera.scale;
    byte shadow_opacity;
    object_get_distance_fades(source_object_index, *(real *)request.camera_distance, &request.distance_opacity, &shadow_opacity);
    object_list = (s_visible_item_list_view *)query->lists[2];
    long item_flags = object_list->flags[list_offset];
    request.geometry_flags = visibility_get_geometry_flags(query, item_flags);
    *(bool *)(request.sky_projection_options + 4) = (item_flags & 0x200) != 0;
    request.group_depth = 0.0f;
    request.has_depth_group = false;
    *(long **)request.depth_group_counter = group_counter;
    request.depth_group_index = group_index;
    request.override_material_index = NONE;
#if GAME_BUILD
    /* The original sets the type only for an object with a depth group but tests it for every object, so for
       the others it reads what the stack held. NONE is the value object_render_request_submit uses for no
       group. */
    request.depth_group_type = NONE;
#endif
    request.is_camouflage_pass = false;
    request.camouflage_strength = 0.0f;
    request.overlay_opacity = 0.0f;
    *(long *)request.sky_projection_options = 0;
    request.cluster_mask_index = NONE;
    short marker = item_flags & 0x800 ? NONE : object_list->cluster_mask_indices[list_offset];
    if (marker != NONE)
    {
        request.part_visibility_flags = 0x40;
        request.cluster_mask_index = marker;
    }
    else
        request.part_visibility_flags = 1;
    object_render_batch_prepare(ignores_first_person, query->mode, request.object_index, *(real *)request.camera_distance,
        request.projected_diameter, (s_object_render_request *)((byte *)&request + 4), &request.bounds_center, *(bool *)(request.sky_projection_options + 4));
    request.part_visibility_flags |= 0x208;
    if (only_casts_shadow)
    {
        request.uses_first_person_models = false;
        request.geometry_flags = (request.geometry_flags & ~2) | 4;
    }
    else if (request.uses_first_person_models && query->mode == 1)
        request.geometry_flags &= ~4;
    bool used_first_person = request.uses_first_person_models;
    if (request.distance_opacity > 0)
    {
        if (!(request.batch_flags & 2) || query->mode == 0)
        {
            query->submit_object_with_children(&request, includes_children, false, ignores_first_person);
            used_first_person = request.uses_first_person_models;
        }
    }
    else ((s_visible_item_list_view *)query->lists[2])->flags[list_offset] |= 1;
    return used_first_person;
}

// Adds the models of an object, a further copy for each of its overlays, and then the objects attached to it.
// Camouflage and the overlay of an object function put the object in a depth group. The camouflage copy takes
// the place of the ordinary models. The copies for the shields leave the attached objects out.
// @retail 0x133ab0
void s_bit_vector_pool::submit_object_with_children(s_object_render_request *entry, bool includes_children, bool is_overlay, bool ignores_first_person)
{
    long child_index;
    if (entry->model_count > 0)
    {
        bool is_camouflaged = false;
        if (!is_overlay)
        {
            if (entry->batch_flags & 0x80)
            {
                vector3f delta;
                vector3d_from_points3d(&this->center, &entry->bounds_center, &delta);
                entry->group_depth = dot3f(&delta, &g_render_view_storage.camera.forward);
                is_camouflaged = false;
                if (!entry->has_depth_group)
                {
                    long *counter = *(long **)entry->depth_group_counter;
                    entry->has_depth_group = true;
                    entry->depth_group_index = (*counter)++;
                    entry->depth_group_type = 3;
                }
                s_object_render_request function_overlay = *entry;
                function_overlay.geometry_flags = function_overlay.part_visibility_flags;
                function_overlay.part_visibility_flags = 0;
                function_overlay.override_material_index = *(long *)((byte *)&function_overlay + 0x180);
                function_overlay.overlay_opacity = *(real *)((byte *)&function_overlay + 0x190);
                submit_object_with_children(&function_overlay, true, true, ignores_first_person);
            }
            if (entry->batch_flags & 2)
            {
                vector3f delta;
                vector3d_from_points3d(&this->center, &entry->bounds_center, &delta);
                real forward_distance = dot3f(&delta, &g_render_view_storage.camera.forward);
                is_camouflaged = true;
                if (!entry->has_depth_group)
                {
                    long *counter = *(long **)entry->depth_group_counter;
                    entry->has_depth_group = true;
                    entry->depth_group_index = (*counter)++;
                    entry->depth_group_type = 1;
                }
                s_object_render_request camouflage_overlay = *entry;
                camouflage_overlay.geometry_flags = entry->part_visibility_flags;
                camouflage_overlay.part_visibility_flags = 0;
                camouflage_overlay.override_material_index = *(long *)((byte *)&camouflage_overlay + 0x178);
                camouflage_overlay.is_camouflage_pass = true;
                camouflage_overlay.camouflage_strength = *(real *)((byte *)&camouflage_overlay + 0x188);
                camouflage_overlay.group_depth = forward_distance;
                submit_object_with_children(&camouflage_overlay, true, true, ignores_first_person);
            }
            dword entry_flags = entry->batch_flags;
            if (entry_flags & 1)
            {
                entry_flags &= ~1;
                s_object_render_request shield_hit_overlay = *entry;
                shield_hit_overlay.geometry_flags |= 0x8000;
                shield_hit_overlay.override_material_index = *(long *)((byte *)&shield_hit_overlay + 0x174);
                shield_hit_overlay.overlay_opacity = *(real *)((byte *)&shield_hit_overlay + 0x184);
                entry->batch_flags = entry_flags;
                is_camouflaged = (bool)((entry_flags >> 1) & 1);
                submit_object_with_children(&shield_hit_overlay, false, true, ignores_first_person);
            }
            dword entry_flags_2 = entry->batch_flags;
            if (entry_flags_2 & 0x20)
            {
                entry_flags_2 &= ~0x20;
                s_object_render_request extra_shield_overlay = *entry;
                extra_shield_overlay.geometry_flags |= 0x8000;
                extra_shield_overlay.override_material_index = *(long *)((byte *)&extra_shield_overlay + 0x17c);
                extra_shield_overlay.overlay_opacity = *(real *)((byte *)&extra_shield_overlay + 0x18c);
                entry->batch_flags = entry_flags_2;
                is_camouflaged = (bool)((entry_flags_2 >> 1) & 1);
                submit_object_with_children(&extra_shield_overlay, false, true, ignores_first_person);
            }
        }
        if (is_overlay || !is_camouflaged)
            object_render_request_submit(entry, !includes_children);
    }
    if (includes_children && !entry->uses_first_person_models)
    {
        child_index = ((s_visible_object_header_view *)g_object_headers->data)[entry->object_index & 0xffff].instance->first_child_index;
        while (child_index != NONE)
        {
            s_object_render_request child_request = *entry;
            child_request.object_index = child_index;
            // An attached weapon whose definition has a nonzero short at 0x290 is not drawn with camouflage.
            if (child_request.depth_group_type == 1)
            {
                s_visible_object_view const *child = ((s_visible_object_header_view *)g_object_headers->data)[child_index & 0xffff].instance;
                if (child->object_kind == 2 ? (bool)*(short *)(g_tag_instances[child->definition_index & 0xffff].bytes + 0x290) : false)
                {
                    child_request.has_depth_group = false;
                    child_request.depth_group_index = 0x1f;
                    child_request.depth_group_type = NONE;
                    child_request.override_material_index = NONE;
                    child_request.is_camouflage_pass = false;
                    child_request.camouflage_strength = 0.0f;
                }
            }
            child_request.part_visibility_flags = (child_request.part_visibility_flags & ~0x40) | 1;
            child_request.cluster_mask_index = NONE;
            object_render_batch_prepare(ignores_first_person, this->mode, child_index, *(real *)child_request.camera_distance,
                child_request.projected_diameter, (s_object_render_request *)((byte *)&child_request + 4), &child_request.bounds_center, *(bool *)(child_request.sky_projection_options + 4));
            submit_object_with_children(&child_request, true, is_overlay, ignores_first_person);
            child_index = ((s_visible_object_header_view *)g_object_headers->data)[child_index & 0xffff].instance->next_sibling_index;
        }
    }
}
