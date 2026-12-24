// @flags /O2 /arch:SSE /Gr
/* Computes the next move of a character from its physics state and input: the code of the current mode sets
   the velocity, then a change of the collision shape is allowed if the new shape fits. */
#include "base_definitions.h"
#include "slot_handler.h"
#include "globals.h"
#include "havok_components.h"
#include "real_math_types.h"
#include "object_tag_definitions.h"
#include <new>

struct s_shape_state;
struct s_biped_ragdoll_state;
struct s_biped_physics_move;
struct s_biped_physics_output;
/* a collision shape of the physics library; v5 returns its type */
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
struct s_biped_physics_move;
struct s_havok_component;
extern real g_havok_contact_margin;
void __stdcall character_physics_step_walker(s_shape_state *state, byte *out, s_shape_carrier_contact const *input);
void __stdcall character_physics_compute_flight_velocity(long *ticks, s_motion_adjustment_result *out, s_motion_adjustment const *input);
void biped_ragdoll_update_motion(byte const *input, s_biped_ragdoll_state *state, byte *output);
void biped_lunge_update_velocity(s_ease_input *input, s_ease_state *state, s_ease_output *output);
void character_physics_track_animation_motion(s_tracked_point *state, s_tracking_output *output, s_tracking_state const *input);
void character_physics_select_animation_direction(byte const *state, s_contact_dispatch_output *output, byte const *input);
void object_store_velocities(long object_index, vector3f const *linear, vector3f const *angular, bool skip);
void havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);
void __stdcall object_remove_from_clusters(long object_index);
void __stdcall object_add_to_clusters(long object_index, long mode);
void havok_object_sync_body_placement(long object_index, bool first, bool second);
void simulation_entity_mark_changed(long object_index, dword mask);
bool havok_shape_has_contact(transform4x3f const *matrix, void *shape, long component, long filter);

static __forceinline long real_to_long(real value);

/* The shape that the input asks for. It is read again at each use to match the original's code. */
#define INPUT_SHAPE(input) (*(c_z_shape_view **)((input) + 0x14c))

void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);
bool __stdcall object_set_placement(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool update, bool physics, bool force, bool keep_partition);
#include "bit_vector.h"
#include "vector_products.h"

// Computes the next move into move from the state (physics) and the input (output). Bit 1 of the move's
// flags tells that the requested shape is in use already, fits, or is a sphere, which is not tested. If bit
// 5 of the definition's flags is set, the object gets the velocity and its new position here.
// @retail 0x1e55d0
void __stdcall character_physics_compute_move(s_biped_physics_move *move, void *physics, s_biped_physics_output *output)
{
	byte *out = (byte *)move;
	byte *state = (byte *)physics;
	byte const *input = (byte const *)output;
	*(long *)out = 0;
	*(vector3f *)(out + 0x24) = *(vector3f const *)(input + 0x100);
	*(vector3f *)(out + 0x18) = *(vector3f const *)(input + 0xf4);
	vector3f const *zero = g_real_math_zero_vector3d;
	*(vector3f *)(out + 0xc) = *zero;
	vector3f &velocity = *(vector3f *)(out + 0xc);
	*(long *)(out + 4) = 0;
	out[8] = false;
	out[0x54] = false;
	*(vector3f *)(out + 0x58) = *(vector3f *)g_real_math_origin3d;
	*(vector3f *)(out + 0x64) = *zero;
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
	c_z_shape_view *requested = INPUT_SHAPE(input);
	if (requested)
	{
		s_havok_component *component = havok_component_get(*(long *)(input + 0x18));
		byte *body = (byte *)havok_component_rigid_body_get(0, component);
		c_z_shape_view *shape = *(c_z_shape_view **)(body + 0xc);
		bool same;
		if (shape->v5() == 0x17)
			same = *(c_z_shape_view **)(body + 0xc) == requested || *(c_z_shape_view **)(*(byte **)(body + 0xc) + 0x30) == requested;
		else
			same = *(c_z_shape_view **)(body + 0xc) == requested;
		if (same) *(dword *)out |= 2;
		else if ((shape = INPUT_SHAPE(input))->v5() == 7)
		{
			/* Tests a capsule slightly thinner than the requested one, at the body's place but a little higher. */
			shape = INPUT_SHAPE(input);
			real margin = g_havok_contact_margin + 0.001f;
			real radius = g_havok_contact_margin > *(real *)((byte *)shape + 0xc) - margin ? g_havok_contact_margin : *(real *)((byte *)shape + 0xc) - margin;
			c_z_capsule_temp capsule((byte *)shape + 0x10, (byte *)shape + 0x20, radius);
			transform4x3f matrix;
			component->rigid_body_matrix_get(0, &matrix);
			matrix.position.z += margin * 0.5f;
			if (!havok_shape_has_contact(&matrix, &capsule, *(long *)(input + 0x18), *(long *)(input + 0x24))) *(dword *)out |= 2;
			else *(dword *)out &= ~2;
		}
		else if ((shape = INPUT_SHAPE(input))->v5() == 4 ||
			((shape = INPUT_SHAPE(input))->v5() == 0x15 && (shape = *(c_z_shape_view **)((byte *)INPUT_SHAPE(input) + 0xc))->v5() == 4))
			*(dword *)out |= 2;
		else *(dword *)out &= ~2;
	}
	if (bit_vector_test((dword const *)&(*(s_biped_movement const *const *)(input + 8))->flags, 5))
	{
		long object_index = *(long *)(state + 4);
		object_change_velocities_and_wake(object_index, &velocity, NULL);
		point3f position;
		vector3f_add_scaled((vector3f const *)(input + 0xe8), &velocity, g_game_time_globals->rate, (vector3f *)&position);
		object_index = *(long *)(state + 4);
		object_set_placement(object_index, &position, NULL, NULL, NULL, false, true, false, false);
		object_request_late_update(object_index);
	}
}
