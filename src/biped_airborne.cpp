// @flags /O2 /Ob1 /arch:SSE /Gr
/* Four small functions that share no subject: whether a biped is in the air, the clamped fraction of a
   value in an interval, the interface of a particle tag, and whether two teams are enemies. */
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "engine_peer.h"
#include "effects.h"
#include "slot_handler.h"
#include <math.h>

/* the fields of a biped that biped_is_airborne reads */
struct s_biped_airborne_view
{
	byte unknown00[0x14];
	long parent_index;
	byte unknown18[0xa9];
	byte physics_disabled : 1;
	byte unknownc1 : 7;
	byte unknownc2[0x286];
	byte is_airborne : 1;
	byte unknown348 : 7;
	byte unknown349[0x50];
	char airborne_ticks;
	byte unknown39a[0x42];
	byte physics_mode;
};

struct s_biped_airborne_header
{
	byte unknown00[8];
	s_biped_airborne_view *object;
};

static __forceinline long real_to_long(real value);

/* Tells whether a biped has been in the air for at least 0.18 seconds. Only one that walks or is a ragdoll
   (physics modes 1 and 3), has its physics on and is not attached to another object counts. */
// @retail 0xe4050
bool biped_is_airborne(long object_index)
{
	s_biped_airborne_view *object = ((s_biped_airborne_header *)g_object_headers->data)[object_index & 0xffff].object;

	return !TEST_FIELD_BIT(object->physics_disabled) && TEST_FIELD_BIT(object->is_airborne) &&
		object->airborne_ticks >= real_to_long(g_game_time_globals->ticks_per_second * 0.18f) &&
		(object->physics_mode == 1 || object->physics_mode == 3) &&
		object->parent_index == NONE;
}

// Declared this way to match the original's code.
inline __declspec(noinline) real real_inverse_lerp_clamped(real a, real b, real c, bool flag);

/* Returns where c lies between a (0) and b (1), clamped to that range. When a and b are equal the result
   is a step at that point: with flag set it is 1 from there up, otherwise 1 below it. */
// @retail 0x12aff0
real real_inverse_lerp_clamped(real a, real b, real c, bool flag)
{
	real t;
	if (!(0.0001f > fabs(a - b)))
		t = (c - a) / (b - a);
	else
		t = (a > c) == flag ? 0.0f : 1.0f;
	if (t < 0.0f)
		t = 0.0f;
	else if (t > 1.0f)
		t = 1.0f;
	return t;
}

/* Returns the interface for a particle or particle model tag, set to that tag, or null for a tag of
   another group. There is one interface object of each kind, so the next call for that kind changes it. */
// @retail 0x137bd0
c_particle_tag_interface *particle_get_tag_interface(long tag_index)
{
	return particle_object_for_tag(tag_index);
}

// Asks the active game engine whether two teams are enemies. False if no engine is active.
// @retail 0x15e020
bool game_engine_is_opposing_team(short a, short b)
{
	bool result = false;
	c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	if (engine)
		result = engine->p27(a, b);
	return result;
}
