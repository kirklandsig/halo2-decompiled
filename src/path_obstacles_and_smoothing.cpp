/* The actor steers around nearby objects represented by circles on the ground plane.
   Overlapping circles form groups for avoidance. Path smoothing skips unnecessary steps
   and finds waypoints around the corners of closed sectors.
   Start at obstacle_list_collect_nearby for obstacles and path_smooth_steps at the end for smoothing. */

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
#include "vocalization_selection.h"
#include "sound_level_constants.h"
#include "new_hud_player_icon.h"
#include "render_light_setup.h"
#include "simulation_entity_create.h"
#include "object_transforms.h"
#include "structure_location.h"
#include "path_transitions.h"
#include "actor_props.h"
#include "fullscreen_passes.h"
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

enum
{
	k_obstacle_bit_vector_words = 2,
	k_invalid_pathfinding_index = 0xffff,
	_pathfinding_surface_sector_edge = 0,
	k_maximum_boundary_vertex_steps = 50,
};

#define k_obstacle_tangent_clearance_margin 0.00390625f

#define k_pathfinding_sector_walkable_flag 1
#define k_pathfinding_sector_breakable_flag 2
#define k_full_turn_radians 6.2831854820251465f
#define k_maximum_smooth_distance_squared 400.0f

/* Flag bits on an object, a biped's vitality flags and an object definition that exclude an object
   from obstacles. With restricted_spheres only spheres with bit 2 set count. */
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

/* Short view of s_object_ai_properties. The path search tests the destructible bit in a word.
   Using the full record here changes the generated code. */
struct s_obstacle_ai_properties
{
	word flags;
	byte field_2[0xc - 2];
	short obstacle_priority;
};

/* An obstacle sphere in a collision model. Bits of flags: 0 counts even for a machine whose other spheres
   do not, 1 counts only for an actor in a vehicle, 2 counts even with restricted_spheres. */
struct s_obstacle_sphere
{
	short node;
	word flags;
	point3f center;
	real radius;
};

struct s_obstacle_physics_view
{
	byte field_0[0x24];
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

static inline bool bit_vector_test(dword const *bits, long index)
{
	return (bits[index >> 5] & (1 << (index & 31))) != 0;
}

static inline void bit_vector_set(dword *bits, long index)
{
	bits[index >> 5] |= 1 << (index & 31);
}

/* The two directions that just touch a circle whose center lies at the distance along the direction, one on
   either side, and how far along them the circle is touched. From inside the circle they are at right angles
   to the direction. */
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

	if (fabs(root) < 0.0001f)
	{
#else
static inline real path_normalize_planar_direction(point2f *v)
{
	real magnitude = (real)sqrt(length_sq2f(v));

	if (fabs(magnitude) < 0.0001f)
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

/* The directions from the point that pass the obstacle, grown by the radius and 1/256, on either side. At the
   obstacle's center they are fixed: along -y and y, with a tangent length of 0. */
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

/* Adds an ungrouped obstacle and counts flags at insertion. Returns false if the list is full. */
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
	real position;
	byte unknown144[0x1cc - 0x144];
	byte machine_flags;
	byte unknown1cd[0x248 - 0x1cd];
	long driver_index;
	byte unknown24c[0x3dc - 0x24c];
	char physics_mode;
	byte unknown3dd[0x448 - 0x3dd];
	long support_object_index;
};

/* The machine definition can restrict the obstacle test to spheres with bit 0 set. */
struct s_obstacle_device_definition
{
	byte unknown000[0x11e];
	word machine_flags;
};

static inline s_obstacle_object_view *obstacle_object_get(long object_index)
{
	return (s_obstacle_object_view *)ai_object_get(object_index);
}

/* Collects nearby collision-model obstacle spheres that pass the object, team and path filters. Objects the
   actor can act on and, when driving, friendly vehicles driving ahead go into blocking_obstacles, or are
   skipped if it is NULL. Each list holds up to 64 circles on the ground plane. Requires non-NULL settings. */
// @retail 0x2c0d60
void __stdcall obstacle_list_collect_nearby(long actor_index, byte flags, s_path_settings const *settings,
    s_obstacle_list *obstacles, s_obstacle_list *blocking_obstacles, point3f const *position, real radius,
    vector3f const *direction, vector3f const *previous_direction, long unit_index, long ignore_index)
{
    short ignore_priority = 0;
    short block_priority = 0;
    short range_min = 0;
    short range_max = 0;
    s_obstacle_object_view *self_unit = NULL;
    s_actor_view *actor = NULL;
    bool straight = true;
    bool aligned = true;
    bool has_vehicle = false;
    if (actor_index != NONE)
    {
        actor = actor_get(actor_index);
        s_obstacle_object_view *unit = obstacle_object_get(actor->unit_index);
        /* With a previous direction, smashing, leaping and climbing require a turn under 30 degrees.
           Vaulting allows about 18 degrees. */
        if (previous_direction)
        {
            real dot = dot3f(direction, previous_direction);
            straight = dot > 0.95f;
            aligned = dot > k_cosine_30_degrees;
        }
        has_vehicle = actor->vehicle_index != NONE;
        if (unit->type == _object_kind_biped)
            self_unit = unit;
        /* Bits 0, 1 and 2 enable the priority limits for ignoring, jumping over and smashing objects. */
        if (settings)
        {
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_ignore)) ignore_priority = settings->max_ignore_priority;
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_smash)) block_priority = settings->max_smash_priority;
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_jump))
            {
                range_min = settings->min_jump_priority;
                range_max = settings->max_jump_priority;
            }
        }
    }
    else
    {
        straight = true;
    }
    // Without a unit, a slightly raised point identifies the search location.
    s_location location;
    if (unit_index != NONE)
        *(__int64 *)&location = *(__int64 *)&obstacle_object_get(unit_index)->location;
    else
    {
        point3f raised;
        vector3f_add_scaled((vector3f const *)position, g_real_math_up3d, 0.05f, (vector3f *)&raised);
        location_find_for_position(&location, &raised);
    }
    long object_indices[128];
    short object_count = objects_search_by_radius(1, k_object_units_scenery_machines_crates_mask,
        &location, position, radius, object_indices, 128);
    s_object_marker first_markers[k_maximum_transition_markers];
    s_object_marker second_markers[k_maximum_transition_markers];
    s_object_marker third_markers[k_maximum_transition_markers];
    for (short i = 0; i < object_count; ++i)
    {
        long object_index = object_indices[i];
        s_obstacle_object_view *object = obstacle_object_get(object_index);
        real inflation = 0.0f;
        bool skip_classification = false;
        bool device_spheres = false;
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
        if (self_unit && self_unit->physics_mode == 1 && object_index == self_unit->support_object_index)
            continue;
        long type = obstacle_object_get(object_index)->type;
        if (type == _object_kind_biped)
        {
            if (TEST_FIELD_BIT(obstacle_object_get(object_index)->unit_flags.no_obstacle))
                continue;
            if (actor_index != NONE)
            {
                long reference_index = actor_resolve_object_prop(object_index, actor_index, false);
                if (reference_index != NONE && prop_ref_get(reference_index)->state < 1)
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
                        if (dot > magnitude3d(&other->path_direction) * 0.7071067690849304f)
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
                g_tag_instances[obstacle_object_get(object_index)->definition_index & 0xffff].bytes;
            /* A door at 1 is fully open.
               Bit 0 of the machine itself disables automatic opening. */
            if (!(device->machine_flags & 1) ||
                ((device->machine_flags & 2) && (obstacle_object_get(object_index)->position == 1.0f ||
                    !(obstacle_object_get(object_index)->machine_flags & 1))))
                device_spheres = true;
        }
        else if (type == _object_kind_crate)
        {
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
        s_object_definition const *definition = (s_object_definition const *)g_tag_instances[object->definition_index & 0xffff].bytes;
        if (TEST_FIELD_BIT(((s_obstacle_definition_flags const *)&definition->flags)->no_obstacle))
            continue;
        s_obstacle_ai_properties *motion = NULL;
        bool blocking = false;
        dword obstacle_flags = 0;
        dword sphere_flags = 0;
        bool enabled = true;
        // The actor avoids repeating a maneuver at the same obstacle.
        if (settings->transition_object_index != object_index && !skip_classification)
        {
            short priority = 0;
            if (definition->ai_properties.count > 0)
            {
                motion = (s_obstacle_ai_properties *)definition->ai_properties.address;
                if ((motion->flags & 2) && object->body_vitality <= 0.0f)
                    enabled = false;
                else
                    priority = motion->obstacle_priority;
            }
            // The physics body supplies the priority when the tag gives none.
            if (priority == 0)
            {
                long component_index = object->component_index;
                if (component_index != NONE)
                    priority = havok_component_get(component_index)->maximum_body_level;
                if (!enabled)
                    continue;
            }
            if (priority > 0)
            {
                if (ignore_priority >= priority)
                    continue;
                if (block_priority >= priority && aligned)
                {
                    obstacle_flags = k_obstacle_flag_smashable;
                    blocking = true;
                }
                else if (range_min <= priority && range_max >= priority && object->type != _object_kind_biped)
                {
                    obstacle_flags = k_obstacle_flag_jumpable;
                    blocking = true;
                }
            }
            /* Bits 3, 4 and 5 enable the checks for vault, leap and climb markers, respectively. */
            if (TEST_FIELD_BIT(flags & k_obstacle_collect_vault) && straight)
            {
                short count = path_collect_vault_markers(object_index, first_markers, k_maximum_transition_markers, (word)settings->marker_flags);
                for (short m = 0; m < count; ++m)
                {
                    s_object_marker const *marker = &first_markers[m];
                    if (path_marker_is_upright(marker))
                    {
                        vector3f offset;
                        vector3d_from_points3d(&marker->matrix.position, position, &offset);
                        real dot = dot3f(&marker->matrix.up, &offset);
                        if (dot >= -0.2f && dot < marker->scale + 0.2f &&
                            fabs(dot3f(&marker->matrix.left, direction)) >= 0.9f)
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
                short count = path_collect_leap_markers(object_index, second_markers, k_maximum_transition_markers, (word)settings->marker_flags);
                for (short m = 0; m < count; ++m)
                {
                    s_object_marker const *marker = &second_markers[m];
                    if (path_marker_is_upright(marker))
                    {
                        vector3f offset;
                        vector3d_from_points3d(&marker->matrix.position, position, &offset);
                        real dot = dot3f(&marker->matrix.up, &offset);
                        if (dot >= 0.1f && dot < marker->scale - 0.1f &&
                            fabs(dot3f(&marker->matrix.left, direction)) >= 0.9f)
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
                short count = path_collect_climb_markers(object_index, third_markers, k_maximum_transition_markers, (word)settings->marker_flags);
                for (short m = 0; m < count; ++m)
                {
                    if (path_marker_is_upright(&third_markers[m]))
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
                            inflation = 4.0f;
                        }
                    }
                }
            }
            /* Bit 6 marks destructible objects only in the ordinary obstacle list. */
            if (motion && TEST_FIELD_BIT(flags & k_obstacle_collect_destructible) && (motion->flags & 2))
                sphere_flags = k_obstacle_flag_destructible;
        }
        if (definition->model_tag_index == NONE)
            continue;
        s_tag_reference const *model = (s_tag_reference const *)g_tag_instances[definition->model_tag_index & 0xffff].bytes;
        if (model[1].tag_index == NONE)
            continue;
        s_obstacle_physics_view *physics = (s_obstacle_physics_view *)g_tag_instances[model[1].tag_index & 0xffff].bytes;
        if (physics->count <= 0)
            continue;
        transform4x3f object_matrix;
        object_compute_world_transform(object_index, &object_matrix);
        for (short s = 0; s < physics->count; ++s)
        {
            s_obstacle_sphere const *sphere = &physics->spheres[s];
            if ((device_spheres && !(physics->spheres[s].flags & 1)) ||
                (restricted_spheres && !(physics->spheres[s].flags & 4)) ||
                (!has_vehicle && (physics->spheres[s].flags & 2)))
                continue;
            // Each sphere follows its model node or the whole object.
            point3f center;
            real bounding_reach;
            if (physics->spheres[s].node != NONE)
            {
                transform4x3f *matrix = object_node_transform(object_index, physics->spheres[s].node);
                transform4x3f_apply_point(matrix, &sphere->center, &center);
                bounding_reach = sphere->radius * matrix->scale;
            }
            else
            {
                transform4x3f_apply_point(&object_matrix, &sphere->center, &center);
                bounding_reach = sphere->radius * object_matrix.scale;
            }
            if (position->z > center.z + bounding_reach + g_math_real_one && direction->k > -0.2f)
                continue;
            if (center.z - bounding_reach - g_math_real_one > position->z && direction->k < 0.2f)
                continue;
            vector3f difference;
            vector3d_from_points3d(position, &center, &difference);
            /* Count vertical separation twice when testing the sphere against the search radius. */
            real squared = difference.i * difference.i + difference.j * difference.j + difference.k * difference.k * 4.0f;
            if (!(squared <= (bounding_reach + radius) * (bounding_reach + radius)))
                continue;
            // A second attempt can ignore fast bipeds moving ahead.
            dword ordinary_obstacle_flags = 0;
            if (object->type == _object_kind_biped)
            {
                real dot = dot3f(&difference, direction);
                if (dot > 0.0f && vector3d_dot_product_zyx(&object->velocity, direction) > 2.0f)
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

/* Returns the first circle containing the point after expansion by radius, including the rim.
   Skips ignore_index and returns NONE if no circle qualifies. */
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

/* Finds the nearest hit strictly before maximum_distance after expanding each circle by radius.
   Only centers strictly ahead count, even for a circle containing the origin, which gives a hit at
   distance zero. ignore_flagged skips obstacles with bit 0 set. */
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
	memset(bits, 0, ((list->count + 31) >> 5) * sizeof(dword));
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

point2f const *g_real_math_unit_j2d = (point2f const *)&g_matrix4x3_identity_transform.left;

PRIVATE __forceinline void path_scale_offset_direction(real scale, point2f const *v, point2f *out)
{
	out->x = scale * v->x;
	out->y = v->y * scale;
}

/* This uses the same length threshold and PC rounding as path_normalize_planar_direction. */
#if GAME_BUILD
PRIVATE __forceinline real path_normalize_offset_direction(point2f *v, double kept_y)
{
    double root = sqrt(kept_y * v->y + (double)v->x * v->x);
    real magnitude = (real)root;
    if (fabs(root) < 0.0001f)
        magnitude = 0.0f;
#else
PRIVATE __forceinline real path_normalize_offset_direction(point2f *v)
{
    real magnitude = (real)sqrt(length_sq2f(v));
    if (fabs(magnitude) < 0.0001f)
        magnitude = 0.0f;
#endif
	else
	{
		path_scale_offset_direction(1.0f / magnitude, v, v);
	}
	return magnitude;
}

/* Places a waypoint where the corner tangents meet. If the two radius vectors have a cross product
   below 0.0001 in magnitude or the intersection is over two radii away, continue one radius beyond
   the first point along the incoming direction. An incoming vector shorter than 0.0001 defaults to +y. */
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
	if (!(fabs(cross) < 0.0001f))
	{
		real factor = radius * radius / cross;
		real y = center->y + (first_offset.x - second_offset.x) * factor;
		real x = s_candidate_x::calculate(center, &first_offset, &second_offset, factor);
		result->x = x;
		result->y = y;
		point2f delta;
		vector2d_from_points2d(center, result, &delta);
		if (!(length_sq2f(&delta) > radius * radius * 4.0f))
		{
			return;
		}
	}
	point2f direction;
	point2f normal;
	vector2d_from_points2d(previous, points, &direction);
#if GAME_BUILD
    /* As in path_normalize_planar_direction, the PC version keeps the unrounded y difference for one factor. */
    double root = sqrt(((double)points->y - previous->y) * direction.y + (double)direction.x * direction.x);
    real magnitude = (real)root;
    if (fabs(root) < 0.0001f)
        magnitude = 0.0f;
#else
    real magnitude = (real)sqrt(length_sq2f(&direction));
    if (fabs(magnitude) < 0.0001f)
        magnitude = 0.0f;
#endif
	else
	{
		path_scale_offset_direction(1.0f / magnitude, &direction, &normal);
	}
	if (magnitude == 0.0f)
	{
		normal = *g_real_math_unit_j2d;
	}
	result->x = points[0].x + normal.x * radius;
	result->y = points[0].y + normal.y * radius;
}

/* Finds where the tangent from the point touches the circle, on the requested side. A point inside the circle
   gives the nearest point of the rim, except within 0.0001 of the center, which gives the rim's point along +y. */
// @retail 0x2c2740
void path_corner_get_tangent_point(point2f const *point, point2f const *center, real radius, bool side, point2f *result)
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
		*result = candidates[orientation != side];
	}
	else
	{
		point2f offset;
		vector2d_from_points2d(center, point, &offset);
#if GAME_BUILD
        /* Here the PC version squares both rounded components and tests the unrounded root. */
        double root = sqrt((double)offset.y * offset.y + (double)offset.x * offset.x);
        real magnitude = (real)root;
        if (fabs(root) < 0.0001f)
            magnitude = 0.0f;
#else
        real magnitude = (real)sqrt(length_sq2f(&offset));
        if (fabs(magnitude) < 0.0001f)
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

/* A walkable sector needs bit 0. Only sectors with bit 1 set are checked for broken surfaces. */
PRIVATE __forceinline bool path_sector_is_open(s_pathfinding_data const *pathfinding, long index)
{
	if (index == NONE || index == k_invalid_pathfinding_index)
	{
		return false;
	}
	return (pathfinding->nodes[index].flags & k_pathfinding_sector_walkable_flag) &&
		(!(pathfinding->nodes[index].flags & k_pathfinding_sector_breakable_flag) ||
			!pathfinding_sector_has_broken_surface(pathfinding, &pathfinding->nodes[index]));
}

/* Applies the same walkability test to the sector on one side of an edge. */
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

/* Follows the boundary on the requested side until it turns away from the path of the given radius.
   Type 0 surface records can lead to another edge and restart the loop check. Fails if neither side is open,
   the walk returns to its first vertex or circles a vertex,
   an edge is missing or it takes over 50 advances at one vertex. The second parameter is unused. */
// @retail 0x2c3030
bool path_find_boundary_corner(s_pathfinding_data const *pathfinding, byte const *unread_source_field, point2f const *origin, real radius,
	long edge_index, bool side, point2f *result)
{
	long first_vertex = NONE;
	long previous_vertex = NONE;
	long current_edge = edge_index;
	for (;;)
	{
		/* Find the open side of the current edge and stop if a portal leads to another open sector. */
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
			short surface_index = *(short const *)(edge->flags_and_surface_index + 2);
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
		if ((dot_product2d(&positive_to_start, &direction) < 0.0f ? 1 : 0) == side &&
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

		/* Choose the next vertex and stop if the walk reverses, loops or hits a flagged start edge. */
		long vertex;
		if ((crossing != first_open) == side)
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
			if (edge->flags_and_surface_index[0] & 0x40)
			{
				*result = *(point2f const *)&pathfinding->vertices[vertex];
				return true;
			}
			first_vertex = vertex;
		}

		/* Follow a matching sector-edge surface record to the linked edge if one exists. */
		if (!(node->flags & 8))
		{
			s_pathfinding_surface const *portal;
			for (long surface = node->first_surface; surface != NONE && pathfinding->surface_count > 0;
				surface = portal->next)
			{
				portal = &pathfinding->surfaces[surface];
				if (portal->type == _pathfinding_surface_sector_edge)
				{
					s_pathfinding_edge const *source = &pathfinding->edges[portal->index];
					if (((long const *)portal->portal_edge_indices)[!side] != current_edge)
					{
						continue;
					}
					s_pathfinding_edge const *target = &pathfinding->edges[portal->linked_edge_or_instance_index];
					if (path_edge_sector_is_open(pathfinding, target, 0) || path_edge_sector_is_open(pathfinding, target, 1))
					{
						current_edge = portal->linked_edge_or_instance_index;
						if (side)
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
				if (path_sector_is_open(pathfinding, edge->nodes[!forward]) == side)
				{
					break;
				}
				current_edge = edge->next_edges[!forward];
				if (current_edge == k_invalid_pathfinding_index)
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

__declspec(noinline) real normalize2d(point2f *v);

/* Chooses which corner to try first when routing around a blocking edge. Prefers left_corner if previous_point
   and endpoint nearly coincide. Otherwise compares turns for corners on the same side of their line or near it,
   and path lengths from current_point through each corner to endpoint for corners on opposite sides. */
// @retail 0x2c2a70
bool path_is_left_corner_preferred(point2f const *previous_point, point2f const *endpoint,
	point2f const *left_corner, point2f const *right_corner, point2f const *current_point)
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
		point2f first_direction;
		point2f second_direction;
		vector2d_from_points2d(left_corner, previous_point, &first_direction);
#if GAME_BUILD
        path_normalize_offset_direction(&first_direction, (double)previous_point->y - left_corner->y);
        vector2d_from_points2d(right_corner, previous_point, &second_direction);
        path_normalize_offset_direction(&second_direction, (double)previous_point->y - right_corner->y);
#else
        path_normalize_offset_direction(&first_direction);
        vector2d_from_points2d(right_corner, previous_point, &second_direction);
        path_normalize_offset_direction(&second_direction);
#endif
		real second_side = dot_product2d(&second_direction, &normal);
		real first_side = dot_product2d(&first_direction, &normal);
		if (fabs(second_side) < 0.001)
		{
			second_side = 0.0f;
		}
		if (fabs(first_side) < 0.001)
		{
			first_side = 0.0f;
		}
		if (first_side * second_side >= 0.0f)
		{
			/* Same side or collinear: prefer the corner with the smaller total turn. */
			point2f target_first;
			point2f target_second;
			point2f endpoint_first;
			point2f endpoint_second;
			vector2d_from_points2d(left_corner, current_point, &target_first);
			normalize2d(&target_first);
			vector2d_from_points2d(right_corner, current_point, &target_second);
			normalize2d(&target_second);
			vector2d_from_points2d(left_corner, endpoint, &endpoint_first);
			normalize2d(&endpoint_first);
			vector2d_from_points2d(right_corner, endpoint, &endpoint_second);
			normalize2d(&endpoint_second);
			real first_target_angle = vector2f_signed_angle_between(
				(vector2f const *)&target_first, (vector2f const *)&first_direction);
			real first_endpoint_angle = vector2f_signed_angle_between(
				(vector2f const *)&first_direction, (vector2f const *)&endpoint_first);
			real second_target_angle = vector2f_signed_angle_between(
				(vector2f const *)&target_second, (vector2f const *)&second_direction);
			real second_endpoint_angle = vector2f_signed_angle_between(
				(vector2f const *)&second_direction, (vector2f const *)&endpoint_second);

			/* Measure the remaining turn counterclockwise around the left corner and clockwise around the right. */
			if (second_endpoint_angle > 0.0f)
			{
				second_endpoint_angle -= k_full_turn_radians;
			}
			if (first_endpoint_angle < 0.0f)
			{
				first_endpoint_angle += k_full_turn_radians;
			}
			result = first_target_angle + first_endpoint_angle < 0.0f - (second_target_angle + second_endpoint_angle);
		}
		else
		{
			/* Opposite sides: prefer the corner giving the shorter path to endpoint. */
			point2f target_first;
			point2f endpoint_first;
			point2f target_second;
			point2f endpoint_second;
			vector2d_from_points2d(current_point, left_corner, &target_first);
			vector2d_from_points2d(endpoint, left_corner, &endpoint_first);
			vector2d_from_points2d(current_point, right_corner, &target_second);
			vector2d_from_points2d(endpoint, right_corner, &endpoint_second);
#if GAME_BUILD
            /* The original squares the first corner's two offsets unrounded and the second corner's
               rounded, and rounds no root or sum before the comparison. The PC version follows that. */
            double target_first_x = (double)left_corner->x - current_point->x, target_first_y = (double)left_corner->y - current_point->y;
            double endpoint_first_x = (double)left_corner->x - endpoint->x, endpoint_first_y = (double)left_corner->y - endpoint->y;
            double first_distance = sqrt(target_first_y * target_first_y + target_first_x * target_first_x) +
                sqrt(endpoint_first_y * endpoint_first_y + endpoint_first_x * endpoint_first_x);
            real target_second_x = PORT_ROUNDED(target_second.x), target_second_y = PORT_ROUNDED(target_second.y);
            real endpoint_second_x = PORT_ROUNDED(endpoint_second.x), endpoint_second_y = PORT_ROUNDED(endpoint_second.y);
            double second_distance =
                sqrt((double)target_second_y * target_second_y + (double)target_second_x * target_second_x) +
                sqrt((double)endpoint_second_y * endpoint_second_y + (double)endpoint_second_x * endpoint_second_x);
            result = first_distance < second_distance;
#else
            real first_distance = (real)sqrt(length_sq2f(&target_first)) + (real)sqrt(length_sq2f(&endpoint_first));
            real second_distance = (real)sqrt(length_sq2f(&target_second)) + (real)sqrt(length_sq2f(&endpoint_second));
            result = first_distance < second_distance;
#endif
		}
	}
	return result;
}

#include "globals.h"
#include "path_point_positions.h"
#include "path_sector_traces.h"

/* Skips intermediate walking steps where a straight path is clear and preserves special links.
   Accepts a corner waypoint if both legs trace clear. Stops at four steps or after
   emitting a step more than 20 units from the start. Requires at least one input step.
   May clear complete. */
// @retail 0x2c2060
void __stdcall path_smooth_steps(s_path_search_state *query, short count, s_actor_point_entry const *points,
	short *result_count, s_actor_point_entry *result, bool *complete)
{
	/* Trace with the actor's radius. Leave an extra 0.05 units when rounding a corner.
	   Written this way to match the original's code. */
	real source_radius = query->source.radius;
	real radius = source_radius + 0.05;
	s_pathfinding_data *data = (s_pathfinding_data *)pathfinding_get_current_block();
	if (data)
	{
		if (count > 1)
		{
			s_path_node_position const *source = (s_path_node_position *)&query->source.point;
			short index = 0;
			short emitted_count = 0;
			bool copied_last = false;
			point2f origin = *(point2f *)&source->point;
			long sector = points[0].node_index;
			while (index < count)
			{
				long edge = k_invalid_pathfinding_index;
				short next = NONE;
				bool stopped_before_end = false;
				short link = NONE;
				short type = NONE;
				short output_index;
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
							edge = k_invalid_pathfinding_index;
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
						if (!avoidance_trace_clearance(data, NULL, NONE, &origin, sector, points[candidate].node_index,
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
					if (edge != k_invalid_pathfinding_index)
					{
						s_actor_point_entry const *next_step = &points[next];
						if (next_step->type == NONE)
						{
							point2f left_corner;
							point2f right_corner;
							bool has_left_corner = path_find_boundary_corner((s_pathfinding_data *)query->pathfinding,
								&query->source.can_cross_broken_surfaces, &origin, source_radius, edge, true, &left_corner);
							bool has_right_corner = path_find_boundary_corner((s_pathfinding_data *)query->pathfinding,
								&query->source.can_cross_broken_surfaces, &origin, source_radius, edge, false, &right_corner);
							if (has_right_corner && has_left_corner)
							{
								point2f const *previous = next > 0 ? (point2f *)&points[next - 1].point.point :
									(point2f *)&source->point;
								point2f const *endpoint = (point2f *)&next_step->point.point;
								bool side = path_is_left_corner_preferred(previous, endpoint, &left_corner, &right_corner, &origin);
								short attempt = 0;
								point3f target;
								target.z = 0.0f;
								point3f start = { origin.x, origin.y, 0.0f };
								long location = (long)&query->location;
								for (; attempt < 2; ++attempt)
								{
									point2f center;
									if (side)
									{
										center = left_corner;
									}
									else
									{
										center = right_corner;
									}
									// Tangents from both ends leave room to round the corner.
									point2f tangents[2];
									point2f candidate;
									path_corner_get_tangent_point(&origin, &center, radius, side, &tangents[0]);
									path_corner_get_tangent_point(endpoint, &center, radius, !side, &tangents[1]);
									path_corner_build_waypoint(tangents, &center, &origin, radius, &candidate);
									target.x = candidate.x;
									target.y = candidate.y;
									// The path must be clear to and from the waypoint.
									s_path_trace_result first_leg_trace;
									s_path_trace_result second_leg_trace;
									path_trace_horizontal_segment(data, (s_path_node_position *)&start, sector, (s_path_node_position *)&target,
										NONE, location, &first_leg_trace);
									if (!((s_sector_trace_result *)&first_leg_trace)->blocked &&
										!path_trace_horizontal_segment(data, (s_path_node_position *)&target,
											((s_sector_trace_result *)&first_leg_trace)->sector_index,
											&next_step->point, next_step->node_index, location, &second_leg_trace))
									{
										sector = ((s_sector_trace_result *)&first_leg_trace)->sector_index;
										origin = candidate;
										output_index = next_step->point.output_index;
										goto emit;
									}
									side = !side;
								}
							}
						}
					}
				}

				/* Take the last clear walking step before next, or take the current step and advance by one. */
				if (next != 0 && next != index)
				{
					origin = *(point2f *)&points[next - 1].point.point;
					output_index = points[next - 1].point.output_index;
					sector = points[next - 1].node_index;
				}
				else
				{
					origin = *(point2f *)&points[next].point.point;
					sector = points[next].node_index;
					output_index = points[next].point.output_index;
					next = index + 1;
				}

				/* Emit the smoothed step and stop if the step or distance limit is reached. */
emit:
				s_actor_point_entry *out = &result[emitted_count++];
				out->node_index = sector;
				s_path_node_position *out_point = &out->point;
				/* The smoothed step takes its height from the step where the scan began. */
				real_point3d_set(&out_point->point, origin.x, origin.y, step->point.point.z);
				out->point.output_index = output_index;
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
				if (source->output_index == out_point->output_index)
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
					if (source->output_index != NONE)
					{
						if (!path_node_point_to_world(source->output_index, &source->point, &start))
						{
							start = source->point;
						}
					}
					else
					{
						start = source->point;
					}
					if (out_point->output_index != NONE)
					{
						if (!path_node_point_to_world(out_point->output_index, &out_point->point, &end))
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
