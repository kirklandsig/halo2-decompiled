// @flags /O2 /arch:SSE /Gr
/* The physics of walking characters, bipeds and creatures alike: which contacts carry a character, how it
   moves along with a platform or another body it stands on, and its velocity, upright direction and ground
   surface in each tick. Start at character_physics_update_ground_contact for support and
   character_physics_step_walker for movement. */

#include "angles.h"
#include "object_kinds.h"
#include "character_physics_records.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "havok_components.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "data_array.h"
#include <math.h>
#include "object_carrier_list.h"
#include "object_tag_definitions.h"
#include "point2f_normalize.h"
#include "vector2f_products.h"
#include "layout_checks.h"

#include "vector_magnitudes.h"
#include "game_time.h"
#include "matrix4x3.h"
#include "havok_bsp_surface_shapes.h"
#include "havok_contact_properties.h"
#include "matrix_products.h"
#include "vehicles.h"
#include "physics_globals.h"
#include "view_projection_and_weather.h"
#include "real_math_validity.h"
#include "vector_basis_and_quaternion.h"
#include "moving_platform_velocity.h"
#include "value_limits.h"

enum
{
	k_max_walk_ticks = 0xfe,
	k_max_support_contacts = 3
};

/* s_havok_component_contact::surface_flags. character_physics_update_ground_contact says what they do. */
#define k_contact_surface_priority_bit 1
#define k_contact_surface_direct_support_flag 4

#define k_surface_follow_turn_rate_radians_per_second 5.2359877f
#define k_ground_adhesion_speed 0.234f
/* Where the ground's normal does not point upward, as on a wall, the vertical part of the movement counts this many
   times. */
#define k_wall_vertical_movement_scale 5.0f
/* A contact gives no direct support if the walker's horizontal motion takes it away from the surface faster than
   this, in world units per second. Surface followers are exempt. */
#define k_direct_support_max_leaving_speed 0.5f
#define k_direct_support_minimum_forward_control -0.001f
#define k_direct_support_minimum_impulse 0.0001f
#define k_ground_minimum_normal_z 0.001f
#define k_contact_minimum_overhang_z -0.999f
#define k_contact_sphere_center_margin 0.001f
#define k_contact_moving_min_distance -0.25f
#define k_contact_min_distance -0.1f
#define k_contact_airborne_max_distance 0.1f
#define k_contact_grounded_max_distance 0.2f
#define k_contact_max_separation 0.0328f
#define k_contact_search_down_scale 30.0f
#define k_contact_search_maximum_dot -0.025f

/* The walker remembers its supporting body and transform, the last recorded input and its tick.
   walk_ticks counts walking steps since reset and stops at 254. */
struct s_walker_state
{
	vector3f platform_velocity; /* last sample at the character's position */
	long last_input_tick;
	vector3f input;
	long support_component_index;
	long support_rigid_body_index;
	transform4x3f matrix;
	long cleared_with_material; // Walkers clear this to NONE with the material and never read it.
	long support_object_index;
	short material;
	byte walk_ticks;
	byte unused_by_walking; // The walking code neither reads nor writes this byte.
	vector3f normal;
	real landing_speed;
};
CHECK_OFFSET(s_walker_state, platform_velocity, 0);
CHECK_OFFSET(s_walker_state, unused_by_walking, 0x63);
CHECK_OFFSET(s_walker_state, normal, 0x64);

transform4x3f *g_real_math_identity_matrix4x3 = (transform4x3f *)&g_matrix4x3_identity_transform;
extern short g_surface_material_none;

// Clears support and movement history and restores the default surface normal, material and transform.
// The volatile stores are written this way to match the original's code.
// @retail 0x1f03e0
void character_physics_reset_walker(s_walker_state *state)
{
	*(volatile long *)&state->last_input_tick = NONE;
	state->platform_velocity.xyz = g_real_math_zero_vector3d->xyz;
	state->walk_ticks = 0;
	state->normal = *g_real_math_up3d;
	*(volatile short *)&state->material = g_surface_material_none;
	*(volatile long *)&state->cleared_with_material = NONE;
	state->support_object_index = NONE;
	state->support_component_index = NONE;
	state->support_rigid_body_index = NONE;
	state->landing_speed = 0.0f;
	state->matrix = *g_real_math_identity_matrix4x3;
}

// Chooses the direction for the movement animation from the larger horizontal component of the controls.
// Vertical input alone selects forward. Without any input the direction stays as it was.
// @retail 0x1f1930
void character_physics_select_step_direction(s_biped_physics_move *move, s_biped_movement_input const *input)
{
	if (input->control.i != 0.0f || input->control.j != 0.0f || input->control.k != 0.0f)
	{
		if (fabs(input->control.i) < fabs(input->control.j))
		{
			if (input->control.j < 0.0f)
				move->direction = _movement_direction_right;
			else
				move->direction = _movement_direction_left;
		}
		else
		{
			if (input->control.i < 0.0f)
				move->direction = _movement_direction_back;
			else
				move->direction = _movement_direction_forward;
		}
	}
}

// Saves the ground normal and material. A contact index of NONE selects the default material.
// The union and the repeated test match the original compiler's code.
// @retail 0x1f1df0
void character_physics_set_ground_surface(s_walker_state *state, long component_index, long contact_index, vector3f const *normal)
{
	union /* one field, read as two types to match the original's code */
	{
		short signed_ground_material_index;
		word ground_material_index;
	} contact_material;
	contact_material.signed_ground_material_index = 0;
	s_havok_component *component = (s_havok_component *)(g_havok_components->data +
		(component_index & k_record_pool_index_mask) * sizeof(s_havok_component));

	state->normal = *normal;
	if (contact_index != NONE)
		contact_material.signed_ground_material_index = component->contacts.data[contact_index].material_b;
	if (contact_index == NONE)
		state->material = g_havok_default_material_index;
	else
		state->material = (short)contact_material.ground_material_index;
}

// Returns true if the last carrier confirmed by ground contact supplies a velocity sample
// at the character's position. This is the settled carrier. It can differ from the object
// the character now stands on.
// Reports the velocity and its change since the previous sample. Saves the new velocity
// and platform transform on success. havok_component_sample_point_motion returns the
// identity rotation on success.
// @retail 0x1f1e50
bool character_physics_sample_platform_motion(s_walker_state *state, s_biped_movement_input const *input,
	vector3f *velocity, vector3f *delta_velocity, matrix3x3 *rotation)
{
	bool result = false;
	long object_index = input->settled_carrier_index;
	if (object_index != NONE)
	{
		s_object_carrier_list_state *objects = g_object_carrier_list;
		for (long i = 0; i < objects->object_count; i++)
		{
			if (objects->object_indices[i] == object_index)
			{
				s_object_common_datum *object = ((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
				result = havok_component_sample_point_motion(object->havok_component_index, &state->platform_velocity,
					&input->position, &input->matrix, &state->matrix, velocity, delta_velocity, rotation);
				break;
			}
		}
	}
	return result;
}

// Returns true if the contact is close enough to the surface of the character's bottom sphere.
// The test limits both penetration and distance outside the sphere. It advances a moving contact
// by one tick. For a negligible radius, it tests the contact's separation instead.
// @retail 0x1f2e60
bool character_physics_is_contact_reachable(s_havok_component_contact const *contact, bool platform_moving,
	vector3f const *velocity, point3f const *base, bool is_airborne, real bottom_sphere_radius)
{
	/* The extra indirection through base matches the original code. */
	point3f const *const *base_reference = &base;
	real base_height = (*base_reference)->z;
	real sphere_center_z = base_height + bottom_sphere_radius;

	if (sphere_center_z - k_contact_sphere_center_margin > base_height)
	{
		point3f point = contact->position;
		point3f center;
		vector3f offset;
		real distance;

		if (platform_moving)
		{
			real tick_duration = g_game_time_globals->seconds_per_tick;
			point.x = velocity->i * tick_duration + point.x;
			point.y = velocity->j * tick_duration + point.y;
			point.z = velocity->k * tick_duration + point.z;
		}
		center.x = (*base_reference)->x;
		center.y = (*base_reference)->y;
		center.z = bottom_sphere_radius + (*base_reference)->z;
		vector3d_from_points3d(&center, &point, &offset);
		distance = (real)sqrt(offset.i * offset.i + offset.j * offset.j + offset.k * offset.k) - bottom_sphere_radius;
		if (PIN(distance, platform_moving ? k_contact_moving_min_distance : k_contact_min_distance,
			is_airborne ? k_contact_airborne_max_distance : k_contact_grounded_max_distance) == distance)
			return true;
		return false;
	}

	if (PIN(contact->separation, k_contact_min_distance, k_contact_max_separation) == contact->separation)
		return true;
	return false;
}

// Track the supporting body and return true if it supplies velocity and rotation for this step.
// Among reachable contacts below the bottom sphere's center, pick the closest match to the ground
// normal within 30 degrees. Record its support body if present. Use its motion only if the support
// component matches the previous one and the vehicle parking brake, if any, is not fully on.
// @retail 0x1f1ee0
bool character_physics_track_support_body(s_biped_movement_input const *input, s_walker_state *state,
	vector3f *velocity, matrix3x3 *rotation)
{
	bool result = false;
	s_biped_movement_input const *movement_input = input;
	byte *components = g_havok_components->data;
	s_havok_component *component = (s_havok_component *)(components + (movement_input->component_index & k_record_pool_index_mask) * (long)sizeof(s_havok_component));
	real sphere_center_z = input->position.z + movement_input->definition->radius;
	long count = component->contacts.size;
	long best_contact_index = NONE;
	real best_dot = -k_real_max;
	// Find the closest match to the ground normal within 30 degrees.
	for (long i = 0; i < count; i++)
	{
		s_havok_component_contact *entry = &component->contacts.data[i];
		if (sphere_center_z - k_contact_sphere_center_margin > entry->position.z &&
			character_physics_is_contact_reachable(entry, false, NULL, &movement_input->position,
				((movement_input->flags >> (long)_movement_input_airborne_bit) & 1) != 0, movement_input->definition->radius))
		{
			vector3f const *ground_normal = &movement_input->support_normal;
			vector3f *normal = &entry->normal;
			real dot = normal->k * ground_normal->k + normal->i * ground_normal->i + ground_normal->j * normal->j;
			if (dot > k_cosine_30_degrees && dot > best_dot)
			{
				best_dot = dot;
				best_contact_index = i;
			}
		}
	}
	if (best_contact_index != NONE)
	{
		/* TABLE_ENTRY keeps the signed byte stride here. Indexing changes the generated code. */
		s_havok_component_contact *entry =
			TABLE_ENTRY(s_havok_component_contact, component->contacts.data, best_contact_index);
		long component_index = entry->component_b;
		if (component_index != NONE)
		{
			s_havok_component *other = (s_havok_component *)(components + (component_index & k_record_pool_index_mask) * (long)sizeof(s_havok_component));
			transform4x3f matrix;
			other->rigid_body_matrix_get(entry->signed_rigid_body_index_b, &matrix);
			// Follow the same support unless its parking brake is fully engaged.
			if (component_index == movement_input->support_component_index)
			{
				long object_index = entry->object_index_b;
				s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
				if (object_index == NONE ||
					!((1 << headers[object_index & k_object_pool_index_mask].type) & k_object_vehicle_flag) ||
					vehicle_get_parking_brake_strength(object_index) != 1.0f)
				{
					transform4x3f inverse;
					transform4x3f relative;
					matrix4x3_invert(&matrix, &inverse);
					matrix4x3_concatenate(&input->matrix, &inverse, &relative);
					havok_component_rigid_body_point_velocity_get(velocity, entry->signed_rigid_body_index_b, other, &input->position);
					matrix4x3_invert(&relative, &relative);
					*rotation = relative.rotation;
					result = true;
				}
			}
			// Remember the support even if it didn't carry the character.
			state->matrix = matrix;
			state->support_component_index = component_index;
			state->support_object_index = entry->object_index_b;
			state->support_rigid_body_index = entry->signed_rigid_body_index_b;
		}
	}
	return result;
}

// Writes the cross product one component at a time. The output must be separate from both inputs.
PRIVATE inline void contact_cross(vector3f const *a, vector3f const *b, vector3f *out)
{
	out->i = a->j * b->k - a->k * b->j;
	out->j = a->k * b->i - a->i * b->k;
	out->k = a->i * b->j - a->j * b->i;
}

// Combines the selected contacts into one normal, that of the surface that supports the walker. desired is the
// direction in which the search looked for support.
// One contact supplies its normal. With two contacts and no reachable overhang, use the first normal
// or the normalized sum, whichever opposes desired more. With an overhang, project the other normal
// onto the overhang's plane instead. Three contacts give world up, projected onto the overhang's
// plane if there is a reachable overhang. The search excludes nearly flat ceilings.
// request is cast at each use: with a typed local the original compiler makes other code.
// TABLE_ENTRY preserves the byte stride where array indexing changes the generated code.
// @retail 0x1f2a80
void character_physics_compute_support_normal(byte const *request, bool platform_moving,
	vector3f const *desired, long const *indices, long count, vector3f *out, vector3f const *velocity)
{
	real lowest_normal_k = 0.0f;
	long overhang_index = NONE;
	s_havok_component *component = (s_havok_component *)(g_havok_components->data +
		(((s_biped_physics_input const *)request)->havok_component_index & k_record_pool_index_mask) * (long)sizeof(s_havok_component));
	// Find the most downward-facing reachable overhang, excluding nearly flat ceilings.
	for (long i = 0; i < count; i++)
	{
		s_havok_component_contact *entry = TABLE_ENTRY(s_havok_component_contact, component->contacts.data, indices[i]);
		if (lowest_normal_k > entry->normal.k && entry->normal.k > k_contact_minimum_overhang_z &&
			character_physics_is_contact_reachable(entry, platform_moving, velocity,
				&((s_biped_physics_input const *)request)->character_world_position,
				((((s_biped_physics_input const *)request)->flags >> k_contact_input_airborne_bit) & 1) != 0,
				((s_biped_physics_input const *)request)->settings->radius))
		{
			lowest_normal_k = entry->normal.k;
			overhang_index = i;
		}
	}
	*out = *g_real_math_up3d;
	switch (count)
	{
	case 1:
		*out = TABLE_ENTRY(s_havok_component_contact, component->contacts.data, indices[0])->normal;
		break;
	case 2:
	{
		vector3f const *first_normal =
			&TABLE_ENTRY(s_havok_component_contact, component->contacts.data, indices[0])->normal;
		vector3f const *second_normal =
			&TABLE_ENTRY(s_havok_component_contact, component->contacts.data, indices[1])->normal;
		// Project the other surface's normal onto the overhang.
		if (overhang_index != NONE)
		{
			vector3f const *normal =
				&TABLE_ENTRY(s_havok_component_contact, component->contacts.data, indices[overhang_index])->normal;
			vector3f axis;
			contact_cross(first_normal, second_normal, &axis);
			if (overhang_index == 0)
				cross3f_staged(&axis, normal, out);
			else
				cross3f_staged(normal, &axis, out);
		}
		else
		{
			// Prefer the average unless the first normal opposes the search more.
			vector3f average;
			average.i = second_normal->i + first_normal->i;
			average.j = second_normal->j + first_normal->j;
			average.k = second_normal->k + first_normal->k;
			vector3f_normalize_get_length(&average);
			real first_dot = basis_dot_xzy(first_normal, desired);
			real dot_average = basis_dot_xzy(&average, desired);
			if (first_dot < dot_average)
				*out = *first_normal;
			else
				*out = average;
		}
		break;
	}
	case 3:
		// With three contacts, project world up onto any overhang.
		if (overhang_index != NONE)
		{
			vector3f const *normal = &component->contacts.data[indices[overhang_index]].normal;
			real vertical = normal->k;
			vector3f_add_scaled(g_real_math_up3d, normal, -vertical, out);
		}
		else
			*out = *g_real_math_up3d;
		break;
	}
	vector3f_normalize_or_default(out, g_real_math_up3d);
}

/* Returns 1 if the character can turn its up vector toward the surface it stands on, otherwise 0. */
PRIVATE __forceinline byte character_physics_can_follow_surfaces(dword movement_flags)
{
	return (movement_flags >> k_character_physics_follows_surfaces_bit) & 1;
}

PRIVATE inline real shape_dot(vector3f const &a, vector3f const &b);

/* Copies the normal into up and returns true if a turn is needed. Writes the turn axis in axis.
   Returns false if the two directions already agree. For opposite directions the axis is the old up
   vector itself. */
PRIVATE __forceinline bool contact_prepare_turn(vector3f const *old_up, vector3f const *normal,
	vector3f *up, vector3f *axis)
{
	*up = *normal;
	contact_cross(old_up, up, axis);
	if (vector3f_normalize_get_length(axis) == 0.0f)
	{
		if (shape_dot(*old_up, *up) > 0.0f)
			return false;
		*axis = *old_up;
	}
	return true;
}

/* Finds a forward direction along the surface and returns true if either projection succeeds.
   Projects forward first, then the negative up vector if needed.
   Returns false if neither projection gives a direction. */
PRIVATE __forceinline bool contact_project_forward(s_biped_movement_input const *input,
	vector3f const *normal, vector3f *forward)
{
	vector3f side;
	contact_cross(&input->forward, normal, &side);
	contact_cross(normal, &side, forward);
	if (vector3f_normalize_get_length(forward) != 0.0f)
		return true;
	contact_cross(normal, &input->up, &side);
	contact_cross(normal, &side, forward);
	return vector3f_normalize_get_length(forward) != 0.0f;
}

/* Turns the up vector toward the normal at up to 300 degrees a second.
   For opposite vectors, takes the normal immediately. */
PRIVATE __forceinline void contact_limit_up(s_biped_movement_input const *input, vector3f const *normal,
	vector3f *up)
{
	vector3f const *old_up = &input->up;
	vector3f axis;
	if (contact_prepare_turn(old_up, normal, up, &axis))
	{
		vector3f limited = *old_up;
		real angle = g_game_time_globals->seconds_per_tick * k_surface_follow_turn_rate_radians_per_second;
		vector3d_rotate_about_axis(&limited, &axis, (real)sin(angle), (real)cos(angle));
		vector3f cross;
		contact_cross(&limited, up, &cross);
		if (dot3f(&cross, &axis) > 0.0f)
			*up = limited;
	}
}

// Keeps the character upright, or turns it gradually toward the ground's normal if it can follow surfaces,
// and makes its forward vector fit.
// @retail 0x1f1460
void character_physics_orient_walker(s_walker_state const *ground, vector3f *up_result, vector3f *forward_result,
	s_biped_movement_input const *input)
{
	s_biped_movement const *settings = input->definition;
	if (character_physics_can_follow_surfaces(settings->flags))
	{
		vector3f up;
		contact_limit_up(input, &ground->normal, &up);
		vector3f forward;
		if (!contact_project_forward(input, &up, &forward))
		{
			up = *g_real_math_up3d;
			forward = *g_real_math_forward3d;
		}
		*forward_result = forward;
		*up_result = up;
	}
	else
	{
		*forward_result = input->forward;
		*up_result = *g_real_math_up3d;
		forward_result->k = 0.0f;
		if (vector3f_normalize_get_length(forward_result) == 0.0f)
			*forward_result = *g_real_math_forward3d;
	}
}

/* Added to the per-tick relative velocity change limit without player movement settings. */
real g_character_walking_accel_margin = 0.5f;

/* Returns the dot product of the two vectors. The parentheses are written this way to match the original's code. */
PRIVATE inline real shape_dot(vector3f const &a, vector3f const &b)
{
	return (a.k * b.k + a.j * b.j) + a.i * b.i;
}

// Computes all three components before writing the cross product, so the output can replace either input.
PRIVATE __forceinline void vector3f_cross_product(vector3f const *first, vector3f const *second, vector3f *product)
{
	real cross_i = first->j * second->k - first->k * second->j;
	real cross_j = first->k * second->i - first->i * second->k;
	real cross_k = first->i * second->j - first->j * second->i;
	product->i = cross_i;
	product->j = cross_j;
	product->k = cross_k;
}

// Computes next tick's velocity relative to the support. The single-use locals and order of flag
// reads are written this way to match the original's code.
// @retail 0x1f0870
void character_physics_compute_walking_velocity(s_walker_state *history, vector3f const *current,
	s_biped_movement_input const *input, s_biped_physics_move *out)
{
	bool can_follow_surfaces = character_physics_can_follow_surfaces(input->definition->flags) != 0;
	bool is_airborne = ((input->flags >> (long)_movement_input_airborne_bit) & 1) != 0;
	bool is_stunned = ((input->flags >> (long)_movement_input_stunned_bit) & 1) != 0;
	bool is_slipping = ((input->flags >> (long)_movement_input_slipping_bit) & 1) != 0;
	if (!(input->flags & k_movement_input_physics_active_flag))
	{
		/* Without active physics, move directly along the character's axes. */
		vector3f left;
		contact_cross(&input->up, &input->direction, &left);
		vector3f scaled;
		real speed_scale = input->scale;
		vector3f_scale(&input->velocity, speed_scale, &scaled);
		vector3f_scale(&input->direction, scaled.i, &out->velocity);
		vector3f_add_scaled(&out->velocity, &left, scaled.j, &out->velocity);
		vector3f_add_scaled(&out->velocity, &input->up, scaled.k, &out->velocity);
		is_slipping = false;
	}
	else if (is_airborne)
	{
		/* In the air, clamp the horizontal velocity change and apply gravity. */
		point2f rotated;
		rotated.x = input->direction.i * input->velocity.i - input->direction.j * input->velocity.j;
		rotated.y = input->direction.j * input->velocity.i + input->direction.i * input->velocity.j;
		real speed_scale = input->scale;
		planar_scale(&rotated, speed_scale, &rotated);
		point2f delta;
		delta.x = rotated.x - current->i;
		delta.y = rotated.y - current->j;
		point2f direction = delta;
		real step = input->direct_acceleration * component_time_step();
		point2f limited;
		real length = normalize2d(&direction);
		if (length > step)
			planar_scale(&direction, step, &limited);
		else
			limited = delta;
		out->velocity.i = current->i + limited.x;
		out->velocity.j = current->j + limited.y;
		out->velocity.k = current->k - input->gravity * component_time_step();
	}
	else
	{
		/* On the ground, project desired movement onto the ground plane and apply slope scaling
		   unless the character follows surfaces. */
		real magnitude = magnitude3d(&input->velocity);
		vector3f desired;
		if (can_follow_surfaces)
		{
			vector3f left;
			vector3f forward = input->facing;
			contact_cross(&input->support_normal, &forward, &left);
			if (vector3f_normalize_get_length(&left) == 0.0f)
			{
				contact_cross(&input->support_normal, g_real_math_up3d, &left);
				if (vector3f_normalize_get_length(&left) == 0.0f)
				{
					contact_cross(&input->support_normal, g_real_math_forward3d, &left);
					vector3f_normalize_get_length(&left);
				}
			}
			contact_cross(&left, &input->support_normal, &forward);
			vector3f_normalize_get_length(&forward);
			desired.i = input->velocity.j * left.i + forward.i * input->velocity.i;
			desired.j = input->velocity.j * left.j + forward.j * input->velocity.i;
			desired.k = input->velocity.j * left.k + forward.k * input->velocity.i + input->velocity.k;
			vector3f_normalize_get_length(&desired);
		}
		else
		{
			if (input->support_normal.k > k_ground_minimum_normal_z)
			{
				vector3f const *movement_direction = &input->direction;
				desired.i = movement_direction->i * input->velocity.i - movement_direction->j * input->velocity.j;
				desired.j = movement_direction->j * input->velocity.i + movement_direction->i * input->velocity.j;
				// The horizontal components are stored as point2f pairs. The dot product takes vectors.
				desired.k = input->velocity.k - dot_product2d((vector2f const *)&input->support_normal.xy,
					(vector2f const *)&desired.xy) / input->support_normal.k;
			}
			else
			{
				vector3f left;
				vector3f forward = input->facing;
				vector3f const *basis = &input->facing;
				contact_cross(g_real_math_up3d, basis, &left);
				vector3f_normalize_get_length(&left);
				vector3f_add_scaled(&forward, &input->support_normal, 0.0f - dot3f(&forward, &input->support_normal), &forward);
				vector3f_add_scaled(&left, &input->support_normal, 0.0f - dot3f(&left, &input->support_normal), &left);
				desired.i = input->velocity.j * left.i + forward.i * input->velocity.i;
				desired.j = input->velocity.j * left.j + forward.j * input->velocity.i;
				desired.k = (input->velocity.j * left.k + forward.k * input->velocity.i + input->velocity.k) *
					k_wall_vertical_movement_scale;
			}
			vector3f_normalize_get_length(&desired);
			/* The original compares with the downhill falloff angle twice, so the second arm is never taken
			   and the full downhill scale starts at the falloff angle. */
			if (input->definition->ground_physics.negative_sine_downhill_falloff_angle >= desired.k)
				magnitude *= input->definition->ground_physics.downhill_velocity_scale;
			else if (input->definition->ground_physics.negative_sine_downhill_falloff_angle > desired.k)
				magnitude *= 1.0f +
					(input->definition->ground_physics.downhill_velocity_scale - 1.0f) *
					(desired.k - input->definition->ground_physics.negative_sine_downhill_falloff_angle) /
					(input->definition->ground_physics.negative_sine_downhill_cutoff_angle -
					 input->definition->ground_physics.negative_sine_downhill_falloff_angle);
			else if (desired.k >= input->definition->ground_physics.sine_uphill_cutoff_angle)
				magnitude *= input->definition->ground_physics.uphill_velocity_scale;
			else if (desired.k > input->definition->ground_physics.sine_uphill_falloff_angle)
				magnitude *= 1.0f +
					(desired.k - input->definition->ground_physics.sine_uphill_falloff_angle) *
					(input->definition->ground_physics.uphill_velocity_scale - 1.0f) /
					(input->definition->ground_physics.sine_uphill_cutoff_angle -
					 input->definition->ground_physics.sine_uphill_falloff_angle);
		}
		// Acceleration limits the change from the current velocity to the requested velocity.
		magnitude = input->scale * magnitude;
		vector3f delta;
		vector3f_scale(&desired, magnitude, &delta);
		delta.i -= current->i;
		delta.j -= current->j;
		delta.k -= current->k;
		vector3f direction = delta;
		real step = input->acceleration * component_time_step();
		real length = vector3f_normalize_get_length(&direction);
		bool limited_step = length > step;
		vector3f limited;
		if (limited_step)
			vector3f_scale(&direction, step, &limited);
		else
			limited = delta;
		if (!limited_step || can_follow_surfaces)
			is_slipping = false;
		/* Ground adhesion presses the character toward the supporting surface unless an external force or script
		   disables it. */
		if (!input->has_external_force && g_physics_globals->ground_adhesion_resume_time - g_game_time_globals->game_time <= 0)
		{
			limited.i -= input->support_normal.i * k_ground_adhesion_speed;
			limited.j -= input->support_normal.j * k_ground_adhesion_speed;
			limited.k -= input->support_normal.k * k_ground_adhesion_speed;
		}
		if (is_stunned)
		{
			real fraction = 1.0f - input->stun_fraction;
			limited.i *= fraction;
			limited.j *= fraction;
		}
		if (is_slipping)
			limited.k -= input->gravity * component_time_step();
		vector3f_add(current, &limited, &out->velocity);
	}
	/* On consecutive grounded ticks without player movement settings, limit the change
	   in relative velocity to the length of the input change plus carrier velocity, taken as a
	   vector sum, plus g_character_walking_accel_margin. */
	if (!(bool)((input->definition->flags >> _biped_movement_player_speeds_bit) & 1) &&
		!(input->flags & k_movement_input_airborne_flag))
	{
		if (history->last_input_tick != NONE && game_time_clock_tick_count() - 1 == history->last_input_tick)
		{
			vector3f const *previous = &history->input;
			vector3f difference;
			vector3d_from_points3d(&previous->xyz, &input->velocity.xyz, &difference);
			vector3f change;
			vector3f_add(&out->ground_velocity, &difference, &change);
			real maximum = magnitude3d(&change) + g_character_walking_accel_margin;
			vector3f offset;
			vector3d_from_points3d(&out->ground_velocity.xyz, &input->body_velocity.xyz, &offset);
			vector3f relative;
			vector3d_from_points3d(&offset.xyz, &out->velocity.xyz, &relative);
			vector3f_limit_length(&relative, maximum);
			vector3f_add(&relative, &offset, &out->velocity);
		}
		history->input = input->velocity;
		history->last_input_tick = game_time_clock_tick_count();
	}
	if (is_slipping)
		out->flags |= k_move_slipping;
	else
		out->flags &= ~k_move_slipping;
}

/* Rotates the vector in place or into out. The sums are written this way to match the original's code. */
PRIVATE inline void shape_rotate_vector(matrix3x3 const *matrix, vector3f const *input, vector3f *out)
{
	vector3f copy;
	if (input == out)
	{
		copy = *input;
		input = &copy;
	}
	vector3f const *left = &matrix->left;
	out->i = (input->j * left->i + input->k * matrix->up.i) + input->i * matrix->forward.i;
	out->j = (input->j * left->j + input->k * matrix->up.j) + input->i * matrix->forward.j;
	real k = input->j * left->k;
	k += input->k * matrix->up.k;
	k += input->i * matrix->forward.k;
	out->k = k;
}

/* Compute the step relative to the carrier, then add its velocity back. A tracked support body
   can turn the character's axes. The platform sampler supplies an identity rotation.
   A nonzero surface_velocity_mode takes the reference velocity from the first body's conveyor
   motion and skips the turn. Keep the separate casts of out, to match the original's code. */
// @retail 0x1f0450
void __stdcall character_physics_step_walker(s_walker_state *history, byte *out, s_biped_movement_input const *input)
{
	s_biped_movement_input const *movement_input = input;
	vector3f current = movement_input->body_velocity;
	s_havok_component *component = (s_havok_component *)(g_havok_components->data +
		(movement_input->component_index & k_record_pool_index_mask) * (long)sizeof(s_havok_component));
	history->support_component_index = NONE;
	history->support_object_index = NONE;
	history->support_rigid_body_index = NONE;
	matrix3x3 rotation = g_real_math_identity_matrix4x3->rotation;
	vector3f velocity = *g_real_math_zero_vector3d;
	vector3f carrier_velocity;
	vector3f delta_velocity;
	/* A sampled platform takes precedence over a body found through contacts. */
	bool override_velocity = component->rigid_bodies.data->surface_velocity_mode != 0;
	bool sampled_platform_motion = character_physics_sample_platform_motion(history, input,
		&carrier_velocity, &delta_velocity, &rotation);
	bool sampled_support_body_motion;
	if (!sampled_platform_motion && character_physics_track_support_body(input, history, &velocity, &rotation))
		sampled_support_body_motion = true;
	else
	{
		sampled_support_body_motion = false;
		if (sampled_platform_motion)
		{
			velocity = carrier_velocity;
			((s_biped_physics_move *)out)->flags |= k_move_on_platform;
			((s_biped_physics_move *)out)->rotation = rotation;
		}
	}
	/* Conveyor motion replaces either source of ground velocity. The first three lanes of the
	   four-component Havok vector give the conveyor velocity. */
	if (override_velocity)
	{
		vector3f const *velocity_source = (vector3f const *)&component->rigid_bodies.data->conveyor_motion;
		real_point3d_set(&((s_biped_physics_move *)out)->ground_velocity.xyz,
			velocity_source->i, velocity_source->j, velocity_source->k);
		current.i -= ((s_biped_physics_move *)out)->ground_velocity.i;
		current.j -= ((s_biped_physics_move *)out)->ground_velocity.j;
		current.k -= ((s_biped_physics_move *)out)->ground_velocity.k;
	}
	else if (sampled_support_body_motion || sampled_platform_motion)
	{
		current.i -= velocity.i;
		current.j -= velocity.j;
		current.k -= velocity.k;
		((s_biped_physics_move *)out)->ground_velocity = velocity;
		((s_biped_physics_move *)out)->rotation = rotation;
		/* From the third walking step on, account for the change in platform velocity. */
		if (sampled_platform_motion && history->walk_ticks > 1)
		{
			current.i += delta_velocity.i;
			current.j += delta_velocity.j;
			current.k += delta_velocity.k;
		}
	}
	character_physics_compute_walking_velocity(history, &current, input, (s_biped_physics_move *)out);
	if (override_velocity)
	{
		vector3f_add(&((s_biped_physics_move *)out)->velocity, &((s_biped_physics_move *)out)->ground_velocity,
			&((s_biped_physics_move *)out)->velocity);
	}
	else if (sampled_support_body_motion || sampled_platform_motion)
	{
		vector3f_add(&velocity, &((s_biped_physics_move *)out)->velocity, &((s_biped_physics_move *)out)->velocity);
		vector3f_rotate_into_axes(&rotation, &((s_biped_physics_move *)out)->forward, &((s_biped_physics_move *)out)->forward);
		shape_rotate_vector(&rotation, &((s_biped_physics_move *)out)->up, &((s_biped_physics_move *)out)->up);
	}
	long count = history->walk_ticks + 1;
	history->walk_ticks = (byte)(count > k_max_walk_ticks ? k_max_walk_ticks : count);
}

/* Adds the three products that make up a dot product.
   The order of the sum is written this way to match the original's code. */
PRIVATE __forceinline real projection_sum(real i, real j, real k)
{
	return (j + i) + k;
}

/* Returns the speed toward the contact surface along its normal. Motion away gives a negative speed. */
PRIVATE __forceinline real approach_speed(s_havok_component_contact const *contact, vector3f const *velocity)
{
	return 0.0f - shape_dot(contact->normal, *velocity);
}

// Takes the dot product in the order used for contact projections.
PRIVATE __forceinline real contact_dot(vector3f const *a, vector3f const *b)
{
	real i = a->i * b->i;
	real j = a->j * b->j;
	real k = a->k * b->k;
	return projection_sum(i, j, k);
}

/* Projects the desired direction onto the plane perpendicular to the normal.
   The caller supplies their dot product in amount. */
PRIVATE __forceinline void project_on_plane(vector3f const *desired, vector3f const *normal,
	real amount, vector3f *direction)
{
	vector3f along;
	vector3f_scale(normal, amount, &along);
	vector3d_from_points3d(&along.xyz, &desired->xyz, direction);
}

/* Projects the desired direction onto the line where two planes meet.
   The vectors a and b are the normals of the two planes. */
PRIVATE __forceinline void project_on_tangent(vector3f const *desired, vector3f const *a,
	vector3f const *b, vector3f *direction)
{
	vector3f tangent;
	vector3f_cross_product(a, b, &tangent);
	normalize3d(&tangent);
	vector3f_scale(&tangent, contact_dot(&tangent, desired), direction);
}

/* Normalizes a vector and gives its old length; one shorter than 0.0001 stays as it is and gives 0. */
PRIVATE inline real contact_normalize(vector3f *vector)
{
	real length = (real)sqrt(contact_dot(vector, vector));
	if (fabs(length) < k_minimum_normalizable_length)
		return 0.0f;
	vector3f_scale(vector, 1.0f / length, vector);
	return length;
}

/* Returns true if the walker has support and the slope is walkable.
   Finds up to three contacts that most oppose the search direction. Searches first along that direction,
   then along the first contact's plane and then along the crease between two planes.
   Stores their combined normal in out and the last contact found in contact_index.
   A separate search reports a touching object, preferring bipeds, and the greatest approach speed
   at a reachable contact below the sphere center while airborne.
   request is cast at each use: with a typed local the original compiler makes other code. */
// @retail 0x1f2250
bool character_physics_find_walkable_support(byte const *request, s_walker_state const *history,
	vector3f const *body_velocity, bool platform_moving, vector3f *out, long *contact_index,
	real *speed, long *touching_object_index)
{
	s_havok_component *component = havok_component_get(((s_biped_physics_input const *)request)->havok_component_index);
	vector3f relative = *body_velocity;
	*speed = 0.0f;
	*out = *g_real_math_up3d;
	*contact_index = NONE;
	long count = 0;
	*touching_object_index = NONE;
	long indices[k_max_support_contacts];
	/* Subtract the sampled platform velocity, or the current carrier's linear velocity when the sample is zero. */
	if (!platform_moving)
	{
		if (((s_biped_physics_input const *)request)->carrier_object_index != NONE)
		{
			vector3f object_velocity;
			if (platform_get_velocity(((s_biped_physics_input const *)request)->carrier_object_index, &object_velocity))
			{
				relative.i -= object_velocity.i;
				relative.j -= object_velocity.j;
				relative.k -= object_velocity.k;
			}
		}
	}
	else
	{
		relative.i -= history->platform_velocity.i;
		relative.j -= history->platform_velocity.j;
		relative.k -= history->platform_velocity.k;
	}
	vector3f desired = relative;
	/* Press against the component that supported the character in the last step while it has a walkable contact. */
	if (((s_biped_physics_input const *)request)->support_component_index != NONE)
	{
		for (long i = 0; i < component->contacts.size; ++i)
		{
			s_havok_component_contact *contact = &component->contacts.data[i];
			if (((s_biped_physics_input const *)request)->support_component_index == contact->component_b &&
				contact->normal.k > ((s_biped_physics_input const *)request)->settings->ground_physics.cosine_maximum_slope_angle &&
				character_physics_is_contact_reachable(contact, platform_moving, &history->platform_velocity,
					&((s_biped_physics_input const *)request)->character_world_position,
					(((((s_biped_physics_input const *)request)->flags >> k_contact_input_airborne_bit) & 1) != 0),
					((s_biped_physics_input const *)request)->settings->radius))
			{
				vector3f_scale(&contact->normal, -1.0f, &desired);
				break;
			}
		}
	}
	/* When airborne, the search subtracts the walker's normal (reset to world up by the caller). When grounded
	   without surface following, search straight down if the current and settled carriers match (including both NONE)
	   or control is zero; otherwise scale negative desired.k by 30. */
	if (character_physics_can_follow_surfaces(((s_biped_physics_input const *)request)->settings->flags))
	{
		if (((((s_biped_physics_input const *)request)->flags & k_contact_input_airborne_flag) != 0))
		{
			vector3d_from_points3d(&history->normal.xyz, &desired.xyz, &desired);
		}
	}
	else
	{
		if (!((((s_biped_physics_input const *)request)->flags & k_contact_input_airborne_flag) != 0))
		{
			if (((s_biped_physics_input const *)request)->settled_carrier_index ==
				((s_biped_physics_input const *)request)->carrier_object_index)
				desired = *g_real_math_down3d;
			else if (desired.k < 0.0f)
				desired.k *= k_contact_search_down_scale;
		}
		if (((((s_biped_physics_input const *)request)->flags & k_contact_input_airborne_flag) != 0))
		{
			vector3d_from_points3d(&history->normal.xyz, &desired.xyz, &desired);
		}
		else if (length_sq3f(&((s_biped_physics_input const *)request)->control) == 0.0f)
			desired = *g_real_math_down3d;
	}
	/* Collect up to three contacts opposing the search direction, projecting onto the plane and then the crease. */
	if (contact_normalize(&desired) != 0.0f)
	{
		vector3f direction = desired;
		for (long iteration = 0; iteration < k_max_support_contacts; ++iteration)
		{
			real minimum_dot = k_real_max;
			long selected = NONE;
			for (long i = 0; i < component->contacts.size; ++i)
			{
				s_havok_component_contact *candidate = &component->contacts.data[i];
				if (character_physics_is_contact_reachable(candidate, platform_moving, &history->platform_velocity,
					&((s_biped_physics_input const *)request)->character_world_position,
					(((((s_biped_physics_input const *)request)->flags >> k_contact_input_airborne_bit) & 1) != 0),
					((s_biped_physics_input const *)request)->settings->radius) &&
					(!((((s_biped_physics_input const *)request)->flags & k_contact_input_airborne_flag) != 0) ||
					((s_biped_physics_input const *)request)->support_component_index == NONE ||
					((s_biped_physics_input const *)request)->support_component_index == candidate->component_b))
				{
					vector3f const *candidate_normal = &candidate->normal;
					real dot = contact_dot(candidate_normal, &direction);
					if (dot < k_contact_search_maximum_dot && dot < minimum_dot)
					{
						minimum_dot = dot;
						selected = i;
					}
				}
			}
			if (selected == NONE)
			{
				if (count ||
					!(character_physics_can_follow_surfaces(((s_biped_physics_input const *)request)->settings->flags)) ||
					!component->contacts.size)
					break;
				/* A surface follower can start with the first contact even if none passed the tests. */
				s_havok_component_contact *first = component->contacts.data;
				minimum_dot = -1.0f;
				selected = 0;
				vector3f_scale(&first->normal, minimum_dot, &desired);
				direction = desired;
			}
			s_havok_component_contact *contact = &component->contacts.data[selected];
			*contact_index = selected;
			indices[count++] = selected;
			switch (count)
			{
			case 1:
			{
				project_on_plane(&desired, &contact->normal, minimum_dot, &direction);
				break;
			}
			case 2:
			{
				project_on_tangent(&desired, &component->contacts.data[indices[0]].normal,
					&component->contacts.data[indices[1]].normal, &direction);
				break;
			}
			}
		}
		character_physics_compute_support_normal(request, platform_moving, &desired, indices, count, out,
			&history->platform_velocity);
	}
	/* In the air, record the greatest approach speed at a reachable contact below the sphere center.
	   The object search includes all contacts and prefers bipeds. */
	bool is_airborne = ((((s_biped_physics_input const *)request)->flags >> k_contact_input_airborne_bit) & 1) != 0;
	real sphere_center_z = ((s_biped_physics_input const *)request)->character_world_position.z +
		((s_biped_physics_input const *)request)->settings->radius;
	for (long i = 0; i < component->contacts.size; ++i)
	{
		s_havok_component_contact *contact = &component->contacts.data[i];
		if (character_physics_is_contact_reachable(contact, platform_moving, &history->platform_velocity,
			&((s_biped_physics_input const *)request)->character_world_position,
			(((((s_biped_physics_input const *)request)->flags >> k_contact_input_airborne_bit) & 1) != 0),
			((s_biped_physics_input const *)request)->settings->radius))
		{
			real projection = approach_speed(contact, &relative);
			if (is_airborne && sphere_center_z - k_contact_sphere_center_margin > contact->position.z && projection > *speed)
				*speed = projection;
		}
		long object = contact->object_index_b;
		if (object != NONE && (*touching_object_index == NONE ||
			((1 << ((s_object_header_datum *)g_object_headers->data)[object & k_object_pool_index_mask].type) & k_object_biped_flag)))
			*touching_object_index = object;
	}
	return count && out->k > ((s_biped_physics_input const *)request)->settings->ground_physics.cosine_maximum_slope_angle;
}

/* Updates the ground normal, material and landing speed after physics. In s_biped_physics_result,
   bit 0 means no ground and bit 1 marks a landing. An inactive component always clears bit 0.
   The caller must set all three result indices to NONE and clear any previous landing flag.
   The staged sums and named pointers match the original's code. */
// @retail 0x1f19c0
void character_physics_update_ground_contact(byte const *request, s_walker_state *history, byte *out)
{
	s_biped_physics_result *result = (s_biped_physics_result *)out;
	s_biped_physics_input const *test = (s_biped_physics_input const *)request;
	s_havok_component *component = (s_havok_component *)(g_havok_components->data +
		(test->havok_component_index & k_record_pool_index_mask) * (long)sizeof(s_havok_component));
	dword flags = test->flags;
	/* Skip the search for preserve_ground, a resting body on the ground, or a jump or its brief
	   contact delay. In the skipped search below, airborne and jumping characters still clear
	   the stored surface. A jump or its delay also sets the airborne flag.
	   The final tests count an inactive body as grounded and confirm a new carrier only when
	   the reported ground contact belongs to it and no carrier is settled yet. */
	bool preserve = (flags & k_contact_input_preserve_ground_flag) ||
		((flags & k_contact_input_at_rest_flag) && !(flags & k_contact_input_airborne_flag)) ||
		(flags & (k_contact_input_recently_jumped_flag | k_contact_input_jumped_flag));
	real platform_speed = (real)sqrt(history->platform_velocity.i * history->platform_velocity.i +
		history->platform_velocity.j * history->platform_velocity.j +
		history->platform_velocity.k * history->platform_velocity.k);
	bool platform_moving = platform_speed != 0.0f;
	result->flags &= ~k_contact_airborne;
	if (!preserve)
	{
		/* These two pointers to the same component match the original code. */
		s_havok_component *typed_component = component;
		s_havok_component_rigid_body_array const *rigid_bodies = &typed_component->rigid_bodies;
		s_havok_component_rigid_body const *rigid_body = rigid_bodies->data;
		vector3f const *velocity = &rigid_body->linear_velocity;
		history->normal = *g_real_math_up3d;
		short *material = &history->material;
		*material = g_surface_material_none;
		history->cleared_with_material = NONE;
		long selected = NONE;
		long most_upright_contact_index = NONE;
		history->landing_speed = 0.0f;
		bool can_follow_surfaces = ((((s_biped_physics_input const *)request)->settings->flags >>
			k_character_physics_follows_surfaces_bit) & 1) != 0;
		bool best_supported = false;
		bool best_has_surface_priority = false;
		real selected_normal_z = -k_real_max;
		real best_approach_speed = -k_real_max;
		real highest_normal_z = -k_real_max;
		long i = 0;
		while (i < component->contacts.size)
		{
			s_havok_component_contact *contact = &component->contacts.data[i];
			vector3f *normal = &contact->normal;
			real approach_speed_along_normal = normal->k;
			approach_speed_along_normal *= velocity->k;
			real normal_velocity_product_j = normal->j * velocity->j;
			approach_speed_along_normal += normal_velocity_product_j;
			approach_speed_along_normal += velocity->i * normal->i;
			approach_speed_along_normal = 0.0f - approach_speed_along_normal;
			real forward_control_into_surface = normal->k * test->facing.k;
			forward_control_into_surface += normal->j * test->facing.j;
			forward_control_into_surface += test->facing.i * normal->i;
			forward_control_into_surface = 0.0f - forward_control_into_surface * test->control.i;
			/* Select one contact. For a surface follower, or on a surface with the direct support flag, it can
			   support the walker by itself if the forward control does not pull away. Such a contact later gives the
			   ground its normal and its material. Prefer faster approaches among those that pass the impulse and
			   motion tests. A contact with the priority bit can override that choice. Without direct support,
			   a separate search tries to find a walkable normal from one to three contacts. If it succeeds,
			   use its normal but ignore its last contact index. The most upward-facing contact in this loop
			   supplies the material. Only when this separate search succeeds does the caller
			   get the index selected by this loop, if any. Direct support leaves contact_index
			   at NONE. */
			bool has_surface_priority = ((contact->surface_flags >> k_contact_surface_priority_bit) & 1) != 0;
			bool supported = (can_follow_surfaces || (contact->surface_flags & k_contact_surface_direct_support_flag)) ?
				forward_control_into_surface >= k_direct_support_minimum_forward_control : false;
			if (normal->k > highest_normal_z)
			{
				most_upright_contact_index = i;
				highest_normal_z = normal->k;
			}
			if (contact->component_b != NONE || approach_speed_along_normal > 0.0f)
			{
				if ((supported
						? (can_follow_surfaces ||
							!(normal->j * velocity->j + normal->i * velocity->i > k_direct_support_max_leaving_speed))
							&& (!best_supported || approach_speed_along_normal > best_approach_speed)
						: has_surface_priority
							? (best_has_surface_priority ? normal->k > selected_normal_z : true)
							: !best_supported && !best_has_surface_priority && normal->k > selected_normal_z)
					&& (!supported || !(fabs(contact->impulse) < k_direct_support_minimum_impulse)))
				{
					selected = i;
					selected_normal_z = normal->k;
					best_supported = supported;
					best_approach_speed = approach_speed_along_normal;
					best_has_surface_priority = has_surface_priority;
				}
			}
			++i;
		}
		// Direct support supplies both the normal and material. Otherwise the search combines contacts.
		if ((short)selected != NONE && best_supported)
		{
			s_havok_component_contact *contact = &component->contacts.data[(short)selected];
			vector3f normal = contact->normal;
			vector3f_normalize_or_default(&normal, g_real_math_up3d);
			character_physics_set_ground_surface(history, test->havok_component_index, (short)selected, &normal);
		}
		else
		{
			vector3f normal;
			long support_contact_index;
			if (character_physics_find_walkable_support(request, history,
				velocity, platform_moving, &normal, &support_contact_index, &history->landing_speed,
				&result->touching_object_index))
			{
				/* Use the combined normal but take the material from the most upward-facing contact. */
				character_physics_set_ground_surface(history, test->havok_component_index, most_upright_contact_index, &normal);
				if ((short)selected != NONE)
				{
					if (history->landing_speed > 0.0f)
						result->flags |= k_contact_landed;
					if (!best_supported)
						result->contact_index = (short)selected;
				}
			}
			else
				result->flags |= k_contact_airborne;
		}
	}
	else
	{
		flags = test->flags;
		bool jumped_or_recently_jumped = (flags & k_contact_input_recently_jumped_flag) || (flags & k_contact_input_jumped_flag);
		if ((flags & k_contact_input_airborne_flag) || jumped_or_recently_jumped)
		{
			history->normal = *g_real_math_up3d;
			history->material = g_surface_material_none;
			history->cleared_with_material = NONE;
			history->landing_speed = 0.0f;
			if (jumped_or_recently_jumped)
				result->flags |= k_contact_airborne;
		}
	}
	if (!havok_component_any_rigid_body_active(component))
		result->flags &= ~k_contact_airborne;
	if (test->settled_carrier_index == NONE)
	{
		history->platform_velocity.xyz = g_real_math_zero_vector3d->xyz;
		if (!(result->low_flags & k_contact_airborne) && result->contact_index != NONE)
		{
			s_havok_component_contact *contact = &component->contacts.data[result->contact_index];
			if (contact->object_index_b == test->carrier_object_index && test->settled_carrier_index == NONE)
			{
				result->object_index = test->carrier_object_index;
				history->platform_velocity.xyz = g_real_math_zero_vector3d->xyz;
			}
		}
	}
}
