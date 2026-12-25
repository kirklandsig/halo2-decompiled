// @flags /O2 /arch:SSE /Gr
/* Computes the next move of a character from its physics state and input: the code of the current mode sets
   the velocity, then a change of the collision shape is allowed if the new shape fits. */
#include "character_physics_records.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "globals.h"
#include "havok_components.h"
#include "real_math_types.h"
#include "object_tag_definitions.h"
#include <new>

#include "character_physics_move.h"
#include "impacts.h"
#include "character_physics_walking.h"
#include "pathfinding_surfaces.h"
#include "biped_lunge_and_ragdoll.h"
#include "character_animation_tracking.h"
#include "character_motion_and_contacts.h"
#include "object_transforms.h"
#include "game_havok_world.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "havok_object_transform.h"
#include "x87_round.h"
#include "object_velocity_change.h"
#include "object_set_placement.h"

struct s_shape_state;
struct s_biped_ragdoll_state;
/* The v5 method returns the collision shape type. */
class c_z_shape_view
{
public:
 virtual void v0() = 0;
 virtual void v1() = 0;
 virtual void v2() = 0;
 virtual void v3() = 0;
 virtual void v4() = 0;
 virtual long v5() = 0;
};
#include "counted_reference_objects.h"
struct s_shape_carrier_contact;
struct s_motion_adjustment_result;
struct s_motion_adjustment;
struct s_ease_input;
struct s_ease_output;
struct s_ease_state;
struct s_tracking_state;
struct s_tracking_output;
struct s_tracked_point;
struct s_contact_dispatch_output;
struct s_havok_component;

#include "bit_vector.h"
#include "vector_products.h"

// Bit 1 of move accepts the current shape, a capsule that passes the clearance test, or a sphere
// with or without a transform. Spheres need no test.
// With definition flag bit 5 set, this also applies the velocity and advances the object one tick.
// @retail 0x1e55d0
void __stdcall character_physics_compute_move(s_biped_physics_move *move, void *physics, s_biped_movement_input *movement_input)
{
	byte *out = (byte *)move;
	byte *state = (byte *)physics;
	byte const *input = (byte const *)movement_input;
	move->signed_flags = 0;
	move->up = movement_input->up;
	move->forward = movement_input->forward;
	vector3f const *zero = g_real_math_zero_vector3d;
	move->velocity = *zero;
	vector3f &velocity = move->velocity;
	move->direction = 0;
	move->value = false;
	move->placement_valid = false;
	move->placement_vector = *(vector3f *)g_real_math_origin3d;
	move->ground_velocity = *zero;
	if (state[1] > 0) --state[1];
	switch (*state)
	{
	case 1: character_physics_step_walker((s_shape_state *)(state + 0x10), out, (s_shape_carrier_contact const *)input); break;
	case 2: character_physics_compute_flight_velocity((long *)(state + 0x10), (s_motion_adjustment_result *)out, (s_motion_adjustment const *)input); break;
	case 3: biped_ragdoll_update_motion(input, (s_biped_ragdoll_state *)(state + 0x10), out); break;
	case 6:
	{
		/* state[1] counts down in every mode; a lunge sets it to 0.3 seconds. */
		real ticks = (real)g_game_time_globals->ticks_per_second * 0.3f;
		long rounded;
		rounded = real_to_long(ticks);
		state[1] = (byte)rounded;
		biped_lunge_update_velocity((s_ease_input *)input, (s_ease_state *)(state + 0x10), (s_ease_output *)out);
		break;
	}
	case 4:
	case 5: character_physics_track_animation_motion((s_tracked_point *)(state + 0x10), (s_tracking_output *)out, (s_tracking_state const *)input); break;
	default: __assume(0);
	}
	character_physics_select_animation_direction(state, (s_contact_dispatch_output *)out, input);
	c_z_shape_view *requested = movement_input->requested_shape;
	if (requested)
	{
		s_havok_component *component = havok_component_get(movement_input->component_index);
		byte *body = (byte *)havok_component_rigid_body_get(0, component);
		c_z_shape_view *shape = *(c_z_shape_view **)(body + 0xc);
		bool same;
		if (shape->v5() == 0x17)
			same = *(c_z_shape_view **)(body + 0xc) == requested || *(c_z_shape_view **)(*(byte **)(body + 0xc) + 0x30) == requested;
		else
			same = *(c_z_shape_view **)(body + 0xc) == requested;
		if (same) move->flags |= 2;
		else if ((shape = movement_input->requested_shape)->v5() == 7)
		{
			/* Tests a capsule slightly thinner than the requested one, at the body's place but a little higher. */
			shape = movement_input->requested_shape;
			real margin = g_havok_contact_margin + 0.001f;
			real radius = g_havok_contact_margin > *(real *)((byte *)shape + 0xc) - margin ? g_havok_contact_margin : *(real *)((byte *)shape + 0xc) - margin;
			c_havok_temporary_capsule capsule((byte *)shape + 0x10, (byte *)shape + 0x20, radius);
			transform4x3f matrix;
			component->rigid_body_matrix_get(0, &matrix);
			matrix.position.z += margin * 0.5f;
			if (!havok_shape_has_contact(&matrix, &capsule, movement_input->component_index, movement_input->value)) move->flags |= 2;
			else move->flags &= ~2;
		}
		else if ((shape = movement_input->requested_shape)->v5() == 4 ||
			((shape = movement_input->requested_shape)->v5() == 0x15 && (shape = *(c_z_shape_view **)((byte *)movement_input->requested_shape + 0xc))->v5() == 4))
			move->flags |= 2;
		else move->flags &= ~2;
	}
	if (bit_vector_test((dword const *)&movement_input->definition->flags, 5))
	{
		long object_index = *(long *)(state + 4);
		object_change_velocities_and_wake(object_index, &velocity, NULL);
		point3f position;
		vector3f_add_scaled((vector3f const *)&movement_input->position, &velocity, g_game_time_globals->seconds_per_tick, (vector3f *)&position);
		object_index = *(long *)(state + 4);
		object_set_placement(object_index, &position, NULL, NULL, NULL, false, true, false, false);
		object_request_late_update(object_index);
	}
}
