#include "unknown_11c920.h"
#include "slot_handler.h"
#include "globals.h"
#include "unknown_1cec30.h"
#include "unknown_0259d0.h"
#include "object_tag_definitions.h"
#include <new>
// @flags /O2 /arch:SSE /Gr

struct s_shape_state;
struct s_state_c570;
struct s_biped_physics_move;
struct s_biped_physics_output;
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
#include "unknown_0a9f20.h"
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
extern real g_47f05c;
void __stdcall function_1f0450(s_shape_state *state, byte *out, s_shape_carrier_contact const *input);
void __stdcall function_1fa810(long *ticks, s_motion_adjustment_result *out, s_motion_adjustment const *input);
void function_1ec690(byte const *input, s_state_c570 *state, byte *output);
void function_1eb6f0(s_ease_input *input, s_ease_state *state, s_ease_output *output);
void function_1fc4b0(s_tracked_point *state, s_tracking_output *output, s_tracking_state const *input);
void function_1e5b50(byte const *state, s_contact_dispatch_output *output, byte const *input);
void function_b7740(long object_index, vector3f const *linear, vector3f const *angular, bool skip);
void function_1c4b00(long object_index, void *linear, void *angular, bool force);
void __stdcall function_b9b90(long object_index, bool disable);
void function_b7360(long object_index);
void function_bba20(long object_index);
void __stdcall function_b87b0(long object_index);
void __stdcall function_b8600(long object_index, long mode);
void function_1c4a80(long object_index, bool first, bool second);
void function_b58c0(long object_index, dword mask);
bool function_1c5210(transform4x3f const *matrix, void *shape, long component, long filter);

static __forceinline long real_to_long(real value);

/* the shape the input carries. It is read at each use: retail loads it again around the shape's
   virtual calls */
#define INPUT_SHAPE(input) (*(c_z_shape_view **)((input) + 0x14c))

void __stdcall function_b77d0(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);
bool __stdcall function_b7430(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool update, bool physics, bool force, bool keep_partition);
#include "bit_vector.h"
#include "vector_products.h"

// @retail 0x1e55d0
void __stdcall function_1e55d0(s_biped_physics_move *move, void *physics, s_biped_physics_output *output)
{
	byte *out = (byte *)move;
	byte *state = (byte *)physics;
	byte const *input = (byte const *)output;
	*(long *)out = 0;
	*(vector3f *)(out + 0x24) = *(vector3f const *)(input + 0x100);
	*(vector3f *)(out + 0x18) = *(vector3f const *)(input + 0xf4);
	vector3f const *zero = g_4687a4;
	*(vector3f *)(out + 0xc) = *zero;
	vector3f &velocity = *(vector3f *)(out + 0xc);
	*(long *)(out + 4) = 0;
	out[8] = false;
	out[0x54] = false;
	*(vector3f *)(out + 0x58) = *(vector3f *)g_468788;
	*(vector3f *)(out + 0x64) = *zero;
	if (state[1] > 0) --state[1];
	switch (*state)
	{
	case 1: function_1f0450((s_shape_state *)(state + 0x10), out, (s_shape_carrier_contact const *)input); break;
	case 2: function_1fa810((long *)(state + 0x10), (s_motion_adjustment_result *)out, (s_motion_adjustment const *)input); break;
	case 3: function_1ec690(input, (s_state_c570 *)(state + 0x10), out); break;
	case 6:
	{
		real ticks = (real)g_510c54->field_2_3 * 0.3f;
		long rounded;
		rounded = real_to_long(ticks);
		state[1] = (byte)rounded;
		function_1eb6f0((s_ease_input *)input, (s_ease_state *)(state + 0x10), (s_ease_output *)out);
		break;
	}
	case 4:
	case 5: function_1fc4b0((s_tracked_point *)(state + 0x10), (s_tracking_output *)out, (s_tracking_state const *)input); break;
	default: __assume(0);
	}
	function_1e5b50(state, (s_contact_dispatch_output *)out, input);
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
			/* a capsule just inside the shape, tested at the component's position */
			shape = INPUT_SHAPE(input);
			real margin = g_47f05c + 0.001f;
			real radius = g_47f05c > *(real *)((byte *)shape + 0xc) - margin ? g_47f05c : *(real *)((byte *)shape + 0xc) - margin;
			c_z_capsule_temp capsule((byte *)shape + 0x10, (byte *)shape + 0x20, radius);
			transform4x3f matrix;
			component->rigid_body_matrix_get(0, &matrix);
			matrix.position.z += margin * 0.5f;
			if (!function_1c5210(&matrix, &capsule, *(long *)(input + 0x18), *(long *)(input + 0x24))) *(dword *)out |= 2;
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
		function_b77d0(object_index, &velocity, NULL);
		point3f position;
		vector3f_add_scaled((vector3f const *)(input + 0xe8), &velocity, g_510c54->rate, (vector3f *)&position);
		object_index = *(long *)(state + 4);
		function_b7430(object_index, &position, NULL, NULL, NULL, false, true, false, false);
		function_bba20(object_index);
	}
}
