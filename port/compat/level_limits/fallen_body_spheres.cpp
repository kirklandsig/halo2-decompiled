// Tests which sphere a fallen body takes for its shape. A body starts with the first sphere of its character and takes
// the last of the later ones that there is room for. The game looks at three, and a character of a level can have fewer.
// The game must not read past the last one.

#include "../../../src/characters/biped_lunge_and_ragdoll.cpp"
#include "../network_limits/limits.h"

real g_physlib_contact_margin;
c_physlib_sphere_shape::c_physlib_sphere_shape(real sphere_radius)
{
	size_and_flags = 0;
	radius = sphere_radius;
}
long c_physlib_sphere_shape::type() { return _physlib_shape_type_sphere; }
static long asked;
static bool blocked;

bool __fastcall physlib_shape_has_contact(transform4x3f const *, void *, long, long)
{
	asked++;
	return blocked;
}

/* Returns the index of the next sphere the body takes, or NONE if it keeps its current sphere.
   The body has count spheres and starts at index now. */
static long takes(long count, long now)
{
	static s_biped_movement definition;
	static s_biped_movement_input input;
	static s_biped_ragdoll_state state;
	long const size = count * (long)sizeof(s_physics_transformed_sphere);

	definition.dead_sphere_shapes.count = count;
	*(void **)&definition.dead_sphere_shapes.address = memory_before_a_wall(size);
	input.definition = &definition;
	state.sphere_shape_index = (byte)now;
	asked = 0;
	return biped_ragdoll_find_clear_sphere((byte const *)&input, &state);
}

static void port_test(void)
{
	limit_check(takes(3, 0) == 2 && asked == 2, "a body with three balls takes the last");
	limit_check(takes(3, 1) == 2 && asked == 1, "also if it has the second");
	limit_check(takes(5, 0) == 2 && asked == 2, "more than three are not looked at");
	blocked = true;
	limit_check(takes(3, 0) == NONE && asked == 2, "without room it keeps the one that it has");
	blocked = false;
	limit_check(takes(2, 0) == 1 && asked == 1, "one with two takes the second");
	limit_check(takes(1, 0) == NONE && asked == 0, "one with a single ball keeps it");
}
