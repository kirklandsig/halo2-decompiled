// @flags /O2 /Ob1 /arch:SSE /Gr
/* The parts of a path that are not walked: whether a jump, climb or vault is within an actor's limits, which
   marker of an object to vault, leap or climb by, and where such a move starts and ends. */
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

/* The movement limits in the globals tag: a launch speed and a greatest drop (0 for no limit) for each of the
   six jump types, the height ranges of the climb types and those of the two vault types. */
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
/* The character can use vault markers selected by bits 0 and 1, leap markers by bits 5 to 7 and climb
   markers by bits 11 and 12. Bit 10 also allows a climb in path_collect_outgoing_links. */
struct s_transition_character
{
    byte unknown00[0x1c];
    word marker_flags;
};
/* A surface record of the pathfinding data. What the words of vertices mean depends on the type, see
   path_build_transition_endpoints. */
struct s_transition_surface
{
    short type, next;
    word vertices[4];
    byte unknown0c[2];
    word destination_node;
    short source_output, destination_output;
};
/* The animation helpers read this block before probing the ground but do not use the pointer. */
struct s_transition_path_block
{
    byte unknown00[0xc4];
    long count;
    s_pathfinding_data *data;
};

/* a whole collision result, as path_probe_ground_along_axis reads fields near its end */
struct s_transition_collision
{
    s_collision_test_result prefix;
};

// Whether a jump of the type gets from start to end: the drop must be below the type's limit, and its launch
// speed must be enough for the arc. With a second pair of points the jump must be possible for both.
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

// The launch speed of a jump type (0 to 5), or 0 for any other type.
// @retail 0x26f290
real path_get_jump_speed(short type)
{
    real result = 0.f;
    s_transition_globals *globals = (s_transition_globals *)g_globals_tag;
    if (type >= 0 && type < 6 && globals && globals->count > 0)
        result = globals->settings->speeds[type];
    return result;
}

// Whether the height from start to end is within the range of a climb type that the settings allow. Only
// types 1 and 2 (bits 11 and 12 of the marker flags) are tested; type 0 (bit 10) is masked out.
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

// Whether the height from start to end is within the range of a vault type that the settings allow (bits 0
// and 1 of the marker flags).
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

// Whether the marker's forward axis is within about 18 degrees of straight up.
// @retail 0x26f8f0
bool path_marker_is_upright(s_object_marker const *marker)
{
    bool result = false;
    if (g_real_math_up3d->k * marker->matrix.forward.k + g_real_math_up3d->j * marker->matrix.forward.j +
        marker->matrix.forward.i * g_real_math_up3d->i > 0.95f)
        result = true;
    return result;
}

// Collects the object's vault markers of the kinds the flags allow (bits 0 and 1) and returns how many.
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

// Collects the object's leap markers of the kinds the flags allow (bits 5 to 7) and returns how many.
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

// Collects the object's climb markers of the kinds the flags allow (bits 11 and 12) and returns how many.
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

static inline void point_along_vector(point3f const *point, vector3f const *vector, real t, point3f *result)
{
    result->x = vector->i * t + point->x;
    result->y = vector->j * t + point->y;
    result->z = vector->k * t + point->z;
}

// The point of a marker's span nearest to a position. The span starts at the marker and runs along its up
// axis for the length of its scale. The point keeps the margin from both ends if the span is longer than two
// margins. Always returns true.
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
            /* The repeated clamp matches the original's code. */
            if (distance < 0.f) distance = 0.f;
            else if (distance > marker->scale) distance = marker->scale;
        }
        point_along_vector(&marker->matrix.position, &marker->matrix.up, distance, out);
    }
    else
        *out = marker->matrix.position;
    return true;
}

// Picks the upright leap marker of an object whose start is nearest to the actor and copies it to path, which
// is an s_object_marker. point, if given, gets the point of its span nearest to the actor; distance is the
// margin to keep from the span's ends. False when the object has no such marker.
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

static __forceinline void scale_vector3d_bx(vector3f const *vector, real scale, vector3f *result)
{
    result->i = vector->i * scale;
    result->j = vector->j * scale;
    result->k = vector->k * scale;
}

/* Segments with squared length at most 0.0001 count as a single point at the start. */
static __forceinline real distance_squared_segment_bx(point3f const *start, vector3f const *segment, point3f const *point)
{
    real squared_distance;
    real length_squared = segment->k * segment->k + segment->j * segment->j + segment->i * segment->i;
    if (length_squared > 0.0001f)
    {
        /* Written this way to match the original's code. */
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

// Picks the upright climb marker of an object whose span is nearest to the actor. The parameters mean the
// same as those of path_choose_leap_marker, and out gets the marker.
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

// Picks the upright vault marker with the lowest weighted distance from the actor to its projection.
// The distance counts once along either direction of the marker's left axis and three times perpendicular
// to it. As in path_choose_leap_marker, distance sets the end margin and point receives the projection.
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

// The world transform a unit has at the start of an animation that is placed at a position and facing. False
// when the unit has no such animation.
// @retail 0x270240
bool path_build_animation_start_transform(long object_index, long mode, long set, point3f const *position,
    vector3f const *forward, transform4x3f *out)
{
    bool result = false;
    /* Written this way to match the original's code. */
    struct { transform4x3f local, world; } matrices;
    if (unit_animation_get_start_matrix(object_index, mode, set, 3, &matrices.local, false))
    {
        matrix4x3_from_position_and_axes(&matrices.world, position, forward, g_real_math_up3d);
        matrix4x3_concatenate(&matrices.world, &matrices.local, out);
        result = true;
    }
    return result;
}

// Places the second animation so the unit starts both animations at the same position and facing.
// Optional outputs give the second placement and its ground probe. If the probe misses, location gets
// the placement as an s_path_node_position and node_index gets NONE. Both animations must be available.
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

// Where the actor's unit has to stand to start an animation placed at position and forward; without an actor,
// the position itself. The outputs are those of path_align_animation_starts.
// @retail 0x270400
bool path_get_animation_start_location(long actor_index, long mode, long set, point3f const *position,
    vector3f const *forward, point3f *out_position, long *location, vector3f *out_forward, long *node_index)
{
    /* Written this way to match the original's code. */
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

// Writes the start point and sector to entry and parent_node_index_out, and the end to out and
// out_node_index. Returns false for unsupported surface types or a jump without a parent point.
// @retail 0x26f3f0
bool path_build_transition_endpoints(long actor_index, s_path_node_position const *entry, s_path_search_state *state,
    s_pathfinding_data *pathfinding, long surface_index, s_path_node_position const *parent_point, long parent_node_index,
    long *parent_node_index_out, s_path_node_position *out, long *out_node_index)
{
    /* The caller passes the entry point of its own search node, which is meant to be changed here. */
    s_path_node_position *start_out = const_cast<s_path_node_position *>(entry);
    s_transition_surface *surface = (s_transition_surface *)&pathfinding->surfaces[surface_index];
    bool volatile result = false;
    switch (surface->type)
    {
    case 1:
    case 6:
        /* Jumps use the same fraction along the takeoff and landing segments. The parent projects onto
           the takeoff segment at least one radius from each end, or halfway if it is too short.
           If either segment has zero length, both points come from the first vertex of their segment. */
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
        /* A climb starts at the ground probe for the animation, or at the parent point if there is
           no actor or the animation is unavailable. */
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
        /* A vertical move uses the animation's ground probe. Without an actor the probe starts from
           the destination. A missing animation calls for a trace up to 0.2 units along the move direction. */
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
