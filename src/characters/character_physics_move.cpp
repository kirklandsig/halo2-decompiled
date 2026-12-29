// @flags /O2 /arch:SSE /Gr
/* Computes the next move of a character from its physics state and input: the code of the current mode sets
   the velocity and the movement animation. When a crouching biped tries to stand, the move also
   reports whether its standing collision shape fits.
   Some characters also move immediately by one tick of velocity. */
#include "character_physics_records.h"
#include "physlib_shape_type_names.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "real_math_types.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "character_physics_move.h"
#include "impacts.h"
#include "character_physics_walking.h"
#include "character_physics_flight.h"
#include "biped_lunge_and_ragdoll.h"
#include "character_animation_tracking.h"
#include "character_motion_and_contacts.h"
#include "game_physlib_world.h"
#include "object_memory_and_update.h"
#include "x87_round.h"
#include "object_velocity_change.h"
#include "object_set_placement.h"

#include "counted_reference_objects.h"
#include "physics_part_tables.h"
#include "physlib_swept_shape.h"
#include "bit_vector.h"
#include "vector_products.h"

#define k_lunge_countdown_seconds 0.3f

// A physics shape of any kind, of which this file needs only the kind (e_physlib_shape_type). That is the sixth
// virtual function, after five that are not called here.
class c_shape_kind_view
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual void v2() = 0;
	virtual void v3() = 0;
	virtual void v4() = 0;
	virtual long shape_kind() = 0;
};

// Each mode owns the storage immediately after the common header.
#define MODE_STATE(type) ((type *)((byte *)state + (long)sizeof(s_character_motion_header)))

// Computes this tick's motion, chooses a movement animation and tests whether the character can stand.
// Some definitions also move the object immediately.
// @retail 0x1e55d0
void __stdcall character_physics_compute_move(s_biped_physics_move *move, void *physics,
	s_biped_movement_input *movement_input)
{
	/* Fallen mode takes both byte pointers. Walking takes only the move as a byte pointer.
	   The other modes take pointers to the records. */
	byte *output = (byte *)move;
	s_character_motion_header *state = (s_character_motion_header *)physics;
	byte const *input = (byte const *)movement_input;

	// The move starts with the current axes, no motion and no placement. It cannot yet interrupt an animation.
	move->signed_flags = 0;
	move->up = movement_input->up;
	move->forward = movement_input->forward;
	vector3f const *zero = g_real_math_zero_vector3d;
	move->velocity = *zero;
	vector3f &velocity = move->velocity;
	move->direction = _movement_direction_none;
	move->may_interrupt = false;
	move->placed = false;
	move->placement = *g_real_math_origin3d;
	move->ground_velocity = *zero;

	// Counts down the ticks in which a lunge protects the biped from impacts. The lunge case below refreshes the
	// count, and the countdown continues after the mode changes. While it runs, physlib_contact_try_record_impact
	// ignores the biped's impacts against any body whose physics component index differs from NONE.
	if (state->lunge_countdown > 0)
		--state->lunge_countdown;

	// Each mode computes velocity from its own part of the input.
	switch (state->mode)
	{
	case _biped_physics_walking:
		character_physics_step_walker(MODE_STATE(s_walker_state), output, (s_biped_movement_input const *)input);
		break;
	case _biped_physics_flying:
		character_physics_compute_flight_velocity(MODE_STATE(s_character_flight_recovery), (s_biped_physics_move *)output,
			(s_biped_movement_input const *)input);
		break;
	case _biped_physics_fallen:
		biped_ragdoll_update_motion(input, MODE_STATE(s_biped_ragdoll_state), output);
		break;
	case _biped_physics_lunge:
	{
		real ticks = (real)g_game_time_globals->ticks_per_second * k_lunge_countdown_seconds;
		long rounded;
		rounded = real_to_long(ticks);
		state->lunge_countdown = (byte)rounded;
		biped_lunge_update_velocity((s_biped_movement_input *)input, MODE_STATE(s_biped_lunge_state), (s_biped_physics_move *)output);
		break;
	}
	case _biped_physics_animation:
	case _biped_physics_vertical_animation:
		character_physics_track_animation_motion(MODE_STATE(s_animation_tracking_state), (s_biped_physics_move *)output,
			(s_character_physics_motion_input const *)input);
		break;
	default:
		__assume(0);
	}
	character_physics_select_animation_direction((byte *)state, (s_biped_physics_move *)output, input);

	// A crouching biped requests its standing shape when crouch is released.
	// No clearance test is needed if the body already has the requested shape, directly or
	// inside a swept shape. The swept shape adds the body's motion to some collision queries.
	c_shape_kind_view *requested = movement_input->requested_shape;
	if (requested)
	{
		s_physlib_component *component = physlib_component_get(movement_input->component_index);
		c_physlib_rigid_body_view *body = physlib_component_rigid_body_get(k_character_root_rigid_body_index,
			component);
		c_shape_kind_view *shape = (c_shape_kind_view *)body->m_collision_shape;
		bool matches_requested_shape;
		if (shape->shape_kind() == _physlib_shape_type_convex_sweep)
			matches_requested_shape = body->m_collision_shape == requested ||
				(c_shape_kind_view *)((c_physlib_swept_shape *)body->m_collision_shape)->child == requested;
		else
			matches_requested_shape = body->m_collision_shape == requested;
		if (matches_requested_shape)
			move->flags |= k_move_can_stand;
		else if ((shape = movement_input->requested_shape)->shape_kind() == _physlib_shape_type_capsule)
		{
			// Test a slightly thinner capsule lifted by half the clearance margin.
			shape = movement_input->requested_shape;
			real margin = g_physlib_contact_margin + k_capsule_clearance;
			real radius = g_physlib_contact_margin > ((c_physics_capsule_shape *)shape)->radius - margin ?
				g_physlib_contact_margin : ((c_physics_capsule_shape *)shape)->radius - margin;
			/* The byte offsets stand to match the original's register order for the two endpoint addresses. */
			c_physlib_temporary_capsule capsule((byte *)shape + (long)offsetof(c_physics_capsule_shape, endpoint_a),
				(byte *)shape + (long)offsetof(c_physics_capsule_shape, endpoint_b), radius);
			transform4x3f matrix;
			component->rigid_body_matrix_get(k_character_root_rigid_body_index, &matrix);
			matrix.position.z += margin * 0.5f;
			if (!physlib_shape_has_contact(
				&matrix, &capsule, movement_input->component_index, movement_input->collision_layer))
				move->flags |= k_move_can_stand;
			else
				move->flags &= ~k_move_can_stand;
		}
		// A sphere needs no clearance test, even inside a transform.
		else if ((shape = movement_input->requested_shape)->shape_kind() == _physlib_shape_type_sphere ||
			((shape = movement_input->requested_shape)->shape_kind() == _physlib_shape_type_transform &&
			(shape = (c_shape_kind_view *)((c_physics_transform_shape *)movement_input->requested_shape)->child)->shape_kind() ==
				_physlib_shape_type_sphere))
			move->flags |= k_move_can_stand;
		else
			move->flags &= ~k_move_can_stand;
	}

	// Some definitions also move the object immediately by one tick of velocity. Of the four flags of
	// object_set_placement only physics is set. This requests body synchronization and skips the direct
	// refresh of nodes and bounds. The same definition bit skips creation of the single character body.
	if (bit_vector_test((dword const *)&movement_input->definition->flags, _biped_movement_apply_velocity_bit))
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
