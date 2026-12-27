/* The actor steers around nearby objects represented by circles on the ground plane.
   Overlapping circles form groups for avoidance. Path smoothing skips unnecessary steps
   and finds waypoints around the corners of closed sectors.
   A sector is a patch of ground, closed here if the actor cannot walk on it.
   Start at obstacle_list_collect_nearby for obstacles and path_smooth_steps at the end for smoothing.
   Left and right are as seen from above: the left of a direction (x, y) is (-y, x). */

#include "ai_team_sides.h"
#include "angles.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "path_obstacles_and_smoothing.h"
#include "vector_magnitudes.h"
#include "vector2f_products.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>
#include "path_node_bindings.h"
#include "sound_level_constants.h"
#include "new_hud_player_icon.h"
#include "simulation_entity_create.h"
#include "object_transforms.h"
#include "structure_location.h"
#include "path_transitions.h"
#include "actor_props.h"
#include "vector_angle_and_perpendicular.h"

// @flags /O2 /arch:SSE /Gr

#include "ai_actor.h"
#include "path.h"
#include "object_markers.h"
#include "object_tag_definitions.h"
#include "props.h"
#include "object_queries.h"
#include "matrix_products.h"
#include "havok_components.h"
#include "scenario_flocks.h"
#include "machine_object_type.h"
#include "unit_record.h"
#include "bit_vector.h"

enum
{
	k_obstacle_bit_vector_words = 2,
	k_maximum_boundary_vertex_steps = 50,
};

#define k_obstacle_tangent_clearance_margin 0.00390625f

#define k_maximum_smooth_distance_squared 400.0f
#define k_cosine_45_degrees 0.70710677f
#define k_maximum_nearby_objects 128

#define k_vault_approach_cosine 0.95f
#define k_marker_approach_cosine 0.9f
#define k_obstacle_location_raise 0.05f
#define k_vault_span_extension 0.2f
#define k_leap_span_margin 0.1f
#define k_friendly_vehicle_clearance 4.0f
#define k_obstacle_vertical_threshold 0.2f
#define k_obstacle_vertical_weight_squared 4.0f
#define k_retry_biped_speed 2.0f
#define k_corner_cross_tolerance 0.0001f
#define k_corner_side_tolerance 0.001
#define k_path_corner_clearance 0.05
#define k_corner_maximum_distance_factor_squared 4.0f

/* Flag bits on an object, a biped's vitality flags and an object definition that exclude an object
   from obstacles. With restricted_spheres only spheres with k_obstacle_sphere_on_restricted_object_flag count. */
struct s_obstacle_object_flags
{
	dword : 22;
	dword restricted_spheres : 1;
	dword no_obstacle : 1;
	dword : 8;
};

struct s_obstacle_unit_flags
{
	word : 2;
	word no_obstacle : 1;
	word : 13;
};

struct s_obstacle_definition_flags
{
	word : 3;
	word no_obstacle : 1;
	word : 12;
};

#define k_object_ai_destructible_flag 2 /* in the flags of s_object_ai_properties */

/* Short view of s_object_ai_properties. The path search tests the destructible bit in a word.
   The skipped bytes include the dialogue kind. Using the full record here changes the generated code. */
struct s_obstacle_ai_properties
{
	word flags; /* The low byte is flags_low there. */
	byte unused_before_obstacle_priority[0xc - 2];
	short obstacle_priority;
};

/* Flags of an obstacle sphere */
#define k_obstacle_sphere_on_clear_machine_flag 1 /* counts even on a machine whose other spheres do not */
#define k_obstacle_sphere_for_vehicles_flag 2 /* counts only for an actor in a vehicle */
#define k_obstacle_sphere_on_restricted_object_flag 4 /* counts even on an object with restricted_spheres set */

/* An obstacle sphere in a collision model */
struct s_obstacle_sphere
{
	short node;
	word flags;
	point3f center;
	real radius;
};

/* Short view of a collision model */
struct s_obstacle_collision_model_view
{
	byte unused_before_sphere_count[0x24];
	long count;
	s_obstacle_sphere *spheres;
};

static inline real dot_product2d(point2f const *a, point2f const *b)
{
	return a->x * b->x + a->y * b->y;
}

static inline real length_sq2f(point2f const *v)
{
	return v->x * v->x + v->y * v->y;
}

/* Sets the bit at index. Unlike bit_vector_set in bit_vector.h, this helper cannot clear a bit. */
static inline void bit_vector_set(dword *bits, long index)
{
	bits[index >> k_bit_vector_dword_shift] |= 1 << (index & k_bit_vector_dword_mask);
}

/* Writes the right and left tangent directions to a circle and the distance to either point of contact.
   direction points toward the center and distance is the distance to it. From inside the circle the
   directions are perpendicular to direction and the tangent length is zero. */
// @retail 0x2c0c40
void tangent_directions(point2f const *direction, point2f *right_direction, point2f *left_direction, real distance, real radius, real *tangent_length)
{
	real sine = 1.0f;
	real cosine;
	real negative_sine;

	if (distance > 0.0f)
	{
		sine = radius / distance;
		if (sine > 1.0f)
		{
			sine = 1.0f;
		}
	}
	cosine = (real)sqrt(1.0f - sine * sine);
	negative_sine = 0.0f - sine;
	point2f_set(right_direction, direction->x * cosine - negative_sine * direction->y,
		direction->x * negative_sine + cosine * direction->y);
#if GAME_BUILD
	/* The original does not round the products of the second pair before adding them, but it does round those
	   of the first pair. The PC version follows that. */
	point2f_set(left_direction, (real)((double)cosine * direction->x - (double)sine * direction->y),
		(real)((double)direction->x * sine + (double)cosine * direction->y));
#else
	point2f_set(left_direction, cosine * direction->x - sine * direction->y,
		direction->x * sine + cosine * direction->y);
#endif
	*tangent_length = cosine * distance;
}

/* Normalizes a vector in place and returns its length, or 0 when that is below 0.0001. */
#if GAME_BUILD
/* The original rounds neither the sum of the squares nor the root before testing it, and the PC version does
   the same. kept_y is the second part as the original still holds it: the difference of the two points before
   rounding, or the vector's own part where it has been stored first. */
static inline real path_normalize_planar_direction(point2f *v, double kept_y)
{
	double root = sqrt(kept_y * v->y + (double)v->x * v->x);
	real magnitude = (real)root;

	if (fabs(root) < k_real_math_minimum_length)
	{
#else
static inline real path_normalize_planar_direction(point2f *v)
{
	real magnitude = (real)sqrt(length_sq2f(v));

	if (fabs(magnitude) < k_real_math_minimum_length)
	{
#endif
		magnitude = 0.0f;
	}
	else
	{
		real inverse = 1.0f / magnitude;

		v->x *= inverse;
		v->y *= inverse;
	}
	return magnitude;
}

/* Writes the directions to pass on either side of the obstacle and the distance to the points of contact.
   The obstacle grows by radius plus 1/256. Within 0.0001 of its center, the right direction is -y,
   the left direction is +y and the tangent length is zero. */
// @retail 0x2c1d90
void obstacle_tangent_directions(point2f const *point, s_obstacle_list const *list, short index, real radius,
	point2f *right_direction, point2f *left_direction, real *tangent_length)
{
	s_obstacle const *obstacle = &list->obstacles[index];
	point2f direction;
	real distance;

	vector2d_from_points2d(point, &obstacle->center, &direction);
#if GAME_BUILD
	distance = path_normalize_planar_direction(&direction, (double)obstacle->center.y - point->y);
#else
	distance = path_normalize_planar_direction(&direction);
#endif
	if (distance > 0.0f)
	{
		tangent_directions(&direction, right_direction, left_direction, distance,
			obstacle->radius + radius + k_obstacle_tangent_clearance_margin, tangent_length);
	}
	else
	{
		right_direction->x = 0.0f;
		right_direction->y = -1.0f;
		left_direction->x = 0.0f;
		left_direction->y = 1.0f;
		*tangent_length = 0.0f;
	}
}

/* Returns true if it adds an ungrouped obstacle and counts its flags at insertion.
   Returns false if the list is full. */
// @retail 0x2c0d00
bool obstacle_list_add(s_obstacle_list *list, word flags, point2f const *center, long object_index, real radius)
{
	s_obstacle *obstacle;

	if (list->count == k_obstacle_list_capacity)
	{
		return false;
	}
	obstacle = &list->obstacles[list->count++];
	if (flags & k_obstacle_flag_ignore_on_retry)
	{
		list->ignorable_count++;
	}
	if (flags & k_obstacle_flag_destructible)
	{
		list->destructible_count++;
	}
	obstacle->flags = flags;
	obstacle->group = NONE;
	obstacle->object_index = object_index;
	point2f_set(&obstacle->center, center->x, center->y);
	obstacle->radius = radius;
	return true;
}

/* These object fields determine which collision-model obstacle spheres count and how large they are. */
struct s_obstacle_object_view
{
	long definition_index;
	s_obstacle_object_flags flags;
	byte unknown008[0x28 - 0x8];
	s_location location;
	point3f center;
	real radius;
	byte unknown040[0x88 - 0x40];
	vector3f velocity;
	byte unknown094[0xaa - 0x94];
	char type;
	byte unknown0ab[0xb4 - 0xab];
	long component_index;
	byte unknown0b8[0xec - 0xb8];
	real body_vitality;
	byte unknown0f0[0x10a - 0xf0];
	s_obstacle_unit_flags unit_flags;
	byte unknown10c[0x12c - 0x10c];
	long actor_index;
	byte unknown130[0x138 - 0x130];
	short team;
	byte unknown13a[2];
	long player_index;
	real machine_open_fraction;
	byte unknown144[0x1cc - 0x144];
	byte machine_flags;
	byte unknown1cd[0x248 - 0x1cd];
	long driver_index;
	byte unknown24c[0x3dc - 0x24c];
	char physics_mode;
	byte unknown3dd[0x448 - 0x3dd];
	long support_object_index;
};

/* Two flags of a machine definition decide when a machine is out of the way. Then only its spheres with
   k_obstacle_sphere_on_clear_machine_flag count. */
#define k_machine_is_obstacle_flag 1 /* without it the machine is always out of the way */
#define k_machine_is_clear_when_open_flag 2 /* out of the way while it is open or can open by itself */

/* Short view of a machine definition */
struct s_obstacle_device_definition
{
	byte unknown000[0x11e];
	word machine_flags;
};

static inline s_obstacle_object_view *obstacle_object_get(long object_index)
{
	return (s_obstacle_object_view *)ai_object_get(object_index);
}

/* Appends circles for nearby objects in the actor's way to the caller's obstacle lists.
   Initialize the lists before calling. Each holds up to 64 circles on the ground plane.
   The circles come from the obstacle spheres in the objects' collision models.
   Objects the actor can smash, vault or otherwise act on go into blocking_obstacles.
   So do friendly vehicles driving ahead when the actor is in a vehicle.
   If blocking_obstacles is NULL, the function skips these objects.
   The other objects in the way go into obstacles. Requires non-NULL settings. */
// @retail 0x2c0d60
void __stdcall obstacle_list_collect_nearby(long actor_index, byte flags, s_path_settings const *settings,
    s_obstacle_list *obstacles, s_obstacle_list *blocking_obstacles, point3f const *position, real radius,
    vector3f const *direction, vector3f const *actor_forward, long unit_index, long ignore_index)
{
    short ignore_priority = 0;
    short smash_priority = 0;
    short minimum_jump_priority = 0;
    short maximum_jump_priority = 0;
    s_obstacle_object_view *self_unit = NULL;
    s_actor_view *actor = NULL;
    bool straight = true;
    bool aligned = true;
    bool has_vehicle = false;
    if (actor_index != NONE)
    {
        actor = actor_get(actor_index);
        s_obstacle_object_view *unit = obstacle_object_get(actor->unit_index);
        /* When the caller supplies the actor's facing direction, smashing, leaping and climbing
           require the proposed direction to be less than 30 degrees from it.
           Vaulting allows about 18 degrees. */
        if (actor_forward)
        {
            real dot = dot3f(direction, actor_forward);
            straight = dot > k_vault_approach_cosine;
            aligned = dot > k_cosine_30_degrees;
        }
        has_vehicle = actor->vehicle_index != NONE;
        if (unit->type == _object_kind_biped)
            self_unit = unit;
        /* Bits 0, 1 and 2 enable the priority limits for ignoring, jumping over and smashing objects. */
        if (settings)
        {
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_ignore)) ignore_priority = settings->max_ignore_priority;
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_smash)) smash_priority = settings->max_smash_priority;
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_jump))
            {
                minimum_jump_priority = settings->min_jump_priority;
                maximum_jump_priority = settings->max_jump_priority;
            }
        }
    }
    else
    {
        straight = true;
    }

    // Without a unit, a slightly raised point identifies the search location.
    s_location location;
    if (unit_index != NONE) // the eight bytes of the location are copied as one number to match the original's code
        *(__int64 *)&location = *(__int64 *)&obstacle_object_get(unit_index)->location;
    else
    {
        point3f raised;
        vector3f_add_scaled((vector3f const *)position, g_real_math_up3d, k_obstacle_location_raise, (vector3f *)&raised);
        location_find_for_position(&location, &raised);
    }
    long object_indices[k_maximum_nearby_objects];
    short object_count = objects_search_by_radius(k_search_collidable_objects_flag,
        k_object_units_scenery_machines_crates_mask, &location, position, radius, object_indices, k_maximum_nearby_objects);
    s_object_marker vault_markers[k_maximum_transition_markers];
    s_object_marker leap_markers[k_maximum_transition_markers];
    s_object_marker climb_markers[k_maximum_transition_markers];
    for (short i = 0; i < object_count; ++i)
    {
        long object_index = object_indices[i];
        s_obstacle_object_view *object = obstacle_object_get(object_index);
        real inflation = 0.0f;
        bool skip_classification = false;
        bool only_marked_spheres = false;
        bool restricted_spheres = false;
        if (object_index == unit_index || object_index == ignore_index)
            continue;
        if (TEST_FIELD_BIT(object->flags.restricted_spheres))
            restricted_spheres = true;
        else if (TEST_FIELD_BIT(object->flags.no_obstacle))
            continue;
        if (object_or_parent_hidden(object_index))
            continue;
        // The biped can ignore the object it stands on.
        if (self_unit && self_unit->physics_mode == _biped_physics_walking && object_index == self_unit->support_object_index)
            continue;
        long type = obstacle_object_get(object_index)->type;
        if (type == _object_kind_biped)
        {
            if (TEST_FIELD_BIT(obstacle_object_get(object_index)->unit_flags.no_obstacle))
                continue;
            if (actor_index != NONE)
            {
                // Skip a biped if the actor has a reference to it but has yet to perceive it.
                long reference_index = actor_resolve_object_prop(object_index, actor_index, false);
                if (reference_index != NONE && prop_ref_get(reference_index)->state < _prop_perceived)
                    continue;
            }
            long other_actor_index = object->actor_index;
            if (other_actor_index != NONE)
            {
                s_actor_view *other = actor_get(other_actor_index);
                bool enemy = actor && game_is_team_hostile(other->team, actor->team);
                // Actors on foot can ignore bipeds moving away from them.
                if (other->is_moving && (!actor || actor->vehicle_index == NONE))
                {
                    point3f center;
                    object_get_world_position(object_index, &center);
                    vector3f offset;
                    vector3d_from_points3d(position, &center, &offset);
                    if (vector3f_normalize_get_length(&offset) > 0.0f)
                    {
                        real dot = dot3f(&offset, &other->path_direction);
                        if (dot > magnitude3d(&other->path_direction) * k_cosine_45_degrees)
                            continue;
                    }
                }
                // Drivers give friendly bipeds extra room.
                if (actor)
                {
                    if (actor->vehicle_index != NONE && !enemy)
                        inflation = 1.0f;
                    else if (enemy && actor->is_close_approach_enabled)
                        inflation = 0.5f;
                }
                skip_classification = !enemy;
            }
            else if (actor && object->player_index != NONE)
            {
                bool enemy = team_is_enemy(actor->team, k_ai_player_team);
                if (actor->vehicle_index != NONE && !enemy)
                    inflation = 1.0f;
                else if (enemy && actor->is_close_approach_enabled)
                    inflation = 0.5f;
                skip_classification = !enemy;
            }
        }
        else if (type == _object_kind_vehicle)
        {
            if (actor && actor->vehicle_index == NONE)
            {
                short team = obstacle_object_get(object_index)->team;
                if (team == actor->team || !game_is_team_hostile(team, actor->team))
                    skip_classification = true;
            }
        }
        else if (type == _object_kind_machine)
        {
            s_obstacle_device_definition const *device = (s_obstacle_device_definition const *)
                g_tag_instances[obstacle_object_get(object_index)->definition_index & k_tag_index_mask].bytes;
            /* A door at 1 is fully open. */
            if (!(device->machine_flags & k_machine_is_obstacle_flag) ||
                ((device->machine_flags & k_machine_is_clear_when_open_flag) &&
                    (obstacle_object_get(object_index)->machine_open_fraction == 1.0f ||
                        !(obstacle_object_get(object_index)->machine_flags & k_machine_not_automatic_flag))))
                only_marked_spheres = true;
        }
        else if (type == _object_kind_crate)
        {
            // A crate whose bodies all have level 0 or 1 is not in the way.
            long component_index = obstacle_object_get(object_index)->component_index;
            if (component_index != NONE && havok_component_get(component_index)->maximum_body_level <= 1)
                continue;
        }
        real object_radius = object->radius + radius;
        vector3f offset;
        vector3d_from_points3d(position, &object->center, &offset);
        real distance_squared = length_sq3f(&offset);
        if (!(distance_squared <= object_radius * object_radius))
            continue;
        s_object_definition const *definition =
            (s_object_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
        // The bit field picks out the exclusion bit in the definition flags.
        if (TEST_FIELD_BIT(((s_obstacle_definition_flags const *)&definition->flags)->no_obstacle))
            continue;
        s_obstacle_ai_properties *ai_properties = NULL;
        bool blocking = false;
        dword obstacle_flags = 0;
        dword sphere_flags = 0;
        bool is_intact = true;

        // The actor avoids repeating a maneuver at the same obstacle.
        if (settings->transition_object_index != object_index && !skip_classification)
        {
            short priority = 0;
            if (definition->ai_properties.count > 0)
            {
                ai_properties = (s_obstacle_ai_properties *)definition->ai_properties.address;
                if ((ai_properties->flags & k_object_ai_destructible_flag) && object->body_vitality <= 0.0f)
                    is_intact = false;
                else
                    priority = ai_properties->obstacle_priority;
            }
            // The physics body supplies the priority when the tag gives none.
            if (priority == 0)
            {
                long component_index = object->component_index;
                if (component_index != NONE)
                    priority = havok_component_get(component_index)->maximum_body_level;
                if (!is_intact)
                    continue;
            }
            if (priority > 0)
            {
                if (ignore_priority >= priority)
                    continue;
                if (smash_priority >= priority && aligned)
                {
                    obstacle_flags = k_obstacle_flag_smashable;
                    blocking = true;
                }
                else if (minimum_jump_priority <= priority && maximum_jump_priority >= priority &&
                    object->type != _object_kind_biped)
                {
                    obstacle_flags = k_obstacle_flag_jumpable;
                    blocking = true;
                }
            }
            /* A marker is a named position and orientation on the object.
               Bits 3, 4 and 5 enable the checks for vault, leap and climb markers, respectively. */
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_vault) && straight)
            {
                short count = path_collect_vault_markers(object_index, vault_markers, k_maximum_transition_markers, (word)settings->marker_flags);
                for (short m = 0; m < count; ++m)
                {
                    s_object_marker const *marker = &vault_markers[m];
                    if (path_marker_is_upright(marker))
                    {
                        vector3f offset;
                        vector3d_from_points3d(&marker->matrix.position, position, &offset);
                        real dot = dot3f(&marker->matrix.up, &offset);
                        if (dot >= -k_vault_span_extension && dot < marker->scale + k_vault_span_extension &&
                            fabs(dot3f(&marker->matrix.left, direction)) >= k_marker_approach_cosine)
                        {
                            obstacle_flags |= k_obstacle_flag_vaultable;
                            blocking = true;
                            break;
                        }
                    }
                }
            }
            // A leap needs room inside both ends of the marker.
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_leap) && aligned)
            {
                short count = path_collect_leap_markers(object_index, leap_markers, k_maximum_transition_markers, (word)settings->marker_flags);
                for (short m = 0; m < count; ++m)
                {
                    s_object_marker const *marker = &leap_markers[m];
                    if (path_marker_is_upright(marker))
                    {
                        vector3f offset;
                        vector3d_from_points3d(&marker->matrix.position, position, &offset);
                        real dot = dot3f(&marker->matrix.up, &offset);
                        if (dot >= k_leap_span_margin && dot < marker->scale - k_leap_span_margin &&
                            fabs(dot3f(&marker->matrix.left, direction)) >= k_marker_approach_cosine)
                        {
                            obstacle_flags |= k_obstacle_flag_leapable;
                            blocking = true;
                            break;
                        }
                    }
                }
            }
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_climb) && aligned)
            {
                short count = path_collect_climb_markers(object_index, climb_markers, k_maximum_transition_markers, (word)settings->marker_flags);
                for (short m = 0; m < count; ++m)
                {
                    if (path_marker_is_upright(&climb_markers[m]))
                    {
                        obstacle_flags |= k_obstacle_flag_climbable;
                        blocking = true;
                        break;
                    }
                }
            }
            // Drivers leave extra space behind friendly vehicles moving ahead.
            if (actor && actor->vehicle_index != NONE && ((1 << object->type) & k_object_unit_mask))
            {
                point3f center;
                object_get_world_position(object_index, &center);
                vector3f offset;
                vector3d_from_points3d(position, &center, &offset);
                real dot = dot3f_kij(&offset, direction);
                if (dot > 0.0f && object->driver_index != NONE)
                {
                    short team = object->team;
                    if (team == actor->team || !game_is_team_hostile(team, actor->team))
                    {
                        long vehicle_actor_index = obstacle_object_get(object->driver_index)->actor_index;
                        s_actor_view *vehicle_actor = NULL;
                        if (vehicle_actor_index != NONE)
                            vehicle_actor = actor_get(vehicle_actor_index);
                        if ((vehicle_actor_index != NONE && vehicle_actor->is_moving &&
                                vector3d_dot_product_zyx(&vehicle_actor->path_direction, direction) > 0.0f) ||
                            vector3d_dot_product_zyx(&object->velocity, direction) > 0.0f)
                        {
                            obstacle_flags |= k_obstacle_flag_friendly_vehicle;
                            blocking = true;
                            inflation = k_friendly_vehicle_clearance;
                        }
                    }
                }
            }
            /* Bit 6 marks destructible objects only in the ordinary obstacle list. */
            if (ai_properties && TEST_FIELD_BIT(flags & k_obstacle_collect_destructible) &&
                (ai_properties->flags & k_object_ai_destructible_flag))
                sphere_flags = k_obstacle_flag_destructible;
        }
        if (definition->model_tag_index == NONE)
            continue;

        // The model tag begins with references. The second is the collision model (collision_model_index of
        // s_model_tag_view). It is read as a reference to match the original's code.
        s_tag_reference const *model =
            (s_tag_reference const *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
        if (model[1].tag_index == NONE)
            continue;
        s_obstacle_collision_model_view *collision_model =
            (s_obstacle_collision_model_view *)g_tag_instances[model[1].tag_index & k_tag_index_mask].bytes;
        if (collision_model->count <= 0)
            continue;
        transform4x3f object_matrix;
        object_compute_world_transform(object_index, &object_matrix);

        for (short s = 0; s < collision_model->count; ++s)
        {
            s_obstacle_sphere const *sphere = &collision_model->spheres[s];
            if ((only_marked_spheres && !(collision_model->spheres[s].flags & k_obstacle_sphere_on_clear_machine_flag)) ||
                (restricted_spheres && !(collision_model->spheres[s].flags & k_obstacle_sphere_on_restricted_object_flag)) ||
                (!has_vehicle && (collision_model->spheres[s].flags & k_obstacle_sphere_for_vehicles_flag)))
                continue;
            // Each sphere follows its model node or the whole object.
            point3f center;
            real bounding_reach;
            if (collision_model->spheres[s].node != NONE)
            {
                transform4x3f *matrix = object_node_transform(object_index, collision_model->spheres[s].node);
                transform4x3f_apply_point(matrix, &sphere->center, &center);
                bounding_reach = sphere->radius * matrix->scale;
            }
            else
            {
                transform4x3f_apply_point(&object_matrix, &sphere->center, &center);
                bounding_reach = sphere->radius * object_matrix.scale;
            }
            if (position->z > center.z + bounding_reach + g_math_real_one && direction->k > -k_obstacle_vertical_threshold)
                continue;
            if (center.z - bounding_reach - g_math_real_one > position->z && direction->k < k_obstacle_vertical_threshold)
                continue;
            vector3f difference;
            vector3d_from_points3d(position, &center, &difference);
            /* The radius test doubles vertical separation before squaring it. */
            real squared = difference.i * difference.i + difference.j * difference.j +
                difference.k * difference.k * k_obstacle_vertical_weight_squared;
            if (!(squared <= (bounding_reach + radius) * (bounding_reach + radius)))
                continue;
            // A second attempt can ignore fast bipeds moving ahead.
            dword ordinary_obstacle_flags = 0;
            if (object->type == _object_kind_biped)
            {
                real dot = dot3f(&difference, direction);
                if (dot > 0.0f && vector3d_dot_product_zyx(&object->velocity, direction) > k_retry_biped_speed)
                    ordinary_obstacle_flags = k_obstacle_flag_ignore_on_retry;
            }
            ordinary_obstacle_flags |= sphere_flags | obstacle_flags;
            if (blocking)
            {
                if (blocking_obstacles)
                    obstacle_list_add(blocking_obstacles, (word)obstacle_flags, (point2f const *)&center,
                        object_index, bounding_reach + inflation);
            }
            else
                obstacle_list_add(obstacles, (word)ordinary_obstacle_flags, (point2f const *)&center, object_index, bounding_reach + inflation);
        }
    }
}

/* Returns the list index of the first circle that contains the point after expansion by radius.
   The rim counts. Skips ignore_index and returns NONE if no circle qualifies. */
// @retail 0x2c1c00
short obstacle_list_find_containing(s_obstacle_list const *list, short ignore_index, point2f const *point, real radius)
{
	short count = list->count;

	for (short i = 0; i < count; i++)
	{
		if (i != ignore_index)
		{
			s_obstacle const *obstacle = &list->obstacles[i];
			point2f offset;
			real distance;
			real distance_squared;

			distance = obstacle->radius + radius;
			vector2d_from_points2d(point, &obstacle->center, &offset);
			distance_squared = length_sq2f(&offset);
			if (distance_squared <= distance * distance)
			{
				return i;
			}
		}
	}
	return NONE;
}

/* Returns true if the ray hits an expanded circle strictly before maximum_distance and writes
   the nearest hit. Supply a unit direction. Each circle grows by radius.
   Only centers strictly ahead count, even for a circle containing the origin, which gives a hit
   at distance zero. ignore_flagged skips obstacles with bit 0 set. */
// @retail 0x2c1c70
bool obstacle_list_cast_ray(s_obstacle_list const *list, short ignore_index, point2f const *origin, point2f const *direction,
	real radius, real maximum_distance, bool ignore_flagged, s_obstacle_hit *hit)
{
	hit->distance = maximum_distance;
	hit->index = NONE;
	hit->group = NONE;
	for (short i = 0; i < list->count; i++)
	{
		if (i != ignore_index)
		{
			s_obstacle const *obstacle = &list->obstacles[i];

			if (!ignore_flagged || !(obstacle->flags & k_obstacle_flag_ignore_on_retry))
			{
				point2f offset;
				real along;
				real distance;

				// The expanded circle leaves room for the actor.
				vector2d_from_points2d(origin, &obstacle->center, &offset);
				distance = obstacle->radius + radius;
				along = dot_product2d(direction, &offset);
				if (along > 0.0f)
				{
					real outside = length_sq2f(&offset) - distance * distance;
					real hit_distance;

					if (outside <= 0.0f)
					{
						hit_distance = 0.0f;
					}
					else
					{
						// The nearer intersection marks where the actor first touches the obstacle.
						real discriminant = along * along - outside;

						if (discriminant >= 0.0f)
						{
							hit_distance = (real)(along - sqrt(discriminant));
						}
						else
						{
							continue;
						}
					}
					if (hit->distance > hit_distance)
					{
						hit->distance = hit_distance;
						hit->index = i;
						hit->group = obstacle->group;
					}
				}
			}
		}
	}
	return hit->index != NONE;
}

/* Marks in bits the first obstacle and those that overlap it, directly or through others, each grown by the
   radius. */
// @retail 0x2c1e70
void obstacle_list_flood(short first_index, dword *bits, real radius, s_obstacle_list const *list)
{
	memset(bits, 0, ((list->count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
	if (first_index != NONE)
	{
		short stack[k_obstacle_list_capacity];
		short stack_count;

		bit_vector_set(bits, first_index);
		stack[0] = first_index;
		stack_count = 1;
		do
		{
			s_obstacle const *current = &list->obstacles[stack[--stack_count]];

			for (short i = 0; i < list->count; i++)
			{
				if (!bit_vector_test(bits, i))
				{
					point2f offset;
					s_obstacle const *other = &list->obstacles[i];
					real distance;
					real other_radius = other->radius;
					distance = (current->radius + radius) + (other_radius + radius);
					vector2d_from_points2d(&current->center, &other->center, &offset);
					distance *= distance;
					real offset_length_squared = offset.x * offset.x;
					offset_length_squared += offset.y * offset.y;
					if (offset_length_squared <= distance)
					{
						bit_vector_set(bits, i);
						stack[stack_count++] = i;
					}
				}
			}
		}
		while (stack_count > 0);
	}
}

/* Numbers the groups of obstacles that overlap when each is grown by the radius. */
// @retail 0x2c1fb0
void obstacle_list_group(s_obstacle_list *list, real radius)
{
	short i;

	list->group_count = 0;
	for (i = 0; i < list->count; i++)
	{
		list->obstacles[i].group = NONE;
	}
	for (i = 0; i < list->count; i++)
	{
		if (list->obstacles[i].group == NONE)
		{
			dword bits[k_obstacle_bit_vector_words];
			short group = list->group_count++;

			obstacle_list_flood(i, bits, radius, list);
			for (short j = 0; j < list->count; j++)
			{
				if (bit_vector_test(bits, j))
				{
					list->obstacles[j].group = group;
				}
			}
		}
	}
}

point2f const *g_real_math_unit_j2d = &g_matrix4x3_identity_transform.left.xy;

PRIVATE __forceinline void path_scale_offset_direction(real scale, point2f const *v, point2f *out)
{
	out->x = scale * v->x;
	out->y = v->y * scale;
}

/* Normalizes a vector in place and returns its length. A vector shorter than 0.0001 stays as it is and gives 0.
   The threshold and the rounding of the PC version are those of path_normalize_planar_direction. */
#if GAME_BUILD
PRIVATE __forceinline real path_normalize_offset_direction(point2f *v, double kept_y)
{
    double root = sqrt(kept_y * v->y + (double)v->x * v->x);
    real magnitude = (real)root;
    if (fabs(root) < k_real_math_minimum_length)
        magnitude = 0.0f;
#else
PRIVATE __forceinline real path_normalize_offset_direction(point2f *v)
{
    real magnitude = (real)sqrt(length_sq2f(v));
    if (fabs(magnitude) < k_real_math_minimum_length)
        magnitude = 0.0f;
#endif
	else
	{
		path_scale_offset_direction(1.0f / magnitude, v, v);
	}
	return magnitude;
}

/* Places a waypoint where two tangents of the circle around a corner meet. They touch it at points[0] and points[1].
   If the two radius vectors have a cross product below 0.0001 in magnitude or the intersection is over two radii away,
   the waypoint lies one radius beyond the first point, along the incoming direction (from previous to that point). An
   incoming vector shorter than 0.0001 defaults to +y. */
// @retail 0x2c2910
void path_corner_build_waypoint(point2f const *points, point2f const *center, point2f const *previous, real radius, point2f *result)
{
	/* Written this way to match the original's code. */
	struct s_candidate_x
	{
		static __forceinline real calculate(point2f const *center, point2f const *first_offset,
			point2f const *second_offset, real factor)
		{
			return center->x - (first_offset->y - second_offset->y) * factor;
		}
	};
	point2f first_offset;
	point2f second_offset;
	vector2d_from_points2d(center, &points[0], &first_offset);
	vector2d_from_points2d(center, &points[1], &second_offset);
	real cross = first_offset.x * second_offset.y - second_offset.x * first_offset.y;
	if (!(fabs(cross) < k_corner_cross_tolerance))
	{
		real factor = radius * radius / cross;
		real y = center->y + (first_offset.x - second_offset.x) * factor;
		real x = s_candidate_x::calculate(center, &first_offset, &second_offset, factor);
		result->x = x;
		result->y = y;
		point2f delta;
		vector2d_from_points2d(center, result, &delta);
		if (!(length_sq2f(&delta) > radius * radius * k_corner_maximum_distance_factor_squared))
		{
			return;
		}
	}
	point2f direction;
	point2f incoming_unit_direction;
	vector2d_from_points2d(previous, points, &direction);
#if GAME_BUILD
    /* As in path_normalize_planar_direction, the PC version keeps the unrounded y difference for one factor. */
    double root = sqrt(((double)points->y - previous->y) * direction.y + (double)direction.x * direction.x);
    real magnitude = (real)root;
    if (fabs(root) < k_real_math_minimum_length)
        magnitude = 0.0f;
#else
    real magnitude = (real)sqrt(length_sq2f(&direction));
    if (fabs(magnitude) < k_real_math_minimum_length)
        magnitude = 0.0f;
#endif
	else
	{
		path_scale_offset_direction(1.0f / magnitude, &direction, &incoming_unit_direction);
	}
	if (magnitude == 0.0f)
	{
		incoming_unit_direction = *g_real_math_unit_j2d;
	}
	result->x = points[0].x + incoming_unit_direction.x * radius;
	result->y = points[0].y + incoming_unit_direction.y * radius;
}

/* Finds where a tangent from the point touches the circle. Of the two, as one looks from the point toward the center,
   right_side selects the right one and false the left one. A point inside the circle gives the nearest point of the
   rim, except within 0.0001 of the center, which gives the rim's point along +y. */
// @retail 0x2c2740
void path_corner_get_tangent_point(point2f const *point, point2f const *center, real radius, bool right_side, point2f *result)
{
	point2f direction;
	vector2d_from_points2d(center, point, &direction);
	real distance_squared = length_sq2f(&direction);
	real factor = distance_squared > 0.0f ? radius / distance_squared : 0.0f;
	point2f candidates[2];
	real tangent_squared = distance_squared - radius * radius;
	if (tangent_squared > 0.0f)
	{
		real tangent = (real)sqrt(tangent_squared);
		candidates[0].x = center->x + (direction.y * tangent + direction.x * radius) * factor;
		candidates[0].y = center->y + (direction.y * radius - direction.x * tangent) * factor;
		candidates[1].x = center->x + (direction.x * radius - direction.y * tangent) * factor;
		candidates[1].y = center->y + (direction.x * tangent + direction.y * radius) * factor;
		point2f first_tangent;
		point2f second_tangent;
		vector2d_from_points2d(point, &candidates[0], &first_tangent);
		vector2d_from_points2d(point, &candidates[1], &second_tangent);
		long orientation = first_tangent.x * second_tangent.y - first_tangent.y * second_tangent.x > 0.0f ? 1 : 0;
		*result = candidates[orientation != right_side];
	}
	else
	{
		point2f offset;
		vector2d_from_points2d(center, point, &offset);
#if GAME_BUILD
        /* Here the PC version squares both rounded components and tests the unrounded root. */
        double root = sqrt((double)offset.y * offset.y + (double)offset.x * offset.x);
        real magnitude = (real)root;
        if (fabs(root) < k_real_math_minimum_length)
            magnitude = 0.0f;
#else
        real magnitude = (real)sqrt(length_sq2f(&offset));
        if (fabs(magnitude) < k_real_math_minimum_length)
            magnitude = 0.0f;
#endif
		else
		{
			path_scale_offset_direction(1.0f / magnitude, &offset, &candidates[0]);
		}
		if (magnitude == 0.0f)
		{
			candidates[0] = *g_real_math_unit_j2d;
		}
		result->x = center->x + candidates[0].x * radius;
		result->y = center->y + candidates[0].y * radius;
	}
}

#include "pathfinding_surfaces.h"

/* Returns whether an actor can walk on a sector: it exists, is walkable and does not lie on a broken surface. */
PRIVATE __forceinline bool path_sector_is_open(s_pathfinding_data const *pathfinding, long index)
{
	if (index == NONE || index == k_pathfinding_invalid_index)
	{
		return false;
	}
	return (pathfinding->nodes[index].flags & k_pathfinding_sector_walkable_flag) &&
		(!(pathfinding->nodes[index].flags & k_pathfinding_sector_breakable_flag) ||
			!pathfinding_sector_has_broken_surface(pathfinding, &pathfinding->nodes[index]));
}

/* Returns true if the sector on the given side of the edge exists, is walkable
   and does not lie on a broken surface. */
PRIVATE __forceinline bool path_edge_sector_is_open(s_pathfinding_data const *pathfinding, s_pathfinding_edge const *edge,
	long side)
{
	word index = edge->nodes[side];
	if (index == NONE || index == (word)NONE)
	{
		return false;
	}
	s_pathfinding_node const *node = &pathfinding->nodes[index];
	return (node->flags & k_pathfinding_sector_walkable_flag) &&
		(!(node->flags & k_pathfinding_sector_breakable_flag) || !pathfinding_sector_has_broken_surface(pathfinding, node));
}

/* Returns true if it finds a corner around the closed area behind edge_index and writes it to result.
   Look from the open side of the edge. right_side selects the right corner, false the left.
   The walk follows the boundary on that side until it turns away from the path of the given radius
   around origin. A portal is a type 0 surface record that joins two edges. It can lead the walk
   to another edge and restart the loop check.
   The search fails if neither side of the edge is open, the walk returns to its first vertex
   or circles a vertex, an edge is missing or the walk takes over 50 advances at one vertex.
   The second parameter is unused. */
// @retail 0x2c3030
bool path_find_boundary_corner(s_pathfinding_data const *pathfinding, byte const *unused_can_cross_broken_surfaces, point2f const *origin, real radius,
	long edge_index, bool right_side, point2f *result)
{
	long first_vertex = NONE;
	long previous_vertex = NONE;
	long current_edge = edge_index;
	for (;;)
	{
		/* A portal to another open sector ends the walk at the previous vertex. */
		s_pathfinding_edge const *edge = &pathfinding->edges[current_edge];
		bool first_open = path_edge_sector_is_open(pathfinding, edge, 0);
		long node_index = edge->nodes[!first_open];
		if (!path_sector_is_open(pathfinding, node_index))
		{
			return false;
		}
		s_pathfinding_node const *node = &pathfinding->nodes[node_index];
		if (previous_vertex != NONE)
		{
			short surface_index = edge->surface_index;
			if (surface_index != NONE && pathfinding->surface_count > 0)
			{
				s_pathfinding_edge const *portal = &pathfinding->edges[pathfinding->surfaces[surface_index].index];
				long opposite = portal->nodes[portal->second_sector_index != node_index];
				if (path_sector_is_open(pathfinding, opposite))
				{
					*result = *(point2f const *)&pathfinding->vertices[previous_vertex];
					return true;
				}
			}
		}

		/* Orient the edge along the open sector and test whether it turns away from the radius around origin. */
		long from_vertex;
		long to_vertex;
		if (first_open)
		{
			from_vertex = edge->vertices[1];
			to_vertex = edge->vertices[0];
		}
		else
		{
			from_vertex = edge->vertices[0];
			to_vertex = edge->vertices[1];
		}
		// The boundary walk projects the vertices onto the ground plane.
		point2f const *start = (point2f const *)&pathfinding->vertices[from_vertex];
		point2f const *end = (point2f const *)&pathfinding->vertices[to_vertex];
		bool crossing = false;
		point2f direction;
		vector2d_from_points2d(start, end, &direction);
		point2f normal = { direction.y, 0.0f - direction.x };
#if GAME_BUILD
        path_normalize_offset_direction(&normal, normal.y);
#else
        path_normalize_offset_direction(&normal);
#endif
		point2f positive_origin;
		point2f negative_origin;
		positive_origin.x = origin->x + normal.x * radius;
		positive_origin.y = origin->y + normal.y * radius;
		negative_origin.x = origin->x + normal.x * (0.0f - radius);
		negative_origin.y = origin->y + normal.y * (0.0f - radius);
		point2f positive_to_start;
		point2f negative_to_start;
		vector2d_from_points2d(&positive_origin, start, &positive_to_start);
		vector2d_from_points2d(&negative_origin, start, &negative_to_start);
		if ((dot_product2d(&positive_to_start, &direction) < 0.0f ? 1 : 0) == right_side &&
			cross_product2d((vector2f const *)&positive_to_start, (vector2f const *)&direction) < 0.0f)
		{
			crossing = true;
		}
		if (cross_product2d((vector2f const *)&negative_to_start, (vector2f const *)&direction) < 0.0f)
		{
			crossing = true;
		}
		if (first_vertex == NONE)
		{
			crossing = true;
		}

		/* Choose the next vertex. If the walk reverses, that vertex is the corner. If it comes back to its first
		   vertex, there is none. A walk that starts on an edge with k_pathfinding_edge_ends_corner_walk_flag has its
		   corner at once. */
		long vertex;
		if ((crossing != first_open) == right_side)
		{
			vertex = edge->vertices[1];
		}
		else
		{
			vertex = edge->vertices[0];
		}
		if (vertex == previous_vertex)
		{
			*result = *(point2f const *)&pathfinding->vertices[vertex];
			return true;
		}
		if (vertex == first_vertex)
		{
			return false;
		}
		if (first_vertex == NONE)
		{
			if (edge->flag_bytes[0] & k_pathfinding_edge_ends_corner_walk_flag)
			{
				*result = *(point2f const *)&pathfinding->vertices[vertex];
				return true;
			}
			first_vertex = vertex;
		}

		/* A portal can carry the walk to another edge. The right walk matches slot zero, the left slot one. */
		if (!(node->flags & k_pathfinding_sector_ignores_links_flag))
		{
			s_pathfinding_surface const *portal;
			for (long surface = node->first_surface; surface != NONE && pathfinding->surface_count > 0;
				surface = portal->next)
			{
				portal = &pathfinding->surfaces[surface];
				if (portal->type == _pathfinding_surface_edge)
				{
					s_pathfinding_edge const *source = &pathfinding->edges[portal->index];
					if (portal->portal_edge_indices[!right_side] != current_edge)
					{
						continue;
					}
					s_pathfinding_edge const *target = &pathfinding->edges[portal->linked_edge_or_instance_index];
					if (path_edge_sector_is_open(pathfinding, target, 0) || path_edge_sector_is_open(pathfinding, target, 1))
					{
						current_edge = portal->linked_edge_or_instance_index;
						if (right_side)
						{
							previous_vertex = source->vertices[0];
						}
						else
						{
							previous_vertex = source->vertices[1];
						}
						first_vertex = NONE;
						goto next_edge;
					}
				}
			}
		}

		/* Otherwise walk the edge ring around the vertex to the next boundary edge. */
		{
			short step_count = 0;
			long first_edge = current_edge;
			for (;;)
			{
				bool forward = vertex == edge->vertices[1];
				if (path_sector_is_open(pathfinding, edge->nodes[!forward]) == right_side)
				{
					break;
				}
				current_edge = edge->next_edges[!forward];
				if (current_edge == k_pathfinding_invalid_index)
				{
					return false;
				}
				edge = &pathfinding->edges[current_edge];
				if (current_edge == first_edge || ++step_count > k_maximum_boundary_vertex_steps)
				{
					return false;
				}
			}
		}
		previous_vertex = vertex;
next_edge:;
	}
}

// The corner comparison calls normalize2d out of line to match the original's code.
__declspec(noinline) real normalize2d(point2f *v);

/* Returns true to try the right corner first when routing around a blocking edge, false to try the left.
   Prefers right_corner if previous_point and endpoint nearly coincide. Otherwise compares turns for corners
   on the same side of their line or near it, and path lengths from current_point through each corner to
   endpoint for corners on opposite sides. */
// @retail 0x2c2a70
bool path_is_right_corner_preferred(point2f const *previous_point, point2f const *endpoint,
	point2f const *right_corner, point2f const *left_corner, point2f const *current_point)
{
	point2f direction;
	vector2d_from_points2d(previous_point, endpoint, &direction);
	bool result;
#if GAME_BUILD
    if (path_normalize_offset_direction(&direction, direction.y) <= 0.0f)
#else
    if (path_normalize_offset_direction(&direction) <= 0.0f)
#endif
	{
		result = true;
	}
	else
	{
		/* Classify which side of previous_point-to-endpoint each corner lies on. */
		point2f normal = { 0.0f - direction.y, direction.x };
		point2f right_to_previous;
		point2f left_to_previous;
		vector2d_from_points2d(right_corner, previous_point, &right_to_previous);
#if GAME_BUILD
        path_normalize_offset_direction(&right_to_previous, (double)previous_point->y - right_corner->y);
        vector2d_from_points2d(left_corner, previous_point, &left_to_previous);
        path_normalize_offset_direction(&left_to_previous, (double)previous_point->y - left_corner->y);
#else
        path_normalize_offset_direction(&right_to_previous);
        vector2d_from_points2d(left_corner, previous_point, &left_to_previous);
        path_normalize_offset_direction(&left_to_previous);
#endif
		real left_corner_side = dot_product2d(&left_to_previous, &normal);
		real right_corner_side = dot_product2d(&right_to_previous, &normal);
		if (fabs(left_corner_side) < k_corner_side_tolerance)
		{
			left_corner_side = 0.0f;
		}
		if (fabs(right_corner_side) < k_corner_side_tolerance)
		{
			right_corner_side = 0.0f;
		}
		if (right_corner_side * left_corner_side >= 0.0f)
		{
			/* Same side or collinear: prefer the corner with the smaller total turn. */
			point2f right_to_current;
			point2f left_to_current;
			point2f right_to_endpoint;
			point2f left_to_endpoint;
			vector2d_from_points2d(right_corner, current_point, &right_to_current);
			normalize2d(&right_to_current);
			vector2d_from_points2d(left_corner, current_point, &left_to_current);
			normalize2d(&left_to_current);
			vector2d_from_points2d(right_corner, endpoint, &right_to_endpoint);
			normalize2d(&right_to_endpoint);
			vector2d_from_points2d(left_corner, endpoint, &left_to_endpoint);
			normalize2d(&left_to_endpoint);
			real right_angle_from_current = vector2f_signed_angle_between(
				(vector2f const *)&right_to_current, (vector2f const *)&right_to_previous);
			real right_angle_to_endpoint = vector2f_signed_angle_between(
				(vector2f const *)&right_to_previous, (vector2f const *)&right_to_endpoint);
			real left_angle_from_current = vector2f_signed_angle_between(
				(vector2f const *)&left_to_current, (vector2f const *)&left_to_previous);
			real left_angle_to_endpoint = vector2f_signed_angle_between(
				(vector2f const *)&left_to_previous, (vector2f const *)&left_to_endpoint);

			/* Measure the remaining turn counterclockwise around the right corner and clockwise around the left. */
			if (left_angle_to_endpoint > 0.0f)
			{
				left_angle_to_endpoint -= k_radians_per_turn;
			}
			if (right_angle_to_endpoint < 0.0f)
			{
				right_angle_to_endpoint += k_radians_per_turn;
			}
			result = right_angle_from_current + right_angle_to_endpoint < 0.0f - (left_angle_from_current + left_angle_to_endpoint);
		}
		else
		{
			/* Opposite sides: prefer the corner giving the shorter path to endpoint. */
			point2f current_to_right;
			point2f endpoint_to_right;
			point2f current_to_left;
			point2f endpoint_to_left;
			vector2d_from_points2d(current_point, right_corner, &current_to_right);
			vector2d_from_points2d(endpoint, right_corner, &endpoint_to_right);
			vector2d_from_points2d(current_point, left_corner, &current_to_left);
			vector2d_from_points2d(endpoint, left_corner, &endpoint_to_left);
#if GAME_BUILD
            /* The original squares the first corner's two offsets unrounded and the second corner's
               rounded, and rounds no root or sum before the comparison. The PC version follows that. */
            double current_to_right_x = (double)right_corner->x - current_point->x,
                current_to_right_y = (double)right_corner->y - current_point->y;
            double endpoint_to_right_x = (double)right_corner->x - endpoint->x,
                endpoint_to_right_y = (double)right_corner->y - endpoint->y;
            double right_distance = sqrt(current_to_right_y * current_to_right_y + current_to_right_x * current_to_right_x) +
                sqrt(endpoint_to_right_y * endpoint_to_right_y + endpoint_to_right_x * endpoint_to_right_x);
            real current_to_left_x = PORT_ROUNDED(current_to_left.x), current_to_left_y = PORT_ROUNDED(current_to_left.y);
            real endpoint_to_left_x = PORT_ROUNDED(endpoint_to_left.x), endpoint_to_left_y = PORT_ROUNDED(endpoint_to_left.y);
            double left_distance =
                sqrt((double)current_to_left_y * current_to_left_y + (double)current_to_left_x * current_to_left_x) +
                sqrt((double)endpoint_to_left_y * endpoint_to_left_y + (double)endpoint_to_left_x * endpoint_to_left_x);
            result = right_distance < left_distance;
#else
            real right_distance = (real)sqrt(length_sq2f(&current_to_right)) + (real)sqrt(length_sq2f(&endpoint_to_right));
            real left_distance = (real)sqrt(length_sq2f(&current_to_left)) + (real)sqrt(length_sq2f(&endpoint_to_left));
            result = right_distance < left_distance;
#endif
		}
	}
	return result;
}

#include "globals.h"
#include "path_point_positions.h"
#include "path_sector_traces.h"

/* Shortens a route: leaves out walking steps where a straight path is clear and keeps special links, the jumps, climbs
   and vertical moves. Where an edge blocks the straight path, tries a waypoint around one of its corners and accepts it
   if both corners exist and both legs trace clear. Stops at four steps or after emitting a step more than 20 units
   from the start. Requires at least one input step. May clear complete. */
// @retail 0x2c2060
void __stdcall path_smooth_steps(s_path_search_state *query, short count, s_actor_point_entry const *points,
	short *result_count, s_actor_point_entry *result, bool *complete)
{
	/* Trace with the actor's radius. Leave an extra 0.05 units when rounding a corner.
	   Written this way to match the original's code. */
	real source_radius = query->source.radius;
	real radius = source_radius + k_path_corner_clearance;
	s_pathfinding_data *data = pathfinding_get_current_block();
	if (data)
	{
		if (count > 1)
		{
			s_path_node_position const *source = &query->source.point;
			short index = 0;
			short emitted_count = 0;
			bool copied_last = false;
			// Horizontal distances use only the first two coordinates of each point.
			point2f origin = *(point2f *)&source->point;
			long sector = points[0].sector_index;
			while (index < count)
			{
				long edge = k_pathfinding_invalid_index;
				short next = NONE;
				bool stopped_before_end = false;
				short link = NONE;
				short type = NONE;
				short binding_index;
				s_actor_point_entry const *step = &points[index];

				/* Preserve special links directly; for walking steps, scan ahead to the next special link. */
				if (points[index].type != NONE)
				{
					next = index;
					link = points[index].surface_index;
					type = points[index].type;
				}
				else
				{
					short end = index;
					while (end < count)
					{
						if (points[end].type != NONE)
						{
							next = end;
							edge = k_pathfinding_invalid_index;
							stopped_before_end = true;
							break;
						}
						++end;
					}
					/* Scan backward until a step is clear or has zero horizontal distance.
					   Keep the last blocked step tested so the path can try rounding the corner. */
					for (short candidate = end - 1; candidate >= index; --candidate)
					{
						point2f direction;
						vector2d_from_points2d(&origin, (point2f *)&points[candidate].point.point, &direction);
#if GAME_BUILD
                        real distance = path_normalize_planar_direction(&direction,
                            (double)((point2f *)&points[candidate].point.point)->y - origin.y);
#else
                        real distance = path_normalize_planar_direction(&direction);
#endif
						if (!(distance > 0.0f))
						{
							break;
						}
						s_avoidance_trace trace;
						if (!avoidance_trace_clearance(data, NULL, NONE, &origin, sector, points[candidate].sector_index,
							&direction, source_radius, distance, false, candidate == count - 1, false, &query->location, &trace))
						{
							break;
						}
						edge = trace.edge;
						next = candidate;
						stopped_before_end = true;
					}
					// A clear path to the destination needs no intermediate step.
					if (!stopped_before_end)
					{
						result[emitted_count++] = points[count - 1];
						copied_last = true;
						break;
					}

					/* Try routing around either boundary corner of the blocking edge. */
					if (edge != k_pathfinding_invalid_index)
					{
						s_actor_point_entry const *next_step = &points[next];
						if (next_step->type == NONE)
						{
							point2f right_corner;
							point2f left_corner;
							// The search stores its sector data as a void pointer.
							bool has_right_corner = path_find_boundary_corner((s_pathfinding_data *)query->pathfinding,
								&query->source.can_cross_broken_surfaces, &origin, source_radius, edge, true, &right_corner);
							bool has_left_corner = path_find_boundary_corner((s_pathfinding_data *)query->pathfinding,
								&query->source.can_cross_broken_surfaces, &origin, source_radius, edge, false, &left_corner);
							if (has_left_corner && has_right_corner)
							{
								point2f const *previous = next > 0 ? (point2f *)&points[next - 1].point.point :
									(point2f *)&source->point;
								point2f const *endpoint = (point2f *)&next_step->point.point;
								bool right_side = path_is_right_corner_preferred(previous, endpoint, &right_corner, &left_corner, &origin);
								short attempt = 0;
								point3f target;
								target.z = 0.0f;
								point3f start = { origin.x, origin.y, 0.0f };
								long location = (long)&query->location;
								for (; attempt < 2; ++attempt)
								{
									point2f center;
									if (right_side)
									{
										center = right_corner;
									}
									else
									{
										center = left_corner;
									}
									// Tangents from both ends leave room to round the corner.
									point2f tangents[2];
									point2f candidate;
									path_corner_get_tangent_point(&origin, &center, radius, right_side, &tangents[0]);
									path_corner_get_tangent_point(endpoint, &center, radius, !right_side, &tangents[1]);
									path_corner_build_waypoint(tangents, &center, &origin, radius, &candidate);
									target.x = candidate.x;
									target.y = candidate.y;
									// Both legs must be clear. The horizontal trace reads just the point
									// at the start of each path position, so the two point3f locals suffice.
									s_path_trace_result first_leg_trace;
									s_path_trace_result second_leg_trace;
									path_trace_horizontal_segment(data, (s_path_node_position *)&start, sector, (s_path_node_position *)&target,
										NONE, location, &first_leg_trace);
									if (!first_leg_trace.blocked &&
										!path_trace_horizontal_segment(data, (s_path_node_position *)&target,
											first_leg_trace.sector_index,
											&next_step->point, next_step->sector_index, location, &second_leg_trace))
									{
										sector = first_leg_trace.sector_index;
										origin = candidate;
										binding_index = next_step->point.binding_index;
										goto emit;
									}
									right_side = !right_side;
								}
							}
						}
					}
				}

				/* Take the last clear walking step before next, or take the current step and advance by one. */
				if (next != 0 && next != index)
				{
					origin = *(point2f *)&points[next - 1].point.point;
					binding_index = points[next - 1].point.binding_index;
					sector = points[next - 1].sector_index;
				}
				else
				{
					origin = *(point2f *)&points[next].point.point;
					sector = points[next].sector_index;
					binding_index = points[next].point.binding_index;
					next = index + 1;
				}

				/* Emit the smoothed step and stop if the step or distance limit is reached. */
emit:
				s_actor_point_entry *out = &result[emitted_count++];
				out->sector_index = sector;
				s_path_node_position *out_point = &out->point;
				/* The smoothed step takes its height from the step where the scan began. */
				real_point3d_set(&out_point->point, origin.x, origin.y, step->point.point.z);
				out->point.binding_index = binding_index;
				out->unused_step_value = step->unused_step_value;
				if (type != NONE)
				{
					out->type = step->type;
					out->surface_index = link;
				}
				else
				{
					out->type = NONE;
					out->surface_index = NONE;
				}
				if (emitted_count >= k_actor_path_step_count)
				{
					break;
				}
				// The distance limit applies from the start of the route.
				real distance_squared;
				if (source->binding_index == out_point->binding_index)
				{
					vector3f delta;
					vector3d_from_points3d(&source->point, &out_point->point, &delta);
					distance_squared = (delta.j * delta.j + delta.k * delta.k) + delta.i * delta.i;
				}
				else
				{
					// Different nodes call for a distance check in world space.
					vector3f delta;
					point3f start;
					point3f end;
					if (source->binding_index != NONE)
					{
						if (!path_node_point_to_world(source->binding_index, &source->point, &start))
						{
							start = source->point;
						}
					}
					else
					{
						start = source->point;
					}
					if (out_point->binding_index != NONE)
					{
						if (!path_node_point_to_world(out_point->binding_index, &out_point->point, &end))
						{
							end = out_point->point;
						}
					}
					else
					{
						end = out_point->point;
					}
					vector3d_from_points3d(&start, &end, &delta);
					distance_squared = (delta.j * delta.j + delta.k * delta.k) + delta.i * delta.i;
				}
				if (distance_squared > k_maximum_smooth_distance_squared)
				{
					break;
				}
				index = next;
			}
			*result_count = emitted_count;
			/* Only copying the last step directly preserves completion here. Even a final
			   special link emitted above clears it. */
			if (!copied_last)
			{
				*complete = false;
			}
		}
		else
		{
			*result_count = 1;
			result[0] = points[0];
		}
	}
	else
	{
		*result_count = 0;
		*complete = false;
	}
}
