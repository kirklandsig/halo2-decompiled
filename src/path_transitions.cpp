// @flags /O2 /Ob1 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "actor_shared_records.h"
#include "path_point_positions.h"
#include "normalize3d.h"
#include "dot_product_jki.h"
#include <float.h>

real vector3f_normalize_get_length(vector3f *v);
long character_movement_settings_get(long index);
bool unit_animation_get_start_matrix(long unit_index, long mode, long set, long flags, transform4x3f *matrix, bool any_weapon);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
bool projectile_solve_ballistic_arc(real speed, real gravity_scale, point3f const *origin, point3f const *target,
    real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc,
    vector3f *direction, real *speed_out, real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);

/* Settings read through g_globals_tag +0xc8/+0xcc. */
struct s_transition_settings
{
    byte unknown00[0x80];
    real speeds[6];
    real maximum_drops[6];
    real_bounds type_bounds[3];
    byte unknownc8[0xe0 - 0xc8];
    real_bounds mode_bounds[2];
};
struct s_transition_globals
{
    byte unknown00[0xc8];
    long count;
    s_transition_settings *settings;
};
struct s_transition_character
{
    byte unknown00[0x1c];
    word marker_flags;
};
struct s_transition_surface
{
    short type, next;
    word vertices[4];
    byte unknown0c[2];
    word destination_node;
    short source_output, destination_output;
};
struct s_transition_path_block
{
    byte unknown00[0xc4];
    long count;
    s_pathfinding_data *data;
};

/* The shared collision result is the whole 0x5c bytes; retail 0x26d100
   also reads +0x50 after its collision call. Keep the complete buffer
   local. */
struct s_transition_collision
{
    s_collision_test_result prefix;
};

// Checks the drop limit and launch trajectory for a jump and its optional second pair of endpoints.
// @retail 0x26f150
bool path_is_jump_feasible(short type, point3f const *start, point3f const *alternate_start,
    point3f const *end, point3f const *alternate_end)
{
    real speed = 0.f;
    if (type >= 0 && type < 6 && ((s_transition_globals *)g_globals_tag) && ((s_transition_globals *)g_globals_tag)->count > 0)
        speed = ((s_transition_globals *)g_globals_tag)->settings->speeds[type];
    if (start->z > end->z || (alternate_start && alternate_end && alternate_start->z > alternate_end->z))
    {
        real maximum = 0.f;
        if (type >= 0 && type < 6 && ((s_transition_globals *)g_globals_tag) && ((s_transition_globals *)g_globals_tag)->count > 0)
            maximum = ((s_transition_globals *)g_globals_tag)->settings->maximum_drops[type];
        real drop = start->z - end->z;
        if (alternate_start && alternate_end && !(drop > alternate_start->z - alternate_end->z))
            drop = alternate_start->z - alternate_end->z;
        if (maximum != 0.f && !(maximum > drop))
            return false;
    }
    vector3f direction;
    bool result = projectile_solve_ballistic_arc(speed, 1.f, start, end, NULL, NULL, NULL, true,
        &direction, NULL, NULL, NULL, NULL, NULL);
    if (result && alternate_start && alternate_end)
        result = projectile_solve_ballistic_arc(speed, 1.f, alternate_start, alternate_end, NULL, NULL, NULL,
            true, &direction, NULL, NULL, NULL, NULL, NULL);
    return result;
}

// Returns the configured launch speed for a jump type, or zero if unavailable.
// @retail 0x26f290
real path_get_jump_speed(short type)
{
    real result = 0.f;
    s_transition_globals *globals = (s_transition_globals *)g_globals_tag;
    if (type >= 0 && type < 6 && globals && globals->count > 0)
        result = globals->settings->speeds[type];
    return result;
}

// Tests whether the height change falls within the limits of an enabled climb type.
// @retail 0x26f2d0
bool path_can_climb_height(point3f const *start, point3f const *end, s_path_settings const *settings)
{
    bool result = false;
    long flags = ((dword)settings->marker_flags >> 10) & 6;
    for (short i = 0; i < 3; i++)
    {
        if ((flags & (1 << i)) && i >= 0 && i < 3 && ((s_transition_globals *)g_globals_tag) && ((s_transition_globals *)g_globals_tag)->count > 0)
        {
            real_bounds bounds = { ((s_transition_globals *)g_globals_tag)->settings->type_bounds[i].lo,
                ((s_transition_globals *)g_globals_tag)->settings->type_bounds[i].hi };
            real height = end->z - start->z;
            result = height >= bounds.lo && height <= bounds.hi;
            if (result) break;
        }
    }
    return result;
}

// Tests whether the height change falls within the limits of an enabled vault type.
// @retail 0x26f360
bool path_can_vault_height(point3f const *start, point3f const *end, s_path_settings const *settings)
{
    bool result = false;
    long flags = settings->marker_flags & 3;
    s_transition_globals *globals = (s_transition_globals *)g_globals_tag;
    for (short i = 0; i < 2; i++)
    {
        if ((flags & (1 << i)) && i >= 0 && i < 2 && globals && globals->count > 0)
        {
            real_bounds bounds = { globals->settings->mode_bounds[i].lo, globals->settings->mode_bounds[i].hi };
            real height = end->z - start->z;
            result = height >= bounds.lo && height <= bounds.hi;
            if (result) break;
        }
    }
    return result;
}

// Checks whether the marker forward axis points almost straight up.
// @retail 0x26f8f0
bool path_marker_is_upright(s_object_marker const *marker)
{
    bool result = false;
    if (g_real_math_up3d->k * marker->matrix.forward.k + g_real_math_up3d->j * marker->matrix.forward.j +
        marker->matrix.forward.i * g_real_math_up3d->i > 0.95f)
        result = true;
    return result;
}

// Collects the enabled vault markers on an object up to the supplied capacity.
// @retail 0x26f930
short path_collect_vault_markers(long object_index, s_object_marker *markers, short capacity, word flags)
{
    short count = 0;
    if (flags & 1)
        count = object_find_markers(object_index, 0x0f000526, markers, capacity, false);
    if (count < capacity && (flags & 2))
        count += object_find_markers(object_index, 0x11000527, markers + count, capacity - count, false);
    return count;
}

// Collects up to three enabled kinds of leap markers on an object without exceeding capacity.
// @retail 0x26fbf0
short path_collect_leap_markers(long object_index, s_object_marker *markers, short capacity, word flags)
{
    short count = 0;
    if (flags & 0x20)
        count = object_find_markers(object_index, 0x0f00052a, markers, capacity, false);
    if (count < capacity && (flags & 0x40))
        count += object_find_markers(object_index, 0x1100052b, markers + count, capacity - count, false);
    if (count < capacity && (flags & 0x80))
        count += object_find_markers(object_index, 0x1000052c, markers + count, capacity - count, false);
    return count;
}

// Collects the enabled climb markers on an object up to the supplied capacity.
// @retail 0x26fe20
short path_collect_climb_markers(long object_index, s_object_marker *markers, short capacity, word flags)
{
    short count = 0;
    if (flags & 0x800)
        count = object_find_markers(object_index, 0x1100052f, markers, capacity, false);
    if (count < capacity && (flags & 0x1000))
        count += object_find_markers(object_index, 0x10000530, markers + count, capacity - count, false);
    return count;
}

/* the point at distance t along a vector from a point */
static inline void point_along_vector(point3f const *point, vector3f const *vector, real t, point3f *result)
{
    result->x = vector->i * t + point->x;
    result->y = vector->j * t + point->y;
    result->z = vector->k * t + point->z;
}

// Projects a position onto the marker segment, keeping the requested end margins when space permits.
// @retail 0x270130
bool path_project_onto_marker(s_object_marker const *marker, point3f const *position, real margin, point3f *out)
{
    if (marker->scale > 0.f)
    {
        vector3f delta;
        vector3d_from_points3d(&marker->matrix.position, position, &delta);
        real distance = dot3f(&delta, &marker->matrix.up);
        if (distance < 0.f) distance = 0.f;
        else if (distance > marker->scale) distance = marker->scale;
        if (marker->scale > margin * 2.f)
        {
            if (margin > distance) distance = margin;
            else if (distance > marker->scale - margin) distance = marker->scale - margin;
        }
        else
        {
            if (distance < 0.f) distance = 0.f;
            else if (distance > marker->scale) distance = marker->scale;
        }
        point_along_vector(&marker->matrix.position, &marker->matrix.up, distance, out);
    }
    else
        *out = marker->matrix.position;
    return true;
}

// Chooses the nearest upright leap marker by its origin and optionally projects the actor onto its span.
// @retail 0x26fc80
bool path_choose_leap_marker(long actor_index, long object_index, real distance, void *path, point3f *point)
{
    bool result = false;
    s_actor_view *actor = actor_get(actor_index);
    s_transition_character *character = (s_transition_character *)character_movement_settings_get(actor->character_index);
    if (character)
    {
        s_object_marker markers[32];
        real best_distance = FLT_MAX;
        short best = NONE;
        short count = path_collect_leap_markers(object_index, markers, 32, character->marker_flags);
        for (short i = 0; i < count; i++)
        {
            s_object_marker *marker = &markers[i];
            real alignment = dot3f(&marker->matrix.forward, g_real_math_up3d);
            if (alignment > 0.95f)
            {
                vector3f delta;
                vector3d_from_points3d(&marker->matrix.position, &actor->position, &delta);
                real squared = length_sq3f(&delta);
                if (best_distance > squared) { best_distance = squared; best = i; }
            }
        }
        if (best != NONE)
        {
            s_object_marker *out = (s_object_marker *)path;
            *out = markers[best];
            if (point && !path_project_onto_marker(out, &actor->position, distance, point))
                *point = out->matrix.position;
            result = true;
        }
    }
    return result;
}

/* point-to-segment squared distance; retail inlines the same helper in 0x1a83e0 (twice)
   and 0x260670 (at 0x260c73), so whoever matches those should try this body */
static __forceinline void scale_vector3d_bx(vector3f const *vector, real scale, vector3f *result)
{
    result->i = vector->i * scale;
    result->j = vector->j * scale;
    result->k = vector->k * scale;
}

static __forceinline real distance_squared_segment_bx(point3f const *start, vector3f const *segment, point3f const *point)
{
    real squared_distance;
    real length_squared = segment->k * segment->k + segment->j * segment->j + segment->i * segment->i;
    if (length_squared > 0.0001f)
    {
        /* delta is read and written only through a pointer, as segment is through the
           helpers: that keeps the projection's operands in retail's order (delta first)
           while the residual still updates the segment components in place */
        vector3f delta;
        vector3f *d = &delta;
        d->i = point->x - start->x;
        d->j = point->y - start->y;
        d->k = point->z - start->z;
        real t = (d->k * segment->k + d->j * segment->j + d->i * segment->i) / length_squared;
        real clamped;
        if (t < 0.f)
            clamped = 0.f;
        else if (t > 1.f)
            clamped = 1.f;
        else
            clamped = t;
        t = 0.f - clamped;
        d->i += segment->i * t;
        d->j += segment->j * t;
        d->k += segment->k * t;
        squared_distance = d->k * d->k + d->j * d->j + d->i * d->i;
    }
    else
    {
        vector3f offset;
        offset.i = start->x - point->x;
        offset.j = start->y - point->y;
        offset.k = start->z - point->z;
        squared_distance = offset.k * offset.k + offset.j * offset.j + offset.i * offset.i;
    }
    return squared_distance;
}

// Chooses the upright climb marker whose segment is closest to the actor and optionally returns a point.
// @retail 0x26fe90
bool path_choose_climb_marker(long actor_index, long object_index, real distance, s_object_marker *out, point3f *point)
{
    bool result = false;
    s_actor_view *actor = actor_get(actor_index);
    s_transition_character *character = (s_transition_character *)character_movement_settings_get(actor->character_index);
    if (character)
    {
        s_object_marker markers[32];
        real best_distance = FLT_MAX;
        short best = NONE;
        short count = path_collect_climb_markers(object_index, markers, 32, character->marker_flags);
        for (short i = 0; i < count; i++)
        {
            if (dot3f(&markers[i].matrix.forward, g_real_math_up3d) > 0.95f)
            {
                vector3f segment;
                scale_vector3d_bx(&markers[i].matrix.up, markers[i].scale, &segment);
                real squared = distance_squared_segment_bx(&markers[i].matrix.position, &segment, &actor->position);
                if (best_distance > squared)
                {
                    best_distance = squared;
                    best = i;
                }
            }
        }
        if (best != NONE)
        {
            *out = markers[best];
            if (point && !path_project_onto_marker(out, &actor->position, distance, point))
                *point = out->matrix.position;
            result = true;
        }
    }
    return result;
}

// Selects an upright vault marker by distance and approach alignment and returns the projected point.
// @retail 0x26f990
bool path_choose_vault_marker(long actor_index, long object_index, real distance, s_object_marker *out, point3f *point)
{
    bool result = false;
    s_actor_view *actor = actor_get(actor_index);
    s_transition_character *character = (s_transition_character *)character_movement_settings_get(actor->character_index);
    if (character)
    {
        s_object_marker markers[32];
        short best = NONE;
        real best_distance = FLT_MAX;
        point3f best_point;
        short count = path_collect_vault_markers(object_index, markers, 32, character->marker_flags);
        for (short i = 0; i < count; i++)
        {
            if (dot3f(&markers[i].matrix.forward, g_real_math_up3d) > 0.95f)
            {
                point3f candidate;
                path_project_onto_marker(&markers[i], &actor->position, distance, &candidate);
                vector3f delta;
                vector3d_from_points3d(&candidate, &actor->position, &delta);
                real length = normalize3d(&delta);
                real dot = dot3f(&delta, &markers[i].matrix.left);
                length *= (real)(3.f / (1.f + 2.f * fabs(dot)));
                if (best_distance > length)
                {
                    best_distance = length;
                    best = i;
                    best_point = candidate;
                }
            }
        }
        if (best != NONE)
        {
            *out = markers[best];
            if (point) *point = best_point;
            result = true;
        }
    }
    return result;
}

// Combines the requested position and facing with the unit animation start transform.
// @retail 0x270240
bool path_build_animation_start_transform(long object_index, long mode, long set, point3f const *position,
    vector3f const *forward, transform4x3f *out)
{
    bool result = false;
    /* Keep both matrix inputs in one scratch object: the existing matrix
       multiply uses register-only inline assembly to read its inputs. */
    struct { transform4x3f local, world; } matrices;
    if (unit_animation_get_start_matrix(object_index, mode, set, 3, &matrices.local, false))
    {
        matrix4x3_from_position_and_axes(&matrices.world, position, forward, g_real_math_up3d);
        matrix4x3_concatenate(&matrices.world, &matrices.local, out);
        result = true;
    }
    return result;
}

// Aligns two animation starts and optionally returns the resulting position, facing and ground sector.
// @retail 0x2702a0
bool path_align_animation_starts(long actor_index, long mode, long set, long target_mode, long target_set,
    point3f const *position, vector3f const *forward, point3f *out_position,
    long *location, vector3f *out_forward, long *node_index)
{
    bool result = false;
    s_actor_view *actor = actor_get(actor_index);
    struct { transform4x3f local, inverse, source; } matrices;
    if (path_build_animation_start_transform(actor->unit_index, mode, set, position, forward, &matrices.source) &&
        unit_animation_get_start_matrix(actor->unit_index, target_mode, target_set, 3, &matrices.local, false))
    {
        matrix4x3_invert(&matrices.local, &matrices.inverse);
        matrix4x3_concatenate(&matrices.source, &matrices.inverse, &matrices.local);
        if (out_position) *out_position = matrices.local.position;
        if (out_forward) *out_forward = matrices.local.forward;
        if (location || node_index)
        {
            s_transition_path_block *block = (s_transition_path_block *)g_loaded_level_section;
            s_pathfinding_data *volatile data = NULL;
            if (block->count > 0) data = block->data;
            s_transition_collision collision;
            collision.prefix.surface_type_index = NONE;
            long node = path_probe_ground_along_axis(g_real_math_up3d, &matrices.local.position, location, &collision.prefix);
            if (node_index) *node_index = node;
        }
        result = true;
    }
    return result;
}

// Finds the animation start pose and optional ground location, using the input pose if no actor is given.
// @retail 0x270400
bool path_get_animation_start_location(long actor_index, long mode, long set, point3f const *position,
    vector3f const *forward, point3f *out_position, long *location, vector3f *out_forward, long *node_index)
{
    /* retail keeps position on the stack */
    point3f const *const *position_reference = &position;
    bool result = false;
    transform4x3f matrix;
    if (actor_index != NONE)
    {
        s_actor_view *actor = actor_get(actor_index);
        if (path_build_animation_start_transform(actor->unit_index, mode, set, *position_reference, forward, &matrix))
        {
            if (out_position) *out_position = matrix.position;
            if (out_forward) *out_forward = matrix.forward;
            if (location || node_index)
            {
                s_transition_path_block *block = (s_transition_path_block *)g_loaded_level_section;
                s_pathfinding_data *volatile data = NULL;
                if (block->count > 0) data = block->data;
                s_transition_collision collision;
                collision.prefix.surface_type_index = NONE;
                long node = path_probe_ground_along_axis(g_real_math_up3d, &matrix.position, location, &collision.prefix);
                if (node_index) *node_index = node;
            }
            result = true;
        }
    }
    else
    {
        if (out_position) *out_position = **position_reference;
        if (out_forward) *out_forward = *forward;
        if (node_index || location)
        {
            s_transition_path_block *block = (s_transition_path_block *)g_loaded_level_section;
            s_pathfinding_data *volatile data = NULL;
            if (block->count > 0) data = block->data;
            s_transition_collision collision;
            collision.prefix.surface_type_index = NONE;
            long node = path_probe_ground_along_axis(g_real_math_up3d, *position_reference, location, &collision.prefix);
            if (node_index) *node_index = node;
        }
        result = true;
    }
    return result;
}

// The parameters are declared with the stack ones in retail's push order and the register ones (entry in EDI,
// pathfinding in EAX, surface_index in ECX) in the order retail's caller sets them up, last to first.
// @retail 0x26f3f0
bool path_build_transition_endpoints(long actor_index, s_path_node_position const *entry, s_path_search_state *state,
    s_pathfinding_data *pathfinding, long surface_index, s_path_node_position const *parent_point, long parent_node_index,
    long *parent_node_index_out, s_path_node_position *out, long *out_node_index)
{
    /* The existing caller's declaration uses const, but retail writes this
       node field: 0x270ffb passes its mutable node +0x18 in EDI. */
    s_path_node_position *start_out = const_cast<s_path_node_position *>(entry);
    s_transition_surface *surface = (s_transition_surface *)&pathfinding->surfaces[surface_index];
    bool volatile result = false;
    switch (surface->type)
    {
    case 1:
    case 6:
        if (parent_point && (long)surface->vertices[0] != NONE && (long)surface->vertices[1] != NONE &&
            (long)surface->vertices[2] != NONE && (long)surface->vertices[3] != NONE)
        {
            point3f const *a = &pathfinding->vertices[surface->vertices[0]];
            point3f const *b = &pathfinding->vertices[surface->vertices[1]];
            point3f const *c = &pathfinding->vertices[surface->vertices[2]];
            point3f const *d = &pathfinding->vertices[surface->vertices[3]];
            vector3f first, second;
            vector3d_from_points3d(a, b, &first);
            real first_length = vector3f_normalize_get_length(&first);
            if (first_length > 0.f)
            {
                vector3d_from_points3d(c, d, &second);
                real second_length = vector3f_normalize_get_length(&second);
                if (second_length > 0.f)
                {
                    real projected = dot3f_jki((vector3f const *)&parent_point->point, &first);
                    real origin = dot3f_jki((vector3f const *)a, &first);
                    real inverse = 1.f / first_length;
                    real fraction = (projected - origin) * inverse;
                    if (first_length > state->source.radius * 2.f)
                    {
                        real margin = inverse * state->source.radius;
                        if (margin > fraction) fraction = margin;
                        else if (fraction > 1.f - margin) fraction = 1.f - margin;
                    }
                    else fraction = 0.5f;
                    real first_distance = fraction * first_length;
                    real second_distance = fraction * second_length;
                    point_along_vector(a, &first, first_distance, &start_out->point);
                    point_along_vector(c, &second, second_distance, &out->point);
                    start_out->output_index = parent_point->output_index;
                    out->output_index = surface->destination_output;
                    *parent_node_index_out = parent_node_index;
                    *out_node_index = surface->destination_node;
                    result = true;
                    return result;
                }
            }
            start_out->point = *a;
            start_out->output_index = parent_point->output_index;
            *parent_node_index_out = parent_node_index;
            out->point = *c;
            out->output_index = surface->destination_output;
            *out_node_index = surface->destination_node;
            result = true;
        }
        return result;
    case 5:
        {
            point3f const *position = &pathfinding->vertices[surface->vertices[2]];
            vector3f direction = *(vector3f const *)&pathfinding->vertices[surface->vertices[3]];
            vector3f_scale(&direction, -1.f, &direction);
            if (actor_index != NONE && path_get_animation_start_location(actor_index, 0x05000534, 0x05000049,
                position, &direction, NULL, (long *)start_out, NULL, parent_node_index_out))
            {
                out->point = *position;
                out->output_index = parent_point->output_index;
                *out_node_index = surface->vertices[0];
                result = true;
                return result;
            }
            *start_out = *parent_point;
            *parent_node_index_out = parent_node_index;
            out->point = *position;
            out->output_index = parent_point->output_index;
            *out_node_index = surface->vertices[0];
            result = true;
        }
        return result;
    case 2:
        {
            point3f const *vertices = ((s_pathfinding_data *)state->pathfinding)->vertices;
            point3f const *direction_point = &vertices[surface->vertices[2]];
            point3f const *position = &vertices[surface->vertices[1]];
            out->point = *position;
            out->output_index = parent_point->output_index;
            *out_node_index = parent_node_index;
            if (!path_get_animation_start_location(actor_index, 0x050000cb, 0x060000cc, position,
                (vector3f const *)direction_point, NULL, (long *)start_out, NULL, parent_node_index_out))
            {
                s_path_trace_result trace;
                path_trace_sectors((s_pathfinding_data *)state->pathfinding, position, parent_node_index, NONE,
                    (vector3f const *)direction_point, 0.2f, NULL, &trace);
                start_out->point = trace.point;
                start_out->output_index = parent_point->output_index;
                *parent_node_index_out = ((s_sector_trace_result *)&trace)->sector_index;
            }
            result = true;
        }
        return result;
    }
    return result;
}
