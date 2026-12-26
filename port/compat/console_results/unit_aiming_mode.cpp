// Check which aiming modes let a biped vary its walking speed.
// A recorded animation can set any byte value. The console tests all
// eight bits, so only zero allows the speed to vary.

#include "../../../src/bipeds.cpp"
#include "check.h"
#include "one_object.h"

/* The movement code only needs one biped with a fixed body.
   Capture the speed before the physics code applies it. */
s_tag_instance *g_tag_instances;
vector3f *g_real_math_zero_vector3d;
s_record_pool *g_havok_components;
s_physics_globals *g_physics_globals;
static real port_speed;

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
	port_speed = speed_scale;
}
void character_physics_set_ragdoll_input(s_character_physics_component *, s_character_physics_motion_input *,
	byte, byte) {}

static void port_test(void)
{
	static long definition[0x400], component[0x40], body[0x200], world[0x40], components[0x60 / sizeof(long)];
	static s_havok_component_rigid_body rigid_body;
	static s_tag_instance tag;
	static vector3f zero;
	s_biped *biped = (s_biped *)port_object;
	int const index = 100; /* The speed adjustment depends on the object index modulo 137. */
	static s_biped_header headers[index + 1];
	int spread = 0, wrong = 0, wrong_example = 0;

	port_make_object();
	headers[index].biped = biped;
	g_object_headers->data = (byte *)headers;
	tag.bytes = (byte *)definition;
	g_tag_instances = &tag;
	g_real_math_zero_vector3d = &zero;
	g_physics_globals = (s_physics_globals *)world;
	g_havok_components = (s_record_pool *)components;
	g_havok_components->data = (byte *)component;
	((s_havok_component *)component)->rigid_bodies.data = &rigid_body;
	rigid_body.rigid_body = (hkRigidBody *)body;
	rigid_body.rigid_body->m_fixed = true;
	BIPED_DEFINITION(biped)->biped.flags = 1 << _biped_definition_spread_speed_bit;
	biped->control_flags = k_control_crouch;
	biped->physics_mode = _biped_physics_ragdoll;

	/* A speed scale of 1 means the spread has no effect. */
	for (int mode = 0; mode < 256; mode++)
	{
		*(byte *)&biped->aiming_mode = (byte)mode;
		port_speed = 0.0f;
		biped_build_movement_input(index, (s_biped_movement_input *)world);
		spread += port_speed != 1.0f;
		if ((port_speed != 1.0f) != (mode == 0))
		{
			wrong++;
			wrong_example = mode;
		}
	}

	printf("the speed is spread for %d of 256 modes; wrong for %d of them (%d is one)\n",
		spread, wrong, wrong_example);
	port_check(spread == 1 && !wrong, "the speed is spread for mode 0 alone");
}
