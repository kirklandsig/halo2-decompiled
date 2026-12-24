// @flags /O2 /Ob1 /arch:SSE /Gr
/* Projectiles: bullets, rockets, grenades and all else that is fired or thrown. The file holds their flight
   with guidance and gravity, what happens when they hit something (detonating, bouncing, passing through,
   sticking), the damage and effects of their detonation, the math for aiming them, and the projectile object
   type. */

#include "base_definitions.h"
#include "globals.h"
#include "object_tag_definitions.h"
#include "impacts.h"
#include "data_array.h"
#include "real_math_types.h"
#include "object_markers.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector_split.h"
#include "axis_rotation.h"
#include "object_iterator.h"
#include "effects.h"
#include "sound_sources.h"
#include "impacts.h"
#include "bit_vector.h"
#include "object_dispatch.h"
#include <math.h>
#include <string.h>

#ifndef NUMBEROF
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))
#endif

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

/* What a guided projectile homes in on: an object, and its marker to aim at (NONE for the default one). */
struct s_projectile_target
{
	long object_index;
	short node_index;
	byte unknown06[2];
};

/* A projectile: the fields that all objects have, then its own from +0x12c. Bit 3 of the object flags, called
   is_attached here, is set while the projectile is under water. Of the projectile's own flags, unknown2 is
   set once it has hit a floor, unknown4 when it has nearly come to rest, unknown5 when its timer runs,
   unknown11 once it has hit anything and unknown13 once stuck_to is set. action is what happens at the end of
   the tick: 0 nothing, 1 it detonates, 2 it is deleted. speed is not a speed but the range of the
   projectile's damage. */
struct s_projectile
{
	long tag_index;
	union
	{
		struct
		{
			struct
			{
				dword unknown0 : 1;
				dword unknown1 : 2;
				dword is_attached : 1;
				dword : 28;
			} object_flags;
			byte unknown08[0x14 - 0x8];
			long parent_object_index;
			byte unknown18[0x64 - 0x18];
			point3f position;
			vector3f forward;
			vector3f up;
			vector3f linear_velocity;
			vector3f angular_velocity;
			byte unknowna0[0xaa - 0xa0];
			byte object_type;
			byte unknownab[0xc1 - 0xab];
			byte motion_state_flags;
			byte unknownc2[0xc4 - 0xc2];
			long firing_player_index;
			byte unknownc8[0xd4 - 0xc8];
			long simulation_index;
			byte unknownd8[0x11c - 0xd8];
			short attachment_states_size;
			short attachment_states_offset;
			byte unknown120[0x12c - 0x120];
		};
		struct
		{
			dword flags;
			byte unknown08[0x64 - 0x8];
			point3f position;
			byte unknown70[0xb8 - 0x70];
			long platform_index;
			byte unknownbc[0xc2 - 0xbc];
			short owner_team;
			long owner_player_index;
			long owner_object_index;
			byte unknowncc[0xd4 - 0xcc];
			long simulation_index;
			byte unknownd8[0xf0 - 0xd8];
			real shield_vitality;
			byte unknownf4[0x10a - 0xf4];
			word vitality_state_flags;
			byte unknown10c[0x12c - 0x10c];
		} object;
	};
	union
	{
		struct
		{
			struct
			{
				dword rotating : 1;
				dword is_tracer : 1;
				dword unknown2 : 1;
				dword is_attached : 1;
				dword unknown4 : 1;
				dword unknown5 : 1;
				dword was_combined : 1;
				dword unknown7 : 1;
				dword has_speed_override : 1;
				dword has_played_material_effects : 1;
				dword is_seat_grenade : 1;
				dword unknown11 : 1;
				dword has_detonated : 1;
				dword unknown13 : 1;
				dword is_resting_on_platform : 1;
				dword rotates_with_platform : 1;
				dword : 16;
			} flags;
			short action;
			byte unknown132[0x140 - 0x132];
			long ignore_object_index;
			s_projectile_target target;
			long attachment_index;
			byte unknown150[0x158 - 0x150];
			real lifetime_fraction;
			real lifetime_step;
			real arming_fraction;
			real arming_step;
			real distance_traveled;
			real speed_scale;
			real speed;
			vector3f rotation_axis;
			real rotation_sine;
			real rotation_cosine;
			real unknown188;
			real guidance_angular_speed;
			real curve_speed;
			real curve_distance;
			byte unknown198[0x1aa - 0x198];
			short age_ticks;
		};
		struct
		{
			dword flags;
			short action;
			short material_index;
			vector3f surface_normal;
			long ignore_object_index;
			s_projectile_target target;
			long attachment_index;
			s_projectile_target stuck_to;
			byte unknown158[0x168 - 0x158];
			real distance_traveled;
			real unknown16c;
			real speed;
			byte unknown174[0x188 - 0x174];
			real damage_scale;
			byte unknown18c[0x1a8 - 0x18c];
			short shot_id;
		} projectile;
	};
};

/* The state of something attached to an object, such as a contrail (type 3), with its index in value. */
struct s_projectile_attachment_state
{
	byte type;
	byte unknown01[3];
	long value;
};

/* The fields of the projectile definition tag ('proj') that are read here. The flags: unknown0 turns the
   projectile along its flight, unknown4 lowers its damage with the distance, drifts moves it by a tick as
   soon as it is fired, unknown6 turns it toward its target and unknown8 lets it turn back to a target behind
   it. The timer starts at once (timer_start_condition 0), at the first hit on a floor (1), at rest (2) or at
   the first hit (3), and in any case when the projectile sticks to something. initial_speed and final_speed
   are the damage range in the air and under water. */
struct s_projectile_definition
{
	s_object_definition object;
	union
	{
		struct
		{
			union
			{
				dword flags;
				struct
				{
					dword unknown0 : 1;
					dword gravity : 1;
					dword uses_attachment_timer : 1;
					dword combines_attached_projectiles : 1;
					dword unknown4 : 1;
					dword drifts : 1;
					dword unknown6 : 1;
					dword disables_guidance_wander : 1;
					dword unknown8 : 1;
					dword uses_spiral_guidance : 1;
					dword difficulty_scaled : 1;
					dword : 21;
				} flag_bits;
			};
			short timer_start_condition;
			word impact_noise;
			byte unknownc4[0xd8 - 0xc4];
			real maximum_fuse_time;
			real unknowndc;
			real maximum_range;
			byte unknowne4[0x13c - 0xe4];
			long flyby_sound_index;
			byte unknown140[0x164 - 0x140];
			real gravity_scale;
			byte unknown168[4];
			real initial_speed;
			real underwater_gravity_scale;
			byte unknown174[0x178 - 0x174];
			real final_speed;
			real launch_speed;
			real terminal_speed;
			byte unknown184[0x18c - 0x184];
			real acceleration_start_distance;
			byte unknown190[4];
			real inverse_acceleration_distance;
			byte unknown198[4];
			long material_response_count;
			byte *material_responses;
		};
		struct
		{
			dword flags;
			byte unknownc0[0xd8 - 0xc0];
			real maximum_fuse_time;
			real minimum_speed;
			byte unknowne0[0xec - 0xe0];
			long attached_effect_index;
			byte unknownf0[0x128 - 0xf0];
			byte damage_reporting_type;
			byte unknown129[0x144 - 0x129];
			long material_effect_index;
			byte unknown148[0x14c - 0x148];
			long damage_effect_index;
		} projectile;
	};
};

struct s_projectile_header
{
	union
	{
		byte object_info[8];
		struct
		{
			byte unknown00_0[3];
			byte object_type;
			byte unknown04[4];
		};
	};
	s_projectile *object;
};

#define PROJECTILE_GET(index) (((s_projectile_header *)g_object_headers->data)[(index) & 0xffff].object)
#define PROJECTILE_DEFINITION_GET(tag) ((s_projectile_definition *)g_tag_instances[(tag) & 0xffff].bytes)

#include "physics_globals.h"
real game_lookup_difficulty_modifier(short column, short row);
void object_detach_from_parent(long object_index);
void projectile_advance_flight(long projectile_index, vector3f *displacement);
bool object_move_with_platform(long projectile_index, vector3f *delta, bool unknown, vector3f *velocity);

/* Row 10 of the difficulty table, which scales the speed of projectiles. Outside a campaign the second
   difficulty counts. */
PRIVATE inline real projectile_difficulty_scale()
{
	return game_lookup_difficulty_modifier(g_current_game_options->state == 1 ? g_current_game_options->difficulty : 1, 10);
}

/* Makes a vector unit length and returns the length it had. One shorter than 0.0001 stays as it is and gives
   0. */
PRIVATE inline real projectile_normalize(vector3f *v)
{
	real magnitude = (real)sqrt(v->j * v->j + v->k * v->k + v->i * v->i);

	if (!(fabs(magnitude) < 0.0001f))
	{
		v->i = (1.0f / magnitude) * v->i;
		real inverse = 1.0f / magnitude;
		v->j = v->j * inverse;
		v->k = v->k * inverse;
		return magnitude;
	}
	return 0.0f;
}

/* Sets what a guided projectile homes in on. */
// @retail 0xf8db0
void projectile_set_target(long projectile_index, s_projectile_target const *target)
{
	PROJECTILE_GET(projectile_index)->target = *target;
}

// Returns the vertical acceleration of a projectile, which is negative for one that falls.
// @retail 0xfa170
real projectile_get_gravity(long definition_index)
{
	return 0.0f - PROJECTILE_DEFINITION_GET(definition_index)->gravity_scale * *(real *)g_physics_globals;
}

/* Makes a projectile forget its target if that is the object that is being deleted. */
// @retail 0xfa9f0
void __stdcall projectile_clear_target(long projectile_index, long object_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (projectile->target.object_index == object_index)
	{
		projectile->target.object_index = NONE;
		projectile->target.node_index = NONE;
	}
}

// Asks for the end of a projectile at the end of the tick: 1 detonates it, 2 deletes it. Deletion wins over
// detonation.
// @retail 0xfaa30
static inline void projectile_request_end_action(long projectile_index, short action)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (action > projectile->action)
		projectile->action = action;
}

/* Sets the range of a projectile's damage, which differs between air and water. */
// @retail 0xfbfd0
static inline void projectile_update_range_for_medium(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);

	projectile->speed = TEST_FIELD_BIT(projectile->object_flags.is_attached) ? definition->final_speed :
		definition->initial_speed;
}

/* Returns the index of a projectile's contrail, or NONE when it has none. */
// @retail 0xfd410
long projectile_get_contrail(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	long attachment_index = projectile->attachment_index;
	long result = NONE;

	if (attachment_index != NONE)
	{
		s_projectile_attachment_state *states =
			(s_projectile_attachment_state *)((byte *)projectile + projectile->attachment_states_offset);

		if (attachment_index >= 0 &&
			attachment_index < (long)(projectile->attachment_states_size / sizeof(s_projectile_attachment_state)) &&
			states[attachment_index].type == 3)
		{
			result = states[attachment_index].value;
		}
	}
	return result;
}

// Stores the contrail index in the projectile attachment slot if the slot exists.
// @retail 0xfd460
void projectile_set_contrail(long projectile_index, long value)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	long attachment_index = projectile->attachment_index;

	if (attachment_index != NONE)
	{
		s_projectile_attachment_state *states =
			(s_projectile_attachment_state *)((byte *)projectile + projectile->attachment_states_offset);

		if (attachment_index >= 0 &&
			attachment_index < (long)(projectile->attachment_states_size / sizeof(s_projectile_attachment_state)))
		{
			states[attachment_index].type = 3;
			states[projectile->attachment_index].value = value;
		}
	}
}

/* Returns the scale of a projectile's speed. For a definition that goes by the difficulty it is 1.5 when a
   player fires it (owner_index is the player) and the difficulty table's value otherwise. */
// @retail 0xfd8b0
real projectile_get_speed_scale(long definition_index, long owner_index)
{
	if (TEST_FIELD_BIT(PROJECTILE_DEFINITION_GET(definition_index)->flag_bits.difficulty_scaled))
	{
		if (owner_index == NONE)
			return projectile_difficulty_scale();
		return 1.5f;
	}
	return 1.0f;
}

// Returns the seconds a projectile needs for a distance at its launch speed, or 0 if it has no speed.
// @retail 0xfa7b0
real projectile_get_flight_duration(long definition_index, real distance)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	real scale = TEST_FIELD_BIT(definition->flag_bits.difficulty_scaled) ? projectile_difficulty_scale() : 1.0f;
	real speed = definition->launch_speed * scale;

	if (speed > 0.0f)
		return distance / speed;
	return 0.0f;
}

// Detaches a projectile from its destroyed parent and lets its timers run out, so that it goes off next.
// @retail 0xfd3c0
bool __stdcall projectile_on_parent_destroyed(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	dword *flags = (dword *)&projectile->flags;

	projectile->arming_fraction = 1.0f;
	projectile->lifetime_fraction = 1.0f;
	*flags &= ~8;
	object_detach_from_parent(projectile_index);
	return true;
}

/* The walk over all projectiles: the current one and the object iterator. */
struct s_projectile_iterator
{
	s_projectile *datum;
	s_object_table_cursor iterator;
};

/* Tells whether there is any projectile in the game and gives the index of the first one. */
// @retail 0xfa9a0
bool __stdcall projectile_find_first(long *value)
{
	s_projectile_iterator iterator;

	object_iterator_new(&iterator.iterator, 0x20, 0);
	if (iterator.datum = (s_projectile *)object_advance_walk(&iterator.iterator))
	{
		*value = iterator.iterator.object_index;
		return true;
	}
	return false;
}

/* Aims at a target in a straight line and gives the direction, and if asked for the distance, speed and time.
   The direction is up when the target is at the origin, and the time is 0 without a speed. The result is
   always true. */
// @retail 0xfa580
bool projectile_aim_straight(real speed, point3f const *origin, point3f const *target, vector3f *direction,
	real *distance, real *speed_out, real *time)
{
	vector3f vector;

	for (long component = 0; component < 3; ++component)
		vector.n[component] = target->n[component] - origin->n[component];

	real length = projectile_normalize(&vector);

	if (length == 0.0f)
		vector = *g_real_math_up3d;

	real seconds = 0.0f;
	if (speed > 0.0001f)
		seconds = length / speed;
	*direction = vector;
	if (distance)
		*distance = length;
	if (speed_out)
		*speed_out = speed;
	if (time)
		*time = seconds;
	return true;
}

/* Works out the rotation that a spinning projectile makes in each tick from its angular velocity. */
// @retail 0xfbd40
void projectile_update_spin(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	dword *flags = (dword *)&projectile->flags;
	vector3f axis = projectile->angular_velocity;
	real speed = projectile_normalize(&axis);

	if (speed > 0.0001f)
	{
		real angle = speed * g_game_time_globals->rate;

		*flags |= 1;
		projectile->rotation_axis = axis;
		projectile->rotation_sine = (real)sin(angle);
		projectile->rotation_cosine = (real)cos(angle);
	}
	else
	{
		*flags &= ~1;
		projectile->rotation_sine = 0.0f;
		projectile->rotation_cosine = 1.0f;
	}
}

/* Gives the function values that a projectile offers, by name: the part of its lifetime that has passed
   (0xe000562), 1 for a tracer (0x6000564), the part of its range that it has flown (0xf000563), how far it
   has changed from its launch speed to its terminal speed (0x12000565) and 1 when it is attached
   (0x11000566). False for any other name. */
// @retail 0xfbe70
bool __stdcall projectile_get_function_value(long projectile_index, long name, real *value, bool *active)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	bool result = true;
	real output;

	switch (name)
	{
	case 0xe000562:
		output = projectile->lifetime_fraction;
		break;
	case 0x6000564:
		output = TEST_FIELD_BIT(projectile->flags.is_tracer) ? 1.0f : 0.0f;
		break;
	case 0xf000563:
		if (definition->maximum_range != 0.0f)
			output = projectile->distance_traveled / definition->maximum_range;
		else
			output = 0.0f;
		break;
	case 0x12000565:
		if (TEST_FIELD_BIT(projectile->flags.has_speed_override))
			output = 1.0f;
		else if (definition->launch_speed == 0.0f || definition->terminal_speed == 0.0f)
			output = 1.0f;
		else
			output = PIN((projectile->distance_traveled - definition->acceleration_start_distance) * definition->inverse_acceleration_distance, 0.0f, 1.0f);
		break;
	case 0x11000566:
		output = TEST_FIELD_BIT(projectile->flags.is_attached) ? 1.0f : 0.0f;
		break;
	default:
		result = false;
		break;
	}
	if (result)
	{
		*value = output;
		*active = output > 0.0f;
	}
	return result;
}

/* Gets the point to aim at on a target: the marker that the target names, or the object's default marker
   (0x40000bd) when it names none or the object lacks it. */
// @retail 0xf86f0
void projectile_get_target_point(s_projectile_target const *target, point3f *point)
{
	long object_index = target->object_index;
	s_projectile *object = PROJECTILE_GET(object_index);
	s_object_marker marker;

	if (target->node_index == NONE)
	{
		object_find_markers(object_index, 0x40000bd, &marker, 1, false);
		*point = marker.matrix.position;
		return;
	}

	byte *model = g_tag_instances[*(long *)(g_tag_instances[object->tag_index & 0xffff].bytes + 0x38) & 0xffff].bytes;
	long marker_name = *(long *)(*(byte **)(model + 0x6c) + target->node_index * 0x1c);
	s_object_marker markers[2];

	if (object_find_markers(object_index, marker_name, markers, 2, false) > 0)
	{
		*point = markers[0].matrix.position;
		return;
	}

	object_find_markers(object_index, 0x40000bd, &marker, 1, false);
	*point = marker.matrix.position;
}

/* Moves a projectile whose definition has the drifts flag by a tick as soon as it is fired. */
// @retail 0xfa100
void projectile_apply_initial_drift(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (TEST_FIELD_BIT(PROJECTILE_DEFINITION_GET(projectile->tag_index)->flag_bits.drifts))
	{
		vector3f displacement = projectile->linear_velocity;

		projectile_advance_flight(projectile_index, &displacement);
	}
}

/* The projectile type's update in each tick. A projectile on a moving platform is carried along with it
   first, and the velocity gained from that is added after the flight. */
// @retail 0xf8de0
bool __stdcall projectile_on_simulation_tick(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	vector3f *velocity = &projectile->linear_velocity;
	vector3f displacement = *velocity;
	vector3f delta;
	bool moved;
	bool rotate;

	/* rotate is set inside the condition to match the original's code. */
	if ((!(projectile->motion_state_flags & 1) || TEST_FIELD_BIT(projectile->flags.is_resting_on_platform)) &&
		(rotate = TEST_FIELD_BIT(projectile->flags.rotates_with_platform),
			object_move_with_platform(projectile_index, &delta, rotate, &displacement)))
	{
		moved = true;
	}
	else
	{
		moved = false;
	}
	projectile_advance_flight(projectile_index, &displacement);
	if (moved)
	{
		velocity->i += delta.i;
		velocity->j += delta.j;
		velocity->k += delta.k;
	}
	return true;
}

struct s_projectile_response_bounds
{
	real lower;
	real upper;
};

/* What a projectile does when it hits a material. The responses: 0 it detonates, 1 it vanishes, 2 it passes
   through, 3 it sticks, 4 it bounces, 5 it bounces and does no more damage, 6 it vanishes, but with the
   effects of response 5. */
struct s_projectile_material_response
{
	word flags;
	short response;
	byte unknown04[0x10 - 0x4];
	short material_index;
	byte unknown12[2];
	/* The response that takes the place of the first one by chance, and when: at which angles in radians and
	   speeds (an upper bound of 0 is no limit), and only against units (flag bit 0) or never against them
	   (bit 1). */
	struct
	{
		short response;
		word flags;
		real chance_fraction;
		s_projectile_response_bounds angle;
		s_projectile_response_bounds velocity;
	} potential;
	byte unknown2c[0x34 - 0x2c];
	struct
	{
		short scale_effects_by;
		byte unknown02[2];
		real angular_noise;
		real velocity_noise;
	} effects;
	byte unknown40[0x48 - 0x40];
	struct
	{
		real initial_friction;
		byte unknown04[4];
	} penetration;
	struct
	{
		real parallel_friction;
		real perpendicular_friction;
	} reflection;
};

/* Used for a material without a response. It is all zero but for its empty effect references (see
   view_limits.cpp), so the projectile detonates. */
s_projectile_material_response g_projectile_impact_fallback;

/* Returns a projectile's response to a material. A material without one takes that of its parent. */
// @retail 0xfd4c0
s_projectile_material_response *__stdcall projectile_get_material_response(s_projectile_definition const *definition,
	c_surface_material_index material_type)
{
	s_projectile_material_response *result = NULL;
	long response_count = definition->material_response_count;
	long i;

	while (!result && global_material_get(material_type.m_index))
	{
		for (i = 0; i < response_count; i++)
		{
			s_projectile_material_response *response = (s_projectile_material_response *)definition->material_responses + i;

			if (response->material_index == material_type.m_index)
			{
				result = response;
				break;
			}
		}
		material_type.m_index = *(short *)(global_material_get(material_type.m_index) + 8);
	}
	if (!result)
		result = &g_projectile_impact_fallback;
	return result;
}

extern vector3f *g_real_math_down3d;
extern vector3f *g_real_math_zero_vector3d;
extern short g_surface_material_none;
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void material_effects_select_tags(long tag_index, bool ignore_distance, point3f const *point, c_surface_material_index element_index, c_surface_material_index entry_element_index,
	long index, long variant, long *first_value04, long *second_value04, long *first_value, long *second_value,
	long *first_value0c, long *second_value0c);
long sound_play_at_position(s_sound_position const *position, real scale, long tag_index);
void location_find_for_position(s_location *location, point3f const *point);
dword vector3d_compress(vector3f const *vector);
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);
void __stdcall object_link_to_parent_node(long parent_index, long object_index, short node_index);
vector3f *random_unit_vector(dword *seed, vector3f *result);
void __stdcall actor_on_projectile_attached(long object_index, long actor_index);
void simulation_event_send_projectile_attached(long object_index, long parent_index, point3f const *point, short node_index,
	vector3f const *forward);

/* The defaults of a new effect: no owner, object or tag, scales of 1 and gray tints. */
PRIVATE inline void projectile_effect_parameters_initialize(s_effect_parameters *parameters)
{
	memset(parameters, 0, sizeof(*parameters));
	parameters->tag_index = NONE;
	parameters->node_index = NONE;
	parameters->object_index = NONE;
	parameters->owner.object_index = NONE;
	parameters->owner.player_index = NONE;
	parameters->scale_a_function = 0;
	parameters->owner.team = NONE;
	parameters->scale_b_function = 0;
	parameters->scale_a = 1.0f;
	parameters->scale_b = 1.0f;
	parameters->tint_color_index = 0;
	parameters->marker_name = 0;
	parameters->color_a = 0xff808080;
	parameters->color_b = 0xff808080;
	parameters->source = 0;
}

/* Pushes a projectile that is not attached to anything: adds to its velocity and spins it about a random axis
   by up to a quarter turn per second for each unit of the push's strength. */
// @retail 0xfa820
void projectile_apply_impulse(long projectile_index, vector3f const *impulse)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (*(long *)((byte *)projectile + 0x14) == NONE)
	{
		vector3f_add(&projectile->linear_velocity, impulse, &projectile->linear_velocity);

		vector3f axis;
		random_unit_vector(&g_random_seeds->deterministic_seed, &axis);
		real spin = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
		spin *= (real)sqrt(length_sq3f(impulse));

		vector3f rotation;
		vector3f_scale(&axis, spin * 1.5707964f, &rotation);
		vector3f *angular_velocity = &projectile->angular_velocity;
		angular_velocity->i = projectile->angular_velocity.i + rotation.i;
		angular_velocity->j = projectile->angular_velocity.j + rotation.j;
		angular_velocity->k = projectile->angular_velocity.k + rotation.k;
		projectile_update_spin(projectile_index);
		object_set_physics_at_rest(projectile_index, false);
	}
}

/* Plays the detonation sound of a projectile definition, if it has one. */
// @retail 0xfcdd0
void projectile_play_detonation_sound(long definition_index, point3f const *point, vector3f const *forward)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	if (*(long *)((byte *)definition + 0x124) != NONE)
	{
		s_sound_position position = { 0 };
		s_location location = { 0 };

		location_find_for_position(&location, point);
		position.position = *point;
		position.compressed_forward = vector3d_compress(forward);
		position.velocity = *g_real_math_zero_vector3d;
		position.location = location;
		sound_play_at_position(&position, 1.0f, *(long *)((byte *)definition + 0x124));
	}
}

/* Starts a projectile's detonation effect at a point, with markers along normal, down, up and against normal.
   The definition has three effects: for projectiles that go off together on one unit (attached), for one that
   goes off in the air (airburst) and for one that goes off at a surface. */
// @retail 0xfcbc0
void projectile_spawn_detonation_effect(long definition_index, point3f const *point, vector3f const *normal,
	s_effect_owner const *owner, bool attached, bool airburst)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	s_effect_marker markers[4];
	s_effect_parameters parameters;
	long effect_index;

	markers[3].position = *point;
	markers[2].position = *point;
	markers[1].position = *point;
	markers[0].position = *point;
	markers[0].forward = *normal;
	markers[1].forward = *g_real_math_down3d;
	markers[2].forward = *g_real_math_up3d;
	markers[3].forward.i = 0.0f - normal->i;
	markers[3].forward.j = 0.0f - normal->j;
	markers[3].forward.k = 0.0f - normal->k;
	markers[0].name = 0x700054c;
	markers[1].name = 0x70000c0;
	markers[2].name = 0x20000ca;
	markers[3].name = 0x8000550;
	if (attached)
		effect_index = *(long *)((byte *)definition + 0x114);
	else if (airburst)
		effect_index = *(long *)((byte *)definition + 0xf4);
	else
		effect_index = *(long *)((byte *)definition + 0xfc);

	projectile_effect_parameters_initialize(&parameters);
	parameters.tag_index = effect_index;
	parameters.marker_count = 4;
	parameters.markers = markers;
	parameters.flags = 4;
	if (owner)
		parameters.owner = *owner;
	effect_new_from_parameters(&parameters);
}

/* The same defaults set in another order, to match the original's code. */
PRIVATE inline void projectile_impact_parameters_reset(s_effect_parameters *parameters)
{
	memset(parameters, 0, sizeof(*parameters));
	parameters->tag_index = NONE;
	parameters->node_index = NONE;
	parameters->object_index = NONE;
	parameters->scale_a_function = 0;
	parameters->scale_b_function = 0;
	parameters->tint_color_index = 0;
	parameters->owner.object_index = NONE;
	parameters->owner.player_index = NONE;
	parameters->owner.team = NONE;
	parameters->scale_a = 1.0f;
	parameters->scale_b = 1.0f;
	parameters->marker_name = 0;
	parameters->color_a = 0xff808080;
	parameters->color_b = 0xff808080;
	parameters->source = 0;
	parameters->flags = 0;
}

/* Picks up to three effects and three sounds for a hit on a material (element_index), or NONE for each.
   effects is the projectile definition, which names its material effects tag at +0x58, and index is the kind
   of hit in that tag: 0xf for a detonation. */
// @retail 0xfd740
void projectile_get_material_effects(point3f const *point, byte const *effects, long index, short element_index,
	long *effect0, long *effect1, long *effect2, long *sound0, long *sound1, long *sound2)
{
	long effect_index = *(long const *)(effects + 0x58);

	if (effect_index != NONE)
	{
		material_effects_select_tags(effect_index, false, point, c_surface_material_index(g_surface_material_none), c_surface_material_index(element_index), index, 0, sound0, effect0,
			sound1, effect1, sound2, effect2);
		return;
	}
	if (effect0)
		*effect0 = NONE;
	if (effect1)
		*effect1 = NONE;
	if (effect2)
		*effect2 = NONE;
	if (sound0)
		*sound0 = NONE;
	if (sound1)
		*sound1 = NONE;
	if (sound2)
		*sound2 = NONE;
}

/* The same for the hit of a given projectile (object_index). In a multiplayer game the distance to the
   players is ignored for a projectile that the network knows, unless this is a client (mode 4). The reference
   to the local is there to match the original's code. */
// @retail 0xfd7d0
void projectile_select_collision_effects(long object_index, long *effect0, long *effect1, long *effect2, point3f const *point,
	byte const *effects, long index, c_surface_material_index element_index, long *sound0, long *sound1, long *sound2)
{
	long effect_index = *(long const *)(effects + 0x58);

	if (effect_index != NONE)
	{
		bool ignore_distance = false;

		if (object_index != NONE)
		{
			s_projectile *object = PROJECTILE_GET(object_index);
			s_projectile *const &kept = object;

			if (g_current_game_options->state == 2 && g_current_game_options->mode != 4 && *(long *)((byte *)kept + 0xd4) != NONE)
				ignore_distance = true;
		}
		material_effects_select_tags(effect_index, ignore_distance, point, c_surface_material_index(g_surface_material_none), element_index, index, 0, sound0, effect0,
			sound1, effect1, sound2, effect2);
		return;
	}
	if (effect0)
		*effect0 = NONE;
	if (effect1)
		*effect1 = NONE;
	if (effect2)
		*effect2 = NONE;
	if (sound0)
		*sound0 = NONE;
	if (sound1)
		*sound1 = NONE;
	if (sound2)
		*sound2 = NONE;
}

/* Sticks a projectile to a node of the object it hit, or to the world when object_index is NONE. location is
   really the s_location of the hit. When a definition lets its projectiles combine, the timers of those
   already stuck to the object start over, and with enough of them (+0xe6 of the definition) the new one gets
   flag bit 7. An actor that is hit is told, and the timer for attached projectiles starts: the one at +0x150
   of the definition for a grenade planted from a seat, else the one at +0xd8 if the definition uses it. */
// @retail 0xfd560
void projectile_attach_at_impact(long projectile_index, long object_index, short node_index, point3f const *point,
	vector3f const *location)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);

	if (object_index != NONE && TEST_FIELD_BIT(definition->flag_bits.combines_attached_projectiles))
	{
		short attached_count = 0;

		for (long child_index = *(long *)((byte *)PROJECTILE_GET(object_index) + 0x10); child_index != NONE; )
		{
			s_projectile *child = PROJECTILE_GET(child_index);

			if (child->tag_index == projectile->tag_index && !TEST_FIELD_BIT(child->flags.was_combined))
			{
				child->arming_fraction = 0.0f;
				child->lifetime_fraction = 0.0f;
				attached_count++;
			}

			short maximum = *(short *)((byte *)definition + 0xe6);

			if (maximum && attached_count >= maximum)
			{
				*(dword *)&projectile->flags |= 0x80;
				break;
			}
			child_index = *(long *)((byte *)child + 0xc);
		}
	}

	object_set_position_and_axes(projectile_index, point, NULL, NULL, (s_location const *)location, false);
	object_change_velocities_and_wake(projectile_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
	*(dword *)&projectile->flags |= 8;
	object_set_physics_at_rest(projectile_index, true);
	if (object_index != NONE)
	{
		object_link_to_parent_node(object_index, projectile_index, (short)(node_index));

		s_projectile_header *header = &((s_projectile_header *)g_object_headers->data)[object_index & 0xffff];

		if ((1 << header->object_info[3]) & 3)
		{
			s_projectile *parent = header->object;

			if (*(long *)((byte *)parent + 0x12c) != NONE && g_ai_shared_state->active)
				actor_on_projectile_attached(projectile_index, *(long *)((byte *)parent + 0x12c));
		}
	}

	real seconds = 0.0f;

	if (TEST_FIELD_BIT(projectile->flags.is_seat_grenade))
		seconds = *(real *)((byte *)definition + 0x150);
	else if (TEST_FIELD_BIT(definition->flag_bits.uses_attachment_timer))
		seconds = *(real *)((byte *)definition + 0xd8);

	real ticks = g_game_time_globals->ticks_per_second * seconds;

	if (ticks >= 1.0f)
		*(real *)((byte *)projectile + 0x15c) = 1.0f / ticks;
	simulation_event_send_projectile_attached(projectile_index, object_index, point, node_index, location);
}

real vector3f_normalize_get_length(vector3f *v);

/* Aims a falling projectile along an arc, high or low, at the given or the forced speed. minimum_speed
   receives the slowest speed that reaches the target at all. When the speed used is too slow for that, the
   result is false and the arc of the slowest speed is given instead. time_scale (0 to 1) lets the projectile
   fly more slowly than speed: it is the wanted flight time as a part of that of the slowest arc. Without
   gravity it aims in a straight line. All results but the direction are optional. The order and the repeated
   terms are there to match the original's code. */
// @retail 0xfa1a0
bool projectile_solve_ballistic_arc(real speed, real gravity_scale, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time_out, real *distance, real *vertical_speed, real *horizontal_speed)
{
	bool result = true;
	vector3f delta;

	delta.i = target->x - origin->x;
	delta.j = target->y - origin->y;

	real horizontal_squared = delta.j * delta.j + delta.i * delta.i;
	real horizontal = (real)sqrt(horizontal_squared);
	s_physics_globals *physics = g_physics_globals;
	delta.k = target->z - origin->z;

	bool has_gravity = !(0.0f > physics->gravity * gravity_scale) && physics->gravity * gravity_scale > 0.0f;

	if (has_gravity && (horizontal > 0.0001f || delta.k > 0.0001f))
	{
		real gravity = physics->gravity * gravity_scale;
		real a = gravity * gravity * 0.25f;
		real distance_squared = delta.k * delta.k + horizontal_squared;
		real discriminant_base = distance_squared * a * 4.0f;
		real root = -(real)sqrt(discriminant_base);
		real optimal_time = (real)sqrt(root * (-1.0f / (2.0f * a)));
		real b = gravity * delta.k;
		real minimum = b - root;
		real minimum_speed_value = 0.0f > minimum ? 0.0f : (real)sqrt(minimum);
		real chosen_speed;
		real time;
		bool found = false;

		if (minimum_speed)
			*minimum_speed = minimum_speed_value;

		if (forced_speed)
		{
			chosen_speed = *forced_speed;
		}
		else
		{
			chosen_speed = speed;
			if (time_scale)
			{
				real scale_value = *time_scale;

				if (scale_value > 0.0f)
				{
					real t = scale_value * optimal_time;

					if (0.001f > t)
						t = 0.001f;
					else if (t > optimal_time)
						t = optimal_time;

					real x = -(distance_squared / (t * t) + t * t * a);
					real needed = (real)sqrt(b - x);

					if (speed > needed)
						chosen_speed = needed;
				}
			}
		}

		if (chosen_speed >= minimum_speed_value)
		{
			real c = b - chosen_speed * chosen_speed;
			real discriminant = c * c - discriminant_base;

			if (0.0f > c && discriminant >= 0.0f)
			{
				real t2 = ((real)sqrt(discriminant) * (high_arc ? 1 : -1) - c) / (2.0f * a);

				if (t2 > 0.0f)
				{
					time = (real)sqrt(t2);
					found = true;
				}
			}
		}
		if (!found)
		{
			result = false;
			time = optimal_time;
			chosen_speed = minimum_speed_value;
		}

		vector3f velocity;

		vector3f_scale(&delta, 1.0f / time, &velocity);
		velocity.k += time * gravity * 0.5f;

		real horizontal_speed_value = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j);

		real vertical = velocity.k;
		real path_distance = time * chosen_speed;

		if (vector3f_normalize_get_length(&velocity) == 0.0f)
		{
			result = false;
			velocity = delta;
			if (vector3f_normalize_get_length(&velocity) == 0.0f)
				velocity = *g_real_math_up3d;
		}
		*direction = velocity;
		if (distance)
			*distance = path_distance;
		if (speed_out)
			*speed_out = chosen_speed;
		if (vertical_speed)
			*vertical_speed = vertical;
		if (horizontal_speed)
			*horizontal_speed = horizontal_speed_value;
		if (time_out)
			*time_out = time;
		return result;
	}
	return projectile_aim_straight(speed, origin, target, direction, distance, speed_out, time_out);
}

/* Aims a projectile of a definition at a target: along an arc if it falls and in a straight line otherwise,
   which linear reports. The speed is the launch speed unless one is given. unknown2 to unknown5 are the
   minimum_speed, time_scale, forced_speed and high_arc of projectile_solve_ballistic_arc. */
// @retail 0xfa6a0
bool projectile_solve_launch_trajectory(long definition_index, real const *speed_override, point3f const *origin, point3f const *target,
	real *unknown2, real const *unknown3, real const *unknown4, bool unknown5, vector3f *direction, real *speed_out,
	real *time, real *distance, bool *linear)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	real speed;
	bool result;

	if (!speed_override)
	{
		real scale = TEST_FIELD_BIT(definition->flag_bits.difficulty_scaled) ? projectile_difficulty_scale() : 1.0f;

		speed = definition->launch_speed * scale;
	}
	else
	{
		speed = *speed_override;
	}

	if (TEST_FIELD_BIT(definition->flag_bits.gravity) && definition->gravity_scale > 0.0f)
	{
		result = projectile_solve_ballistic_arc(speed, definition->gravity_scale, origin, target, unknown2, unknown3, unknown4,
			unknown5, direction, speed_out, time, distance, NULL, NULL);
		if (linear)
			*linear = false;
		return result;
	}
	result = projectile_aim_straight(speed, origin, target, direction, distance, speed_out, time);
	if (linear)
		*linear = true;
	return result;
}

/* What a line hit. The types: 1 the level, 2 the surface of water or fog, 3 a placed piece of geometry, 4 an
   object. t is the place of the hit along the line, from 0 to 1. */
struct s_collision_test_result
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x1c - 0x14];
	s_location location;
	short surface_type_index;
	byte unknown26[2];
	union
	{
		vector3f normal;
		struct
		{
			vector3f normal;
			real distance;
		} plane;
	};
	byte unknown38[0x3c - 0x38];
	long geometry_instance_index;
	long object_index;
	short hit_region_index;
	short node_index;
	byte unknown48[0x50 - 0x48];
	long hit_surface_index;
	byte unknown54[0x58 - 0x54];
	byte hit_surface_flags;
	byte breakable_bit_index;
	short surface_material_index;
};

bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
real vector3f_normalize_get_length(vector3f *v);
extern vector3f *g_real_math_left3d;

/* Tells whether a projectile's path to a point hits anything. For a projectile with a radius (+0xc8 of the
   definition) that a player fired, the lines at that distance on its left and right are tested too, with
   other flags. */
// @retail 0xfc030
bool projectile_path_has_collision(long projectile_index, point3f const *point, s_collision_test_result *collision)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	point3f const *origin = &projectile->position;
	bool hit;
	{
		long ignore_object_index = projectile->ignore_object_index;
		vector3f vector;

		vector3d_from_points3d(origin, point, &vector);
		hit = collision_trace_line(0x2480000f, origin, &vector, ignore_object_index, projectile_index, collision);
	}
	if (hit)
		return true;
	else
	{
		if (!(0.0001f > *(real *)((byte *)definition + 0xc8)) && projectile->firing_player_index != NONE)
		{
			vector3f side;
			vector3f delta;

			vector3d_from_points3d(origin, point, &delta);
			cross3f_staged(g_real_math_up3d, &delta, &side);
			if (vector3f_normalize_get_length(&side) == 0.0f)
				side = *g_real_math_left3d;

			point3f start;
			point3f end;
			point3f opposite_start;
			point3f opposite_end;

			point_offset_along_vector(&projectile->position, &side, *(real *)((byte *)definition + 0xc8), &start);
			point_offset_along_vector(point, &side, *(real *)((byte *)definition + 0xc8), &end);
			point_offset_along_vector(&projectile->position, &side, -*(real *)((byte *)definition + 0xc8), &opposite_start);
			point_offset_along_vector(point, &side, -*(real *)((byte *)definition + 0xc8), &opposite_end);
			{
				long ignore_object_index = projectile->ignore_object_index;
				vector3f vector;

				vector3d_from_points3d(&start, &end, &vector);
				if (collision_trace_line(0x4800008, &start, &vector, ignore_object_index, NONE, collision))
					return true;
			}
			{
				long ignore_object_index = projectile->ignore_object_index;
				vector3f vector;

				vector3d_from_points3d(&opposite_start, &opposite_end, &vector);
				if (collision_trace_line(0x4800008, &opposite_start, &vector, ignore_object_index, NONE, collision))
					return true;
			}
		}
		return false;
	}
}

void effect_markers_from_impact(point3f const *point, vector3f const *direction, s_effect_marker *markers,
	vector3f const *normal);
long sound_play_request(s_sound_request const *request, long tag_index);

/* Plays the effects and sounds of a projectile that detonates at a point on a material. effects_index is the
   projectile definition, index the material. */
// @retail 0xfcea0
void projectile_play_material_effects(long effects_index, point3f const *point, vector3f const *direction,
	s_effect_owner const *owner, short index, vector3f const *normal)
{
	byte *effects = g_tag_instances[effects_index & 0xffff].bytes;
	long sounds[3];
	long effect_indices[3];
	s_location location;
	long i;

	location_find_for_position(&location, point);
	projectile_get_material_effects(point, effects, 0xf, index, &effect_indices[0], &effect_indices[1], &effect_indices[2], &sounds[0], &sounds[1],
		&sounds[2]);
	for (i = 0; i < NUMBEROF(effect_indices); i++)
	{
		long effect_index = effect_indices[i];

		if (effect_index != NONE)
		{
			s_effect_marker markers[6];
			s_effect_parameters parameters;

			effect_markers_from_impact(point, direction, markers, normal);
			projectile_effect_parameters_initialize(&parameters);
			parameters.markers = markers;
			parameters.tag_index = effect_index;
			parameters.marker_count = 6;
			parameters.flags = 4;
			if (owner)
				parameters.owner = *owner;
			effect_new_from_parameters(&parameters);
		}
	}
	for (i = 0; i < NUMBEROF(sounds); i++)
	{
		long sound_index = sounds[i];

		if (sound_index != NONE)
		{
			s_sound_position position;
			s_sound_request request;

			position.position = *point;
			position.compressed_forward = vector3d_compress(direction);
			position.velocity = *g_real_math_zero_vector3d;
			position.location = location;
			request.location.distance_mode = 0;
			request.location.flags = 0;
			request.location.spatial = position;
			request.location.scale = 1.0f;
			request.location.audible = 1;
			request.location.requested_audible = 1;
			request.location.gain = 0;
			request.marker = NULL;
			request.source = NULL;
			request.variant = NULL;
			request.object_index = NONE;
			request.platform_playback = NONE;
			sound_play_request(&request, sound_index);
		}
	}
}

/* Plays the effects and sounds of a projectile that hit an object, attached to the object's node if attached
   is set. index is the material. With alternate, only the definition's own effect at +0xec is played, if it
   has one. */
// @retail 0xfd0e0
void projectile_play_impact_effects(long definition_index, real scale_a, real scale_b, vector3f const *direction,
	point3f const *point, vector3f const *normal, word index, bool attached, long object_index,
	long node_index, bool alternate)
{
	long sounds[3];
	long effect_indices[3];
	s_location location;
	long i;

	effect_indices[0] = NONE;
	effect_indices[1] = NONE;
	effect_indices[2] = NONE;
	sounds[0] = NONE;
	sounds[1] = NONE;
	sounds[2] = NONE;
	byte *definition = g_tag_instances[definition_index & 0xffff].bytes;
	location_find_for_position(&location, point);
	{
		s_effect_marker markers[6];
		s_effect_parameters parameters;

		effect_markers_from_impact(point, direction, markers, normal);
		projectile_impact_parameters_reset(&parameters);
		if (attached)
		{
			parameters.flags = 1;
			parameters.object_index = object_index;
			parameters.node_index = node_index;
		}
		parameters.scale_a = scale_a;
		parameters.markers = markers;
		parameters.scale_b = scale_b;
		parameters.marker_count = 6;
		projectile_get_material_effects(point, definition, 0xf, index, &effect_indices[0], &effect_indices[1], &effect_indices[2], &sounds[0], &sounds[1],
			&sounds[2]);
		if (alternate && *(long *)(definition + 0xec) != NONE)
		{
			parameters.flags |= 4;
			parameters.tag_index = *(long *)(definition + 0xec);
			effect_new_from_parameters(&parameters);
			return;
		}
		for (i = 0; i < NUMBEROF(effect_indices); i++)
		{
			if (effect_indices[i] != NONE)
			{
				parameters.tag_index = effect_indices[i];
				effect_new_from_parameters(&parameters);
			}
		}
		parameters.flags |= 4;
		if (*(long *)(definition + 0x144) != NONE)
		{
			parameters.tag_index = *(long *)(definition + 0x144);
			effect_new_from_parameters(&parameters);
		}
	}
	for (i = 0; i < NUMBEROF(sounds); i++)
	{
		long sound_index = sounds[i];

		if (sound_index != NONE)
		{
			s_sound_position position;
			s_sound_request request;

			position.position = *point;
			position.compressed_forward = vector3d_compress(direction);
			position.velocity = *g_real_math_zero_vector3d;
			position.location = location;
			request.location.distance_mode = 0;
			request.location.flags = 0;
			request.location.spatial = position;
			request.location.scale = 1.0f;
			request.location.audible = 1;
			request.location.requested_audible = 1;
			request.location.gain = 0;
			request.object_index = NONE;
			request.platform_playback = NONE;
			request.marker = NULL;
			request.source = NULL;
			request.variant = NULL;
			sound_play_request(&request, sound_index);
		}
	}
}

struct s_match_globals;
extern s_match_globals *g_loaded_level_section;

PRIVATE __forceinline real projectile_random_range(real lower, real upper)
{
	real random = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);

	return (upper - lower) * random + lower;
}

/* The outermost parent of an object, the object itself if it has none, or NONE for NONE. */
PRIVATE inline long projectile_object_root(long object_index)
{
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = *(long *)((byte *)PROJECTILE_GET(object_index) + 0x14);
	}
	return root;
}

/* Sets up a new projectile: no target, a lifetime drawn from the definition's range, its contrail, its launch
   velocity and spin, and whether it starts under water. data is the placement of the object, with the
   position at +0x1c, the player at +0x5c and the owner object at +0x60. A projectile that is fired by a biped
   with stable support takes over whether, and by which platform, the biped is carried. The local weapon_index
   is not a weapon but the object the biped stands on, and the test repeats biped_has_stable_support. Always
   returns true. */
// @retail 0xf8200
bool __stdcall projectile_initialize(long projectile_index, byte const *data, long unused)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(PROJECTILE_GET(projectile_index)->tag_index);
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	bit_vector_set((dword *)&projectile->flags, 1, true);
	projectile->target.object_index = NONE;
	projectile->target.node_index = NONE;
	projectile->action = 0;
	*(short *)((byte *)projectile + 0x132) = g_surface_material_none;
	*(vector3f *)((byte *)projectile + 0x134) = *g_real_math_up3d;
	*(long *)((byte *)projectile + 0x140) = projectile_object_root(*(long const *)(data + 0x60));
	*(real *)((byte *)projectile + 0x188) = 1.0f;
	*(short *)((byte *)projectile + 0x1a8) = NONE;
	*(short *)((byte *)projectile + 0x1aa) = 0;
	*(real *)((byte *)projectile + 0x16c) = projectile_get_speed_scale(projectile->tag_index, *(long const *)(data + 0x5c));

	if (*(real *)(((byte *)definition) + 0x184) == *(real *)(((byte *)definition) + 0x188))
	{
		*(real *)((byte *)projectile + 0x18c) = *(real *)(((byte *)definition) + 0x184);
	}
	else
	{
		*(real *)((byte *)projectile + 0x18c) =
			projectile_random_range(*(real *)(((byte *)definition) + 0x184), *(real *)(((byte *)definition) + 0x188));
	}

	real ticks;

	if (TEST_FIELD_BIT(definition->flag_bits.uses_attachment_timer))
		ticks = g_game_time_globals->ticks_per_second * *(real *)(((byte *)definition) + 0xd4);
	else if (*(real *)(((byte *)definition) + 0xd4) == *(real *)(((byte *)definition) + 0xd8))
		ticks = g_game_time_globals->ticks_per_second * *(real *)(((byte *)definition) + 0xd4);
	else
		ticks = projectile_random_range(*(real *)(((byte *)definition) + 0xd4), *(real *)(((byte *)definition) + 0xd8)) *
			g_game_time_globals->ticks_per_second;
	if (ticks >= 1.0f)
		*(real *)((byte *)projectile + 0x15c) = 1.0f / ticks;

	real arming_ticks = g_game_time_globals->ticks_per_second * *(real *)(((byte *)definition) + 0xcc);

	if (arming_ticks >= 1.0f)
		*(real *)((byte *)projectile + 0x164) = 1.0f / arming_ticks;

	projectile->attachment_index = NONE;
	for (short i = 0; i < definition->object.attachments.count; i++)
	{
		if (((s_tag_reference const *)((byte const *)definition->object.attachments.address + i * 0x18))->group_tag == 'cont')
		{
			projectile->attachment_index = i;
			break;
		}
	}

	real speed = *(real *)((byte *)projectile + 0x16c) * definition->launch_speed;
	vector3f *forward = (vector3f *)((byte *)projectile + 0x70);

	vector3f_add_scaled(&projectile->linear_velocity, forward, speed, &projectile->linear_velocity);
	*(real *)((byte *)projectile + 0x190) = *(real *)((byte *)projectile + 0x16c) * definition->launch_speed;
	bit_vector_set((dword *)&projectile->flags, 8, false);

	bool under_water = false;
	short cluster_index = *(short *)((byte *)projectile + 0x2c);

	if (cluster_index != NONE)
	{
		byte *bsp = (byte *)g_loaded_level_section;
		byte *cluster = *(byte **)(bsp + 0xa0) + cluster_index * 0xb0;

		if (cluster[0x70] != 0xff)
		{
			byte *plane = *(byte **)(bsp + 0x68) + (cluster[0x70] & 0x7f) * 0x18;
			point3f *center = (point3f *)((byte *)projectile + 0x30);

			if (*(short *)(plane + 2) != NONE &&
				(!(cluster[0x70] & 0x80) ||
				0.0f > plane_distance_to_point((plane3f const *)(plane + 4), center)))
			{
				under_water = true;
			}
		}
	}
	bit_vector_set((dword *)&projectile->object_flags, 3, under_water);

	projectile_update_spin(projectile_index);
	projectile_update_range_for_medium(projectile_index);
	bit_vector_set((dword *)&projectile->object_flags, 16, true);
	bit_vector_set((dword *)&projectile->object_flags, 17, true);
	*(point3f *)((byte *)projectile + 0x198) = *(point3f const *)(data + 0x1c);
	*(long *)((byte *)projectile + 0x1a4) = NONE;

	long owner_index = *(long const *)(data + 0x60);

	if (owner_index != NONE)
	{
		long root = projectile_object_root(owner_index);
		s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[root & 0xffff];

		if ((1 << header->type) & 1)
		{
			s_object_common_datum *unit = header->object;
			long weapon_index = *(long *)((byte *)unit + 0x3e8);

			if (weapon_index != NONE &&
				(TEST_FIELD_BIT(unit->was_carried_by_platform) || TEST_FIELD_BIT(unit->carried_by_platform) ||
					weapon_index == *(long *)((byte *)unit + 0x3e4)))
			{
				bit_vector_set((dword *)&projectile->flags, 15, true);
				word_flags_set((word *)((byte *)projectile + 0xc0), 2,
					TEST_FIELD_BIT(header->object->carried_by_platform));
				word_flags_set((word *)((byte *)projectile + 0xc0), 1,
					TEST_FIELD_BIT(header->object->was_carried_by_platform));
				((s_object_common_datum *)projectile)->platform_index = header->object->platform_index;
			}
		}
	}
	return true;
}

real curve_evaluate_periodic(short function_type, real input);
real game_time_get_seconds(void);
real magnitude3d(vector3f const *v);

struct s_projectile_aim_angles
{
	real yaw;
	real pitch;
};

static __forceinline void projectile_aim_direction_from_angles(vector3f *out, s_projectile_aim_angles const *angles)
{
#if GAME_BUILD
	double cosine_pitch = cos(angles->pitch); /* not rounded to a real, as in the original's arithmetic */
	out->i = (real)(cos(angles->yaw) * cosine_pitch);
	out->j = (real)(sin(angles->yaw) * cosine_pitch);
#else
	real cosine_pitch = (real)cos(angles->pitch);
	out->i = (real)cos(angles->yaw) * cosine_pitch;
	out->j = (real)sin(angles->yaw) * cosine_pitch;
#endif
	out->k = (real)sin(angles->pitch);
}

static inline real projectile_pin_real(real value, real minimum, real maximum)
{
	return value < minimum ? minimum : (value > maximum ? maximum : value);
}

/* Gets the point that a guided projectile steers for. It is the target's point, moved ahead by the target's
   velocity as far as the definition's lead (+0x198) says, for at most 2 seconds and 2 units. With spiral
   guidance the point circles around that, and otherwise it wanders by up to 0.8 units, less when the target
   is closer than 10 units and not at all within 2, unless the definition forbids it. */
// @retail 0xf87f0
void projectile_compute_guidance_point(long projectile_index, point3f *aim_point)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	s_projectile_target *target = &projectile->target;
	point3f *center = (point3f *)((byte *)projectile + 0x30);
	point3f aim_position;
	vector3f to_target;

	projectile_get_target_point(target, &aim_position);
	vector3d_from_points3d(center, &aim_position, &to_target);

	real distance = normalize3d(&to_target);

	if (*(real *)((byte *)definition + 0x198) > 0.0f)
	{
		real speed = magnitude3d(&projectile->linear_velocity);

		if (speed > 0.0001f)
		{
			vector3f target_velocity;

			object_root_read_velocities(target->object_index, &target_velocity, NULL);

			real target_speed = vector3f_normalize_get_length(&target_velocity);
			real time = distance / speed;
			time = projectile_pin_real(time, 0.0f, 2.0f);
			real lead = *(real *)((byte *)definition + 0x198) * target_speed;
			lead *= time;
			lead = projectile_pin_real(lead, 0.0f, 2.0f);

			point_offset_along_vector(&aim_position, &target_velocity, lead, &aim_position);
		}
	}

	if (TEST_FIELD_BIT(definition->flag_bits.uses_spiral_guidance) && distance > 0.0001f)
	{
		vector3f axis;

		cross3f_staged(g_real_math_up3d, &to_target, &axis);
		vector3f_normalize_get_length(&axis);

		real time = game_time_get_seconds();
		real angle = time * 6.5f;
		real amount = projectile_pin_real(distance * 0.05f, 0.0f, 2.0f);
		real sine = (real)sin(angle);
		real cosine = (real)cos(angle);

		vector3f_rotate_about_axis(&axis, &to_target, sine, cosine);
		point_offset_along_vector(&aim_position, &axis, amount, aim_point);
		return;
	}
	else if (!TEST_FIELD_BIT(definition->flag_bits.disables_guidance_wander))
	{
		vector3f offset;

		vector3d_from_points3d(&aim_position, center, &offset);

		real range = magnitude3d(&offset);
		real amount;

		if (range > 10.0f)
			amount = 0.8f;
		else if (range > 2.0f)
		{
			amount = (range - 2.0f) * 0.1f;
			amount = projectile_pin_real(amount, 0.0f, 0.8f);
		}
		else
			amount = 0.0f;

		long ticks = g_game_time_globals->game_time;
		real time_a = (real)((ticks + (projectile_index >> 16) * 3) & 0xffff) * g_game_time_globals->rate;
		real yaw = curve_evaluate_periodic(10, (real)((ticks + (projectile_index >> 16) * 7) & 0xffff) * g_game_time_globals->rate * (1.0f / 3.0f)) * 6.2831855f;
		s_projectile_aim_angles angles;
		angles.pitch = 3.1415927f - curve_evaluate_periodic(10, time_a * (1.0f / 3.0f)) * 1.5707964f;
		angles.yaw = yaw;
		vector3f wander;
		projectile_aim_direction_from_angles(&wander, &angles);
		point_offset_along_vector(&aim_position, &wander, amount, aim_point);
		return;
	}
	*aim_point = aim_position;
}

void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
bool __stdcall object_move_out_of_wall(long object_index, point3f const *point, long ignore_unit_index);
struct s_damage_owner;
void object_get_owner(long object_index, s_damage_owner *owner);
void __stdcall simulation_event_send_projectile_effect(long projectile_index, short *material_index, vector3f const *vector, dword flags);
void __stdcall ai_report_projectile_event(long object_index, void const *data, short a, short b, long c);
point3f *object_get_world_position(long object_index, point3f *result);
real random_draw_fraction(dword *seed);
void contrail_update(long contrail_index, bool detach, real dt);
void object_widgets_new(long object_index);
extern point3f *g_real_math_origin3d;

/* The damage event of damage.cpp and its owner, with the fields that are used here. */
struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

struct s_damage_event
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	long unknown14;
	long unknown18;
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	byte unknown58[0x78 - 0x58];
	real remaining_vitality;
	c_surface_material_index material_index; /* starts as NONE */
	short shot_identifier;
	void const *material_response;
	byte attack_category;
	byte unknown85[3];
};

void damage_event_initialize(s_damage_event *data, long definition_index);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);
long __stdcall damage_apply_in_radius(s_damage_event *data, long ignore_object_index);

/* the directions in which a detonation looks for a surface: only down */
vector3f const g_projectile_detonation_probe_table[1] = { { 0.0f, 0.0f, -1.0f } };

/* Detonates a projectile, once: its sound, the last points of its contrail, the damage to what it is attached
   to and around it, and its effects. When more projectiles that combine are stuck to a living biped than the
   definition's limit (+0xe6), as many as the limit go off as one, with stronger damage and effects of their
   own (the local attached), and the others get random timers. This does not happen on a player in a campaign.
   A detonation in the air is an airburst, one with a surface within the definition's distance below it
   (+0x134) is not and also plays the effects of the surface's material. A network client (mode 4) does no
   damage. contrail_time is the part of the tick that was left when the projectile stopped. */
// @retail 0xfc330
void __stdcall projectile_trigger_explosion(long projectile_index, bool detach_contrail, real contrail_time)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (TEST_FIELD_BIT(projectile->flags.has_detonated))
		return;

	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	byte *definition_bytes = (byte *)definition;
	bool attached = false;
	long attached_parent = NONE;
	bool airburst = true;
	real damage_scale = *(real *)((byte *)projectile + 0x188);

	bit_vector_set((dword *)&projectile->flags, 12, true);
	if (TEST_FIELD_BIT(definition->flag_bits.combines_attached_projectiles) && !(TEST_FIELD_BIT(projectile->flags.was_combined)) &&
		*(long *)((byte *)projectile + 0x14) != NONE)
	{
		byte *parent = (byte *)PROJECTILE_GET(*(long *)((byte *)projectile + 0x14));
		long stuck_count = 0;

		if (!(TEST_FIELD_BIT(((s_object_flags_10a const *)parent)->has_died)))
		{
			for (long child_index = *(long *)(parent + 0x10); child_index != NONE; )
			{
				s_projectile *child = PROJECTILE_GET(child_index);

				if (child->tag_index == projectile->tag_index && !(TEST_FIELD_BIT(child->flags.was_combined)))
					stuck_count++;
				child_index = *(long *)((byte *)child + 0xc);
			}
		}

		if (*(parent + 0xaa) == 0 && *(short *)(definition_bytes + 0xe6) && (short)stuck_count > *(short *)(definition_bytes + 0xe6) &&
			!(*(long *)(parent + 0x13c) != NONE && g_current_game_options->state == 1))
		{
			/* The center is the mean position of the projectiles that go off together. The sum and the scale
			   are written this way to match the original's code. */
			real inverse = 1.0f;
			point3f center = *g_real_math_origin3d;

			for (long child_index = *(long *)(parent + 0x10); child_index != NONE; )
			{
				s_projectile *child = PROJECTILE_GET(child_index);

				if (child->tag_index == projectile->tag_index && !(TEST_FIELD_BIT(child->flags.was_combined)))
				{
					if ((short)stuck_count <= *(short *)(definition_bytes + 0xe6))
					{
						point3f child_position;

						bit_vector_set((dword *)&child->flags, 6, true);
						bit_vector_set((dword *)&child->flags, 12, true);
						child->lifetime_fraction = 0.0f;
						child->arming_fraction = 0.0f;
						object_get_world_position(child_index, &child_position);
						center.x += child_position.x;
						center.y += child_position.y;
						center.z = center.z + child_position.z;
					}
					else
					{
						dword *seed = &g_random_seeds->deterministic_seed;

						child->lifetime_fraction = random_draw_fraction(seed) * child->lifetime_fraction;
						child->arming_fraction = random_draw_fraction(seed) * child->arming_fraction;
					}
					stuck_count--;
				}
				child_index = *(long *)((byte *)child + 0xc);
			}

			inverse /= (real)*(short *)(definition_bytes + 0xe6);

			center.x *= inverse;
			center.y *= inverse;
			center.z *= inverse;
			attached_parent = *(long *)((byte *)projectile + 0x14);
			object_detach_from_parent(projectile_index);
			{
				point3f prior_position = *(point3f *)((byte *)projectile + 0x64);
				object_set_position_and_axes(projectile_index, &center, NULL, NULL, NULL, false);
				object_move_out_of_wall(projectile_index, &prior_position, *(long *)((byte *)projectile + 0x14));
			}
			attached = true;
		}
	}

	point3f position;
	vector3f forward;
	vector3f up;

	object_get_world_position(projectile_index, &position);
	object_get_facing_in_world(projectile_index, &forward, &up);
	if (*(long *)(definition_bytes + 0x124) != NONE)
	{
		s_sound_position sound_position;

		sound_position.position = position;
		sound_position.compressed_forward = vector3d_compress(&forward);
		sound_position.velocity = *g_real_math_zero_vector3d;
		sound_position.location = *(s_location *)((byte *)projectile + 0x28);
		sound_play_at_position(&sound_position, 1.0f, *(long *)(definition_bytes + 0x124));
	}
	if (detach_contrail)
	{
		long contrail_index = projectile_get_contrail(projectile_index);

		if (contrail_index != NONE)
			contrail_update(contrail_index, false, g_game_time_globals->rate - contrail_time);
	}

	if (g_current_game_options->mode != 4)
	{
		long damage_index;

		if (TEST_FIELD_BIT(projectile->flags.is_seat_grenade))
			damage_index = *(long *)(definition_bytes + 0x160);
		else if (attached)
			damage_index = *(long *)(definition_bytes + 0x130);
		else
			damage_index = *(long *)(definition_bytes + 0x10c);

		long object_index = attached ? attached_parent : *(long *)((byte *)projectile + 0x14);

		if (object_index != NONE && damage_index != NONE)
		{
			s_damage_event data;

			damage_event_initialize(&data, damage_index);
			data.attack_category = (*(definition_bytes + 0x128) & 0x3f) | 0x80;
			data.scale = damage_scale;
			data.flags |= 0x1008;
			object_get_facing_in_world(projectile_index, &data.direction, NULL);
			object_get_world_position(projectile_index, &data.position);
			data.origin = data.position;
			data.shot_identifier = *(short *)((byte *)projectile + 0x1a8);
			object_get_owner(projectile_index, &data.owner);
			damage_apply_to_object(&data, object_index, NONE, NONE, NONE, NULL);
		}
	}

	c_surface_material_index material_index(*(short *)((byte *)projectile + 0x132));
	real probe_length = *(real *)(definition_bytes + 0x134);
	dword effect_flags = 0;

	if (probe_length == 0.0f || *(long *)((byte *)projectile + 0x14) != NONE || (projectile->motion_state_flags & 1))
	{
		airburst = false;
	}
	else
	{
		material_index = c_surface_material_index(g_surface_material_none);
		for (dword i = 0; i < 1; i++)
		{
			s_collision_test_result collision;
			vector3f vector;
			vector3f const *probe = &g_projectile_detonation_probe_table[i];

			vector.i = probe->i * probe_length;
			vector.j = probe->j * probe_length;
			collision.surface_type_index = NONE;
			vector.k = probe->k * probe_length;
			if (collision_trace_line(0x2480000f, &position, &vector, projectile_index, NONE, &collision))
			{
				material_index = c_surface_material_index(collision.surface_type_index);
				airburst = false;
				break;
			}
		}
	}

	long effect_index;

	if (attached)
		effect_index = *(long *)(definition_bytes + 0x114);
	else if (airburst)
		effect_index = *(long *)(definition_bytes + 0xf4);
	else
		effect_index = *(long *)(definition_bytes + 0xfc);

	s_projectile *current = PROJECTILE_GET(projectile_index);
	s_effect_owner owner;

	owner.object_index = *(long *)((byte *)current + 0xc8);
	owner.player_index = *(long *)((byte *)current + 0xc4);
	owner.team = *(short *)((byte *)current + 0xc2);
	if (!(material_index == c_surface_material_index(NONE)) && !(TEST_FIELD_BIT(projectile->flags.has_played_material_effects)))
	{
		bit_vector_set((dword *)&projectile->flags, 9, true);
		effect_flags = 4;
		projectile_play_material_effects(projectile->tag_index, &position, &forward, &owner, material_index.m_index,
			(vector3f const *)((byte *)projectile + 0x134));
	}
	if (effect_index != NONE)
	{
		if (attached)
			effect_flags |= 2;
		else
			effect_flags |= 1;
		projectile_spawn_detonation_effect(projectile->tag_index, &position, &forward, &owner, attached, airburst);
	}
	if (*(long *)(definition_bytes + 0x124) != NONE)
		effect_flags |= 8;
	switch (g_current_game_options->mode)
	{
	case 2:
	case 4:
		break;
	default:
		if (effect_flags)
			simulation_event_send_projectile_effect(projectile_index, &material_index.m_index, (vector3f const *)((byte *)projectile + 0x134), effect_flags);
		break;
	}

	if (g_current_game_options->mode != 4)
	{
		long area_index;

		if (attached)
			area_index = *(long *)(definition_bytes + 0x11c);
		else if (TEST_FIELD_BIT(projectile->flags.is_seat_grenade))
			area_index = *(long *)(definition_bytes + 0x158);
		else
			area_index = *(long *)(definition_bytes + 0x104);

		if (area_index != NONE)
		{
			s_damage_event data;
			damage_event_initialize(&data, area_index);
			data.attack_category = *(definition_bytes + 0x128) & 0x3f;

			s_projectile *object = PROJECTILE_GET(projectile_index);

			data.owner.object_index = *(long *)((byte *)object + 0xc8);
			data.owner.player_index = *(long *)((byte *)object + 0xc4);
			data.owner.team = *(short *)((byte *)object + 0xc2);
			data.scale = damage_scale;
			object_get_root_location(projectile_index, &data.location);
			data.origin = position;
			data.position = position;
			data.direction = forward;
			data.shot_identifier = *(short *)((byte *)projectile + 0x1a8);
			damage_apply_in_radius(&data, NONE);
		}
	}
	object_widgets_new(projectile_index);
	ai_report_projectile_event(projectile_index, &position, 3, *(word *)(definition_bytes + 0xe4), 1);
}

void contrail_delete_points(long contrail_index);
extern s_record_pool *g_contrails;
s_object *object_try_get(long object_index, dword type_mask);
real game_get_campaign_modifier(short row);
real magnitude3d(vector3f const *v);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);
bool sound_play_projectile_flyby(long local_player_index, long unit_index, long tag_index, s_location const *location,
	point3f const *origin, vector3f const *direction);
void __stdcall ai_on_projectile_impact(long object_index, long unknown);
void object_store_velocities(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool unknown);
void havok_object_set_velocity(long object_index, void *a, void *b, bool c);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);
bool simulation_object_is_client_copy(long object_index);
bool object_root_is_in_clusters(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long a, long b, long c, bool d);
void object_refresh_cluster_record(long object_index);
void __stdcall object_request_deletion(long object_index);
void projectile_resolve_collision(vector3f *velocity, long projectile_index, s_collision_test_result const *collision,
	point3f *end_point, vector3f *displacement, long collision_count);

/* Whether a projectile may detonate: it has no arming time, or that time has passed. */
PRIVATE inline bool projectile_armed(s_projectile const *projectile)
{
	return projectile->arming_step == 0.0f || !(1.0f > projectile->arming_fraction);
}

/* Whether an object is a network client's copy of an object of the host. */
PRIVATE inline bool projectile_object_predicted(long object_index)
{
	bool result = false;

	if (g_current_game_options->mode == 4)
		result = PROJECTILE_GET(object_index)->simulation_index != NONE;
	return result;
}

/* Moves a projectile through a tick. Its timers advance, guidance turns it toward its target, and its speed
   curve and gravity change its velocity. Then it flies along a line until it hits something, and goes on with
   the rest of the tick; at the tenth hit it detonates. At the end it is oriented, and detonated or deleted if
   that was asked for, though not detonated before it is armed. A projectile that ends on a network client is
   only hidden (object flag bit 0), because the host deletes it. One that is no tracer loses its contrail
   here. */
// @retail 0xf8eb0
void projectile_advance_flight(long projectile_index, vector3f *displacement)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(PROJECTILE_GET(projectile_index)->tag_index);
	real remaining = g_game_time_globals->rate;
	bool sound_started = false;
	short collision_count = 0;

	if (!bit_vector_test((dword const *)&projectile->flags, 1))
	{
		long contrail_index = projectile_get_contrail(projectile_index);

		if (contrail_index != NONE)
		{
			contrail_delete_points(contrail_index);
			record_pool_release(g_contrails, contrail_index);
		}
		projectile_set_contrail(projectile_index, NONE);
		projectile->attachment_index = NONE;
	}

	{
		s_collision_test_result collision;
		bool fading;

		projectile->arming_fraction += projectile->arming_step;
		projectile->age_ticks = projectile->age_ticks + 1;
		switch (definition->timer_start_condition)
		{
		case 1:
			fading = bit_vector_test((dword const *)&projectile->flags, 2);
			break;
		case 2:
			fading = bit_vector_test((dword const *)&projectile->flags, 4);
			break;
		case 3:
			fading = bit_vector_test((dword const *)&projectile->flags, 11);
			break;
		default:
			fading = true;
			break;
		}
		if (bit_vector_test((dword const *)&projectile->flags, 5) ||
			bit_vector_test((dword const *)&projectile->flags, 3) || fading)
		{
			if (!bit_vector_test((dword const *)&projectile->flags, 5))
				bit_vector_set((dword *)&projectile->flags, 5, true);

			real fade_step = projectile->lifetime_step;

			projectile->lifetime_fraction += fade_step;
			if (projectile->lifetime_fraction >= 1.0f)
				projectile_request_end_action(projectile_index, 1);
		}

		while (remaining > 0.0f &&
			(projectile->action == 0 ||
				(projectile->action == 1 && projectile->arming_step != 0.0f && projectile->arming_fraction < 1.0f)) &&
			!bit_vector_test((dword const *)&projectile->flags, 3) && !field_bit_test(projectile->motion_state_flags, 0) &&
			!bit_vector_test((dword const *)&projectile->flags, 14) && projectile->parent_object_index == NONE)
		{
			real step_start = remaining;
			collision.surface_type_index = NONE;
			bool moved = false;
			real speed = magnitude3d(&projectile->linear_velocity);
			real average_speed = speed;
			vector3f velocity = projectile->linear_velocity;
			vector3f average_velocity = projectile->linear_velocity;

			if (projectile->target.object_index != NONE && object_try_get(projectile->target.object_index, NONE) &&
				projectile->guidance_angular_speed > 0.0f)
			{
				real rate = projectile->guidance_angular_speed;
				s_projectile_target const *aim_target = &projectile->target;

				if (TEST_FIELD_BIT((1 << PROJECTILE_GET(aim_target->object_index)->object_type) & 3) &&
					*(long *)((byte *)PROJECTILE_GET(aim_target->object_index) + 0x13c) != NONE)
				{
					rate *= game_get_campaign_modifier(19);
				}

				point3f aim_point;
				vector3f to_aim;
				vector3f axis;

				projectile_compute_guidance_point(projectile_index, &aim_point);
				vector3d_from_points3d(&projectile->position, &aim_point, &to_aim);
				cross3f_staged(&projectile->linear_velocity, &to_aim, &axis);
				if ((bit_vector_test((dword const *)&definition->flag_bits, 8) ||
					dot3f(&to_aim, &projectile->linear_velocity) > 0.0f) &&
					vector3f_normalize_get_length(&axis) > 0.0f)
				{
					real angle = rate * remaining;

					vector3d_rotate_about_axis(&velocity, &axis, (real)sin(angle), (real)cos(angle));
					if (bit_vector_test((dword const *)&definition->flag_bits, 6))
					{
						vector3f guided_forward = to_aim;
						vector3f guided_up = projectile->up;
						vector3f side;

						vector3f_normalize_get_length(&guided_forward);
						cross3f(&guided_forward, &guided_up, &side);
						cross3f_staged(&side, &guided_forward, &guided_up);
						vector3f_normalize_get_length(&guided_up);
						object_set_position_and_axes(projectile_index, NULL, &guided_forward, &guided_up, NULL, false);
					}
				}
			}

			if (!bit_vector_test((dword const *)&projectile->flags, 8))
			{
				if (definition->launch_speed != 0.0f && definition->terminal_speed != 0.0f)
				{
					vector3f forward = projectile->forward;
					real interpolation = PIN((projectile->curve_distance - definition->acceleration_start_distance * projectile->speed_scale) *
						definition->inverse_acceleration_distance, 0.0f, 1.0f);
					real new_speed = ((definition->terminal_speed - definition->launch_speed) * interpolation +
						definition->launch_speed) * projectile->speed_scale;
					real change = new_speed - projectile->curve_speed;

					projectile->curve_speed = new_speed;
					projectile->curve_distance += new_speed * remaining;
					vector3f_add_scaled(&velocity, &forward, change, &velocity);
					average_velocity.i = (projectile->linear_velocity.i + velocity.i) * 0.5f;
					average_velocity.j = (projectile->linear_velocity.j + velocity.j) * 0.5f;
					average_velocity.k = (projectile->linear_velocity.k + velocity.k) * 0.5f;

					real new_magnitude = magnitude3d(&velocity);

					average_speed = (new_magnitude + speed) * 0.5f;
					if (definition->maximum_range == 0.0f && definition->maximum_fuse_time == 0.0f &&
						projectile->distance_traveled >= projectile->speed)
					{
						projectile_request_end_action(projectile_index, 2);
					}
				}
				else
				{
					velocity = projectile->linear_velocity;
					average_velocity = projectile->linear_velocity;
				}
			}

			real gravity = bit_vector_test((dword const *)&projectile->object_flags, 3) ?
				definition->underwater_gravity_scale * physics_gravity_get() : definition->gravity_scale * physics_gravity_get();
			real drop = gravity * remaining;

			velocity.k -= drop;
			average_velocity.k -= drop * 0.5f;

			real fraction;
			real step_distance;

			if (definition->maximum_range != 0.0f &&
				projectile->distance_traveled + (step_distance = average_speed * remaining) > definition->maximum_range)
			{
				if (average_speed != 0.0f)
					fraction = (definition->maximum_range - projectile->distance_traveled) / step_distance;
				else
					fraction = 0.0f;
				projectile_request_end_action(projectile_index, 1);
			}
			else
			{
				fraction = 1.0f;
			}

			point3f end_point;

			end_point.x = average_velocity.i * (fraction * remaining) + projectile->position.x;
			end_point.y = average_velocity.j * (fraction * remaining) + projectile->position.y;
			end_point.z = average_velocity.k * (fraction * remaining) + projectile->position.z;

			bool hit = false;

			if (collision_count != 10)
			{
				if (projectile->action != 2)
				{
					moved = true;
					hit = projectile_path_has_collision(projectile_index, &end_point, &collision);
					if (hit)
					{
						vector3f change;

						remaining = (1.0f - collision.t) * remaining;
						vector3d_from_points3d((point3f const *)&projectile->linear_velocity, (point3f const *)&velocity,
							&change);
						vector3f_add_scaled(&projectile->linear_velocity, &change, collision.t, &velocity);
						bit_vector_set((dword *)&projectile->flags, 11, true);
						if (collision.normal.k > 0.3f)
							bit_vector_set((dword *)&projectile->flags, 2, true);
						ai_on_projectile_impact(projectile_index, collision.object_index);
						projectile->ignore_object_index = NONE;
						collision_count += 1;
						projectile_resolve_collision(&velocity, projectile_index, &collision, &end_point, displacement, collision_count);
						ai_report_projectile_event(projectile_index, &collision.point, 2, definition->impact_noise, 1);
					}
				}
			}
			else
			{
				projectile_request_end_action(projectile_index, 1);
			}
			if (!hit)
				remaining = 0.0f;

			if (!bit_vector_test((dword const *)&projectile->flags, 3) && moved)
			{
				vector3f movement;
				vector3f forward = projectile->forward;
				vector3f up = projectile->up;

				vector3d_from_points3d(&projectile->position, &end_point, &movement);

				vector3f const *moved_by = &movement;

				projectile->distance_traveled += magnitude3d(moved_by);
				if (!sound_started && definition->flyby_sound_index != NONE)
				{
					for (long i = 0; i < 4; i++)
					{
						if (sound_play_projectile_flyby(i, projectile->firing_player_index, definition->flyby_sound_index, &collision.location,
							&projectile->position, &movement))
						{
							sound_started = true;
						}
					}
				}

				if (bit_vector_test((dword const *)&definition->flag_bits, 0) &&
					(velocity.i != 0.0f || velocity.j != 0.0f || velocity.k != 0.0f))
				{
					forward = velocity;

					real length = vector3f_normalize_get_length(&forward);

					if (length > 0.0f)
					{
						vector3f side;

						cross3f_staged(&up, &forward, &side);
						cross3f_staged(&forward, &side, &up);

						real up_length = vector3f_normalize_get_length(&up);

						if (up_length == 0.0f)
							vector3f_normalize_get_length(vector3f_get_any_perpendicular(&forward, &up));
					}
					else
					{
						forward = projectile->forward;
					}
					vector3f_rotate_about_axis(&up, &forward, projectile->rotation_sine, projectile->rotation_cosine);
				}
				else if (TEST_FIELD_BIT(projectile->flags.rotating))
				{
					vector3d_rotate_about_axis(&forward, &projectile->rotation_axis, projectile->rotation_sine,
						projectile->rotation_cosine);
					vector3f_rotate_about_axis(&up, &projectile->rotation_axis, projectile->rotation_sine,
						projectile->rotation_cosine);
				}

				object_set_position_and_axes(projectile_index, &end_point, &forward, &up, &collision.location, false);
				object_store_velocities(projectile_index, &velocity, NULL, false);
				havok_object_set_velocity(projectile_index, &velocity, NULL, 1);
				if (length_sq3f(&velocity) > 0.0001f)
				{
					object_set_physics_at_rest(projectile_index, false);
					object_wake_with_parents(projectile_index);
					object_request_late_update(projectile_index);
				}
				if (remaining > 0.0f && collision_count != 0)
				{
					long contrail_index = projectile_get_contrail(projectile_index);

					if (contrail_index != NONE)
					{
						real elapsed = step_start - remaining;

						contrail_update(contrail_index, false, elapsed);
					}
				}
			}
		}
	}

	switch (projectile->action)
	{
	case 1:
		if (!projectile_armed(projectile))
			break;
		if (simulation_object_is_client_copy(projectile_index))
		{
			projectile_request_end_action(projectile_index, 2);
		}
		else
		{
			bool untouched = collision_count == 0;

			projectile_trigger_explosion(projectile_index, untouched, remaining);
		}
		// fall through
	case 2:
		if (simulation_object_is_client_copy(projectile_index))
		{
			s_projectile *current = PROJECTILE_GET(projectile_index);

			if (!bit_vector_test((dword const *)&current->object_flags, 0))
			{
				if (object_root_is_in_clusters(projectile_index))
					object_relink_attached_lights(projectile_index, 1, 0, 0, false);
				bit_vector_set((dword *)&current->object_flags, 0, true);
				object_refresh_cluster_record(projectile_index);
			}
		}
		else
		{
			object_request_deletion(projectile_index);
		}
		break;
	}
}

real vector3f_angle_between(vector3f const *a, vector3f const *b);
real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);
void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);
struct s_globals_element;
s_globals_element *global_material_get_by_index(c_surface_material_index index);
void breakable_surface_try_shatter(long unknown3c, long unknown59, s_damage_event *data, long unknown50);
void simulation_event_send_projectile_impact(long projectile_index, vector3f const *direction, s_collision_test_result const *collision,
	bool unknown, real scale_a, real scale_b);

#define COLLIDED_OBJECT_TYPE(index) (((s_projectile_header *)g_object_headers->data)[(index) & 0xffff].object_type)

/* Does the same as sound_play_at_position; it exists to match the original's code in
   projectile_resolve_collision. */
PRIVATE inline long projectile_sound_start(s_sound_position const *position, real scale, long tag_index)
{
	s_sound_request request;

	request.location.distance_mode = 0;
	request.location.flags = 0;
	request.location.spatial = *position;
	request.location.scale = scale;
	request.location.audible = 1;
	request.location.requested_audible = 1;
	request.location.gain = 0;
	request.object_index = NONE;
	request.platform_playback = NONE;
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	return sound_play_request(&request, tag_index);
}

/* Handles a projectile's hit: damages the object it hit, picks the response of the material (see
   s_projectile_material_response) and changes the velocity and the end of the path to match, plays the
   effects and sounds, and asks for the projectile's end if it detonates or vanishes. A projectile that passes
   through the surface of water changes between air and water, one that passes through an object goes on
   without hitting it again, and on anything else it bursts, or sticks if it has a timer. One that is slower
   than 0.3 on a floor comes to rest. A network client (mode 4) shows a hit on a shield but does no damage,
   and leaves it to the host to show the effects of projectiles that detonate or stick. */
// @retail 0xfaa60
void projectile_resolve_collision(vector3f *velocity, long projectile_index, s_collision_test_result const *collision,
	point3f *end_point, vector3f *displacement, long collision_count)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	c_surface_material_index material_index(collision->surface_type_index);
	vector3f direction = *velocity;
	real first_effect_scale = 1.0f;
	real second_effect_scale = 0.0f;
	real speed = normalize3d(&direction);
	long sounds[3];
	long effect_indices[3];
	real damage_scale;

	effect_indices[0] = NONE;
	effect_indices[1] = NONE;
	effect_indices[2] = NONE;
	sounds[0] = NONE;
	sounds[1] = NONE;
	sounds[2] = NONE;
	if (speed == 0.0f)
		direction = *g_real_math_up3d;

	if (field_bit_test(definition->projectile.flags, 4))
	{
		vector3f offset;

		vector3d_from_points3d(&projectile->object.position, &collision->point, &offset);
		damage_scale = 1.0f - ((real)sqrt(basis_dot_xzy(&offset, &offset)) + projectile->projectile.distance_traveled) / projectile->projectile.speed;
		damage_scale = PIN(projectile->projectile.damage_scale * damage_scale, 0.0f, 1.0f);
	}
	else
		damage_scale = projectile->projectile.damage_scale;

	long mode = g_current_game_options->mode;

	if (mode >= 4 && mode <= 5 && collision_count == 1 && collision->type == 4 &&
		field_bit_test(definition->projectile.flags, 5) && !field_bit_test(projectile->projectile.flags, 13) &&
		collision->object_index != NONE && PROJECTILE_GET(collision->object_index)->simulation_index != NONE)
	{
		projectile->projectile.stuck_to.object_index = collision->object_index;
		projectile->projectile.stuck_to.node_index = collision->node_index;
		bit_vector_set(&projectile->projectile.flags, 13, true);
	}

	if (collision->type == 4 && definition->projectile.damage_effect_index != NONE)
	{
		if (g_current_game_options->mode == 4)
		{
			if (collision->object_index != NONE)
			{
				long object_index = collision->object_index;
				s_projectile *object = PROJECTILE_GET(object_index);

				if (object->object.shield_vitality > 0.0f && !field_bit_test(object->object.vitality_state_flags, 2) && projectile->object.owner_object_index != object_index)
				{
					byte *object_definition = g_tag_instances[object->tag_index & 0xffff].bytes;
					long model_index = *(long *)(object_definition + 0x38);

					if (model_index != NONE)
					{
						byte *model = g_tag_instances[model_index & 0xffff].bytes;
						long material_count = *(long *)(model + 0x60);

						if (material_count > 0)
						{
							byte *materials = *(byte **)(model + 0x64);

							material_index.m_index = *(short *)(materials + 0xcc);
							second_effect_scale = object->object.shield_vitality;
						}
					}
				}
			}
		}
		else
		{
			s_damage_event damage;

			damage_event_initialize(&damage, definition->projectile.damage_effect_index);
			bit_vector_set(&damage.flags, 3, true);
			damage.attack_category = definition->projectile.damage_reporting_type & 0x3f;
			damage.scale = damage_scale;
			damage.shot_identifier = projectile->projectile.shot_id;
			object_get_owner(projectile_index, &damage.owner);
			damage.origin = collision->point;
			damage.position = collision->point;
			damage.direction = *velocity;
			vector3f_normalize_get_length(&damage.direction);
			damage_apply_to_object(&damage, collision->object_index, collision->node_index, collision->hit_region_index, collision->surface_material_index,
				&collision->plane.normal);
			if (global_material_get_by_index(damage.material_index))
				material_index = damage.material_index;
			second_effect_scale = damage.remaining_vitality;
		}
	}

	projectile->projectile.material_index = material_index.m_index;
	projectile->projectile.surface_normal = collision->plane.normal;

	s_projectile_material_response *response = projectile_get_material_response(definition, material_index);
	real cosine = 0.0f - dot3f(velocity, &collision->plane.normal);

	if (response->effects.velocity_noise > 0.0f)
		cosine -= random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, 0.0f, response->effects.velocity_noise);

	real angle = vector3f_angle_between(&direction, &collision->plane.normal) - 1.5707964f;

	if (response->effects.angular_noise > 0.0f)
		angle += random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, -response->effects.angular_noise, response->effects.angular_noise);

	bool potential = response->potential.chance_fraction > 0.0f;

	if (response->potential.angle.upper != 0.0f)
		potential = potential && angle >= response->potential.angle.lower && angle <= response->potential.angle.upper;
	if (response->potential.velocity.upper != 0.0f)
		potential = potential && speed >= response->potential.velocity.lower && speed <= response->potential.velocity.upper;
	if (response->potential.flags & 2)
		potential = potential && !(collision->type == 4 && TEST_FIELD_BIT((1 << COLLIDED_OBJECT_TYPE(collision->object_index)) & 3));
	if (response->potential.flags & 1)
		potential = potential && collision->type == 4 && TEST_FIELD_BIT((1 << COLLIDED_OBJECT_TYPE(collision->object_index)) & 3);
	if (response->potential.chance_fraction < 1.0f)
		potential = potential && random_draw_fraction(&g_random_seeds->deterministic_seed) < response->potential.chance_fraction;

	short response_type = potential ? response->potential.response : response->response;

	long effect_slot;

	switch (response_type)
	{
	case 0:
		bit_vector_set(&projectile->projectile.flags, 9, true);
		effect_slot = 0xf;
		break;
	case 1:
		effect_slot = 0x10;
		break;
	case 2:
		effect_slot = 0x11;
		break;
	case 3:
		effect_slot = 0x12;
		break;
	case 4:
		effect_slot = 0x13;
		break;
	case 5:
	case 6:
		effect_slot = 0x14;
		break;
	default:
		effect_slot = NONE;
		break;
	}
	if (effect_slot != NONE)
		projectile_select_collision_effects(projectile_index, &effect_indices[0], &effect_indices[1], &effect_indices[2], &collision->point,
			(byte const *)definition, effect_slot, material_index, &sounds[0], &sounds[1], &sounds[2]);

	if (g_current_game_options->mode != 4 && (collision->type == 1 || collision->type == 3) && field_bit_test(collision->hit_surface_flags, 3))
	{
		s_damage_event damage;

		damage_event_initialize(&damage, definition->projectile.damage_effect_index);
		bit_vector_set(&damage.flags, 3, true);
		damage.origin = collision->point;
		damage.position = collision->point;
		damage.direction = *velocity;
		vector3f_normalize_get_length(&damage.direction);
		damage.attack_category = definition->projectile.damage_reporting_type & 0x3f;
		damage.material_index = *(c_surface_material_index const *)&collision->surface_type_index;
		s_projectile_material_response *damage_response = projectile_get_material_response(definition, *(c_surface_material_index const *)&collision->surface_type_index);

		damage.material_response = damage_response;
		damage.location = collision->location;
		damage.scale = damage_scale;
		damage.shot_identifier = projectile->projectile.shot_id;
		breakable_surface_try_shatter(collision->geometry_instance_index, collision->breakable_bit_index, &damage, collision->hit_surface_index);
	}

	*end_point = collision->point;

	if (response_type == 2)
	{
		if (collision->type == 2)
		{
			if (!bit_vector_test(&projectile->object.flags, 3))
				bit_vector_set(&projectile->object.flags, 3, true);
			else
				bit_vector_set(&projectile->object.flags, 3, false);
			projectile_update_range_for_medium(projectile_index);
			end_point->x -= collision->plane.normal.i * 0.001f;
			end_point->y -= collision->plane.normal.j * 0.001f;
			end_point->z -= collision->plane.normal.k * 0.001f;
		}
		else if (collision->type == 4)
		{
			vector3f_scale(velocity, 1.0f - response->penetration.initial_friction, velocity);
			projectile->projectile.ignore_object_index = collision->object_index;
		}
		else
		{
			if (definition->projectile.maximum_fuse_time != 0.0f)
			{
				bit_vector_set(&projectile->projectile.flags, 2, true);
				bit_vector_set(&projectile->projectile.flags, 11, true);
				bit_vector_set(&projectile->projectile.flags, 4, true);
				response_type = 3;
			}
			else
				response_type = 0;
		}
	}
	if (response_type == 5)
		projectile->projectile.damage_scale = 0.0f;
	if (response_type == 4 || response_type == 5)
	{
		vector3f perpendicular;
		vector3f parallel;
		vector3f reflected;

		vector3f_split_by_normal(displacement, &collision->plane.normal, &parallel, &perpendicular);
		real parallel_scale = 1.0f - response->reflection.parallel_friction;
		real perpendicular_scale = 1.0f - response->reflection.perpendicular_friction;
		reflected.i = parallel.i * parallel_scale - perpendicular.i * perpendicular_scale;
		reflected.j = parallel.j * parallel_scale - perpendicular.j * perpendicular_scale;
		reflected.k = parallel.k * parallel_scale - perpendicular.k * perpendicular_scale;
		vector3f_assign(velocity, velocity->i + (reflected.i - displacement->i), velocity->j + (reflected.j - displacement->j), velocity->k + (reflected.k - displacement->k));
		*displacement = reflected;
	}
	else if (response_type != 2)
		*velocity = *g_real_math_zero_vector3d;
	if (response->effects.angular_noise > 0.0f)
		random_vector_in_cone(&g_random_seeds->deterministic_seed, velocity, 0.0f, response->effects.angular_noise, velocity);
	if (response->effects.velocity_noise != 0.0f)
	{
		real length = vector3f_normalize_get_length(velocity);

		if (length != 0.0f)
			vector3f_scale(velocity, length + random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, -response->effects.velocity_noise,
				response->effects.velocity_noise), velocity);
	}

	real speed_squared = length_sq3f(velocity);

	if (response_type != 3 && speed_squared < definition->projectile.minimum_speed * definition->projectile.minimum_speed)
		projectile_request_end_action(projectile_index, 1);
	if (speed_squared < 0.09f)
	{
		bit_vector_set(&projectile->projectile.flags, 4, true);
		if (collision->plane.normal.k > 0.3f && (collision->object_index == NONE || collision->object_index == projectile->object.platform_index))
		{
			vector3f_assign(velocity, 0.0f, 0.0f, 0.0f);
			if (collision->object_index == projectile->object.platform_index)
				bit_vector_set(&projectile->projectile.flags, 14, true);
			else
				object_set_physics_at_rest(projectile_index, true);
			if (definition->projectile.maximum_fuse_time == 0.0f)
				projectile_request_end_action(projectile_index, 1);
		}
	}

	short scale_effects_by = response->effects.scale_effects_by;

	switch (scale_effects_by)
	{
	case 1:
		first_effect_scale = angle * 0.63661975f;
		first_effect_scale = PIN(first_effect_scale, 0.0f, 1.0f);
		break;
	case 0:
		first_effect_scale = damage_scale;
		break;
	}

	s_effect_marker markers[6];
	vector3f forward = direction;
	bool authoritative = !projectile_object_predicted(projectile_index);
	bool detonates = response_type == 0;
	bool attaches = response_type == 3;
	bool stopped = !field_bit_test(projectile->projectile.flags, 5) && (field_bit_test(projectile->projectile.flags, 4) || response_type == 3);

	vector3f_normalize_or_default(&forward, g_real_math_down3d);
	effect_markers_from_impact(&collision->point, &forward, markers, &collision->plane.normal);
	first_effect_scale = PIN(first_effect_scale, 0.0f, 1.0f);
	second_effect_scale = PIN(second_effect_scale, 0.0f, 1.0f);

	{
		s_effect_parameters parameters;

		projectile_effect_parameters_initialize(&parameters);
		parameters.markers = markers;
		parameters.scale_a = first_effect_scale;
		parameters.scale_b = second_effect_scale;
		parameters.marker_count = 6;
		parameters.source = (s_effect_source *)collision;

		if (!(g_current_game_options->mode == 4 && !authoritative && (detonates || attaches)))
		{
			if (cosine > 0.25f)
			{
				bool played = false;

				for (long effect = 0; effect < NUMBEROF(effect_indices); effect++)
				{
					if (effect_indices[effect] != NONE)
					{
						parameters.tag_index = effect_indices[effect];
						{
							s_projectile *current = PROJECTILE_GET(projectile_index);

							parameters.owner.object_index = current->object.owner_object_index;
							parameters.owner.player_index = current->object.owner_player_index;
							parameters.owner.team = current->object.owner_team;
						}
						bit_vector_set(&parameters.flags, 2, false);
						if (collision->type == 4)
						{
							bit_vector_set(&parameters.flags, 0, true);
							parameters.object_index = collision->object_index;
							parameters.node_index = collision->node_index;
						}
						effect_new_from_parameters(&parameters);
						played = true;
					}
				}
				long material_effect_index = definition->projectile.material_effect_index;

				if (material_effect_index != NONE && !(material_index == c_surface_material_index(g_surface_material_none)))
				{
					parameters.tag_index = material_effect_index;
					{
						s_projectile *current = PROJECTILE_GET(projectile_index);

						parameters.owner.object_index = current->object.owner_object_index;
						parameters.owner.player_index = current->object.owner_player_index;
						parameters.owner.team = current->object.owner_team;
					}
					bit_vector_set(&parameters.flags, 2, true);
					if (collision->type == 4)
					{
						bit_vector_set(&parameters.flags, 0, true);
						parameters.object_index = collision->object_index;
						parameters.node_index = collision->node_index;
					}
					effect_new_from_parameters(&parameters);
					played = true;
				}
				for (long sound = 0; sound < NUMBEROF(sounds); sound++)
				{
					long sound_index = sounds[sound];

					if (sound_index != NONE)
					{
						s_sound_position position;

						position.position = collision->point;
						dword compressed_forward = vector3d_compress(&direction);

						position.compressed_forward = compressed_forward;
						position.velocity = *g_real_math_zero_vector3d;
						position.location = collision->location;
						projectile_sound_start(&position, 1.0f, sound_index);
						played = true;
					}
				}
				if ((stopped || played) && g_current_game_options->mode != 4 && projectile->object.simulation_index != NONE && (detonates || attaches))
					simulation_event_send_projectile_impact(projectile_index, &forward, collision, stopped, first_effect_scale, second_effect_scale);
			}
			if (!field_bit_test(projectile->projectile.flags, 5) && (field_bit_test(projectile->projectile.flags, 4) || response_type == 3))
			{
				long attach_effect_index = definition->projectile.attached_effect_index;

				parameters.tag_index = attach_effect_index;
				{
					s_projectile *current = PROJECTILE_GET(projectile_index);

					parameters.owner.object_index = current->object.owner_object_index;
					parameters.owner.player_index = current->object.owner_player_index;
					parameters.owner.team = current->object.owner_team;
				}
				bit_vector_set(&parameters.flags, 2, true);
				if (collision->type == 4)
				{
					bit_vector_set(&parameters.flags, 0, true);
					parameters.object_index = collision->object_index;
					parameters.node_index = collision->node_index;
				}
				effect_new_from_parameters(&parameters);
			}
		}
	}

	switch (response_type)
	{
	case 1:
	case 6:
		projectile_request_end_action(projectile_index, 2);
		break;
	case 0:
		projectile_request_end_action(projectile_index, 1);
		break;
	case 3:
		if (!projectile_object_predicted(projectile_index))
			projectile_attach_at_impact(projectile_index, collision->type == 4 ? collision->object_index : NONE, collision->node_index, end_point,
				(vector3f const *)&collision->location);
		break;
	}
}

/* An object type definition as this file fills it in; s_object_type_definition in object_dispatch.h names the
   callbacks. */
struct s_object_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void *functions[29];
	void *parent;
	void *self;
	byte unknown8c[0xc8 - 0x8c];
};

void callback_empty();
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
extern s_object_type_definition_view g_object_type_projectile;

/* The projectile object type: its name, tag group and size, its callbacks, then its base type and itself. */
s_object_type_definition_view g_object_type_projectile =
{
	"projectile",
	'proj',
	0x1ac,
	NONE,
	NONE,
	{
		(void *)callback_empty, (void *)callback_empty, (void *)callback_empty, (void *)callback_empty,
		NULL, NULL, NULL, (void *)projectile_initialize,
		NULL, NULL, NULL, NULL,
		(void *)projectile_on_simulation_tick, NULL, NULL, (void *)projectile_get_function_value,
		NULL, NULL, (void *)projectile_clear_target, NULL,
		NULL, (void *)projectile_on_parent_destroyed, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL
	},
	&g_object_type_base,
	&g_object_type_projectile
};
