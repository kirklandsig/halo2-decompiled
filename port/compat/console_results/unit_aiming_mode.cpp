// Check which aiming modes give a biped a walking speed of its own.
// The object index sets that speed, so bipeds of one type can move at different speeds.
// A recorded animation can set any byte value. The console tests all
// eight bits, so only zero gives the biped its own speed.

#include "../../../src/characters/bipeds.cpp"
#include <new>
#include "check.h"

/* The movement code only needs one biped with a fixed body.
   Capture the speed multiplier before the physics code applies it. */
s_tag_instance *g_tag_instances;
vector3f *g_real_math_zero_vector3d;
s_record_pool *g_object_headers, *g_physlib_components;
s_physics_globals *g_physics_globals;
static real port_speed_scale;

point3f *object_get_world_position(long, point3f *result)
{
	return result;
}
void unit_get_aim_direction(long, vector3f *) {}
bool biped_is_airborne(long)
{
	return false;
}
real game_get_campaign_modifier(short)
{
	return 0.5f;
}
void character_physics_initialize_movement_input(s_biped_movement_input *, void *, void *, real speed_scale,
	long, long, void const *, long, bool, bool, bool,
	bool, bool, bool, bool, bool, real, real, vector3f const *, point3f const *, vector3f const *, vector3f const *,
	vector3f const *, vector3f const *, vector3f const *, long)
{
	port_speed_scale = speed_scale;
}
void character_physics_set_ragdoll_input(s_character_physics_component *, s_character_physics_motion_input *,
	byte, byte) {}

static void port_test(void)
{
	static s_biped_definition definition;
	static s_record_pool objects, components;
	static s_biped biped;
	/* The component borrows the test body. Its normal destructor would try to free the static array entry
	   through the physics library. */
	alignas(s_physlib_component) static byte storage[sizeof(s_physlib_component)];
	s_physlib_component *component = ::new (storage) s_physlib_component();
	static c_physlib_rigid_body_view body;
	static s_physics_globals physics;
	static s_biped_movement_input movement;
	static s_physlib_component_rigid_body rigid_body;
	static s_tag_instance tag;
	static vector3f zero;
	int const index = 100; /* The speed depends on the object index modulo 137. A multiple of 137 would leave the scale at 1. */
	static s_biped_header headers[index + 1];
	int spread = 0, wrong = 0, wrong_example = 0;

	headers[index].biped = &biped;
	objects.data = (byte *)headers;
	g_object_headers = &objects;
	tag.bytes = (byte *)&definition;
	g_tag_instances = &tag;
	g_real_math_zero_vector3d = &zero;
	g_physics_globals = &physics;
	g_physlib_components = &components;
	components.data = storage;
	component->rigid_bodies.data = &rigid_body;
	rigid_body.rigid_body = &body;
	body.m_fixed = true;
	definition.biped.flags = 1 << _biped_definition_spread_speed_bit;
	biped.control_flags = k_control_crouch;
	biped.physics_mode = _biped_physics_fallen;

	/* A speed scale of 1 means the spread has no effect. */
	for (int mode = 0; mode < 256; mode++)
	{
		biped.aiming_mode = (byte)mode;
		port_speed_scale = 0.0f;
		biped_build_movement_input(index, &movement);
		bool speed_varies = port_speed_scale != 1.0f;
		spread += speed_varies;
		if (speed_varies != (mode == 0))
		{
			wrong++;
			wrong_example = mode;
		}
	}

	printf("the speed is spread for %d of 256 modes; wrong for %d of them (%d is one)\n",
		spread, wrong, wrong_example);
	port_check(spread == 1 && !wrong, "the speed is spread for mode 0 alone");
}
