/* Lists the objects in an actor's way as circles on the ground plane and shortens the actor's route.
   avoidance_search.cpp uses the circles to find a detour.
   Touching or overlapping circles form groups for avoidance. Path smoothing skips unnecessary
   steps and tries waypoints around corners of closed sectors.
   A sector is a patch of ground, closed here if the actor cannot walk on it.
   Start at obstacle_list_collect_nearby for obstacles and path_smooth_steps for smoothing.
   Seen from above, the left of (x, y) is (-y, x). */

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
#include "physlib_components.h"
#include "scenario_flocks.h"
#include "machine_object_type.h"
#include "unit_record.h"
#include "bit_vector.h"
#include "physics_model_body_assembly.h"

enum
{
	k_obstacle_bit_vector_words = 2, /* one bit for each of the k_obstacle_list_capacity circles */
	k_maximum_boundary_vertex_steps = 50, /* advances allowed around one vertex before the next makes the walk fail */
};

#define k_obstacle_tangent_clearance_margin 0.00390625f

#define k_maximum_smooth_distance_squared 400.0f
#define k_maximum_nearby_objects 128

#define k_vault_approach_cosine 0.95f
#define k_marker_approach_cosine 0.9f
#define k_obstacle_location_raise 0.05f
#define k_vault_span_extension 0.2f
#define k_leap_span_margin 0.1f
/* Room added to the radius of a friend's or enemy's circles */
#define k_friendly_vehicle_clearance 4.0f
#define k_friendly_biped_clearance_in_vehicle 1.0f
#define k_enemy_biped_close_approach_clearance 0.5f
/* The direction counts as leading up or down if its vertical part reaches this size.
   Vehicle steering passes a whole waypoint offset, not a unit direction. */
#define k_obstacle_vertical_threshold 0.2f
#define k_obstacle_vertical_weight_squared 4.0f
#define k_retry_biped_speed 2.0f
#define k_corner_cross_tolerance 0.0001f
#define k_corner_side_tolerance 0.001
#define k_path_corner_clearance 0.05
#define k_corner_maximum_distance_factor_squared 4.0f

/* The bits of an object's flags that decide whether it is an obstacle. no_obstacle leaves it out.
   restricted_spheres overrides that bit and admits only the spheres flagged for it.
   Depleted bipeds and objects whose definitions set no_obstacle stay out either way. */
struct s_obstacle_object_flags
{
	dword : 22;
	dword restricted_spheres : 1;
	dword no_obstacle : 1;
	dword : 8;
};

/* Short view of vitality_flags in s_object_common_datum */
struct s_obstacle_vitality_flags
{
	word : 2;
	word body_depleted : 1;
	word : 13;
};

/* Short view of the flags in s_object_definition */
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

/* Flags of an obstacle sphere. A sphere counts only if it passes every test that applies. */
#define k_obstacle_sphere_on_clear_machine_flag 1 /* required on a machine treated as clear */
#define k_obstacle_sphere_for_vehicles_flag 2 /* counts only for an actor in a vehicle */
#define k_obstacle_sphere_on_restricted_object_flag 4 /* required by restricted_spheres */

/* A sphere in a collision model that stands for part of the object in the path search */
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

// Returns the dot product of two horizontal vectors.
static inline real dot_product2d(point2f const *a, point2f const *b)
{
	return a->x * b->x + a->y * b->y;
}

// Returns the squared length of a horizontal vector.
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
	point2f_set(left_direction, cosine * direction->x - sine * direction->y,
		direction->x * sine + cosine * direction->y);
	*tangent_length = cosine * distance;
}

/* Normalizes a vector in place and returns its original length.
   A vector shorter than 0.0001 stays unchanged and gives 0. */
static inline real path_normalize_planar_direction(point2f *v)
{
	real magnitude = (real)sqrt(length_sq2f(v));

	if (fabs(magnitude) < k_real_math_minimum_length)
	{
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

/* Writes the directions to pass on either side of the obstacle and the distance to contact.
   The circle grows by radius plus 1/256. On or inside it, the distance is zero and the directions
   are perpendicular to the radius. Within 0.0001 of the center, right is -y and left is +y. */
// @retail 0x2c1d90
void obstacle_tangent_directions(point2f const *point, s_obstacle_list const *list, short index, real radius,
	point2f *right_direction, point2f *left_direction, real *tangent_length)
{
	s_obstacle const *obstacle = &list->obstacles[index];
	point2f direction;
	real distance;

	vector2d_from_points2d(point, &obstacle->center, &direction);
	distance = path_normalize_planar_direction(&direction);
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

/* Returns true if it adds an ungrouped obstacle and counts its retry and destruction flags.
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

/* Short view of an object's record: what decides whether the object is in the way and which spheres of its
   collision model count. The fields from actor_index on belong to units, except the two of machines.
   The unused_ bytes hold fields that this file does not read. */
struct s_obstacle_object_view
{
	long definition_index;
	s_obstacle_object_flags flags;
	byte unused_after_flags[0x28 - 0x8];
	s_location location;
	point3f bounds_center;
	real bounds_radius;
	byte unused_after_bounds[0x88 - 0x40];
	vector3f velocity;
	byte unused_after_velocity[0xaa - 0x94];
	char type;
	byte unused_after_type[0xb4 - 0xab];
	long physlib_component_index; /* the object's physics component, or NONE */
	byte unused_after_physlib_component[0xec - 0xb8];
	real body_vitality;
	byte unused_after_body_vitality[0x10a - 0xf0];
	s_obstacle_vitality_flags vitality_flags;
	byte unused_after_vitality_flags[0x12c - 0x10c];
	long actor_index;
	byte unused_after_actor[0x138 - 0x130];
	short team;
	byte unused_after_team[2];
	long player_index;
	real machine_position; /* 0 for a closed door, 1 for a fully open one */
	byte unused_after_machine_position[0x1cc - 0x144];
	byte machine_flags;
	byte unused_after_machine_flags[0x248 - 0x1cd];
	long driver_index;
	byte unused_after_driver[0x3dc - 0x24c];
	char physics_mode; /* e_biped_physics_mode, on a biped */
	byte unused_after_physics_mode[0x448 - 0x3dd];
	long support_object_index; /* the object a walking biped stands on, or NONE */
};

/* On a clear machine, only spheres with k_obstacle_sphere_on_clear_machine_flag count. */
#define k_machine_is_obstacle_flag 1 /* always clear without this bit */
#define k_machine_is_clear_when_open_flag 2 /* clear when fully open or automatic */

/* Short view of a machine definition */
struct s_obstacle_device_definition
{
	byte unused_before_machine_flags[0x11e];
	word machine_flags;
};

/* Returns the object with the fields used to decide whether it blocks the actor. */
static inline s_obstacle_object_view *obstacle_object_get(long object_index)
{
	return (s_obstacle_object_view *)ai_object_get(object_index);
}

/* Appends ground circles from nearby objects' collision spheres. Supply settings and initialized lists.
   radius is how far around position to search. The circles do not grow by it.
   Objects the actor can act on go into blocking_obstacles. When the actor is in a vehicle, so do friendly
   vehicles ahead that have a driver and move forward or whose driver moves forward.
   Both are skipped if that list is NULL. Other obstacles go into obstacles.
   Each list holds 64 circles. */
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
	bool facing_allows_vault = true;
	bool facing_allows_smash_leap_or_climb = true;
	bool has_vehicle = false;
	if (actor_index != NONE)
	{
		actor = actor_get(actor_index);
		s_obstacle_object_view *unit = obstacle_object_get(actor->unit_index);
		/* If actor_forward is supplied, the proposed direction must be less than 30 degrees from it
		   for smashing, leaping and climbing. Vaulting allows about 18 degrees. */
		if (actor_forward)
		{
			real dot = dot3f(direction, actor_forward);
			facing_allows_vault = dot > k_vault_approach_cosine;
			facing_allows_smash_leap_or_climb = dot > k_cosine_30_degrees;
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
		// Without an actor the facing is not tested. The flag is true already.
		facing_allows_vault = true;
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
			if (TEST_FIELD_BIT(obstacle_object_get(object_index)->vitality_flags.body_depleted))
				continue;
			if (actor_index != NONE)
			{
				// Skip the biped if the actor has a reference to it or its swarm but has yet to perceive it.
				long reference_index = actor_resolve_object_prop(object_index, actor_index, false);
				if (reference_index != NONE && prop_ref_get(reference_index)->state < _prop_perceived)
					continue;
			}
			long other_actor_index = object->actor_index;
			if (other_actor_index != NONE)
			{
				s_actor_view *other = actor_get(other_actor_index);
				bool enemy = actor && game_is_team_hostile(other->team, actor->team);
				// On foot or without an actor, skip bipeds moving within 45 degrees of directly away.
				if (other->is_moving && (!actor || actor->vehicle_index == NONE))
				{
					point3f object_world_position;
					object_get_world_position(object_index, &object_world_position);
					vector3f offset;
					vector3d_from_points3d(position, &object_world_position, &offset);
					if (vector3f_normalize_get_length(&offset) > 0.0f)
					{
						real dot = dot3f(&offset, &other->path_direction);
						if (dot > magnitude3d(&other->path_direction) * k_cosine_45_degrees)
							continue;
					}
				}
				// An actor in a vehicle leaves extra room around friends, and any actor on close approach around enemies.
				if (actor)
				{
					if (actor->vehicle_index != NONE && !enemy)
						inflation = k_friendly_biped_clearance_in_vehicle;
					else if (enemy && actor->is_close_approach_enabled)
						inflation = k_enemy_biped_close_approach_clearance;
				}
				skip_classification = !enemy;
			}
			else if (actor && object->player_index != NONE)
			{
				bool enemy = team_is_enemy(actor->team, k_ai_player_team);
				if (actor->vehicle_index != NONE && !enemy)
					inflation = k_friendly_biped_clearance_in_vehicle;
				else if (enemy && actor->is_close_approach_enabled)
					inflation = k_enemy_biped_close_approach_clearance;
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
			/* At position 1 the machine is fully open. */
			if (!(device->machine_flags & k_machine_is_obstacle_flag) ||
				((device->machine_flags & k_machine_is_clear_when_open_flag) &&
					(obstacle_object_get(object_index)->machine_position == 1.0f ||
						!(obstacle_object_get(object_index)->machine_flags & k_machine_not_automatic_flag))))
				only_marked_spheres = true;
		}
		else if (type == _object_kind_crate)
		{
			// Ignore a crate if its highest physics body level is 0 or 1. The highest level supplies a missing
			// obstacle priority below. Each moving body group's highest level helps select its collision layer.
			long component_index = obstacle_object_get(object_index)->physlib_component_index;
			if (component_index != NONE && physlib_component_get(component_index)->maximum_body_level <= k_maximum_low_body_level)
				continue;
		}
		real combined_radius = object->bounds_radius + radius;
		vector3f offset;
		vector3d_from_points3d(position, &object->bounds_center, &offset);
		real distance_squared = length_sq3f(&offset);
		if (!(distance_squared <= combined_radius * combined_radius))
			continue;
		s_object_definition const *definition =
			(s_object_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		// The bit field picks out the exclusion bit in the definition flags.
		if (TEST_FIELD_BIT(((s_obstacle_definition_flags const *)&definition->flags)->no_obstacle))
			continue;
		s_obstacle_ai_properties *ai_properties = NULL;
		bool blocking = false;
		dword obstacle_flags = 0;
		dword destructible_flag = 0;
		bool is_intact = true;

		// Decide whether the actor can ignore the object or act on it: smash, jump over, vault, leap onto or climb it.
		// An object it can act on counts as blocking. skip_classification keeps friendly bipeds, and friendly
		// vehicles for an actor on foot, as ordinary obstacles.
		// Treat the transition object as an ordinary obstacle to avoid repeating a maneuver.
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
			// If the object's definition gives no priority, use its highest physics body level. Skip destroyed objects.
			if (priority == 0)
			{
				long component_index = object->physlib_component_index;
				if (component_index != NONE)
					priority = physlib_component_get(component_index)->maximum_body_level;
				if (!is_intact)
					continue;
			}
			if (priority > 0)
			{
				if (ignore_priority >= priority)
					continue;
				if (smash_priority >= priority && facing_allows_smash_leap_or_climb)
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
			/* A marker gives a named position and orientation on the object.
			   An upright marker has its forward axis pointing nearly straight up.
			   For vaults and leaps, the span starts at the marker and runs along its up axis for the length
			   of its scale. Vaults extend both ends and leaps trim them. The actor approaches along either sign of the left axis.
			   k_obstacle_collect_vault, _leap and _climb each enable the check for their markers. */
			if (TEST_FIELD_BIT(flags & k_obstacle_collect_vault) && facing_allows_vault)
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
			if (TEST_FIELD_BIT(flags & k_obstacle_collect_leap) && facing_allows_smash_leap_or_climb)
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
			if (TEST_FIELD_BIT(flags & k_obstacle_collect_climb) && facing_allows_smash_leap_or_climb)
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
			// In a vehicle, give friendly units ahead extra room if they have a driver and either the unit
			// or its driver moves forward.
			if (actor && actor->vehicle_index != NONE && ((1 << object->type) & k_object_unit_mask))
			{
				point3f object_world_position;
				object_get_world_position(object_index, &object_world_position);
				vector3f offset;
				vector3d_from_points3d(position, &object_world_position, &offset);
				real dot = dot3f_kij(&offset, direction);
				if (dot > 0.0f && object->driver_index != NONE)
				{
					short team = object->team;
					if (team == actor->team || !game_is_team_hostile(team, actor->team))
					{
						long driver_actor_index = obstacle_object_get(object->driver_index)->actor_index;
						s_actor_view *driver_actor = NULL;
						if (driver_actor_index != NONE)
							driver_actor = actor_get(driver_actor_index);
						if ((driver_actor_index != NONE && driver_actor->is_moving &&
								vector3d_dot_product_zyx(&driver_actor->path_direction, direction) > 0.0f) ||
							vector3d_dot_product_zyx(&object->velocity, direction) > 0.0f)
						{
							obstacle_flags |= k_obstacle_flag_friendly_vehicle;
							blocking = true;
							inflation = k_friendly_vehicle_clearance;
						}
					}
				}
			}
			/* k_obstacle_collect_destructible marks destructible objects only among the ordinary obstacles. */
			if (ai_properties && TEST_FIELD_BIT(flags & k_obstacle_collect_destructible) &&
				(ai_properties->flags & k_object_ai_destructible_flag))
				destructible_flag = k_obstacle_flag_destructible;
		}
		if (definition->model_tag_index == NONE)
			continue;

		// The model tag begins with references. The second is the collision model (collision_model_index of
		// s_model_tag_view). It is read as a reference to match the original's code.
		s_tag_reference const *model =
			(s_tag_reference const *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		if (model[1].tag_index == NONE)
			continue;
		s_obstacle_collision_model_view *collision_tag =
			(s_obstacle_collision_model_view *)g_tag_instances[model[1].tag_index & k_tag_index_mask].bytes;
		if (collision_tag->count <= 0)
			continue;
		transform4x3f object_matrix;
		object_compute_world_transform(object_index, &object_matrix);

		for (short s = 0; s < collision_tag->count; ++s)
		{
			s_obstacle_sphere const *sphere = &collision_tag->spheres[s];
			if ((only_marked_spheres && !(collision_tag->spheres[s].flags & k_obstacle_sphere_on_clear_machine_flag)) ||
				(restricted_spheres && !(collision_tag->spheres[s].flags & k_obstacle_sphere_on_restricted_object_flag)) ||
				(!has_vehicle && (collision_tag->spheres[s].flags & k_obstacle_sphere_for_vehicles_flag)))
				continue;
			// Each sphere follows its model node or the whole object.
			point3f center;
			real bounding_reach;
			if (collision_tag->spheres[s].node != NONE)
			{
				transform4x3f *matrix = object_node_transform(object_index, collision_tag->spheres[s].node);
				transform4x3f_apply_point(matrix, &sphere->center, &center);
				bounding_reach = sphere->radius * matrix->scale;
			}
			else
			{
				transform4x3f_apply_point(&object_matrix, &sphere->center, &center);
				bounding_reach = sphere->radius * object_matrix.scale;
			}
			// A sphere that ends more than one unit below or above the position counts only if the direction leads
			// down or up to it.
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
			// Flag spheres ahead on fast forward-moving bipeds. If the detour search in avoidance_search.cpp
			// finds no way, it can run once more. A normal retry ignores the flagged circles.
			dword ordinary_obstacle_flags = 0;
			if (object->type == _object_kind_biped)
			{
				real dot = dot3f(&difference, direction);
				if (dot > 0.0f && vector3d_dot_product_zyx(&object->velocity, direction) > k_retry_biped_speed)
					ordinary_obstacle_flags = k_obstacle_flag_ignore_on_retry;
			}
			ordinary_obstacle_flags |= destructible_flag | obstacle_flags;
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
			real expanded_radius;
			real distance_squared;

			expanded_radius = obstacle->radius + radius;
			vector2d_from_points2d(point, &obstacle->center, &offset);
			distance_squared = length_sq2f(&offset);
			if (distance_squared <= expanded_radius * expanded_radius)
			{
				return i;
			}
		}
	}
	return NONE;
}

/* Returns true if the ray hits a circle before maximum_distance and writes the nearest hit.
   Supply a unit direction. Each circle grows by radius. Only centers strictly ahead count,
   even when the origin is on or inside the expanded circle, which gives a hit at distance zero.
   ignore_flagged skips circles with k_obstacle_flag_ignore_on_retry set. */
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
				real expanded_radius;

				// The expanded circle leaves room for the actor.
				vector2d_from_points2d(origin, &obstacle->center, &offset);
				expanded_radius = obstacle->radius + radius;
				along = dot_product2d(direction, &offset);
				if (along > 0.0f)
				{
					real outside = length_sq2f(&offset) - expanded_radius * expanded_radius;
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

/* Marks the first circle and all circles connected to it by contact or overlap after each grows by radius.
   bits holds one bit per circle. The function clears it first, and a first_index of NONE leaves it clear. */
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
					real expanded_radius_sum;
					real other_radius = other->radius;
					expanded_radius_sum = (current->radius + radius) + (other_radius + radius);
					vector2d_from_points2d(&current->center, &other->center, &offset);
					expanded_radius_sum *= expanded_radius_sum;
					real offset_length_squared = offset.x * offset.x;
					offset_length_squared += offset.y * offset.y;
					if (offset_length_squared <= expanded_radius_sum)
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

/* Numbers connected groups of touching or overlapping circles from zero after each grows by radius. */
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

/* The +y direction stands in for one too short to normalize. */
point2f const *g_real_math_unit_j2d = &g_matrix4x3_identity_transform.left.xy;

/* Scales a horizontal offset. The input and output can be the same point. */
PRIVATE __forceinline void path_scale_offset_direction(real scale, point2f const *v, point2f *out)
{
	out->x = scale * v->x;
	out->y = v->y * scale;
}

/* Normalizes a vector in place and returns its length. A vector shorter than 0.0001 stays as it is and gives 0. */
PRIVATE __forceinline real path_normalize_offset_direction(point2f *v)
{
	real magnitude = (real)sqrt(length_sq2f(v));
	if (fabs(magnitude) < k_real_math_minimum_length)
		magnitude = 0.0f;
	else
	{
		path_scale_offset_direction(1.0f / magnitude, v, v);
	}
	return magnitude;
}

/* Places a waypoint where two tangents of the circle around a corner meet. tangent_points holds the two points
   where they touch it.
   If the two radius vectors have a cross product below 0.0001 in magnitude or the intersection is over two radii away,
   the waypoint lies one radius beyond the first point, along the incoming direction (from previous to that point). An
   incoming vector shorter than 0.0001 defaults to +y. */
// @retail 0x2c2910
void path_corner_build_waypoint(point2f const *tangent_points, point2f const *center, point2f const *previous, real radius, point2f *result)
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
	vector2d_from_points2d(center, &tangent_points[0], &first_offset);
	vector2d_from_points2d(center, &tangent_points[1], &second_offset);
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
	vector2d_from_points2d(previous, tangent_points, &direction);
	real magnitude = (real)sqrt(length_sq2f(&direction));
	if (fabs(magnitude) < k_real_math_minimum_length)
		magnitude = 0.0f;
	else
	{
		path_scale_offset_direction(1.0f / magnitude, &direction, &incoming_unit_direction);
	}
	if (magnitude == 0.0f)
	{
		incoming_unit_direction = *g_real_math_unit_j2d;
	}
	result->x = tangent_points[0].x + incoming_unit_direction.x * radius;
	result->y = tangent_points[0].y + incoming_unit_direction.y * radius;
}

/* Finds the tangent point on the right or left as seen from the point toward the center.
   On or inside the circle, uses the nearest rim point, or the one along +y if the point
   is less than 0.0001 from the center. */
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
		// A positive cross product puts candidate 1 to the left of candidate 0.
		long orientation = first_tangent.x * second_tangent.y - first_tangent.y * second_tangent.x > 0.0f ? 1 : 0;
		*result = candidates[orientation != right_side];
	}
	else
	{
		point2f offset;
		vector2d_from_points2d(center, point, &offset);
		real magnitude = (real)sqrt(length_sq2f(&offset));
		if (fabs(magnitude) < k_real_math_minimum_length)
			magnitude = 0.0f;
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

/* Returns true for a walkable sector unless its first breakable surface is broken.
   Only sectors marked breakable get this check. NONE and k_pathfinding_invalid_index give false. */
PRIVATE __forceinline bool path_sector_is_open(s_pathfinding_data const *pathfinding, long index)
{
	if (index == NONE || index == k_pathfinding_invalid_index)
	{
		return false;
	}
	return (pathfinding->sectors[index].flags & k_pathfinding_sector_walkable_flag) &&
		(!(pathfinding->sectors[index].flags & k_pathfinding_sector_breakable_flag) ||
			!pathfinding_sector_has_broken_surface(pathfinding, &pathfinding->sectors[index]));
}

/* Returns true if the sector on the given side of the edge is open. */
PRIVATE __forceinline bool path_edge_sector_is_open(s_pathfinding_data const *pathfinding, s_pathfinding_edge const *edge,
	long side)
{
	word index = edge->sector_indices[side];
	// The index is 16 bits wide, so a missing sector meets only the second test.
	if (index == NONE || index == (word)NONE)
	{
		return false;
	}
	s_pathfinding_sector const *sector = &pathfinding->sectors[index];
	return (sector->flags & k_pathfinding_sector_walkable_flag) &&
		(!(sector->flags & k_pathfinding_sector_breakable_flag) || !pathfinding_sector_has_broken_surface(pathfinding, sector));
}

/* Returns true if it finds and writes the corner where the boundary turns away from the circle around origin.
   The boundary separates open sectors from closed ones. The walk along it starts at edge_index.
   Returns false if an edge on the walk has no open sector, the walk returns to its first vertex
   or it finds no next edge. It also fails if it circles one vertex or advances more than 50 times around it.
   As seen from the first open sector, right_side selects the right corner if true and the left if false.
   A portal is a link of type _pathfinding_link_edge that joins two edges. It can restart the walk on another
   edge and reset the first-vertex check. The second parameter is unused. */
// @retail 0x2c3030
bool path_find_boundary_corner(s_pathfinding_data const *pathfinding, byte const *unused_can_cross_broken_surfaces, point2f const *origin, real radius,
	long edge_index, bool right_side, point2f *result)
{
	long first_vertex = NONE;
	long previous_vertex = NONE;
	long current_edge = edge_index;
	for (;;)
	{
		/* The link of an edge names another edge that it joins. If the sector across that one is open,
		   the previous vertex is the corner. */
		s_pathfinding_edge const *edge = &pathfinding->edges[current_edge];
		bool first_open = path_edge_sector_is_open(pathfinding, edge, 0);
		long sector_index = edge->sector_indices[!first_open];
		if (!path_sector_is_open(pathfinding, sector_index))
		{
			return false;
		}
		s_pathfinding_sector const *sector = &pathfinding->sectors[sector_index];
		if (previous_vertex != NONE)
		{
			short link_index = edge->link_index;
			if (link_index != NONE && pathfinding->link_count > 0)
			{
				s_pathfinding_edge const *linked_edge = &pathfinding->edges[pathfinding->links[link_index].index];
				long opposite_sector = linked_edge->sector_indices[linked_edge->second_sector_index != sector_index];
				if (path_sector_is_open(pathfinding, opposite_sector))
				{
					*result = *(point2f const *)&pathfinding->vertices[previous_vertex];
					return true;
				}
			}
		}

		/* Put the open sector on the right and test whether the boundary turns away from the circle.
		   normal points into the open sector. open_side_origin lies one radius from origin along normal,
		   closed_side_origin one radius the other way. The walk goes on if closed_side_origin is on the open side
		   of the edge's line. It also goes on if open_side_origin is on that side and start lies behind it
		   on a right walk, or not behind it on a left walk. The first edge of a walk and the first after
		   a portal always pass this direction test. */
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
		bool continue_along_boundary = false;
		point2f direction;
		vector2d_from_points2d(start, end, &direction);
		point2f normal = { direction.y, 0.0f - direction.x };
		path_normalize_offset_direction(&normal);
		point2f open_side_origin;
		point2f closed_side_origin;
		open_side_origin.x = origin->x + normal.x * radius;
		open_side_origin.y = origin->y + normal.y * radius;
		closed_side_origin.x = origin->x + normal.x * (0.0f - radius);
		closed_side_origin.y = origin->y + normal.y * (0.0f - radius);
		point2f open_side_to_start;
		point2f closed_side_to_start;
		vector2d_from_points2d(&open_side_origin, start, &open_side_to_start);
		vector2d_from_points2d(&closed_side_origin, start, &closed_side_to_start);
		if ((dot_product2d(&open_side_to_start, &direction) < 0.0f ? 1 : 0) == right_side &&
			cross_product2d((vector2f const *)&open_side_to_start, (vector2f const *)&direction) < 0.0f)
		{
			continue_along_boundary = true;
		}
		if (cross_product2d((vector2f const *)&closed_side_to_start, (vector2f const *)&direction) < 0.0f)
		{
			continue_along_boundary = true;
		}
		if (first_vertex == NONE)
		{
			continue_along_boundary = true;
		}

		/* A reversal or a starting edge with k_pathfinding_edge_ends_corner_walk_flag gives the corner
		   immediately. Any other return to the first vertex fails. */
		long vertex;
		if ((continue_along_boundary != first_open) == right_side)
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
		if (!(sector->flags & k_pathfinding_sector_ignores_links_flag))
		{
			s_pathfinding_link const *portal;
			for (long link_index = sector->first_link_index; link_index != NONE && pathfinding->link_count > 0;
				link_index = portal->next)
			{
				portal = &pathfinding->links[link_index];
				if (portal->type == _pathfinding_link_edge)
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

		/* Walk around the vertex to an open sector on a right walk or a closed one on a left walk. */
		{
			short step_count = 0;
			long first_edge = current_edge;
			for (;;)
			{
				bool forward = vertex == edge->vertices[1];
				if (path_sector_is_open(pathfinding, edge->sector_indices[!forward]) == right_side)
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

// Scales a planar vector to unit length and returns its original length.
// A vector shorter than 0.0001 stays unchanged and gives 0.
// The corner comparison calls normalize2d out of line to match the original's code.
__declspec(noinline) real normalize2d(point2f *v);

/* Returns true to try the right corner first, false for the left. Nearly coincident previous_point
   and endpoint favor the right. For corners clearly on opposite sides of their line, the shorter route
   from current_point through a corner to endpoint wins. Otherwise the smaller turn wins. Ties favor the left. */
// @retail 0x2c2a70
bool path_is_right_corner_preferred(point2f const *previous_point, point2f const *endpoint,
	point2f const *right_corner, point2f const *left_corner, point2f const *current_point)
{
	point2f direction;
	vector2d_from_points2d(previous_point, endpoint, &direction);
	bool result;
	if (path_normalize_offset_direction(&direction) <= 0.0f)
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
		path_normalize_offset_direction(&right_to_previous);
		vector2d_from_points2d(left_corner, previous_point, &left_to_previous);
		path_normalize_offset_direction(&left_to_previous);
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
			/* Compare signed turns, counting opposite directions around the two corners. */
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
			real right_distance = (real)sqrt(length_sq2f(&current_to_right)) + (real)sqrt(length_sq2f(&endpoint_to_right));
			real left_distance = (real)sqrt(length_sq2f(&current_to_left)) + (real)sqrt(length_sq2f(&endpoint_to_left));
			result = right_distance < left_distance;
		}
	}
	return result;
}

// Only path_smooth_steps below needs the sector traces.
#include "path_sector_traces.h"

/* Writes a shorter route to result. Skips walking steps where a straight path is clear, keeps special moves
   (jumps, climbs and vertical moves) and tries waypoints around blocking edges.
   It tries a waypoint only if it finds both corners and accepts it only if both legs trace clear.
   Supply at least one step. The scan stops at four steps or after a step more than 20 units from the start.
   It clears complete unless it copies the last step directly. Without pathfinding data it returns no steps and
   clears complete. */
// @retail 0x2c2060
void __stdcall path_smooth_steps(s_path_search_state *query, short count, s_actor_point_entry const *points,
	short *result_count, s_actor_point_entry *result, bool *complete)
{
	/* Add 0.05 units to the actor's radius only for the waypoint. Trace its two legs along their center lines.
	   Written this way to match the original's code. */
	real source_radius = query->source.radius;
	real radius = source_radius + k_path_corner_clearance;
	s_pathfinding_data *current_pathfinding = pathfinding_get_current_block();
	if (current_pathfinding)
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
				long blocking_edge = k_pathfinding_invalid_index;
				short next = NONE;
				bool has_special_link_or_blocked_step = false;
				short link_index = NONE;
				short type = NONE;
				short binding_index;
				s_actor_point_entry const *step = &points[index];

				/* Preserve special links directly; for walking steps, scan ahead to the next special link. */
				if (points[index].type != NONE)
				{
					next = index;
					link_index = points[index].link_index;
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
							blocking_edge = k_pathfinding_invalid_index;
							has_special_link_or_blocked_step = true;
							break;
						}
						++end;
					}
					/* Scan backward until a step is clear or its horizontal distance is below 0.0001.
					   Keep the last blocked step tested so the path can try rounding the corner. */
					for (short candidate = end - 1; candidate >= index; --candidate)
					{
						point2f direction;
						vector2d_from_points2d(&origin, (point2f *)&points[candidate].point.point, &direction);
						real distance = path_normalize_planar_direction(&direction);
						if (!(distance > 0.0f))
						{
							break;
						}
						s_avoidance_trace trace;
						if (!avoidance_trace_clearance(current_pathfinding, NULL, NONE, &origin, sector,
							points[candidate].sector_index, &direction, source_radius, distance, false, candidate == count - 1,
							false, &query->link_exclusions, &trace))
						{
							break;
						}
						blocking_edge = trace.edge;
						next = candidate;
						has_special_link_or_blocked_step = true;
					}
					// Copy the destination directly if clear or too close horizontally to test.
					if (!has_special_link_or_blocked_step)
					{
						result[emitted_count++] = points[count - 1];
						copied_last = true;
						break;
					}

					/* Try routing around either boundary corner of the blocking edge. */
					if (blocking_edge != k_pathfinding_invalid_index)
					{
						s_actor_point_entry const *next_step = &points[next];
						if (next_step->type == NONE)
						{
							point2f right_corner;
							point2f left_corner;
							// The corner search uses the search state's sector data.
							// The clearance trace above uses the current structure's sector data.
							bool has_right_corner = path_find_boundary_corner(query->pathfinding,
								&query->source.can_cross_broken_surfaces, &origin, source_radius, blocking_edge, true, &right_corner);
							bool has_left_corner = path_find_boundary_corner(query->pathfinding,
								&query->source.can_cross_broken_surfaces, &origin, source_radius, blocking_edge, false, &left_corner);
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
								long link_exclusions = (long)&query->link_exclusions;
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
									// Use the two rim points to build a waypoint around the corner.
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
									path_trace_horizontal_segment(current_pathfinding, (s_path_node_position *)&start, sector,
										(s_path_node_position *)&target, NONE, link_exclusions, &first_leg_trace);
									if (!first_leg_trace.blocked &&
										!path_trace_horizontal_segment(current_pathfinding, (s_path_node_position *)&target,
											first_leg_trace.sector_index,
											&next_step->point, next_step->sector_index, link_exclusions, &second_leg_trace))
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

				/* Take the walking step before next if there is one in this scan.
				   It either tests clear or lies too close horizontally to test.
				   Otherwise take the current step and advance by one. */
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

				/* Emit the smoothed step and check the step and distance limits. */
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
					out->link_index = link_index;
				}
				else
				{
					out->type = NONE;
					out->link_index = NONE;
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
					// Different bindings require a world-space distance check. Keep stored coordinates if conversion
					// fails.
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
