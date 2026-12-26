// @flags /O2 /arch:SSE /Gr
/* Computes the next move of a character from its physics state and input: the code of the current mode sets
   the velocity, then a change of the collision shape is allowed if the new shape fits. */
#include "character_physics_records.h"
#include "havok_shape_type_names.h"
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "real_math_types.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "character_physics_move.h"
#include "impacts.h"
#include "character_physics_walking.h"
#include "pathfinding_surfaces.h"
#include "biped_lunge_and_ragdoll.h"
#include "character_animation_tracking.h"
#include "character_motion_and_contacts.h"
#include "game_havok_world.h"
#include "object_memory_and_update.h"
#include "x87_round.h"
#include "object_velocity_change.h"
#include "object_set_placement.h"

#include "counted_reference_objects.h"
#include "physics_part_tables.h"
#include "havok_swept_shape.h"
#include "bit_vector.h"
#include "vector_products.h"

enum
{
	k_character_root_rigid_body_index = 0,
	_movement_direction_none = 0,
	_move_can_stand_bit = 1,
	k_move_can_stand = 1 << _move_can_stand_bit,
	_character_apply_velocity_bit = 5
};

#define k_lunge_countdown_seconds 0.3f
#define k_capsule_clearance 0.001f

// The sixth virtual function returns the shape kind. The simulation uses the same slots.
class c_z_shape_view
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual void v2() = 0;
	virtual void v3() = 0;
	virtual void v4() = 0;
	virtual long shape_kind() = 0;
};

struct s_character_body_view
{
	byte unknown00[0xc];
	c_z_shape_view *shape;
};
CHECK_OFFSET(s_character_body_view, shape, 0xc);

// Each mode owns the storage immediately after the common header.
#define MODE_STATE(type) ((type *)((byte *)state + (long)sizeof(s_character_motion_header)))

// Compute the motion for this tick and test whether the character can stand.
// Some definitions also move the object immediately.
// @retail 0x1e55d0
void __stdcall character_physics_compute_move(s_biped_physics_move *move, void *physics,
	s_biped_movement_input *movement_input)
{
	byte *output = (byte *)move;
	s_character_motion_header *state = (s_character_motion_header *)physics;
	byte const *input = (byte const *)movement_input;

	// Keep the current axes. Start with no motion, placement or permission to interrupt an animation.
	move->signed_flags = 0;
	move->up = movement_input->up;
	move->forward = movement_input->forward;
	vector3f const *zero = g_real_math_zero_vector3d;
	move->velocity = *zero;
	vector3f &velocity = move->velocity;
	move->direction = _movement_direction_none;
	move->may_interrupt = false;
	move->placement_valid = false;
	move->placement_vector = *(vector3f *)g_real_math_origin3d;
	move->ground_velocity = *zero;

	// A lunge refreshes the countdown. It keeps running after the mode changes.
	if (state->lunge_countdown > 0)
		--state->lunge_countdown;

	// Each mode computes velocity from its own part of the input.
	switch (state->mode)
	{
	case _biped_physics_walking:
		character_physics_step_walker(MODE_STATE(s_shape_state), output, (s_biped_movement_input const *)input);
		break;
	case _biped_physics_flying:
		character_physics_compute_flight_velocity(MODE_STATE(long), (s_motion_adjustment_result *)output,
			(s_biped_movement_input const *)input);
		break;
	case _biped_physics_ragdoll:
		biped_ragdoll_update_motion(input, MODE_STATE(s_biped_ragdoll_state), output);
		break;
	case _biped_physics_lunge:
	{
		real ticks = (real)g_game_time_globals->ticks_per_second * k_lunge_countdown_seconds;
		long rounded;
		rounded = real_to_long(ticks);
		state->lunge_countdown = (byte)rounded;
		biped_lunge_update_velocity((s_biped_movement_input *)input, MODE_STATE(s_ease_state), (s_biped_physics_move *)output);
		break;
	}
	case _biped_physics_animation:
	case _biped_physics_vertical_animation:
		character_physics_track_animation_motion(MODE_STATE(s_tracked_point), (s_biped_physics_move *)output,
			(s_character_physics_motion_input const *)input);
		break;
	default:
		__assume(0);
	}
	character_physics_select_animation_direction((byte *)state, (s_contact_dispatch_output *)output, input);

	// A crouching biped requests its standing shape when crouch is released.
	// If the body or its swept shape's child already has that shape, no clearance test is needed.
	c_z_shape_view *requested = movement_input->requested_shape;
	if (requested)
	{
		s_havok_component *component = havok_component_get(movement_input->component_index);
		s_character_body_view *body = (s_character_body_view *)havok_component_rigid_body_get(
			k_character_root_rigid_body_index, component);
		c_z_shape_view *shape = body->shape;
		bool matches_requested_shape;
		if (shape->shape_kind() == _havok_shape_type_convex_sweep)
			matches_requested_shape = body->shape == requested ||
				(c_z_shape_view *)((c_havok_swept_shape *)body->shape)->child == requested;
		else
			matches_requested_shape = body->shape == requested;
		if (matches_requested_shape)
			move->flags |= k_move_can_stand;
		else if ((shape = movement_input->requested_shape)->shape_kind() == _havok_shape_type_capsule)
		{
			// Test a slightly thinner capsule lifted by half the clearance margin.
			shape = movement_input->requested_shape;
			real margin = g_havok_contact_margin + k_capsule_clearance;
			real radius = g_havok_contact_margin > ((c_physics_capsule_shape *)shape)->radius - margin ?
				g_havok_contact_margin : ((c_physics_capsule_shape *)shape)->radius - margin;
			c_havok_temporary_capsule capsule((byte *)shape + (long)offsetof(c_physics_capsule_shape, endpoint_a),
				(byte *)shape + (long)offsetof(c_physics_capsule_shape, endpoint_b), radius);
			transform4x3f matrix;
			component->rigid_body_matrix_get(k_character_root_rigid_body_index, &matrix);
			matrix.position.z += margin * 0.5f;
			if (!havok_shape_has_contact(
				&matrix, &capsule, movement_input->component_index, movement_input->collision_layer))
				move->flags |= k_move_can_stand;
			else
				move->flags &= ~k_move_can_stand;
		}
		// A sphere needs no clearance test, even inside a transform.
		else if ((shape = movement_input->requested_shape)->shape_kind() == _havok_shape_type_sphere ||
			((shape = movement_input->requested_shape)->shape_kind() == _havok_shape_type_transform &&
			(shape = (c_z_shape_view *)((c_physics_transform_shape *)movement_input->requested_shape)->child)->shape_kind() ==
				_havok_shape_type_sphere))
			move->flags |= k_move_can_stand;
		else
			move->flags &= ~k_move_can_stand;
	}

	// Some definitions also move the object immediately by one tick of velocity.
	if (bit_vector_test((dword const *)&movement_input->definition->flags, _character_apply_velocity_bit))
	{
		long object_index = state->object_index;
		object_change_velocities_and_wake(object_index, &velocity, NULL);
		point3f position;
		vector3f_add_scaled((vector3f const *)&movement_input->position, &velocity,
			g_game_time_globals->seconds_per_tick, (vector3f *)&position);
		object_index = state->object_index;
		object_set_placement(object_index, &position, NULL, NULL, NULL, false, true, false, false);
		object_request_late_update(object_index);
	}
}
