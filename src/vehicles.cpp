// @flags /O2 /Ob1 /arch:SSE /Gr
/* The vehicle object type: how a vehicle is created and placed, its update of each tick (controls, engine,
   the physics of each kind of vehicle, tricks, flipping back over, suspension and ground effects), its
   animations and function values, and what other code asks about vehicles. g_object_type_vehicle at the end
   lists the callbacks. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "bit_vector.h"
#include "vector_products.h"
#include "matrix_transform.h"
#include "normalize3d.h"
#include "vector2f_normalize.h"
#include "vector2f_products.h"
#include "matrix_products.h"
#include "animation_playback_sampling.h"
#include "animation_state.h"
#include "havok_components.h"
#include "effects.h"
#include "bit_vector.h"
#include "object_markers.h"
#include "object_iterator.h"
#include "physics_globals.h"
#include "vehicle_ray.h"
#include "object_tag_definitions.h"
#include "sound_listener_math.h"
#include <math.h>
#include <string.h>

#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif

#ifndef MAX
#define MAX(a,b) ((a)>(b)?(a):(b))
#endif

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

#ifndef FLAG
#define FLAG(bit) (1 << (bit))
#endif

#ifndef SET_FLAG
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#endif

/* The driver's input as speeds: ahead (speed) and sideways or around (turn), and the angle to steer by, in
   radians. */
struct s_vehicle_controls
{
	real speed;
	real turn;
	real steering_angle;
};

/* The vehicle's own fields, from driving_flags to load_torque of s_vehicle, once more in groups. Only
   vehicle_update_skating_physics reads them this way, to match the original's code. */
struct s_vehicle_status
{
	word flags;
	byte unknown02[2];
	byte airborne_ticks;
	byte unknown05[2];
	byte contact_ticks;
	byte unknown08[2];
	word contact_flags;
};

/* how much grip a skating vehicle has on the ground, 0 to 1; see the end of vehicle_update_skating_physics */
struct s_vehicle_traction
{
	real fraction;
	real unknown04;
};

struct s_vehicle_motion_state
{
	s_vehicle_controls controls;
	real unknown0c[4];
	s_vehicle_traction traction;
};

struct s_vehicle_vehicle_part
{
	s_vehicle_status status;
	s_vehicle_motion_state state;
};

/* A vehicle: the fields of an object and a unit, then its own.
   local_velocity is not a velocity but the direction the driver wants to face (facing_goal of s_unit in
   unit_object_type.cpp). boost is how far the vehicle crouches, 0 to 1; boost_time and boost_cooldown_time
   run the boost (unit_get_boost_fraction). driver_presence and gunner_presence rise to 1 when a driver or a
   gunner gets in.
   gear is NONE in neutral, 0 in reverse, and pending_gear is -2 while no shift is under way. contact_flags
   has a bit for each contact that is in the air or slides. suspension_samples and suspension_compression
   hold a byte for each suspension animation, 255 for fully pressed in. trick is 1 for a roll to the left, 2
   for one to the right, 3 for a loop. flip_mode tells which way the vehicle is turned back over: 1 and 2
   roll it about its forward axis, 3 and 4 turn it about its side axis. */
struct s_vehicle
{
	long definition_index;
	dword object_flags;
	byte unknown008[4];
	long next_object_index;
	long first_child_index;
	long parent_object_index;
	byte unknown018[0x30 - 0x18];
	point3f center;
	byte unknown03c[0x64 - 0x3c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown0a0[0xaa - 0xa0];
	byte object_type;
	byte unknown0ab[0xb4 - 0xab];
	long havok_component_index;
	byte unknown0b8[0xbc - 0xb8];
	long last_physics_active_time;
	word body_state_flags;
	byte unknown0c2[0x10a - 0xc2];
	byte vitality_flags;
	byte unknown10b[0x118 - 0x10b];
	short unknown118;
	short unknown11a;
	byte unknown11c[0x120 - 0x11c];
	short region_states_size;
	short region_states_offset;
	byte unknown124[0x12a - 0x124];
	short animation_state_offset;
	byte unknown12c[0x134 - 0x12c];
	dword unit_flags;
	byte unknown138[0x148 - 0x138];
	dword control_flags;
	byte unknown14c[4];
	vector3f local_velocity;
	byte unknown15c[0x1b0 - 0x15c];
	real throttle;
	real steering;
	real lift_input;
	byte unknown1bc[0x248 - 0x1bc];
	long driver_index;
	byte unknown24c[0x25c - 0x24c];
	real driver_presence;
	real gunner_presence;
	byte unknown264[0x288 - 0x264];
	real smoothed_seat_acceleration[3];
	byte unknown294[0x2c4 - 0x294];
	real boost;
	byte unknown2c8[0x334 - 0x2c8];
	real boost_time;
	real boost_cooldown_time;
	byte unknown33c[0x348 - 0x33c];
	union
	{
		struct
		{
			byte driving_flags;
			byte suspension_and_reverse_flags;
			byte idle_ticks;
			byte inverted_contact_ticks;
			byte airborne_ticks;
			byte flip_mode;
			byte flip_ticks;
			byte contact_ticks;
			byte trick;
			byte trick_ticks;
			word unknown352;
			union
			{
				struct
				{
					real speed;
					real turn;
					real steering_angle;
				};
				s_vehicle_controls controls;
			};
			real wheel_spin;
			real braked_wheel_spin;
			real left_wheel_spin;
			real right_wheel_spin;
			real lift_speed;
			real turn_rate_fraction;
		};
		s_vehicle_vehicle_part vehicle;
	};
	real engine_angular_velocity;
	real load_torque;
	real engine_load;
	byte brake_ticks;
	byte shift_ticks;
	byte time_in_gear_ticks;
	byte upshift_ticks;
	byte downshift_ticks;
	byte unknown389[2];
	char gear;
	char pending_gear;
	byte unknown38d;
	short contact_flags;
	long suspension_samples[2];
	long suspension_compression[2];
	long squad_index;
	long next_vehicle_index;
	long unknown3a8;
	long unknown3ac;
	long script_reserved_seats;
	long actor_reserved_seats;
	long ground_query_time;
	long ground_surface_index;
	long ground_sector_index;
	long unknown3c4;
	long ground_object_index;
	long ground_node_index;
	point3f support_position;
	real root_speed;
	real root_throttle;
	point3f previous_root_position;
	vector3f root_displacement;
	real average_hover_compression;
	long animation_graph_index;
	short driving_overlays[12];
	short acceleration_overlays[3][2];
};

struct s_vehicle_header
{
	byte unknown00[2];
	byte flags;
	byte type;
	byte unknown04[4];
	s_vehicle *vehicle;
};

#define VEHICLE_GET(index) (((s_vehicle_header *)g_object_headers->data)[(index) & 0xffff].vehicle)
#define VEHICLE_HEADER_GET(index) (&((s_vehicle_header *)g_object_headers->data)[(index) & 0xffff])
#define VEHICLE_OVERLAY(vehicle, index) (*(c_animation_in_graph *)&(vehicle)->driving_overlays[(index) * 2])
#define VEHICLE_OVERLAY41C(vehicle, index) (*(c_animation_in_graph *)(vehicle)->acceleration_overlays[index])
#define VEHICLE_DEFINITION_GET(vehicle) (g_tag_instances[(vehicle)->definition_index & 0xffff].bytes)

/* The driving flags of a vehicle as bits. is_braking is set by the brake, or by a throttle against the motion
   if the definition says so; bit 8 asks for one more update of the suspension when the vehicle comes to rest;
   bit 9 tells that it backs up.
   The struct also serves to test bits of other words, where the names do not hold. In body_state_flags, bit 6
   tells that the physics is active and bit 8 that the body is at rest. In vitality_flags, bit 2 tells that
   the object is destroyed and bit 7 that it cannot be hurt. */
struct s_vehicle_word_flag_bits
{
	word has_fast_regions : 1;
	word has_masked_fast_regions : 1;
	word has_fixed_motion : 1;
	word is_braking : 1;
	word is_boosting : 1;
	word is_handbrake_engaged : 1;
	word is_flipping : 1;
	word tracks_root_motion : 1;
	word is_at_rest : 1;
	word bit9 : 1;
	word bit10 : 1;
	word bit11 : 1;
	word bit12 : 1;
	word bit13 : 1;
	word bit14 : 1;
	word bit15 : 1;
};

/* The flags of a vehicle definition as bits. The five that prevent sleep name the controls that keep the
   physics awake (vehicle_has_active_controls).
   Some names belong to other words that are tested with this struct: is_boost_pressed to control_flags,
   is_crouch_held to unit_flags, can_boost to the flags of the unit definition, and bit 4 of a contact's flags
   tells that the handbrake locks that wheel. Bit 1 of unit_flags lets a unit act without a driver. */
struct s_vehicle_flag_bits
{
	dword drive_prevents_sleep : 1;
	dword steering_prevents_sleep : 1;
	dword driver_prevents_sleep : 1;
	dword gunner_prevents_sleep : 1;
	dword brakes_on_reverse : 1;
	dword slide_prevents_sleep : 1;
	dword can_damage_falling_riders : 1;
	dword bit7 : 1;
	dword bit8 : 1;
	dword bit9 : 1;
	dword bit10 : 1;
	dword is_boost_pressed : 1;
	dword bit12 : 1;
	dword bit13 : 1;
	dword bit14 : 1;
	dword bit15 : 1;
	dword bit16 : 1;
	dword has_handbrake : 1;
	dword bit18 : 1;
	dword bit19 : 1;
	dword bit20 : 1;
	dword bit21 : 1;
	dword bit22 : 1;
	dword is_crouch_held : 1;
	dword bit24 : 1;
	dword bit25 : 1;
	dword bit26 : 1;
	dword bit27 : 1;
	dword can_boost : 1;
	dword bit29 : 1;
	dword bit30 : 1;
	dword bit31 : 1;
};

#define VEHICLE_DEFINITION_FLAGS(definition) ((s_vehicle_flag_bits const *)((definition) + 0x1ec))
#define VEHICLE_WORD_BITS(field) ((s_vehicle_word_flag_bits const *)&(field))
#define VEHICLE_DWORD_BITS(field) ((s_vehicle_flag_bits const *)&(field))


void __stdcall unit_apply_placement(long unit_index, void const *placement);
bool __stdcall unit_animation_base_change(long unit_index, long field_7c, long state_name, long weapon_name, long action_name,
	real blend, bool flags, long mode);
void __stdcall object_refresh_nodes_and_bounds(long object_index);
point3f *object_get_center_of_mass(long object_index, point3f *result);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
real unit_get_boost_fraction(long object_index);

// Speeds a value up or slows it down for one tick within its limits. rates holds the limit forward, the limit
// in reverse, the acceleration and the deceleration. Against the motion it brakes first; the tick that
// reaches zero spends what is left of it on the new direction.
// @retail 0x2053c0
void vehicle_control_apply_acceleration(real *value, real const *rates, real direction, real dt)
{
	(void)&direction;
	(void)&dt;
	if (direction != 0.0f)
	{
		real acceleration = (real)(fabs(direction) * rates[2] * dt);
		real deceleration = (real)(fabs(direction) * rates[3] * dt);
		if (direction > 0.0f)
		{
			if (*value <= -deceleration)
				*value += deceleration;
			else if (*value >= 0.0f)
				*value += acceleration;
			else
				*value = (*value / deceleration + 1.0f) * acceleration;
			*value = *value > rates[0] ? rates[0] : *value;
		}
		else
		{
			if (*value >= deceleration)
				*value -= deceleration;
			else if (*value <= 0.0f)
				*value -= acceleration;
			else
				*value = (*value / deceleration - 1.0f) * acceleration;
			*value = *value > -rates[1] ? *value : -rates[1];
		}
	}
}

// Moves a control value toward its target without overshooting and reports whether it arrived.
// @retail 0x2054b0
bool vehicle_control_approach_target(real *value, real const *rates, real direction, real dt, real target)
{
	bool result = true;
	if (*value > target)
	{
		vehicle_control_apply_acceleration(value, rates, -direction, dt);
		if (*value <= target)
			*value = target;
		else
			result = false;
	}
	else if (*value < target)
	{
		vehicle_control_apply_acceleration(value, rates, direction, dt);
		if (*value >= target)
			*value = target;
		else
			result = false;
	}
	return result;
}

/* Returns the vehicle's animation state. */
PRIVATE inline s_animation_state *vehicle_animation_state_get(s_vehicle *vehicle)
{
	return (s_animation_state *)((byte *)vehicle + vehicle->animation_state_offset);
}

/* Places a vehicle from the scenario. A placement with bit 1 of its flags set starts the vehicle closed, at
   the end of its closing animation (0x700005d), or in its resting one (0x400000c) if it has none. */
// @retail 0xee910
void __stdcall vehicle_place(long vehicle_index, byte const *placement)
{
	unit_apply_placement(vehicle_index, placement + 0x4c);
	if (placement[0x50] & 2)
	{
		if (unit_animation_base_change(vehicle_index, 0x7000001, 0x7000101, 0x7000101, 0x700005d, 0.0f, 0, 0))
		{
			vehicle_animation_state_get(VEHICLE_GET(vehicle_index))->channels_finish();
			object_refresh_nodes_and_bounds(vehicle_index);
		}
		else
		{
			unit_animation_base_change(vehicle_index, 0x7000001, 0x7000101, 0x7000101, 0x400000c, 0.0f, 0, 0);
			object_refresh_nodes_and_bounds(vehicle_index);
		}
	}
}

/* Sets everything about a vehicle's driving back to the start: no gear, no speed, no trick, no known ground,
   and no overlay animations looked up. A new vehicle starts this way too. */
// @retail 0xee9b0
void __stdcall vehicle_on_physics_detached(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	c_animation_in_graph *overlay;
	long i;

	vehicle->idle_ticks = 0;
	*(word *)&vehicle->driving_flags = 0;
	vehicle->inverted_contact_ticks = 0;
	vehicle->airborne_ticks = 0;
	vehicle->flip_mode = 0;
	vehicle->flip_ticks = 0;
	vehicle->contact_ticks = 0;
	vehicle->trick = 0;
	vehicle->brake_ticks = 0;
	vehicle->shift_ticks = 0;
	vehicle->time_in_gear_ticks = 0;
	vehicle->upshift_ticks = 0;
	vehicle->downshift_ticks = 0;
	vehicle->contact_flags = 0;
	vehicle->trick_ticks = (byte)NONE;
	vehicle->speed = 0.0f;
	vehicle->turn = 0.0f;
	vehicle->steering_angle = 0.0f;
	vehicle->boost_time = 0.0f;
	vehicle->boost_cooldown_time = 0.0f;
	vehicle->wheel_spin = 0.0f;
	vehicle->braked_wheel_spin = 0.0f;
	vehicle->left_wheel_spin = 0.0f;
	vehicle->right_wheel_spin = 0.0f;
	vehicle->turn_rate_fraction = 0.0f;
	vehicle->lift_speed = 0.0f;
	vehicle->engine_angular_velocity = 0.0f;
	vehicle->load_torque = 0.0f;
	vehicle->pending_gear = (char)0xfe;
	vehicle->engine_load = 0.0f;
	vehicle->gear = NONE;
	memset(vehicle->suspension_compression, 0, sizeof(vehicle->suspension_compression));
	memset(vehicle->suspension_samples, 0, sizeof(vehicle->suspension_samples));
	vehicle->unknown3ac = 0;
	word *flags = (word *)&vehicle->driving_flags;
	*flags |= FLAG(8);
	object_get_center_of_mass(vehicle_index, &vehicle->support_position);
	vehicle->ground_query_time = NONE;
	vehicle->ground_surface_index = NONE;
	vehicle->ground_object_index = NONE;
	vehicle->ground_sector_index = NONE;
	vehicle->ground_node_index = NONE;
	vehicle->animation_graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 0).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 0).index = NONE;
	VEHICLE_OVERLAY(vehicle, 1).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 1).index = NONE;
	VEHICLE_OVERLAY(vehicle, 2).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 2).index = NONE;
	VEHICLE_OVERLAY(vehicle, 3).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 3).index = NONE;
	VEHICLE_OVERLAY(vehicle, 4).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 4).index = NONE;
	VEHICLE_OVERLAY(vehicle, 5).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 5).index = NONE;
	overlay = &VEHICLE_OVERLAY41C(vehicle, 0);
	for (i = 0; i < 3; i++)
	{
		overlay->graph_index = NONE;
		overlay->index = NONE;
		overlay++;
	}
}

/* Sets up a new vehicle, open: at the end of its opening animation (0x700005c), or in its resting one
   (0x400000c). Fails if the vehicle's model has no physics. */
// @retail 0xeeb80
bool __stdcall vehicle_create(long vehicle_index, void const *data, long unused)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool result = false;

	if (*(long *)(g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes + 0x24) != NONE)
	{
		vehicle->squad_index = NONE;
		vehicle->next_vehicle_index = NONE;
		vehicle->unknown3a8 = 0;
		vehicle->script_reserved_seats = 0;
		vehicle->actor_reserved_seats = 0;
		vehicle_on_physics_detached(vehicle_index);
		if (definition[0x2ac] & 1)
			object_set_physics_at_rest(vehicle_index, true);
		if (VEHICLE_GET(vehicle_index)->animation_state_offset != NONE)
		{
			if (unit_animation_base_change(vehicle_index, 0x7000001, 0x7000101, 0x7000101, 0x700005c, 0.0f, 0, 0))
			{
				vehicle_animation_state_get(vehicle)->channels_finish();
				return true;
			}
			unit_animation_base_change(vehicle_index, 0x7000001, 0x7000101, 0x7000101, 0x400000c, 0.0f, 0, 0);
		}
		result = true;
	}
	return result;
}

bool vehicle_is_performing_trick(long vehicle_index);

PRIVATE inline void vehicle_approach(real *value, real const *rates, real bound, real dt);

/* Steers a vehicle toward the direction its driver wants to face. steering receives the angle to that
   direction in radians, positive to the left, bent by the definition's steering curve; the wheels follow it
   at a limited rate and are turned the other way in reverse. The throttle and the sideways input change the
   speeds, and the brake brings both to zero unless a trick or a boost is on. */
// @retail 0xeec90
void vehicle_steer_toward_heading(long vehicle_index, real *steering)
{
	real dt = g_game_time_globals->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	vector3f const *forward = &vehicle->forward;
	vector3f left;

	cross3f(&vehicle->up, forward, &left);
	real angle = (real)atan2(left.k * vehicle->local_velocity.k + left.j * vehicle->local_velocity.j +
		left.i * vehicle->local_velocity.i, dot3f(&vehicle->local_velocity, forward));

	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_braking) &&
		!vehicle_is_performing_trick(vehicle_index) && !(unit_get_boost_fraction(vehicle_index) > 0.0f))
	{
		vehicle_control_approach_target(&vehicle->speed, (real const *)(definition + 0x1f4), 1.0f, dt, 0.0f);
		vehicle_control_approach_target(&vehicle->turn, (real const *)(definition + 0x22c), 1.0f, dt, 0.0f);
	}
	else
	{
		real throttle = vehicle->throttle;
		real const *rates = (real const *)(definition + 0x1f4);
		real bound = (0.0f > throttle ? rates[1] : rates[0]) * throttle;
		vehicle_approach(&vehicle->speed, rates, bound, dt);
		real turn_input = vehicle->steering;
		rates = (real const *)(definition + 0x22c);
		bound = (0.0f > turn_input ? rates[1] : rates[0]) * turn_input;
		vehicle_approach(&vehicle->turn, rates, bound, dt);
	}

	real maximum_angle = (*(real *)(definition + 0x250) == 0.0f ? 1.0 : *(real *)(definition + 0x250)) *
		0.017453292384743690;
	real exponent = *(real *)(definition + 0x254) == 0.0f ? 1.0 : *(real *)(definition + 0x254);

	if (angle < -3.1415927f)
		angle = -3.1415927f;
	else if (angle > 3.1415927f)
		angle = 3.1415927f;

	real ratio = (real)fabs(angle / maximum_angle);
	real sign = angle >= 0.0f ? 1.0f : -1.0f;
	real eased = (real)pow(ratio, exponent) * sign * maximum_angle;

	if (eased < -3.1415927f)
		eased = -3.1415927f;
	else if (eased > 3.1415927f)
		eased = 3.1415927f;

	real target = !vehicle->gear ? 0.0f - eased : eased;
	real rate = *(real *)(definition + 0x210) * 0.017453292f;
	/* the steering limits in degrees: the definition holds the largest angle first, then the smallest */
	real_bounds angles = *(real_bounds const *)(definition + 0x204);
	real minimum = angles.hi * 0.017453292f;
	real maximum = angles.lo * 0.017453292f;
	real difference = target - vehicle->steering_angle;

	if (difference != 0.0f)
	{
		real direction = difference > 0.0f ? 1.0f : -1.0f;

		vehicle->steering_angle = direction * rate * dt + vehicle->steering_angle;
		if (minimum > vehicle->steering_angle)
			vehicle->steering_angle = minimum;
		else if (vehicle->steering_angle > maximum)
			vehicle->steering_angle = maximum;

		real remaining = target - vehicle->steering_angle;

		if (remaining != 0.0f)
			remaining = remaining > 0.0f ? 1.0f : -1.0f;
		if (direction != remaining)
			vehicle->steering_angle = target;
	}
	*steering = eased;
}

/* the direction (1, 0), for vectors without a length */
extern vector2f *g_real_math_unit_i2d;

/* The next three do in two dimensions what vector3f_assign and vector3f_add_scaled do in three, and turn a
   vector a quarter turn to the left. */
PRIVATE inline void vector2f_assign(vector2f *vector, real i, real j)
{
	vector->i = i;
	vector->j = j;
}

PRIVATE inline void vector2f_perpendicular(vector2f const *vector, vector2f *result)
{
	result->i = 0.0f - vector->j;
	result->j = vector->i;
}

PRIVATE inline void vector2f_add_scaled(vector2f const *a, vector2f const *b, real scale, vector2f *result)
{
	result->i = b->i * scale + a->i;
	result->j = b->j * scale + a->j;
}

/* Steers a vehicle that turns toward where the driver pushes, as seen in the direction the driver wants to
   face. A push of 110 degrees or more away from a direction between that one and the vehicle's front means
   backing up (gear 0). The angle left to turn, times a factor of the definition, asks for the full turn speed
   from 45 degrees on. */
// @retail 0xef070
void vehicle_update_direct_steering(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	vector2f velocity;
	vector2f forward;
	vector2f heading;
	vector2f input;

	real input_magnitude_squared = length_sq3f((vector3f const *)&vehicle->throttle);

	velocity = *(vector2f const *)&vehicle->local_velocity;
	planar_normalize(&velocity);
	vector2f_assign(&input,
		vehicle->throttle * velocity.i - vehicle->steering * velocity.j,
		vehicle->throttle * velocity.j + vehicle->steering * velocity.i);
	forward = *(vector2f const *)&vehicle->forward;
	if (planar_normalize(&forward) == 0.0f)
		forward = *(vector2f const *)g_real_math_unit_i2d;

	vector2f left;
	vector2f_perpendicular(&forward, &left);

	heading = *(vector2f const *)&vehicle->local_velocity;
	if (planar_normalize(&heading) == 0.0f)
		heading = *(vector2f const *)g_real_math_unit_i2d;

	real k = 1.0f - dot_product2d(&heading, &forward);
	vector2f blend;
	vector2f_add_scaled(&heading, &forward, k, &blend);
	if (planar_normalize(&blend) == 0.0f)
		blend = forward;

	vector2f blend_left;
	vector2f_perpendicular(&blend, &blend_left);

	bool reversing = (real)fabs(atan2(dot_product2d(&input, &blend_left), dot_product2d(&blend, &input))) >= 1.9198622f;
	real angle = (real)atan2(dot_product2d(&input, &left), dot_product2d(&forward, &input));
	real offset;

	if (reversing)
		offset = angle > 0.0f ? -3.1415927f : 3.1415927f;
	else
		offset = 0.0f;
	angle = offset + angle;
	vehicle->gear = length_sq3f((vector3f const *)&vehicle->throttle) != 0.0f ? !reversing : vehicle->gear;

	real steer = PIN(*(real *)(definition + 0x220) * angle, -0.78539819f, 0.78539819f) * 1.2732395f;
	real const *rates = (real const *)(definition + 0x22c);
	real bound = (0.0f > steer ? rates[1] : rates[0]) * steer;
	real dt = g_game_time_globals->rate;

	vehicle_approach(&vehicle->turn, rates, bound, dt);
	word_flags_set((word *)&vehicle->driving_flags, 9, reversing && input_magnitude_squared > 0.09f);
}

/* Tuning values of the flying vehicles (type 5): the times of a trick in seconds, the speeds between which
   the lift grows from nothing to its full strength, and scales. */
real g_vehicle_flight_trick_cooldown = 1.5f;
real g_vehicle_loop_trick_duration = 1.5f;
real g_vehicle_roll_trick_duration = 1.5f;
real g_vehicle_flight_lift_max_speed = 1.5f;
real g_vehicle_flight_lift_min_speed = 0.5f;
real g_vehicle_roll_lateral_speed_scale = 7.5f;
real g_vehicle_flight_idle_deceleration_scale = 0.1f;
real g_vehicle_flight_minimum_throttle = 0.4f;
real g_vehicle_flight_pitch_speed_scale = 0.4f;

/* the direction to the right, (0, -1, 0) */
vector3f *g_real_math_right3d = (vector3f *)&g_matrix4x3_negative_identity.left;

/* Moves a value toward a bound by the definition's rates, without passing it. */
PRIVATE inline void vehicle_approach(real *value, real const *rates, real bound, real dt)
{
	if (*value > bound)
	{
		vehicle_control_apply_acceleration(value, rates, -1.0f, dt);
		if (bound >= *value)
			*value = bound;
	}
	else if (bound > *value)
	{
		vehicle_control_apply_acceleration(value, rates, 1.0f, dt);
		if (*value >= bound)
			*value = bound;
	}
}

/* Turns the driver's input into speeds and steering for a tick: sets the brake, handbrake and boost flags,
   then steers as the definition's control type asks. A flying vehicle that does not back up gets at least
   the throttle g_vehicle_flight_minimum_throttle. A boost or a trick pushes full ahead, and a roll pushes to
   its side at the full sideways speed. */
// @retail 0xef4f0
void __stdcall vehicle_update_controls(long vehicle_index, real *steering)
{
	s_vehicle_header *header = VEHICLE_HEADER_GET(vehicle_index);
	s_vehicle *vehicle = header->vehicle;
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool special = vehicle_is_performing_trick(vehicle_index);
	bool braking = special || (vehicle->control_flags & 0x800);

	if (*(short *)(definition + 0x1f0) == 5)
	{
		real throttle = PIN(vehicle->throttle, 0.0f, g_vehicle_flight_minimum_throttle);

		if (throttle == vehicle->throttle)
			vehicle->throttle = g_vehicle_flight_minimum_throttle;
	}
	*steering = 0.0f;
	word_flags_set((word *)&vehicle->driving_flags, 3, (vehicle->control_flags & 2) ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->brakes_on_reverse) &&
		(vehicle->throttle > 0.0f && 0.0f > vehicle->speed || 0.0f > vehicle->throttle && vehicle->speed > 0.0f));
	if (TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->has_handbrake))
		word_flags_set((word *)&vehicle->driving_flags, 5,
			TEST_FIELD_BIT(((s_vehicle_flag_bits const *)&vehicle->control_flags)->is_boost_pressed));
	*(word *)&vehicle->driving_flags &= ~FLAG(4);
	if (TEST_FIELD_BIT(((s_vehicle_flag_bits const *)(definition + 0xbc))->can_boost) &&
		(braking || vehicle->boost_time > 0.0f))
	{
		word_flags_set((word *)&vehicle->driving_flags, 4, vehicle->boost_time > vehicle->boost_cooldown_time);
		if (braking)
		{
			vector3f *input = (vector3f *)&vehicle->throttle;

			*input = *g_real_math_forward3d;
			if (special)
			{
				if (vehicle->trick == 1)
				{
					real rate;

					*input = *g_real_math_left3d;
					if (*(real *)(definition + 0x22c) >= 0.0f)
						rate = *(real *)(definition + 0x22c);
					else
						rate = 0.0f - *(real *)(definition + 0x22c);
					vehicle->turn = rate;
				}
				else if (vehicle->trick == 2)
				{
					real rate;

					*input = *g_real_math_right3d;
					if (*(real *)(definition + 0x230) >= 0.0f)
						rate = *(real *)(definition + 0x230);
					else
						rate = 0.0f - *(real *)(definition + 0x230);
					vehicle->turn = 0.0f - rate;
				}
			}
		}
	}

	switch (*(short *)(definition + 0x1f2))
	{
	case 0:
		vehicle_steer_toward_heading(vehicle_index, steering);
		break;
	case 2:
		vehicle_update_direct_steering(vehicle_index);
		break;
	}

	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->tracks_root_motion))
	{
		s_vehicle *current = VEHICLE_GET(vehicle_index);
		point3f const *root = (point3f const *)((byte *)current + *(short *)((byte *)current + 0x116) + 0x28);
		real dt = g_game_time_globals->rate;
		real root_input = vehicle->root_throttle;
		real const *rates = (real const *)(definition + 0x1f4);
		real bound = (0.0f > root_input ? rates[1] : rates[0]) *
			root_input;

		vehicle_approach(&vehicle->root_speed, rates, bound, dt);
		vector3d_from_points3d(&vehicle->previous_root_position, root, &vehicle->root_displacement);
		vehicle->previous_root_position = *root;
	}
}

void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);

/* Rounds a real to the nearest integer. */
__forceinline long vehicle_round(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* Returns the vehicle's flip mode. A function to match the original's code. */
PRIVATE inline byte vehicle_flip_mode(s_vehicle const *vehicle)
{
	return vehicle->flip_mode;
}

/* Turns an overturned vehicle back onto its wheels, once unit_action_vehicle_flip has asked for it: spins it
   as its flip mode says, for two seconds at most or until it is nearly upright. A vehicle of type 0 keeps
   only its speed along its forward axis meanwhile. Returns true while the flip runs. */
// @retail 0xef870
bool vehicle_update_flip_recovery(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool result = false;

	if (!(TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_flipping) && vehicle->flip_mode &&
		(long)vehicle->flip_ticks < vehicle_round((real)g_game_time_globals->ticks_per_second * 2.0f) &&
		0.9f >= vehicle->up.k))
	{
		vehicle->flip_ticks = 0;
		vehicle->flip_mode = 0;
		word_flags_set((word *)&vehicle->driving_flags, 6, false);
	}
	else
	{
		real strength = vehicle->flip_mode == 2 || vehicle->flip_mode == 4 ? 0.3 : -0.3;
		vector3f linear_velocity;
		vector3f angular_velocity;
		vector3f axis;
		vector3f const *up = &vehicle->up;

		object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
		if (vehicle_flip_mode(vehicle) == 4 || vehicle->flip_mode == 3)
		{
			cross3f_staged(&vehicle->forward, up, &axis);
		}
		else
		{
			axis = vehicle->forward;
		}

		real rate = up->k / g_game_time_globals->rate * -2.0f;

		if (*(real *)(definition + 0x23c) > rate)
			rate = *(real *)(definition + 0x23c);
		else if (rate > *(real *)(definition + 0x240))
			rate = *(real *)(definition + 0x240);
		strength *= rate;
		if (vehicle->flip_mode == 2 || vehicle->flip_mode == 1)
		{
			vector3f side;

			cross3f_staged(&vehicle->forward, &vehicle->up, &side);
			vector3f_add_scaled(&axis, &side, 0.0f - vehicle->forward.k, &axis);
		}
		vector3f_scale(&axis, strength, &angular_velocity);
		if (*(short *)(definition + 0x1f0) == 0)
		{
			vector3f_scale(&vehicle->forward, dot3f(&vehicle->forward, &linear_velocity), &linear_velocity);
		}
		object_change_velocities_and_wake(vehicle_index, &linear_velocity, &angular_velocity);
		vehicle->flip_ticks++;
		result = true;
	}
	return result;
}

/* Whether a control that the definition names keeps the vehicle's physics awake. */
// @retail 0xefb60
bool vehicle_has_active_controls(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);

	return TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->drive_prevents_sleep) && (vehicle->speed != 0.0f || vehicle->gear != NONE) ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->steering_prevents_sleep) && vehicle->steering_angle != 0.0f ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->driver_prevents_sleep) && vehicle->driver_presence != 0.0f ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->gunner_prevents_sleep) && vehicle->gunner_presence != 0.0f ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->slide_prevents_sleep) && vehicle->turn != 0.0f;
}

/* Scales a control value down, or sets it to zero when it is small. */
PRIVATE inline void vehicle_decay(real *value, real scale)
{
	real magnitude = *value >= 0.0f ? *value : 0.0f - *value;

	if (0.05f > magnitude)
		*value = 0.0f;
	else
		*value = *value * scale;
}

/* Lets the controls of a disabled vehicle go: each falls to a part of itself every tick, until it is zero. */
// @retail 0xefc30
void vehicle_decay_controls(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real scale = g_game_time_globals->rate * 10.0f;

	/* Written this way to match the original's code. */
	VEHICLE_GET(vehicle_index)->gear = NONE;
	((s_vehicle_word_flag_bits *)&vehicle->driving_flags)->is_handbrake_engaged = false;
	vehicle_decay(&vehicle->engine_angular_velocity, scale);
	vehicle_decay(&vehicle->speed, scale);
	vehicle_decay(&vehicle->steering_angle, scale);
	vehicle_decay(&vehicle->turn, scale);
	vehicle_decay(&vehicle->lift_speed, scale);
	vehicle_decay(&vehicle->turn_rate_fraction, scale);
}

/* A point that hovers over the ground, in the physics state. mass scales its lift, wobble is how much the
   lift flickers when the point is damaged, and value is how far the point is pressed down, 0 to 1. */
struct s_vehicle_physics_point
{
	byte unknown00[0x80];
	bool is_touching;
	byte unknown81[0x9c - 0x81];
	real mass;
	real wobble;
	real value;
};

/* a wheel or other point that rubs on the ground, in the physics state (0xd8 bytes) */
struct s_vehicle_contact
{
	transform4x3f matrix;
	byte unknown34[0x70 - 0x34];
	byte contact_type;
	byte unknown71[3];
	vector3f contact_velocity;
	bool is_touching_ground;
	byte unknown81[2];
	bool is_locked;
	real compression;
	byte unknown88[4];
	real torque;
	byte unknown90[0xa0 - 0x90];
	vector3f contact_normal;
	long contact_handle;
	short material_index;
	byte unknownb2[0xd8 - 0xb2];
};

/* a contact of the physics definition (0x4c bytes). Bits 2 and 3 of flags are for wheels that steer with the
   steering angle and against it, bit 4 for those that the handbrake locks */
struct s_vehicle_contact_definition
{
	byte unknown00[4];
	dword flags;
	byte unknown08[4];
	real distance;
	byte unknown10[0x48 - 0x10];
	long region_index;
};

/* the physics part of the vehicle definition; bit 0 of flags leaves the vehicle without physics */
struct s_vehicle_physics_definition
{
	dword flags;
	byte unknown04[0x3c - 0x4];
	long point_count;
	byte unknown40[4];
	long contact_count;
	s_vehicle_contact_definition *contacts;
};

/* The limits of the level for flying vehicles: the lowest and highest height, and a sphere. Zero stands for
   no limit. */
struct s_vehicle_structure_bsp
{
	byte unknown000[0x1c];
	real height_lower;
	real height_upper;
	byte unknown024[0x1c0 - 0x24];
	real radius;
	point3f center;
};

/* the vehicle's tag definition (the fields vehicle_on_simulation_tick reads) */
struct s_vehicle_tag_record
{
	byte unknown000[0x1ec];
	dword flags;
	short type;
	byte unknown1f2[0x214 - 0x1f2];
	real region_switch_speed;
	byte unknown218[0x25c - 0x218];
	real boost_rate;
	byte unknown260[0x2ac - 0x260];
	s_vehicle_physics_definition physics;
};

/* the physics state's matrix, inertia and mass, in groups for vehicle_update_skating_physics as in
   s_vehicle_status */
struct s_vehicle_state_inertia
{
	matrix3x3 tensor;
	byte unknown24[0xc];
	real mass;
};

struct s_vehicle_state_body
{
	transform4x3f matrix;
	s_vehicle_state_inertia inertia;
};

/* What the physics of a vehicle works on during a tick: vehicle_prepare_physics_state fills it in, the
   function for the vehicle's type sets the controls of its points and contacts, and
   vehicle_apply_physics_step turns it into forces. */
struct s_vehicle_physics_state
{
	byte unknown000[4];
	s_vehicle_physics_definition *definition;
	union
	{
		struct
		{
			transform4x3f matrix;
			real rotational_inertia;
			byte unknown040[0x4c - 0x40];
			real unknown4c;
			byte unknown050[0x5c - 0x50];
			real unknown5c;
			byte unknown060[0x6c - 0x60];
			real mass;
		};
		s_vehicle_state_body body;
	};
	real wheel_speed;
	byte unknown074[0x8c - 0x74];
	real steering;
	s_vehicle_physics_point points[16];
	s_vehicle_contact contacts[16];
};

/* what the search for the ground under a contact found */
struct s_vehicle_contact_result
{
	bool valid;
	byte unknown01[3];
	real distance;
	short material;
	byte unknown0a[0x18 - 0xa];
	vector3f normal;
	byte unknown24[8];
	byte type;
	byte unknown2d[3];
	vector3f velocity;
};

extern short g_havok_default_material_index;

PRIVATE __forceinline void reset_vehicle_contact(s_vehicle_contact *contact)
{
	contact->contact_normal = *g_real_math_up3d;
	contact->material_index = g_havok_default_material_index;
	real *compression = &contact->compression;
	*compression = 0.0f;
}

// Resets a contact and, if the search found ground under it, takes over the material, the normal and the
// velocity of the surface, and how far the contact is pressed in.
// @retail 0x207ab0
void vehicle_apply_contact_result(s_vehicle_physics_state *state, long index, s_vehicle_contact_result const *result)
{
	s_vehicle_contact *contact = &state->contacts[index];
	s_vehicle_contact_definition *definition = &state->definition->contacts[index];
	reset_vehicle_contact(contact);
	if (result->valid)
	{
		contact->material_index = result->material;
		contact->contact_normal = result->normal;
		contact->compression = PIN(definition->distance - result->distance, 0.001f, definition->distance);
		contact->contact_handle = NONE;
		contact->contact_type = result->type;
		contact->contact_velocity = result->velocity;
	}
}

long game_time_clock_tick_count(void);

struct s_damage_event
{
	long definition_index;
	byte unknown04[0x7c - 0x4];
	short material_index;
	byte unknown7e[0x88 - 0x7e];
};

bool vehicle_is_disabled_by_damage(long vehicle_index);
void __stdcall havok_component_apply_phantom_forces(s_havok_component *component, float position);
void havok_component_refresh_phantom_bodies(s_havok_component *component);
bool vehicle_get_contact_query_bounds(s_havok_component *component, void const *definition_physics, void *buffer);
transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);
void havok_component_update_query_bounds(s_havok_component *component, transform4x3f const *matrix, void const *buffer);
bool __stdcall vehicle_update_suspension(long vehicle_index, bool update);
void object_cancel_pose_blend(long object_index);
s_vehicle_physics_state *vehicle_clear_contact_materials(s_vehicle_physics_state *state);
bool __stdcall vehicle_prepare_physics_state(s_vehicle_physics_state *state, long vehicle_index);
void __stdcall vehicle_update_differential_drive(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall vehicle_update_wheel_drive(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall vehicle_apply_hover_thrust(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall vehicle_update_skating_physics(long vehicle_index, s_vehicle_physics_state *state, real steering);
void __stdcall vehicle_update_flight_physics(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall vehicle_apply_physics_step(long vehicle_index, s_vehicle_physics_state *state, real braking,
	vector3f const *force, vector3f const *torque);
void vehicle_update_ground_effects(long vehicle_index);
void __stdcall vehicle_update_contact_timers(long vehicle_index, s_vehicle_physics_state *state);
bool unit_is_controlled_by_actor(long object_index);
void damage_event_initialize(s_damage_event *data, long definition_index);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);
void __stdcall object_set_region_state_flag(long object_index, long a, long b, long mask);
bool unit_animation_base_is_unfinished(long unit_index);
void object_request_late_update(long object_index);
bool __stdcall unit_action_advance_active_requests(long unit_index);
bool __stdcall unit_animation_advance_channels(long unit_index, long *names);
long unit_animation_get_name(long object_index);

/* The update of a vehicle for one tick; returns true when the vehicle must stay awake.
   Runs the controls and the physics of the vehicle's type; a vehicle at rest with idle controls is left
   alone, but its suspension settles once. Type 6 vehicles do not drive. A flying vehicle (types 3 and 5)
   with a player in it is pushed back when it leaves the limits of the level.
   Then it hurts bipeds that ride in a vehicle that falls too fast, moves the crouch toward its goal, and
   switches the state of the model's regions when the speed passes a limit; while the handbrake is on, the
   regions of the wheels it locks do not switch. */
// @retail 0xefde0
bool __stdcall vehicle_on_simulation_tick(long vehicle_index)
{
	s_vehicle_physics_state state;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_record const *definition = (s_vehicle_tag_record const *)VEHICLE_DEFINITION_GET(vehicle);
	bool stopped = vehicle_is_disabled_by_damage(vehicle_index);
	bool changed = false;
	word flags_c0 = vehicle->body_state_flags;
	vector3f linear_velocity;

	if (field_bit_test(flags_c0, 12) && vehicle->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(vehicle->havok_component_index);
		real powered = (vehicle->control_flags & 0x2000) ? 1.0f : 0.0f;
		real open = field_bit_test(flags_c0, 10) ? 1.0f : 0.0f;
		real position = MAX(powered, open);

		havok_component_apply_phantom_forces(component, position);
		havok_component_refresh_phantom_bodies(component);
		if (position > 0.0f)
			changed = true;
	}
	if (!field_bit_test(vehicle->body_state_flags, 8))
	{
		vehicle->last_physics_active_time = game_time_clock_tick_count();
		changed = true;
	}
	if (stopped)
		vehicle_decay_controls(vehicle_index);

	s_vehicle_physics_definition const *physics = &definition->physics;
	if (definition->type != 6 && !stopped && field_bit_test(vehicle->body_state_flags, 6))
	{
		if (vehicle->parent_object_index != NONE)
		{
			object_set_physics_at_rest(vehicle_index, true);
		}
		else if (!(physics->flags & 1))
		{
			real steering = 0.0f;

			vehicle_update_controls(vehicle_index, &steering);
			changed |= vehicle_update_flip_recovery(vehicle_index);
			if (field_bit_test(vehicle->body_state_flags, 8) && !vehicle_has_active_controls(vehicle_index))
			{
				if ((vehicle->suspension_and_reverse_flags & 1) && vehicle->havok_component_index != NONE)
				{
					s_havok_component *component = havok_component_get(vehicle->havok_component_index);
					real buffer[6];

					if (vehicle_get_contact_query_bounds(component, physics, buffer))
					{
						transform4x3f matrix;

						object_compute_world_transform(vehicle_index, &matrix);
						havok_component_update_query_bounds(component, &matrix, buffer);
						vehicle_update_suspension(vehicle_index, false);
						object_cancel_pose_blend(vehicle_index);
					}
				}
			}
			else
			{
				vehicle_clear_contact_materials(&state);
				changed = true;
				object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
				if (vehicle_prepare_physics_state(&state, vehicle_index))
				{
					if (!field_bit_test(*(word *)&vehicle->driving_flags, 2))
					{
						switch (definition->type)
						{
						case 0:
							vehicle_update_differential_drive(vehicle_index, &state);
							break;
						case 1:
							vehicle_update_wheel_drive(vehicle_index, &state);
							break;
						case 3:
							vehicle_apply_hover_thrust(vehicle_index, &state);
							break;
						case 4:
							vehicle_update_skating_physics(vehicle_index, &state, steering);
							break;
						case 5:
							vehicle_update_flight_physics(vehicle_index, &state);
							break;
						case 6:
							vehicle_apply_physics_step(vehicle_index, &state, 0.0f, NULL, NULL);
							break;
						}
					}
					vehicle_update_ground_effects(vehicle_index);
					vehicle_update_suspension(vehicle_index, true);
					vehicle_update_contact_timers(vehicle_index, &state);

					long count = physics->point_count;
					real total = 0.0f;
					__assume(count <= 16);
					for (long i = 0; i < count; i++)
					{
						total += state.points[i].value;
					}
					vehicle->average_hover_compression = count ? total / (real)count : 0.0f;

					if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->body_state_flags)->is_flipping) && ((1 << definition->type) & 0x28) &&
						vehicle->driver_presence > 0.0f && !unit_is_controlled_by_actor(vehicle_index) && !TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->vitality_flags)->has_fixed_motion))
					{
						s_vehicle_structure_bsp const *bsp = (s_vehicle_structure_bsp const *)g_loaded_level_section;
						real lower = bsp->height_lower;
						real upper = bsp->height_upper;
						real radius = bsp->radius;
						real rate = g_game_time_globals->rate * 6.0f;
						real damping = (real)pow(0.30000001192092896, (double)g_game_time_globals->rate);
						point3f const *position = &vehicle->position;

						object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
						if (lower != 0.0f && lower > position->z)
							linear_velocity.k = (lower - position->z) * rate + linear_velocity.k * damping;
						if (upper != 0.0f && position->z > upper)
							linear_velocity.k = (upper - position->z) * rate + linear_velocity.k * damping;
						if (radius != 0.0f)
						{
							vector3f offset;
							real distance_squared;

							vector3d_from_points3d(position, &bsp->center, &offset);

							distance_squared = length_sq3f(&offset);

							if (distance_squared > radius * radius)
							{
								real distance = (real)sqrt(distance_squared);

								vector3f_scale(&offset, (distance - radius) / distance * rate, &offset);
								linear_velocity.k *= damping;
								vector3f_add(&linear_velocity, &offset, &linear_velocity);
							}
						}
						object_change_velocities_and_wake(vehicle_index, &linear_velocity, NULL);
					}
				}
			}

			if (g_current_game_options->mode != 4 && TEST_FIELD_BIT(((s_vehicle_flag_bits const *)&definition->flags)->can_damage_falling_riders))
			{
				byte *globals = *(byte **)((byte *)g_globals_tag + 0x144);

				object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
				if (0.0f - *(real *)(globals + 0x5c) > linear_velocity.k)
				{
					long child_index = vehicle->first_child_index;

					while (child_index != NONE)
					{
						s_vehicle *child = VEHICLE_GET(child_index);

						if (((1 << child->object_type) & 1) && !TEST_FIELD_BIT(VEHICLE_WORD_BITS(child->vitality_flags)->tracks_root_motion))
						{
							s_damage_event damage;

							damage.material_index = NONE;
							damage_event_initialize(&damage, *(long *)(globals + 0x28));
							damage_apply_to_object(&damage, child_index, NONE, NONE, NONE, NULL);
						}
						child_index = child->next_object_index;
					}
				}
			}

			SET_FLAG(vehicle->unit_flags, 23, vehicle->control_flags & 1);
			if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(vehicle->unit_flags)->is_crouch_held))
			{
				if (1.0f > vehicle->boost)
				{
					vehicle->boost += definition->boost_rate * g_game_time_globals->rate;
					vehicle->boost = MIN(vehicle->boost, 1.0f);
					changed = true;
				}
			}
			else if (vehicle->boost > 0.0f)
			{
				vehicle->boost -= definition->boost_rate * g_game_time_globals->rate;
				vehicle->boost = MAX(vehicle->boost, 0.0f);
				changed = true;
			}

			bool fast = fabs(vehicle->speed) >= definition->region_switch_speed;
			bool alternate = TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_handbrake_engaged);
			bool lights_change = alternate ? fast != TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->has_masked_fast_regions) :
				fast != TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->has_fast_regions);

			if (lights_change)
			{
				dword mask = fast ? 0xffffffff : 0;

				if (alternate)
				{
					long i = 0;

					while (i < definition->physics.contact_count)
					{
						s_vehicle_contact_definition *light = &definition->physics.contacts[i];

						if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(light->flags)->brakes_on_reverse) && light->region_index != NONE)
							mask &= ~(1 << light->region_index);
						i++;
					}
				}
				object_set_region_state_flag(vehicle_index, NONE, 0, mask);
				if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_handbrake_engaged))
				{
					word_flags_set((word *)&vehicle->driving_flags, 1, fast);
					word_flags_set((word *)&vehicle->driving_flags, 0, false);
				}
				else
				{
					word_flags_set((word *)&vehicle->driving_flags, 1, false);
					word_flags_set((word *)&vehicle->driving_flags, 0, fast);
				}
			}
		}
	}

	bool unattached = false;

	if (vehicle->parent_object_index == NONE &&
		(vehicle->havok_component_index == NONE || !TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->body_state_flags)->is_at_rest)))
	{
		unattached = true;
	}
	if ((unit_animation_base_is_unfinished(vehicle_index) && unit_animation_get_name(vehicle_index) != 0x400000c) || unattached)
	{
		changed = true;
		object_request_late_update(vehicle_index);
	}

	long names[3];

	memset(names, 0, sizeof(names));
	names[0] = 0x7000101;
	names[1] = 0x7000101;

	bool result = unit_action_advance_active_requests(vehicle_index);

	result |= unit_animation_advance_channels(vehicle_index, names);
	vehicle->ground_surface_index = NONE;
	vehicle->unknown3c4 = NONE;
	vehicle->ground_object_index = NONE;
	vehicle->ground_node_index = NONE;
	object_get_center_of_mass(vehicle_index, &vehicle->support_position);
	result |= changed;
	return result;
}

/* Sets the ground material of all sixteen contacts to none. Returns state to match the original's code. */
// @retail 0xf06c0
s_vehicle_physics_state *vehicle_clear_contact_materials(s_vehicle_physics_state *state)
{
	s_vehicle_contact *contact = state->contacts;
	short i;

	for (i = 16; i; i--)
	{
		contact->material_index = NONE;
		contact++;
	}
	return state;
}

/* the node transforms that the vehicle's animations are sampled into */
struct s_vehicle_animation_sample
{
	long node_count;
	real_quaternion_transform *transforms;
	dword const *node_mask;
};

typedef void (__stdcall *vehicle_animation_value_callback)(long vehicle_index, s_graph_tag *graph,
	c_animation_channel *channel, real ratio, real pitch, real weight, void *user);

/* Samples one of the vehicle's value-driven animations: an aiming screen with the value as its yaw, any other
   animation at the frame that the value, 0 to 1, stands for. */
// @retail 0xf06e0
void __stdcall vehicle_sample_animation_value(long vehicle_index, s_graph_tag *graph, c_animation_channel *channel, real ratio,
	real pitch, real weight, void *user)
{
	s_vehicle_animation_sample *sample = (s_vehicle_animation_sample *)user;
	s_animation *animation = NULL;

	if (channel->animation_id.index != NONE)
	{
		animation = animation_graph_resolve_and_request(graph_tag_get(channel->graph_tag_index), channel->animation_id);
	}
	if (animation->blend_screen != NONE)
	{
		channel->sample_aiming(ratio, pitch, weight, sample->node_mask, sample->node_count, sample->transforms);
	}
	else
	{
		channel->sample_ratio(ratio, weight, sample->node_count, sample->transforms, sample->node_mask);
	}
}

bool animation_graph_next_suspension(s_graph_iterator3c *iterator, s_graph_tag *graph);

/* Maps a speed to 0 to 1 for an animation: 0.5 at rest, 1 at the definition's full speed forward. */
PRIVATE __forceinline real vehicle_speed_fraction(real speed, byte const *definition)
{
	real reverse_limit = *(real *)(definition + 0x1f8);
	real forward_limit = *(real *)(definition + 0x1f4);
	real result = 0.5f;

	if (speed > 0.0f)
	{
		if (forward_limit > 0.0f)
		{
			result = speed / forward_limit * 0.5f;
			result += 0.5f;
		}
	}
	else if (reverse_limit > 0.0f)
	{
		result = speed / reverse_limit * 0.5f;
		result += 0.5f;
	}
	return PIN(result, 0.0f, 1.0f);
}

/* Hands each of the vehicle's value-driven animations to the callback with its value. The driving overlays
   show, in their order, the steering angle, the sideways speed, the speed of the controls, the real forward
   speed, the turning of the wheels and that of the wheels the handbrake stops. Then come the suspension
   animations and three overlays for the acceleration in the seats. The overlays are looked up again only
   when the animation graph changes. */
// @retail 0xf0760
void __stdcall vehicle_visit_animation_values(long vehicle_index, vehicle_animation_value_callback callback, void *user)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	s_graph_tag *graph = (s_graph_tag *)g_tag_instances[*(long *)(g_tag_instances[
		((s_object_definition const *)definition)->model.tag_index & 0xffff].bytes + 4) & 0xffff].bytes;
	vector3f linear_velocity;

	object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
	if (graph && VEHICLE_GET(vehicle_index)->animation_state_offset != NONE)
	{
		vector3f const *forward = &vehicle->forward;
		s_animation_state *state = vehicle_animation_state_get(vehicle);
		c_animation_channel channel;
		long i;

		if (state->graph_tag_index != vehicle->animation_graph_index && state->current_weapon_class != NONE && state->current_weapon_type != NONE)
		{
			vehicle->animation_graph_index = state->graph_tag_index;
			VEHICLE_OVERLAY(vehicle, 0) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x8000078);
			VEHICLE_OVERLAY(vehicle, 1) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x4000079);
			VEHICLE_OVERLAY(vehicle, 2) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x800007a);
			VEHICLE_OVERLAY(vehicle, 3) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x800007b);
			VEHICLE_OVERLAY(vehicle, 4) = state->overlay_find_for_class(0x7000101, 0x7000101, 0xc00007d);
			VEHICLE_OVERLAY(vehicle, 5) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x110005c9);
			for (i = 0; i < 3; i++)
			{
				VEHICLE_OVERLAY41C(vehicle, i) = state->overlay_kind_get(i);
			}
		}
		if (VEHICLE_OVERLAY(vehicle, 0).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 0), 0))
		{
			callback(vehicle_index, graph, &channel, vehicle->steering_angle, 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 1).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 1), 0))
		{
			vector3f left;

			cross3f(&vehicle->up, &vehicle->forward, &left);
			callback(vehicle_index, graph, &channel,
				((left.k * linear_velocity.k + linear_velocity.j * left.j + left.i * linear_velocity.i) /
					*(real *)(definition + 0x1f4) + 1.0f) * 0.5f,
				0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 2).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 2), 0))
		{
			callback(vehicle_index, graph, &channel, vehicle_speed_fraction(vehicle->speed, definition), 0.0f, 1.0f,
				user);
		}
		if (VEHICLE_OVERLAY(vehicle, 3).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 3), 0))
		{
			real speed = forward->k * linear_velocity.k;

			speed += forward->j * linear_velocity.j;
			speed += linear_velocity.i * forward->i;

			callback(vehicle_index, graph, &channel, vehicle_speed_fraction(speed, definition), 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 4).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 4), 0))
		{
			callback(vehicle_index, graph, &channel, *(real *)(definition + 0x20c) > 0.0f ?
				vehicle->wheel_spin / *(real *)(definition + 0x20c) : 0.0f, 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 5).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 5), 0))
		{
			callback(vehicle_index, graph, &channel, *(real *)(definition + 0x20c) > 0.0f ?
				vehicle->braked_wheel_spin / *(real *)(definition + 0x20c) : 0.0f, 0.0f, 1.0f, user);
		}

		{
			s_graph_iterator3c iterator;
			c_animation_channel function_channel;

			while (animation_graph_next_suspension(&iterator, graph_tag_get(state->graph_tag_index)))
			{
				if (state->channel_play(&function_channel, iterator.animation_id, 0))
				{
					char value = ((char *)vehicle->suspension_compression)[iterator.index];

					callback(vehicle_index, graph, &function_channel,
						value == NONE ? 1.0f : (byte)value * (1.0f / 255.0f), 0.0f, 1.0f, user);
				}
			}
		}
		for (i = 0; i < 3; i++)
		{
			if (VEHICLE_OVERLAY41C(vehicle, i).valid())
			{
				real value = vehicle->smoothed_seat_acceleration[i] * 0.5f;

				value += 0.5f;
				value = PIN(value, 0.0f, 1.0f);

				if (state->channel_play(&channel, VEHICLE_OVERLAY41C(vehicle, i), 0))
				{
					callback(vehicle_index, graph, &channel, value, 0.0f, 1.0f, user);
				}
			}
		}
	}
}

/* Adds the vehicle's value-driven animations to the node transforms. */
// @retail 0xf0f50
void __stdcall vehicle_adjust_node_orientations(long vehicle_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	s_vehicle_animation_sample sample;

	sample.node_count = node_count;
	sample.transforms = transforms;
	sample.node_mask = node_mask;
	vehicle_visit_animation_values(vehicle_index, vehicle_sample_animation_value, &sample);
}

/* Whether the definition marks the vehicle as one that AI actors keep out of the way of. */
// @retail 0xf0f90
bool vehicle_is_ai_collision_hazard(long vehicle_index)
{
	bool result = (*(dword *)(VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index)) + 0x1ec) >> 7) & 1;
	return result;
}

void havok_component_remove_from_world(s_havok_component *component);
void __stdcall havok_component_release_bodies(s_havok_component *component);
void havok_component_build_for_object(long component_index);
void havok_component_add_to_world(s_havok_component *component);

/* Turns the fixed motion of a vehicle on or off; while it is on, the update leaves out the physics of the
   vehicle's type. A change builds the physics bodies again. */
// @retail 0xf0fd0
void vehicle_set_fixed_motion(long vehicle_index, bool set)
{
	if (vehicle_index != NONE)
	{
		s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
		bool was_set = (vehicle->driving_flags >> 2) & 1;

		if (set)
		{
			((s_vehicle_word_flag_bits *)&vehicle->driving_flags)->has_fixed_motion = true;
		}
		else
		{
			((s_vehicle_word_flag_bits *)&vehicle->driving_flags)->has_fixed_motion = false;
		}
		if (was_set != set && vehicle->havok_component_index != NONE)
		{
			s_havok_component *component = havok_component_get(vehicle->havok_component_index);
			bool active = TEST_FIELD_BIT(component->is_in_world);

			if (active)
			{
				havok_component_remove_from_world(component);
			}
			havok_component_release_bodies(component);
			havok_component_build_for_object(vehicle->havok_component_index);
			if (active)
			{
				havok_component_add_to_world(component);
			}
		}
	}
}

/* the collision result as vehicle_get_ground_location reads it (0x5c bytes) */
struct s_vehicle_ground_collision
{
	byte unknown00[8];
	point3f point;
	byte unknown14[0x24 - 0x14];
	short material_type;
	byte unknown26[0x3c - 0x26];
	long structure_index;
	long object_index;
	byte unknown44[4];
	long node_index;
	byte unknown4c[4];
	long surface_index;
	byte unknown54[0x5c - 0x54];
};

struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
point3f *object_get_world_position(long object_index, point3f *result);
long pathfinding_find_contact_sector(long a, long b, long object_index, long c, point3f const *point);
extern vector3f *g_real_math_down3d;

/* Finds the ground under a vehicle of a type that drives on it, with a ray from just above its position
   straight down, once a tick at most. Gives the surface (location), the pathfinding sector (unknown3c0), the
   point, and the object (unknown3c8) and node (unknown3cc) that the vehicle stands on; each may be null. For
   other types, and when the ray finds nothing, the point is the vehicle's position and the rest is NONE. */
// @retail 0xf1070
void vehicle_get_ground_location(long vehicle_index, long *location, long *unknown3c0, point3f *point, long *unknown3c8,
	long *unknown3cc)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);

	switch (*(short *)(definition + 0x1f0))
	{
	case 0:
	case 1:
	case 4:
	case 6:
		if (g_game_time_globals->game_time > vehicle->ground_query_time)
		{
			s_vehicle_ground_collision collision;
			point3f origin;
			vector3f vector;

			vehicle->ground_query_time = g_game_time_globals->game_time;
			collision.material_type = NONE;
			object_get_world_position(vehicle_index, &origin);
			origin.x += g_real_math_up3d->i * 0.4f;
			origin.y += g_real_math_up3d->j * 0.4f;
			origin.z += g_real_math_up3d->k * 0.4f;
			vector.i = g_real_math_down3d->i * 2.0f;
			vector.j = g_real_math_down3d->j * 2.0f;
			vector.k = g_real_math_down3d->k * 2.0f;
			if (!collision_trace_line(0x84000d, &origin, &vector, NONE, NONE, (s_collision_test_result *)&collision))
			{
				break;
			}
			vehicle->support_position = collision.point;
			vehicle->ground_surface_index = collision.surface_index;
			vehicle->ground_object_index = collision.object_index;
			vehicle->ground_node_index = collision.node_index;
			if (collision.surface_index != NONE)
			{
				vehicle->ground_sector_index = pathfinding_find_contact_sector(collision.structure_index, collision.surface_index, collision.object_index, collision.node_index,
					&collision.point);
			}
			else
			{
				vehicle->ground_sector_index = NONE;
			}
		}
		if (point)
		{
			*point = vehicle->support_position;
		}
		if (location)
		{
			*location = vehicle->ground_surface_index;
		}
		if (unknown3c8)
		{
			*unknown3c8 = vehicle->ground_object_index;
		}
		if (unknown3cc)
		{
			*unknown3cc = vehicle->ground_node_index;
		}
		if (unknown3c0)
		{
			*unknown3c0 = vehicle->ground_sector_index;
		}
		return;
	}
	if (point)
	{
		object_get_world_position(vehicle_index, point);
	}
	if (location)
	{
		*location = NONE;
	}
	if (unknown3c8)
	{
		*unknown3c8 = NONE;
	}
	if (unknown3c0)
	{
		*unknown3c0 = NONE;
	}
	if (unknown3cc)
	{
		*unknown3cc = NONE;
	}
}

/* Whether the vehicle can be moved together with a player: any but a type 6 vehicle, which does not drive. */
// @retail 0xf12e0
bool vehicle_can_relocate_with_player(long vehicle_index)
{
	bool result = false;

	if (*(short *)(VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index)) + 0x1f0) != 6)
	{
		result = true;
	}
	return result;
}

/* Whether the vehicle is destroyed and of a kind that no longer runs then: type 5, or type 4 with the
   specific type 1. The type is read again at each test to match the original's code. */
// @retail 0xf1320
bool vehicle_is_disabled_by_damage(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	bool flagged = TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->vitality_flags)->has_fixed_motion);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool result = false;

	if (flagged)
	{
		if ((*(short *)(definition + 0x1f0) == 4 && *(short *)(definition + 0x218) == 1) || *(short *)(definition + 0x1f0) == 5)
		{
			result = true;
		}
	}
	return result;
}

/* A gear's torque over the angular velocity of the engine: from min_torque it rises to max_torque at
   peak_torque_scale of the full angular velocity, then falls to the torque at the full angular velocity and
   on toward the one at twice that. */
struct s_vehicle_torque_curve
{
	real min_torque;
	real max_torque;
	real peak_torque_scale;
	real past_peak_torque_exponent;
	real torque_at_max_angular_velocity;
	real torque_at_2x_max_angular_velocity;
};

/* A gear of the vehicle definition (0x44 bytes). The times are in seconds; the two shift scales are parts of
   the engine's full angular velocity. Gear 0 is the reverse gear. */
struct s_vehicle_gear
{
	s_vehicle_torque_curve loaded;
	s_vehicle_torque_curve cruising;
	real min_time_to_upshift;
	real engine_upshift_scale;
	real gear_ratio;
	real min_time_to_downshift;
	real engine_downshift_scale;
};

#define VEHICLE_MAX_ANGULAR_VELOCITY(definition) (*(real *)((definition) + 0x264))
#define VEHICLE_GEAR_COUNT(definition) (*(long *)((definition) + 0x268))
#define VEHICLE_GEARS(definition) (*(s_vehicle_gear **)((definition) + 0x26c))

/* Gives the acceleration (velocity) that turns the velocity b into a within value seconds, with its length
   capped. The cap goes from limit to aligned_limit as the acceleration lines up with a. */
// @retail 0xf1380
void __stdcall vehicle_compute_limited_acceleration(vector3f const *b, vector3f const *a, vector3f *velocity, real aligned_limit,
	real limit, real value)
{
	real scale;
	real dot;
	real length_squared;

	velocity->i = a->i - b->i;
	velocity->j = a->j - b->j;
	velocity->k = a->k - b->k;
	scale = 1.0f / value;
	velocity->i *= scale;
	value = velocity->i;
	velocity->j *= scale;
	velocity->k *= scale;
	dot = a->j * velocity->j + a->k * velocity->k + a->i * velocity->i;
	if (dot > 0.0001f)
	{
		aligned_limit = dot * dot / (velocity->k * velocity->k + velocity->j * velocity->j + velocity->i * velocity->i) /
			(a->j * a->j + a->k * a->k + a->i * a->i) * (aligned_limit - limit) + limit;
	}
	else
	{
		aligned_limit = limit;
	}
	length_squared = velocity->k * velocity->k + velocity->j * velocity->j + velocity->i * velocity->i;
	if (length_squared > aligned_limit * aligned_limit)
	{
		real factor = aligned_limit / (real)sqrt(length_squared);

		velocity->i = value * factor;
		velocity->j *= factor;
		velocity->k *= factor;
	}
}

/* Returns the ratio of one of the vehicle's gears, 0 for NONE. */
// @retail 0xf14f0
real vehicle_get_gear_ratio(short gear, long vehicle_index)
{
	long index = gear;

	if (index != NONE)
	{
		return VEHICLE_GEARS(VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index)))[index].gear_ratio;
	}
	return 0.0f;
}

/* Returns the torque of a curve at an angular velocity of the engine. */
// @retail 0xf15d0
real vehicle_evaluate_torque_curve(long vehicle_index, s_vehicle_torque_curve const *curve, real angular_velocity)
{
	byte *definition = VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index));
	real peak_scale = 0.001f > curve->peak_torque_scale ? 0.001f : curve->peak_torque_scale;
	real peak = VEHICLE_MAX_ANGULAR_VELOCITY(definition) * peak_scale;

	if (peak > angular_velocity)
	{
		if (peak > 0.001f)
		{
			return (curve->max_torque - curve->min_torque) / peak * angular_velocity + curve->min_torque;
		}
		return 0.0f;
	}
	if (angular_velocity >= VEHICLE_MAX_ANGULAR_VELOCITY(definition))
	{
		real slope = (curve->torque_at_2x_max_angular_velocity - curve->torque_at_max_angular_velocity) /
			VEHICLE_MAX_ANGULAR_VELOCITY(definition);

		return curve->torque_at_max_angular_velocity - VEHICLE_MAX_ANGULAR_VELOCITY(definition) * slope +
			slope * angular_velocity;
	}
	else
	{
		real result;
		real range = VEHICLE_MAX_ANGULAR_VELOCITY(definition) - peak;

		if ((range >= 0.0f ? range : 0.0f - range) > 0.0001f)
		{
			real slope = (curve->torque_at_max_angular_velocity - curve->max_torque) / range;
			real intercept = curve->max_torque - slope * peak;

			if ((curve->max_torque >= 0.0f ? curve->max_torque : 0.0f - curve->max_torque) > 0.001f)
			{
				real torque = curve->max_torque;
				real fraction = (slope * angular_velocity + intercept) / torque;

				if (PIN(fraction, 0.0f, 1.0f) == fraction)
				{
					fraction = (real)pow(fraction, curve->past_peak_torque_exponent);
				}
				result = fraction * torque;
			}
			else result = 0.0f;
		}
		else result = 0.0f;
		return result;
	}
	return 0.0f;
}

/* Returns the torque of a gear at an angular velocity of the engine, blended between its cruising and loaded
   curves by the load of the engine. */
// @retail 0xf1540
real __stdcall vehicle_get_gear_torque(long vehicle_index, short gear, real angular_velocity)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_gear *definition_gear = &VEHICLE_GEARS(VEHICLE_DEFINITION_GET(vehicle))[gear];
	real cruising = vehicle_evaluate_torque_curve(vehicle_index, &definition_gear->cruising, angular_velocity) *
		(1.0f - vehicle->engine_load);

	return cruising + vehicle_evaluate_torque_curve(vehicle_index, &definition_gear->loaded, angular_velocity) * vehicle->engine_load;
}

/* Chooses the gear to shift to: neutral (NONE) when the engine turns slowly without throttle, and for
   vehicles of type 1 the reverse gear (0) or gear 1 as the throttle points, or the next gear up or down at
   the engine's shift points. braking is volatile to match the original's code. */
// @retail 0xf1740
short __stdcall vehicle_select_gear(long vehicle_index, real throttle_input)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	s_game_time_globals *time = g_game_time_globals;
	volatile bool braking;

	if (vehicle->brake_ticks && (0.5f > vehicle->brake_ticks * time->rate || (vehicle->control_flags & 2)))
	{
		braking = true;
	}
	else
	{
		braking = false;
	}
	char current = vehicle->gear;
	short gear = current;

	if (VEHICLE_MAX_ANGULAR_VELOCITY(definition) >= 0.001f)
	{
		real throttle = braking ? 0.0f : throttle_input;
		real angular_velocity = vehicle->engine_angular_velocity;
		real ratio = PIN(angular_velocity / VEHICLE_MAX_ANGULAR_VELOCITY(definition), 0.0f, 1.0f);

		if (throttle == 0.0f)
		{
			if (VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 0.25f > angular_velocity ||
				(vehicle->driver_index == NONE && vehicle->time_in_gear_ticks * time->rate > 1.0f))
			{
				gear = NONE;
				goto done;
			}
		}
		else if (*(short *)(definition + 0x1f0) == 1)
		{
			if (0.0f > throttle)
			{
				if (!braking)
				{
					gear = 0;
					goto done;
				}
			}
			else if (current < 1)
			{
				if (!braking)
				{
					gear = 1;
					goto done;
				}
			}
			else
			{
				s_vehicle_gear *definition_gear = &VEHICLE_GEARS(definition)[current];

				if (vehicle->upshift_ticks * time->rate > definition_gear->min_time_to_upshift && throttle >= ratio &&
					ratio > definition_gear->engine_upshift_scale)
				{
					long higher = current + 1;
					if (higher < 1)
					{
						higher = 1;
					}
					else if (higher > VEHICLE_GEAR_COUNT(definition) - 1)
					{
						higher = VEHICLE_GEAR_COUNT(definition) - 1;
					}
					gear = (short)higher;
				}
				if (vehicle->downshift_ticks * time->rate > definition_gear->min_time_to_downshift &&
					definition_gear->engine_downshift_scale > ratio)
				{
					if (gear <= 0)
					{
						gear = 1;
						goto done;
					}
					long lower = current - 1;

					gear = (short)PIN(lower, 1, VEHICLE_GEAR_COUNT(definition) - 1);
				}
			}
		}
	}
done:
	return gear;
}

bool vehicle_is_braking(long vehicle_index);

/* Runs the vehicle's engine for a tick. The load follows the throttle, which counts as zero while the
   vehicle shifts or brakes. A new gear engages after 0.05 seconds, or at once from neutral or when it
   changes the direction. The torque of the gear and the load of the wheels then change the engine's angular
   velocity; in neutral it dies away. */
// @retail 0xf1950
void __stdcall vehicle_update_engine(long vehicle_index, real throttle_input, short new_gear)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);

	if (VEHICLE_MAX_ANGULAR_VELOCITY(definition) > 0.001f)
	{
		real throttle = !vehicle->shift_ticks && !vehicle_is_braking(vehicle_index) ? throttle_input : 0.0f;

		real gear_ratio = vehicle_get_gear_ratio(vehicle->gear, vehicle_index);
		real engine;

		if (VEHICLE_MAX_ANGULAR_VELOCITY(definition) * -0.5f > vehicle->engine_angular_velocity)
		{
			engine = VEHICLE_MAX_ANGULAR_VELOCITY(definition) * -0.5f;
		}
		else if (vehicle->engine_angular_velocity > VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 1.5f)
		{
			engine = VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 1.5f;
		}
		else
		{
			engine = vehicle->engine_angular_velocity;
		}
		engine /= VEHICLE_MAX_ANGULAR_VELOCITY(definition);

		bool reversed = new_gear != -2 && (new_gear >= 1) != (vehicle->gear >= 1);

		vehicle->engine_load += (throttle - engine) * (g_game_time_globals->rate * 45.454544f);
		vehicle->engine_load = PIN(vehicle->engine_load, 0.0f, 1.0f);
		if (reversed || (vehicle->gear == NONE && new_gear != vehicle->gear))
		{
			vehicle->gear = (char)new_gear;
			vehicle->pending_gear = (char)0xfe;
			vehicle->time_in_gear_ticks = 0;
			vehicle->upshift_ticks = 0;
			vehicle->shift_ticks = 0;
			vehicle->downshift_ticks = 0;
		}
		else if (vehicle->pending_gear == (char)0xfe && new_gear == vehicle->gear)
		{
			vehicle->shift_ticks = 0;
			vehicle->time_in_gear_ticks = (byte)MIN(vehicle->time_in_gear_ticks + 1, 0xff);
			if (vehicle->gear >= 0)
			{
				s_vehicle_gear *definition_gear = &VEHICLE_GEARS(definition)[vehicle->gear];

				if (engine > definition_gear->engine_upshift_scale)
				{
					vehicle->upshift_ticks = (byte)MIN(vehicle->upshift_ticks + 1, 0xff);
				}
				else
				{
					vehicle->upshift_ticks = 0;
				}
				if (definition_gear->engine_downshift_scale > engine)
				{
					vehicle->downshift_ticks = (byte)MIN(vehicle->downshift_ticks + 1, 0xff);
				}
				else
				{
					vehicle->downshift_ticks = 0;
				}
			}
		}
		else
		{
			long delay = real_truncate(g_game_time_globals->ticks_per_second * 0.05f);

			if (delay <= 1)
			{
				delay = 1;
			}
			if (!vehicle->shift_ticks)
			{
				vehicle->pending_gear = (char)new_gear;
				vehicle->shift_ticks = 1;
			}
			else if (vehicle->shift_ticks == delay)
			{
				vehicle->gear = vehicle->pending_gear;
				vehicle->pending_gear = (char)0xfe;
				vehicle->time_in_gear_ticks = 0;
				vehicle->upshift_ticks = 0;
				vehicle->shift_ticks = 0;
				vehicle->downshift_ticks = 0;
			}
			else
			{
				vehicle->shift_ticks++;
			}
		}
		if (vehicle->gear >= 0)
		{
			real torque = vehicle_get_gear_torque(vehicle_index, vehicle->gear, vehicle->engine_angular_velocity);
			real angular_velocity = vehicle->engine_angular_velocity +
				(vehicle->load_torque * gear_ratio + torque) / *(real *)(definition + 0x260) * g_game_time_globals->rate;

			vehicle->engine_angular_velocity = angular_velocity;
			vehicle->engine_angular_velocity = PIN(angular_velocity, VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 0.05f,
				VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 1.3f);
		}
		else
		{
			vehicle->engine_angular_velocity *= 0.95f;
		}
	}
}

/* Takes over the torque with which the wheels load the engine, and holds the upshift timer at zero while no
   contact touches the ground. */
// @retail 0xf1c80
void vehicle_update_engine_feedback(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	long count;
	long i;

	vehicle->load_torque = state->wheel_speed;
	count = state->definition->contact_count;
	for (i = 0; i < count; i++)
	{
		if (state->contacts[i].is_touching_ground)
		{
			return;
		}
	}
	vehicle->upshift_ticks = 0;
}

real vehicle_get_parking_brake_strength(long vehicle_index);
void vehicle_update_idle_timer(long vehicle_index);

/* The physics of type 0 vehicles, which steer by driving their two sides at different speeds. Contacts with
   an even index are on the left. A full turn drives the sides against each other. */
// @retail 0xf1cd0
void __stdcall vehicle_update_differential_drive(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_game_time_globals->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real magnitude = (real)sqrt(vehicle->throttle * vehicle->throttle + vehicle->steering * vehicle->steering +
		vehicle->lift_input * vehicle->lift_input);
	real maximum_turn = 0.001f > *(real *)(definition + 0x22c) ? 0.001f : *(real *)(definition + 0x22c);
	real turn = vehicle->turn / maximum_turn;
	real gear_throttle = MIN(magnitude, 1.0f);
	real engine_throttle = MIN(magnitude, 1.0f);
	real torque;
	real torque_magnitude;
	real left;
	real right;
	long i;

	vehicle_update_engine(vehicle_index, engine_throttle, vehicle_select_gear(vehicle_index, gear_throttle));
	short gear = vehicle->gear;
	if (gear == NONE)
		torque = 0.0f;
	else
		torque = vehicle_get_gear_ratio(gear, vehicle_index) * VEHICLE_GET(vehicle_index)->engine_angular_velocity;
	torque_magnitude = torque >= 0.0f ? torque : 0.0f - torque;

	left = (1.0f - (turn >= 0.0f ? turn : 0.0f - turn)) * torque - torque_magnitude * turn;
	right = (1.0f - (turn >= 0.0f ? turn : 0.0f - turn)) * torque + torque_magnitude * turn;
	for (i = 0; i < state->definition->contact_count; i++)
	{
		state->contacts[i].torque = (i & 1) ? right : left;
	}
	/* the turning of each side for the animation, kept within the definition's period */
	vehicle->left_wheel_spin += left * dt;
	vehicle->left_wheel_spin = *(real *)(definition + 0x20c) > 0.001f ?
		(real)fmod(vehicle->left_wheel_spin > 0.0f ? vehicle->left_wheel_spin : vehicle->left_wheel_spin + *(real *)(definition + 0x20c),
			*(real *)(definition + 0x20c)) : 0.0f;
	vehicle->right_wheel_spin += right * dt;
	vehicle->right_wheel_spin = *(real *)(definition + 0x20c) > 0.001f ?
		(real)fmod(vehicle->right_wheel_spin > 0.0f ? vehicle->right_wheel_spin : vehicle->right_wheel_spin + *(real *)(definition + 0x20c),
			*(real *)(definition + 0x20c)) : 0.0f;
	vehicle_apply_physics_step(vehicle_index, state, vehicle_get_parking_brake_strength(vehicle_index), NULL, NULL);
	vehicle_update_engine_feedback(vehicle_index, state);
	vehicle_update_idle_timer(vehicle_index);
}

void vehicle_update_brake_timer(long vehicle_index);
matrix3x3 *matrix3x3_from_quaternion(matrix3x3 *out, quaternionf const *q);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

/* Turns a wheel on by delta and keeps it within the definition's period. */
PRIVATE inline void vehicle_wheel_spin_wrap(real *spin, real delta, real const *period)
{
	*spin += delta;
	*spin = *period > 0.001f ? (real)fmod(*spin, *period) : 0.0f;
	if (0.0f > *spin)
	{
		*spin += *period;
	}
}

/* Turns a contact about its up axis; sine and cosine are those of half the steering angle. */
PRIVATE inline void vehicle_contact_steer(s_vehicle_physics_state *state, s_vehicle_contact *contact, real sine,
	real cosine, quaternionf *rotation)
{
	rotation->i = 0.0f;
	rotation->j = 0.0f;
	rotation->k = sine;
	rotation->w = cosine;
	matrix3x3_from_quaternion(&contact->matrix.rotation, rotation);
	contact->matrix.position.x = 0.0f;
	contact->matrix.position.y = 0.0f;
	contact->matrix.position.z = 0.0f;
	contact->matrix.scale = 1.0f;
	matrix4x3_concatenate(&state->matrix, &contact->matrix, &contact->matrix);
}

/* The physics of type 1 vehicles, which steer with their wheels. The engine drives every contact alike, the
   brake locks them all, and those that steer are turned. */
// @retail 0xf1f80
void __stdcall vehicle_update_wheel_drive(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_game_time_globals->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real half_angle = vehicle->steering_angle * 0.5f;
	real cosine = (real)cos(half_angle);
	real sine = (real)sin(half_angle);
	bool braking;
	real torque;
	long i;

	vehicle_update_brake_timer(vehicle_index);

	if (VEHICLE_GET(vehicle_index)->brake_ticks && (0.5f > VEHICLE_GET(vehicle_index)->brake_ticks * g_game_time_globals->rate ||
		(VEHICLE_GET(vehicle_index)->control_flags & 2)))
	{
		braking = true;
	}
	else
	{
		braking = false;
	}

	real throttle = vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle;

	vehicle_update_engine(vehicle_index, throttle, vehicle_select_gear(vehicle_index, vehicle->throttle));
	if (braking)
	{
		torque = 0.0f;
	}
	else
	{
		short gear = vehicle->gear;
		real gear_torque;

		if (gear == NONE)
		{
			gear_torque = 0.0f;
		}
		else
		{
			gear_torque = vehicle_get_gear_ratio(gear, vehicle_index) * VEHICLE_GET(vehicle_index)->engine_angular_velocity;
		}
		torque = gear_torque;
	}
	for (i = 0; i < state->definition->contact_count; i++)
	{
		s_vehicle_contact_definition *contact_definition = &state->definition->contacts[i];
		s_vehicle_contact *contact = &state->contacts[i];
		quaternionf rotation;
		bool turn_left = TEST_FIELD_BIT((contact_definition->flags >> 2) & 1);
		bool turn_right = TEST_FIELD_BIT((contact_definition->flags >> 3) & 1);

		state->contacts[i].torque = torque;
		if (braking)
		{
			contact->is_locked = true;
		}
		if (turn_left)
		{
			vehicle_contact_steer(state, contact, sine, cosine, &rotation);
		}
		else if (turn_right)
		{
			vehicle_contact_steer(state, contact, 0.0f - sine, cosine, &rotation);
		}
		else
		{
			contact->matrix.rotation = state->matrix.rotation;
		}
	}
	vehicle_apply_physics_step(vehicle_index, state, vehicle_get_parking_brake_strength(vehicle_index), NULL, NULL);
	vehicle_update_engine_feedback(vehicle_index, state);
	vehicle_update_idle_timer(vehicle_index);

	real spin = torque * dt;

	vehicle_wheel_spin_wrap(&vehicle->wheel_spin, spin, (real const *)(definition + 0x20c));
	if (!(TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_handbrake_engaged)))
	{
		vehicle_wheel_spin_wrap(&vehicle->braked_wheel_spin, spin, (real const *)(definition + 0x20c));
	}
}

void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
quaternionf *quaternion_from_matrix3x3(matrix3x3 const *matrix, quaternionf *out);
void quaternion_get_angle_and_axis(quaternionf const *q, real *angle, vector3f *axis);

/* Returns the absolute value of a real. */
PRIVATE inline real vehicle_magnitude(real value)
{
	return value >= 0.0f ? value : 0.0f - value;
}

/* Returns a damping force against a speed, at most the speed times ticks. */
PRIVATE __forceinline real vehicle_friction(real speed, real friction, real scale, real ticks)
{
	real direction = speed > 0.0f ? 1.0f : -1.0f;
	real magnitude = speed >= 0.0f ? speed : 0.0f - speed;
	real force = scale * (friction >= 0.0f ? friction : 0.0f - friction) * direction;
	real limit = magnitude * ticks;

	return PIN(0.0f - force, 0.0f - limit, limit);
}

/* how much faster a hovering vehicle of the specific type 4 may turn while control flag 0x1000 is set */
real g_vehicle_hover_turn_boost_scale = 2.5f;

/* The limits of a speed in the vehicle definition, forward or left (maximum) and in reverse or right
   (minimum), and the rates at which it changes away from zero and back. */
struct s_vehicle_rates
{
	real maximum;
	real minimum;
	real acceleration;
	real deceleration;
};

/* The vehicle definition as the physics of types 3, 4 and 5 reads it. maximum_steering and maximum_turn_rate
   are in degrees, unmanned_pitch is in radians. lift is the scale of vehicle_scale_impulse. */
struct s_vehicle_hover_definition
{
	byte unknown000[0x1d0];
	real boost_scale;
	byte unknown1d4[0x1f4 - 0x1d4];
	s_vehicle_rates speed;
	real maximum_steering;
	byte unknown208[0x210 - 0x208];
	real maximum_turn_rate;
	byte unknown214[0x218 - 0x214];
	short specific_type;
	byte unknown21a[0x22c - 0x21a];
	s_vehicle_rates slide;
	byte unknown23c[0x24c - 0x23c];
	real unmanned_pitch;
	byte unknown250[0x270 - 0x250];
	real turn_torque_scale;
	byte unknown274[0x27c - 0x274];
	real idle_friction_scale;
	real traction;
	byte unknown284[0x2e0 - 0x284];
	real lift;
	byte unknown2e4[0x2e8 - 0x2e4];
	long friction_point_count;
	struct s_vehicle_friction_point *grip_points;
};

/* A hover point of the vehicle definition. With bit 0 of flags set, strengths tells how much its lift
   flickers in each damage state of a region. */
struct s_vehicle_friction_point
{
	byte unknown00[4];
	dword flags;
	byte unknown08[0x32 - 0x8];
	short region_index;
	byte unknown34[4];
	real strengths[5];
};

/* the record of one of the object's regions (the last output of object_get_region_arrays) */
struct s_vehicle_region
{
	char permutation;
	char state;
	byte unknown02[6];
};

#define ABSOLUTE(n) ((n) >= 0.0f ? (n) : 0.0f - (n))

PRIVATE inline void vehicle_turn_about(vector3f const *axis, real sine, real cosine, vector3f *v);

/* The physics of type 3 vehicles, which hover and fly in every direction. Forces push toward the wanted
   speeds along the direction the driver wants to face, its left and its up; crouching sinks and the brake
   control rises. A direction without input is slowed by friction. A torque turns the vehicle toward the
   wanted direction and banks it into turns. */
// @retail 0xf2360
void __stdcall vehicle_apply_hover_thrust(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_game_time_globals->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_hover_definition const *definition = (s_vehicle_hover_definition const *)VEHICLE_DEFINITION_GET(vehicle);
	real traction = definition->traction;
	real scale = TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_boosting) ?
		((definition->boost_scale - 1.0f) * unit_get_boost_fraction(vehicle_index)) + 1.0f : 1.0f;
	real maximum_speed = definition->speed.maximum * scale;
	vector3f const *forward = &vehicle->local_velocity;
	vector3f linear_velocity;
	vector3f angular_velocity;

	object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
	if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(vehicle->unit_flags)->is_crouch_held))
		vehicle->lift_input = -1.0f;
	else if (vehicle->control_flags & 2)
		vehicle->lift_input = 1.0f;

	real lift_input = vehicle->lift_input;
	real bound = (0.0f > lift_input ? definition->speed.minimum : definition->speed.maximum) * lift_input;
	vehicle_approach(&vehicle->lift_speed, (real const *)&definition->slide, bound, dt);

	real speed = vehicle->speed * scale;
	real speed_fraction = PIN(speed, -maximum_speed, maximum_speed) / maximum_speed;
	real slide_fraction = PIN(vehicle->turn, -maximum_speed, maximum_speed) / maximum_speed;
	real lift_fraction = PIN(vehicle->lift_speed, -maximum_speed, maximum_speed) / maximum_speed;

	vector3f drag;
	vector3f_assign(&drag, (speed_fraction * speed_fraction), (slide_fraction * slide_fraction), (lift_fraction * lift_fraction));
	vector3f_scale(&drag, vehicle->driver_presence, &drag);
	vector3f up;
	vector3f_assign(&up, -forward->k * forward->i, -forward->k * forward->j, 1.0f - forward->k * forward->k);
	if (normalize3d(&up) == 0.0f)
		vector3f_assign(&up, 1.0f, 0.0f, 0.0f);

	vector3f left;
	cross3f_staged(&up, forward, &left);

	real forward_speed = dot3f(&linear_velocity, forward);
	real lift_speed = dot3f(&linear_velocity, &up);
	real slide_speed = dot3f(&linear_velocity, &left);
	drag.i = (speed - forward_speed) * drag.i * traction * state->mass;
	drag.j = (vehicle->turn - slide_speed) * drag.j * traction * state->mass;
	drag.k = (vehicle->lift_speed - lift_speed) * drag.k * traction * state->mass;
	vector3f force;
	force.i = (forward->i * drag.i + up.i * drag.k) + left.i * drag.j;
	force.j = (forward->j * drag.i + up.j * drag.k) + left.j * drag.j;
	force.k = (forward->k * drag.i + up.k * drag.k) + left.k * drag.j;

	static real brake_scale = g_game_time_globals->ticks_per_second * 0.1f;

	if (vehicle->speed == 0.0f)
	{
		real sign = forward_speed > 0.0f ? 1.0f : -1.0f;
		real magnitude = ABSOLUTE(forward_speed);
		real friction = -(definition->idle_friction_scale * ABSOLUTE(definition->speed.deceleration) * sign * traction);
		real limit = magnitude * brake_scale;
		friction = PIN(friction, -limit, limit);
		vector3f push;
		vector3f_scale(forward, friction * state->mass, &push);
		vector3f_add(&force, &push, &force);
	}
	if (vehicle->turn == 0.0f)
	{
		real sign = slide_speed > 0.0f ? 1.0f : -1.0f;
		real magnitude = ABSOLUTE(slide_speed);
		real friction = -(definition->idle_friction_scale * ABSOLUTE(definition->slide.deceleration) * sign);
		real limit = magnitude * brake_scale;
		friction = PIN(friction, -limit, limit);
		friction *= state->mass;
		vector3f push;
		vector3f_scale(&left, friction, &push);
		vector3f_add(&force, &push, &force);
	}
	if (vehicle->lift_speed == 0.0f)
	{
		real sign = lift_speed > 0.0f ? 1.0f : -1.0f;
		real magnitude = ABSOLUTE(lift_speed);
		real friction = -(definition->idle_friction_scale * ABSOLUTE(definition->slide.deceleration) * sign);
		real limit = magnitude * brake_scale;
		friction = PIN(friction, -limit, limit);
		friction *= state->mass;
		vector3f push;
		vector3f_scale(&up, friction, &push);
		vector3f_add(&force, &push, &force);
	}

	real turn_rate = definition->turn_torque_scale * 15.0f;
	real maximum_turn = 2.0943952f;
	real maximum_bank = 1.5707964f;
	if (definition->specific_type == 4)
	{
		if (vehicle->control_flags & 0x1000)
			maximum_turn *= g_vehicle_hover_turn_boost_scale;
		maximum_bank = 0.78539819f;
	}

	vector2f forward2d = *(vector2f const *)forward;
	vector2f velocity2d = *(vector2f const *)&linear_velocity;
	real slide_ratio = 0.001f > definition->slide.maximum ? 0.0f : (real)(vehicle->turn / fabs(definition->slide.maximum));
	real speed_ratio = 0.001f > maximum_speed ? 0.0f : speed / maximum_speed;
	real bank_factor = MAX(0.0f, ABSOLUTE(speed_ratio) - ABSOLUTE(slide_ratio));
	real turn_bank = (real)(cross_product2d(&forward2d, &velocity2d) / fabs(maximum_speed) * bank_factor * maximum_bank);
	real slide_bank = slide_ratio * maximum_bank * -0.25f;
	real bank;
	if (ABSOLUTE(slide_bank) > maximum_bank * 0.075f)
		bank = 0.0f > slide_bank ? MIN(slide_bank, turn_bank) : MAX(slide_bank, turn_bank);
	else
		bank = ABSOLUTE(turn_bank) > ABSOLUTE(slide_bank) ? turn_bank : slide_bank;
	bank = PIN(bank, -maximum_bank, maximum_bank);
	real cosine = (real)cos(bank);
	vehicle_turn_about(forward, (real)(sin(bank)), cosine, &up);

	{
		transform4x3f current;
		transform4x3f desired;
		transform4x3f relative;
		quaternionf rotation;
		real angle;
		vector3f axis;
		current.scale = 1.0f;
		current.forward = vehicle->forward;
		cross3f(&vehicle->up, &vehicle->forward, &current.left);
		current.up = vehicle->up;
		real_point3d_set(&current.position, 0.0f, 0.0f, 0.0f);
		desired.scale = 1.0f;
		desired.forward = *forward;
		cross3f(&up, forward, &desired.left);
		desired.up = up;
		real_point3d_set(&desired.position, 0.0f, 0.0f, 0.0f);
		matrix4x3_invert(&current, &current);
		matrix4x3_concatenate(&desired, &current, &relative);
		quaternion_from_matrix3x3(&relative.rotation, &rotation);
		quaternion_get_angle_and_axis(&rotation, &angle, &axis);

		real rate = angle * maximum_turn * 0.95492965f;
		rate = PIN(rate, -maximum_turn, maximum_turn);
		vector3f torque;
		vector3f_assign(&torque, axis.i * rate - vehicle->angular_velocity.i, axis.j * rate - vehicle->angular_velocity.j,
			axis.k * rate - vehicle->angular_velocity.k);
		real turn_scale = turn_rate * state->mass;
		torque.i *= turn_scale;
		torque.j *= turn_scale;
		torque.k *= turn_scale;
		vector3f_scale(&force, vehicle->driver_presence, &force);
		vector3f_scale(&torque, vehicle->driver_presence, &torque);
		vehicle_apply_physics_step(vehicle_index, state, 0.0f, &force, &torque);
	}
}

/* the point (0, 0) */
point2f *g_real_math_zero_vector2d = (point2f *)g_real_math_zero_components;

real normalize2d(point2f *v);
real vector3f_normalize_get_length(vector3f *v);
void object_get_region_arrays(long object_index, long *state_count, byte **states, long *a, long *b);
bool __stdcall vector3f_limit_length(vector3f *vector, real maximum);
extern vector3f *g_real_math_zero_vector3d;

/* Returns how far an angle points ahead: 1 straight ahead, 0 at a right angle, -1 straight behind. Returns a
   double to match the original's code. */
PRIVATE inline double vehicle_angle_fraction(real angle)
{
	return (1.5707964f - fabsf(angle)) * 0.63661975f;
}

/* the sign of a real as an integer; a macro to match the original's code */
#define SIGN(n) ((n) != 0.0f ? (0.0f > (n) ? -1 : 1) : 0)

/* Returns the dot product of two vectors, added up in the order that matches the original's code. */
PRIVATE inline real vehicle_dot(vector3f const *a, vector3f const *b)
{
	return a->i * b->i + (a->j * b->j + a->k * b->k);
}

/* Scales and rotates a vector by a matrix; out may be the vector itself. It is
   matrix4x3_turn_and_scale_vector once more, here as an inline function to match the original's code. */
static inline vector3f *matrix_rotate_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
	return out;
}

/* Holds a value between two bounds. vehicle_update_skating_physics uses this in some places and PIN in
   others to match the original's code. */
PRIVATE inline real vehicle_pin(real value, real lower, real upper)
{
	return PIN(value, lower, upper);
}

/* The physics of type 4 vehicles, which glide over the ground and can move sideways. A force pushes toward
   the speed the driver asks for (for the specific type 1, less uphill and more downhill), and a torque turns
   the vehicle by the steering angle; both need grip. The less grip there is, the more the driver can tilt
   the vehicle in the air, while it rights itself. The brake raises the nose and lifts the moving vehicle,
   and pushes it on for up to a second in the air. The controls do nothing when the vehicle is tipped by more
   than about 100 degrees. The grip follows the part of the hover points that touch the ground, less when the
   vehicle leans, by at most 0.1 a tick. */
// @retail 0xf3010
void __stdcall vehicle_update_skating_physics(long vehicle_index, s_vehicle_physics_state *state, real steering)
{
	real dt = component_time_step();
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real mass = vehicle->driver_presence;
	s_vehicle_hover_definition const *definition = (s_vehicle_hover_definition const *)VEHICLE_DEFINITION_GET(vehicle);
	vector3f force = *g_real_math_zero_vector3d;
	vector3f torque = *g_real_math_zero_vector3d;
	vector3f linear_velocity;
	vector3f angular_velocity;

	object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
	if (vehicle->up.k > -0.2f)
	{
		vector3f local_velocity;
		world_vector_to_listener(&state->body.matrix, &linear_velocity, &local_velocity);

		vector2f aim;
		vector2f_assign(&aim, vehicle->local_velocity.i, vehicle->local_velocity.j);
		normalize2d((point2f *)&aim);
		vector2f facing;
		vector2f_assign(&facing, vehicle->forward.i, vehicle->forward.j);
		normalize2d((point2f *)&facing);
		vector3f throttle;
		throttle.i = dot_product2d_stepwise(&aim, &facing) * vehicle->throttle - cross_product2d(&facing, &aim) * vehicle->steering;
		throttle.j = dot_product2d_stepwise(&aim, &facing) * vehicle->steering + cross_product2d(&facing, &aim) * vehicle->throttle;
		throttle.k = 0.0f;

		if (vehicle->vehicle.state.traction.fraction > 0.0f)
		{
			word flags = vehicle->vehicle.status.flags;
			real scale = 1.0f;
			if (field_bit_test(flags, 4))
				scale = (definition->boost_scale - 1.0f) * unit_get_boost_fraction(vehicle_index) + 1.0f;
			real angle = (real)atan2(throttle.j, throttle.i);
			real forward_part = vehicle_angle_fraction(angle);
			real forward_amount = (real)fabs(forward_part);
			real side_part = (1.0f - forward_amount) * (angle > 0.0f ? 1.0f : -1.0f);
			real side_amount = (real)fabs(side_part);
			bool ahead = forward_part > 0.0f;
			bool leftward = side_part > 0.0f;
			real forward_speed = ahead ? definition->speed.maximum : definition->speed.minimum;
			real side_speed = leftward ? definition->slide.maximum : definition->slide.minimum;

			if (definition->specific_type == 1)
			{
				real pitch = (real)atan2(state->body.matrix.forward.k, magnitude2d((vector2f const *)&state->body.matrix.forward));
				real roll = (real)atan2(state->body.matrix.left.k, magnitude2d((vector2f const *)&state->body.matrix.left));
				real pitch_slope = MIN((pitch * 2.3149807f) * (pitch * 2.3149807f), 1.0f);
				real roll_slope = MIN((roll * 2.3149807f) * (roll * 2.3149807f), 1.0f);
				/* The slopes are squares, so ABSOLUTE changes nothing; it matches the original's code. */
				real pitch_loss = ABSOLUTE(pitch_slope);
				forward_speed -= (ahead == (pitch > 0.0f) ? 1.0f : -1.0f) * pitch_loss * forward_speed * 0.33f;
				real roll_loss = ABSOLUTE(roll_slope);
				side_speed -= (leftward == (roll > 0.0f) ? 1.0f : -1.0f) * roll_loss * side_speed * 0.33f;
			}

			/* The parentheses match the original's code. */
			real speed = (side_speed * side_amount) + (forward_speed * forward_amount);
			if (field_bit_test(flags, 3))
				speed *= 0.8f;
			speed *= scale;

			vector3f desired;
			vector3f_assign(&desired, speed * throttle.i, speed * throttle.j, 0.0f);
			vector3f local;
			vector2d_from_points2d((point2f const *)&local_velocity, (point2f const *)&desired, (point2f *)&local);
			planar_scale((vector2f const *)&local, 1.0f / dt, (vector2f *)&local);
			local.k = 0.0f;

			bool pushing = vehicle->throttle != 0.0f || vehicle->steering != 0.0f;
			/* with idle controls the push goes against the speed that is left */
			real push_angle = pushing ? (real)atan2(desired.j, desired.i) : (real)atan2(-local.j, -local.i);
			real push_forward = (real)fabs(vehicle_angle_fraction(push_angle));
			/* a variable of its own to match the original's code */
			real push_side_part = (1.0f - push_forward) * (push_angle > 0.0f ? 1.0f : -1.0f);
			real push_side = (real)fabs(push_side_part);
			real forward_limit = pushing ? definition->speed.acceleration : definition->speed.deceleration;
			real side_limit = pushing ? definition->slide.acceleration : definition->slide.deceleration;
			real limit = side_limit * push_side + forward_limit * push_forward;
			if (vehicle->vehicle.status.contact_ticks > 0 && fabs(steering) > 0.7853982f)
				limit *= 1.0f - MIN(vehicle->vehicle.status.contact_ticks * 0.05f, 0.98f);
			/* The missing velocity over dt is an acceleration. The pointer matches the original's code. */
			vector3f *acceleration = &local;
			vector3f_limit_length(acceleration, limit * scale);
			if (vehicle->vehicle.status.contact_flags & 0x20)
				vector3f_scale(&local, 0.5f, &local);
			else if (vehicle->vehicle.status.contact_flags & 0x10)
				vector3f_scale(&local, 0.9f, &local);

			matrix_rotate_vector(&state->body.matrix, &local, &local);
			vector3f_add_scaled(&force, &local, state->body.inertia.mass * vehicle->vehicle.state.traction.fraction, &force);
		}
		if (vehicle->vehicle.state.traction.fraction > 0.0f)
		{
			real turn_rate;
			real maximum_turn;
			if (definition->specific_type != 1 && definition->specific_type != 2 && definition->specific_type != 3)
			{
				turn_rate = dot3f(&vehicle->up, &vehicle->angular_velocity);
				maximum_turn = 3.1415927f;
			}
			else
			{
				turn_rate = (dot3f(&vehicle->up, &vehicle->angular_velocity) + vehicle->angular_velocity.k) * 0.5f;
				maximum_turn = 4.712389f;
				if ((steering > 0.0f) != (turn_rate > 0.0f))
				{
					real magnitude = ABSOLUTE(turn_rate);
					maximum_turn = (PIN(magnitude, 0.7853982f, 3.1415927f) - 0.7853982f) * 14.0f + 4.712389f;
				}
			}
			real rate = (real)(sqrt(fabs(steering) * maximum_turn * 2.0f) * SIGN(steering));
			if (SIGN(steering) == SIGN(rate) && ABSOLUTE(steering) < ABSOLUTE(rate) * dt * 2.0f)
				rate = steering / dt * 0.5f;
			/* two statements to match the original's code */
			rate = (rate - turn_rate) / dt;
			rate = vehicle_pin(rate, -maximum_turn, maximum_turn);
			vector3f_add_scaled(&torque, &vehicle->up, state->body.inertia.tensor.up.k * rate * vehicle->vehicle.state.traction.fraction, &torque);
		}
		if (1.0f > vehicle->vehicle.state.traction.fraction)
		{
			vector3f left;
			cross3f_staged(&vehicle->up, &vehicle->forward, &left);
			vector2f tilt = *(vector2f const *)g_real_math_zero_vector2d;
			vector2f forward2d = *(vector2f const *)&vehicle->forward;
			vector2f left2d = *(vector2f const *)&left;
			normalize2d((point2f *)&forward2d);
			normalize2d((point2f *)&left2d);
			if (vehicle->up.k > 0.0f)
			{
				vector2f lean;
				vector2f_assign(&lean, dot_product2d((vector2f const *)&vehicle->up, &forward2d), dot_product2d((vector2f const *)&vehicle->up, &left2d));
				vector2f lean_rate;
				lean_rate.i = dot_product2d((vector2f const *)&vehicle->angular_velocity, &left2d);
				lean_rate.j = 0.0f - dot_product2d((vector2f const *)&vehicle->angular_velocity, &forward2d);
				vector2f error = *(vector2f const *)g_real_math_zero_vector2d;
				error.i -= lean.i;
				error.j -= lean.j;
				error.i -= lean_rate.i * 0.5f;
				error.j -= lean_rate.j * 0.5f;
				vector2f agreement;
				agreement.i = (real)(fabs(error.i) * SIGN(error.i * throttle.i));
				agreement.j = (real)(fabs(error.j) * SIGN(error.j * throttle.j));
				tilt.i += vehicle_pin(agreement.i + 1.0f, 0.3f, 2.5f) * throttle.i * 1.3962634f;
				tilt.j += vehicle_pin(agreement.j + 1.0f, 0.3f, 2.5f) * throttle.j * 1.3962634f;
				tilt.i += error.i * ((1.0f - vehicle->up.k) * 3.4906585f);
				tilt.j += error.j * ((1.0f - vehicle->up.k) * 3.4906585f);
			}
			else
			{
				tilt.i += throttle.i * 1.3962634f;
				tilt.j += throttle.j * 1.3962634f;
			}
			vector3f turning = *g_real_math_zero_vector3d;
			vector3f_add_scaled(&turning, &left, state->body.inertia.tensor.left.j * tilt.i, &turning);
			/* a variable of its own to match the original's code */
			real roll_torque = 0.0f - state->body.inertia.tensor.forward.i * tilt.j;
			vector3f_add_scaled(&turning, &vehicle->forward, roll_torque, &turning);
			vector3f_add_scaled(&torque, &turning, 1.0f - vehicle->vehicle.state.traction.fraction, &torque);
		}
		if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->vehicle.status.flags)->is_braking))
		{
			real fraction = vehicle_dot(&vehicle->forward, &linear_velocity) / definition->speed.maximum;
			fraction = PIN(fraction, 0.0f, 1.0f);
			vector3f left;
			cross3f_staged(&vehicle->up, &vehicle->forward, &left);
			if (fraction > 0.0f)
			{
				vector3f_add_scaled(&torque, &left, state->body.inertia.tensor.left.j * fraction * vehicle->vehicle.state.traction.fraction * -5.2359877f, &torque);
				vector3f_add_scaled(&force, g_real_math_up3d, state->body.inertia.mass * fraction * vehicle->vehicle.state.traction.fraction * 3.6000001f, &force);
			}
			if (vehicle->vehicle.status.airborne_ticks > 0)
			{
				vector3f direction;
				cross3f(&left, g_real_math_up3d, &direction);
				if (vector3f_normalize_get_length(&direction) > 0.0f)
				{
					real fade = 1.0f - vehicle->vehicle.status.airborne_ticks * dt;
					real strength = (1.0f - vehicle->vehicle.state.traction.fraction) * state->body.inertia.mass * PIN(fade, 0.0f, 1.0f);
					/* a variable of its own to match the original's code */
					real push = strength * 1.8000001f;
					vector3f_add_scaled(&force, &direction, push, &force);
					vector3f_add_scaled(&force, g_real_math_up3d, strength * 0.90000004f, &force);
				}
			}
		}
		vector3f_scale(&force, mass, &force);
		vector3f_scale(&torque, mass, &torque);
	}

	long region_count;
	s_vehicle_region *regions;
	long i;
	object_get_region_arrays(vehicle_index, &region_count, NULL, NULL, (long *)&regions);
	for (i = 0; i < definition->friction_point_count; i++)
	{
		s_vehicle_friction_point const *point = &definition->grip_points[i];
		state->points[i].mass = mass;
		if (field_bit_test(point->flags, 0) && point->region_index >= 0 && point->region_index < region_count)
			state->points[i].wobble = point->strengths[regions[point->region_index].state];
		else
			state->points[i].wobble = 0.0f;
	}
	state->steering = steering;
	vehicle_apply_physics_step(vehicle_index, state, 0.0f, &force, &torque);

	real upright = MAX(0.4f, vehicle->up.k);
	real touching = 0.0f;
	long touching_count = 0;
	for (i = 0; i < definition->friction_point_count; i++)
	{
		if (state->points[i].is_touching)
			touching_count++;
	}
	/* after the loop, i is the number of points; read this way to match the original's code */
	if (i > 0)
		touching = (real)touching_count / (real)i;
	touching *= upright;
	real goal = PIN(touching, 0.0f, 1.0f);
	real change = goal - vehicle->vehicle.state.traction.fraction;
	if (change > 0.1f)
		vehicle->vehicle.state.traction.fraction += 0.1f;
	else if (-0.1f > change)
		vehicle->vehicle.state.traction.fraction -= 0.1f;
	else
		vehicle->vehicle.state.traction.fraction = goal;
}

/* Returns how long the vehicle's current trick takes, in seconds: a roll (1 or 2) or a loop (3). */
PRIVATE inline real vehicle_flip_duration(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);

	if (vehicle->trick > 0)
	{
		if (vehicle->trick > 2)
		{
			if (vehicle->trick == 3)
			{
				return g_vehicle_loop_trick_duration;
			}
		}
		else
		{
			return g_vehicle_roll_trick_duration;
		}
	}
	return 0.0f;
}

/* Returns how far through its trick the vehicle is, 0 to 1. A roll starts fast and slows down, a loop starts
   slowly. Without a trick, or after its end, the result is 0. */
// @retail 0xf4250
real vehicle_get_trick_progress(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real elapsed = vehicle->trick_ticks * g_game_time_globals->rate;
	real duration = vehicle_flip_duration(vehicle_index);
	real result = 0.0f;

	if (duration > elapsed)
	{
		if (vehicle->trick == 1 || vehicle->trick == 2)
		{
			real remaining = 1.0f - elapsed / duration;

			result = 1.0f - remaining * remaining;
		}
		else
		{
			result = elapsed / duration;
			result *= result;
		}
	}
	return result;
}

/* Whether the vehicle is in the middle of a trick. */
// @retail 0xf42f0
bool vehicle_is_performing_trick(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	bool result = false;

	if (vehicle->trick)
	{
		real elapsed = vehicle->trick_ticks * g_game_time_globals->rate;

		result = vehicle_flip_duration(vehicle_index) > elapsed;
	}
	return result;
}

/* Returns the trick the driver asks for by pushing the stick far while braking without the boost control: a
   loop (3) for a push back, within 36 degrees, or a roll to the left (1) or right (2) for any other
   direction but straight ahead, within 5 degrees. 0 stands for no trick. */
// @retail 0xf4360
long vehicle_get_requested_trick(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	long result = 0;

	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_braking) && !(vehicle->control_flags & 0x800))
	{
		real throttle = vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle;
		real steering = vehicle->steering >= 0.0f ? vehicle->steering : 0.0f - vehicle->steering;

		if (throttle > 0.75f || steering > 0.7f)
		{
			real angle = (real)atan2(vehicle->steering, vehicle->throttle);
			real direction = fmod(angle + 12.566371f, 6.2831855f);

			if (PIN(direction, 2.5132742f, 3.7699113f) == direction)
			{
				result = 3;
			}
			else if (!(0.08726646f > direction) && !(direction > 6.195919f))
			{
				if (PIN(direction, 0.0f, 2.5132742f) == direction)
				{
					result = 1;
				}
				else
				{
					result = 2;
				}
			}
		}
	}
	return result;
}

/* Turns a vector toward the unit vector at its side, by the sine and cosine of an angle. */
PRIVATE inline void vehicle_turn_toward(vector3f const *side, real sine, vector3f *v, real cosine)
{
	v->i = cosine * v->i + sine * side->i;
	v->j = cosine * v->j + sine * side->j;
	v->k = cosine * v->k + sine * side->k;
}

/* Turns a vector about a unit axis at a right angle to it, by the sine and cosine of an angle. */
PRIVATE inline void vehicle_turn_about(vector3f const *axis, real sine, real cosine, vector3f *v)
{
	vector3f cross;

	cross3f(axis, v, &cross);
	v->i = cosine * v->i + sine * cross.i;
	v->j = cosine * v->j + sine * cross.j;
	v->k = cosine * v->k + sine * cross.k;
}

/* Works out the orientations a flying vehicle aims for. facing looks where the driver wants to face, without
   a bank. result is the same turned as far as the trick has come, or the vehicle's own orientation without a
   trick. Returns whether a trick is on. */
// @retail 0xf44a0
bool __stdcall vehicle_build_trick_orientation(long vehicle_index, matrix3x3 *facing, s_vehicle_physics_state *state,
	matrix3x3 *result)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real fraction = vehicle_get_trick_progress(vehicle_index);
	bool flipping = fraction > 0.0f;

	facing->forward = vehicle->local_velocity;
	facing->up = *g_real_math_up3d;

	vector3f projection;

	vector3f_scale(&facing->forward, vehicle_dot(&facing->up, &facing->forward), &projection);
	vector3d_from_points3d((point3f const *)&projection, (point3f const *)&facing->up, &facing->up);
	if (vector3f_normalize_get_length(&facing->up) == 0.0f)
	{
		facing->up = *g_real_math_forward3d;
	}
	cross3f_staged(&facing->up, &facing->forward, &facing->left);
	if (flipping)
	{
		// a roll starts a sixteenth of a half turn in and sweeps that much less than a full turn
		real const lead_angle = 0.19634955f;
		real const sweep_angle = 6.0868359f;
		real const full_turn = 6.2831855f;
		long double angle;
		real cosine;
		real sine;
		vector3f backward;

		*result = *facing;
		switch (vehicle->trick)
		{
		case 1:
			angle = (real)(lead_angle - fraction * sweep_angle);
			break;
		case 2:
			angle = fraction * sweep_angle - lead_angle;
			break;
		default:
			angle = fraction * full_turn;
			sine = (real)sin(angle);
			cosine = (real)cos(angle);
			backward.i = 0.0f - result->forward.i;
			backward.j = 0.0f - result->forward.j;
			backward.k = 0.0f - result->forward.k;
			result->forward.i = cosine * result->forward.i + sine * result->up.i;
			result->forward.j = cosine * result->forward.j + sine * result->up.j;
			result->forward.k = cosine * result->forward.k + sine * result->up.k;
			vehicle_turn_toward(&backward, sine, &result->up, cosine);
			goto build_left;
		}
		vehicle_turn_about(&result->forward, (real)sin(angle), (real)cos(angle), &result->up);
build_left:
		cross3f_staged(&result->up, &result->forward, &result->left);
	}
	else
	{
		*result = state->matrix.rotation;
	}
	return flipping;
}

void __stdcall vehicle_emit_engine_wash(long vehicle_index);
void __stdcall vehicle_emit_ground_spray(long vehicle_index);

/* Counts the ticks for which a type 1 vehicle brakes, up to 254: with the brake control, or with the throttle
   against its motion when it is faster than 1 unit per second. */
// @retail 0xf5bf0
void vehicle_update_brake_timer(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	long count;

	if (*(short *)(definition + 0x1f0) == 1)
	{
		if (vehicle->control_flags & 2)
		{
			goto braking;
		}
		if (vehicle->throttle != 0.0f)
		{
			vector3f velocity;

			object_root_read_velocities(vehicle_index, &velocity, NULL);
			if (vector3f_normalize_get_length(&velocity) > 1.0f)
			{
				if (0.0f > vehicle->throttle)
				{
					if (dot3f(&velocity, &vehicle->forward) > 0.0f)
					{
						goto braking;
					}
				}
				else if (vehicle->throttle > 0.0f && 0.0f > dot3f(&velocity, &vehicle->forward))
				{
					goto braking;
				}
			}
		}
	}
	count = 0;
	goto done;

braking:
	count = MIN(vehicle->brake_ticks + 1, 0xfe);
done:
	vehicle->brake_ticks = (byte)count;
}

/* Marks one of the vehicle's seats as reserved by an actor, or free again. Returns false for a seat outside 0
   to 31. */
// @retail 0xf5d10
bool __stdcall vehicle_set_seat_reservation(long vehicle_index, long bit, bool set)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	bool result = false;

	if (bit >= 0 && bit < 32)
	{
		if (set)
		{
			vehicle->actor_reserved_seats |= 1 << bit;
		}
		else
		{
			vehicle->actor_reserved_seats &= ~(1 << bit);
		}
		result = true;
	}
	return result;
}

/* Whether the vehicle brakes: always during the first half second, then only while the brake control is
   held. So a throttle against the motion brakes for half a second and then drives the other way. */
// @retail 0xf5d70
bool vehicle_is_braking(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);

	return vehicle->brake_ticks && (0.5f > vehicle->brake_ticks * g_game_time_globals->rate || (vehicle->control_flags & 2));
}

/* Returns how firmly the parking brake holds, 0 to 1. It sets in after 0.45 seconds without use and holds
   fully 0.8 seconds later, but not with a driver at 1.75 units per second or more. */
// @retail 0xf5e00
real vehicle_get_parking_brake_strength(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	long delay = vehicle_round(g_game_time_globals->ticks_per_second * 0.45f);
	real result = 0.0f;

	if ((char)vehicle->idle_ticks > delay &&
		(vehicle->driver_index == NONE || 3.0625f > vehicle->linear_velocity.i * vehicle->linear_velocity.i +
			vehicle->linear_velocity.j * vehicle->linear_velocity.j +
			vehicle->linear_velocity.k * vehicle->linear_velocity.k))
	{
		real brake = ((char)vehicle->idle_ticks * g_game_time_globals->rate - 0.45f) * 1.25f;

		result = PIN(brake, 0.0f, 1.0f);
	}
	return result;
}

/* Counts the ticks without use of the vehicle, up to 126: no control is pushed or the brake is on, at least
   one contact holds on the ground, and there is no driver or the speed is 1.75 units per second at most. */
// @retail 0xf5ee0
void vehicle_update_idle_timer(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool pushed;

	if (*(short *)(definition + 0x1f0) == 1)
	{
		pushed = (vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle) > 0.001f;
	}
	else
	{
		vector3f const *input = (vector3f const *)&vehicle->throttle;

		pushed = input->i * input->i + input->j * input->j + input->k * input->k > 0.001f * 0.001f;
	}
	if ((!pushed || vehicle_is_braking(vehicle_index)) &&
		vehicle->contact_flags != (1 << *(long *)(definition + 0x2f0)) - 1 &&
		(vehicle->driver_index == NONE || !(vehicle->linear_velocity.i * vehicle->linear_velocity.i +
			vehicle->linear_velocity.j * vehicle->linear_velocity.j +
			vehicle->linear_velocity.k * vehicle->linear_velocity.k > 3.0625f)))
	{
		vehicle->idle_ticks = (byte)MIN((char)vehicle->idle_ticks + 1, 0x7e);
	}
	else
	{
		vehicle->idle_ticks = 0;
	}
}

/* Starts the effects that types 3 and 4 raise from the ground. */
// @retail 0xf6010
void vehicle_update_ground_effects(long vehicle_index)
{
	switch (*(short *)(VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index)) + 0x1f0))
	{
	case 3:
		vehicle_emit_engine_wash(vehicle_index);
		break;
	case 4:
		vehicle_emit_ground_spray(vehicle_index);
		break;
	}
}

/* the collision result as the two ground effects read it */
struct s_vehicle_wash_collision
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x24 - 0x14];
	short material_type;
	byte unknown26[2];
	vector3f normal;
	byte unknown34[0x5c - 0x34];
};

void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle,
	vector3f *result);
real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);
void effect_markers_from_impact(point3f const *point, vector3f const *direction, s_effect_marker *markers,
	vector3f const *normal);
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);

/* Raises the wash of a hovering vehicle: casts a ray from each engine marker, up to 15 degrees off its
   forward direction, and starts the definition's effect where it hits, weaker with the distance. The rays of
   the first kind of marker reach farther with the lift speed, those of the second with the turn rate. */
// @retail 0xf6060
void __stdcall vehicle_emit_engine_wash(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);

	if (*(long *)(definition + 0x2a0) != NONE)
	{
		s_object_marker markers[16];
		short primary_count = object_find_markers(vehicle_index, 0xf0000bb, markers, 15, false);
		long count = primary_count;
		short secondary_count = object_find_markers(vehicle_index, 0xd0000bc, &markers[count], 16 - primary_count, false);
		short i = 0;

		/* the count is never negative; said here to match the original's code */
		__assume(secondary_count >= 0);
		count += secondary_count;
		for (; i < count; i++)
		{
			s_object_marker *marker = &markers[i];
			s_vehicle_wash_collision collision;
			vector3f direction;
			vector3f vector;
			real length;

			collision.material_type = NONE;
			random_vector_in_cone(&g_random_seeds->seed, &marker->matrix.forward, 0.0f, 0.2617994f, &direction);
			length = (i < primary_count ? vehicle->lift_speed : vehicle->turn_rate_fraction) * 6.0f + 2.0f;
			vector.i = direction.i * length;
			vector.j = direction.j * length;
			vector.k = direction.k * length;
			if (collision_trace_line(0x800007, &marker->matrix.position, &vector, vehicle_index, NONE,
				(s_collision_test_result *)&collision))
			{
				s_effect_marker effect_markers[6];
				s_effect_parameters parameters;
				vector3f facing = direction;
				real scale;

				vector3f_normalize_or_default(&facing, g_real_math_down3d);
				effect_markers_from_impact(&collision.point, &facing, effect_markers, &collision.normal);
				scale = 1.0f - collision.t;
				memset(&parameters, 0, sizeof(parameters));
				parameters.scale_a_function = 0;
				parameters.scale_b_function = 0;
				parameters.tint_color_index = 0;
				parameters.marker_name = 0;
				parameters.color_a = 0xff808080;
				parameters.color_b = 0xff808080;
				parameters.source = NULL;
				parameters.node_index = NONE;
				parameters.object_index = NONE;
				parameters.owner.object_index = NONE;
				parameters.owner.player_index = NONE;
				parameters.owner.team = NONE;
				parameters.tag_index = *(long *)(definition + 0x2a0);
				parameters.marker_count = 6;
				parameters.markers = effect_markers;
				parameters.flags = 4;
				parameters.scale_a = scale;
				parameters.scale_b = scale;
				effect_new_from_parameters(&parameters);
			}
		}
	}
}

extern byte g_vehicle_ground_spray_enabled;

/* Raises the spray of a vehicle of type 4 with a driver: casts a ray of one unit from each spray marker and
   starts the definition's effect where it hits. The effect is stronger near the ground and the more the
   marker points down. Its seventh marker sits halfway to the hit and points along the reflected ray. The
   original gives the angle of the cone as 15, not as 15 degrees in radians like the engine wash. */
// @retail 0xf62f0
void __stdcall vehicle_emit_ground_spray(long vehicle_index)
{
	if (TEST_FIELD_BIT(g_vehicle_ground_spray_enabled))
	{
		s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
		byte *definition = VEHICLE_DEFINITION_GET(vehicle);

		if (*(long *)(definition + 0x2a0) != NONE)
		{
			if (vehicle->driver_presence > 0.0f)
			{
				s_object_marker markers[16];
				short count = object_find_markers(vehicle_index, 0xf0000bb, markers, 15, false);

				for (short marker_index = 0; marker_index < count; ++marker_index)
				{
					s_object_marker *marker = &markers[marker_index];
					vector3f direction;
					s_vehicle_wash_collision collision;
					vector3f vector;

					collision.material_type = NONE;
					random_vector_in_cone(&g_random_seeds->seed, &marker->matrix.forward, 0.0f, 15.0f, &direction);
					vector3f_assign(&vector, direction.i, direction.j, direction.k);
					if (collision_trace_line(0x800007, &marker->matrix.position, &vector, vehicle_index, NONE,
						(s_collision_test_result *)&collision))
					{
						real strength = PIN((1.0f - collision.t) * (0.0f - marker->matrix.forward.k) * vehicle->driver_presence,
							0.0f, 1.0f);

						if (strength > 0.0f)
						{
							s_effect_marker effect_markers[7];
							s_effect_parameters parameters;
							point3f middle;
							real dot;

							middle.x = (marker->matrix.position.x + collision.point.x) * 0.5f;
							middle.y = (marker->matrix.position.y + collision.point.y) * 0.5f;
							middle.z = (marker->matrix.position.z + collision.point.z) * 0.5f;
							vector3f facing = direction;
							vector3f_normalize_or_default(&facing, g_real_math_down3d);
							effect_markers_from_impact(&collision.point, &facing, effect_markers, &collision.normal);
							dot = (collision.normal.i * facing.i + facing.j * collision.normal.j +
								facing.k * collision.normal.k) * 2.0f;
							effect_markers[6].position = middle;
							memset(&parameters, 0, sizeof(parameters));
							parameters.scale_a_function = 0;
							parameters.scale_b_function = 0;
							parameters.tint_color_index = 0;
							parameters.marker_name = 0;
							effect_markers[6].name = 0x80000ba;
							effect_markers[6].forward.i = facing.i - collision.normal.i * dot;
							effect_markers[6].forward.j = facing.j - collision.normal.j * dot;
							effect_markers[6].forward.k = facing.k - collision.normal.k * (real)dot;
							parameters.color_a = 0xff808080;
							parameters.source = NULL;
							parameters.color_b = 0xff808080;
							parameters.node_index = NONE;
							parameters.object_index = NONE;
							parameters.owner.object_index = NONE;
							parameters.owner.player_index = NONE;
							parameters.owner.team = NONE;
							parameters.tag_index = *(long *)(definition + 0x2a0);
							parameters.marker_count = 7;
							parameters.markers = effect_markers;
							parameters.flags = 4;
							parameters.scale_a = strength;
							parameters.scale_b = strength;
							effect_new_from_parameters(&parameters);
						}
					}
				}

			}
		}
	}
}

/* the part of the physics world around a vehicle, in which its rays look for the ground */
class c_bounded_query_world
{
public:
	bool havok_bounded_ray_find_nearest(s_vehicle_ray *ray, long ignore_index);
};
bool __stdcall collision_point_is_inside_solid(long flags, s_vehicle_ray const *ray, long ignore_object_index, long ignore_unit_index);
byte real_pack_byte_rounded_down(real lo, real hi, real value);
long sound_play_on_node(long object_index, short value, point3f const *position, vector3f const *direction,
	real scale, long tag_index);

/* Moves the suspension: for each suspension animation, a ray down from its marker finds how far the ground
   presses that wheel in. A region that is damaged enough uses the depths for a damaged wheel. While the
   vehicle moves (update), each wheel casts its ray only every fourth tick, the wheels in turn, and moves
   half the way to the new value. A wheel that is pressed in by more than 0.3 at once plays the definition's
   sound; returns whether it did. */
// @retail 0xf6670
bool __stdcall vehicle_update_suspension(long vehicle_index, bool update)
{
	bool sounded = false;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	s_animation_state *state = vehicle_animation_state_get(vehicle);

	if (!(definition[0x2ac] & 1))
	{
		long permutation_count;
		long permutations;
		s_graph_iterator3c iterator;
		real largest_change = 0.0f;

		object_get_region_arrays(vehicle_index, &permutation_count, NULL, NULL, &permutations);
		bool changed = false;

		while (animation_graph_next_suspension(&iterator, graph_tag_get(state->graph_tag_index)))
		{
			long index = iterator.index;
			byte current_value = ((byte *)vehicle->suspension_compression)[index];
			real current = current_value == 0xff ? 1.0f : current_value * (1.0f / 255.0f);
			s_object_marker marker;

			if (object_find_markers(vehicle_index, iterator.marker_name, &marker, 1, false) == 1 && iterator.marker_name)
			{
				real offset;
				real length;
				real rest;
				real value;
				long override_count = *(long *)(definition + 0x2f0);
				byte *override = NULL;
				long i;

				for (i = 0; i < override_count; i++)
				{
					byte *entry = *(byte **)(definition + 0x2f4) + i * 0x4c;

					if (*(long *)(entry + 0x44) == iterator.damage_region_name && *(long *)(entry + 0x48) != NONE)
					{
						override = entry;
						break;
					}
				}

				if (override && (char)((byte const *)permutations)[*(long *)(override + 0x48) * 8 + 1] >=
					*(short *)(override + 0x42))
				{
					offset = iterator.damaged_ray_offset;
					rest = iterator.damaged_compression_depth;
					length = iterator.damaged_extension_depth;
				}
				else
				{
					offset = iterator.ray_offset;
					rest = iterator.compression_depth;
					length = iterator.extension_depth;
				}

				s_vehicle_ray ray;

				ray.point = marker.matrix.position;
				ray.vector = vehicle->up;
				vector3f_add_scaled((vector3f const *)&ray.point, &ray.vector, offset,
					(vector3f *)&ray.point);
				real reach = 0.0f - length;

				ray.vector.i = ray.vector.i * reach;
				ray.vector.j = ray.vector.j * reach;
				ray.vector.k = ray.vector.k * reach;
				if (!marker.node_index)
				{
					if (update && (g_game_time_globals->game_time + index) % 4)
					{
						byte last = ((byte *)vehicle->suspension_samples)[index];

						value = last == 0xff ? 1.0f : last * (1.0f / 255.0f);
					}
					else
					{
						c_bounded_query_world *world = NULL;
						s_havok_component *component;

						if (vehicle->havok_component_index != NONE)
						{
							component = havok_component_get(vehicle->havok_component_index);

							if (TEST_FIELD_BIT(component->is_in_world))
							{
								world = (c_bounded_query_world *)component->query_bounds_volume;
							}
						}

						if (world && world->havok_bounded_ray_find_nearest(&ray, NONE))
						{
							real compression = ray.t * length - rest;
							real travel = length - rest;

							value = 1.0f - compression / travel;

							if (value < 0.0f)
							{
								value = 0.0f;
							}
							else if (value > 1.0f)
							{
								value = 1.0f;
							}
						}
						else
						{
							value = collision_point_is_inside_solid(0x8c2d, &ray, vehicle_index, NONE) ? 1.0f : 0.0f;
						}
						((byte *)vehicle->suspension_samples)[index] = real_pack_byte_rounded_down(0.0f, 1.0f, value);
					}
				}
				else
				{
					value = 0.0f;
				}
				if (value - current > largest_change)
				{
					largest_change = value - current;
				}
				long quantized = real_pack_byte_rounded_down(0.0f, 1.0f, update ? (value + current) * 0.5f : value);

				if (((byte *)vehicle->suspension_compression)[index] != quantized)
				{
					changed = true;
					((byte *)vehicle->suspension_compression)[index] = quantized;
				}
			}
		}
		if (*(long *)(definition + 0x288) != NONE && largest_change > 0.3f && update)
		{
			sound_play_on_node(vehicle_index, NONE, g_real_math_origin3d, g_real_math_forward3d,
				PIN((largest_change - 0.3f) * 1.6666667f, 0.0f, 1.0f), *(long *)(definition + 0x288));
			sounded = true;
		}
		if (changed)
		{
			object_request_late_update(vehicle_index);
		}
	}
	word_flags_set((word *)&vehicle->driving_flags, 8, update);
	return sounded;
}

real magnitude3d(vector3f const *v);
void vector3f_split_along_direction(vector3f const *a, vector3f const *b, vector3f *projection,
	vector3f *rejection);
bool unit_action_active(long unit_index, long action_type);

/* Returns a value as a part of its maximum, or 0 when the maximum is too small. */
// @retail 0xf78b0
static inline real __stdcall vehicle_get_limit_fraction(real value, real maximum)
{
	real result = 0.0f;

	if ((real)fabs(maximum) > 0.001f)
	{
		result = value / maximum;
	}
	return result;
}

/* Returns the size of one of the definition's limits: 0 the forward speed, 1 the reverse speed, 2 the larger
   of the two, 3 to 5 the same for the turn or sideways speed to the left and right, and 6 to 8 for the
   steering angle to the left and right, in radians. */
// @retail 0xf78e0
static inline real __stdcall vehicle_get_control_limit(long vehicle_index, long limit)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real result;

	switch (limit)
	{
	case 0:
		result = (real)fabs(*(real *)(definition + 0x1f4));
		break;
	case 1:
		result = (real)fabs(*(real *)(definition + 0x1f8));
		break;
	case 2:
		result = MAX((real)fabs(*(real *)(definition + 0x1f4)), (real)fabs(*(real *)(definition + 0x1f8)));
		break;
	case 3:
		result = (real)fabs(*(real *)(definition + 0x22c));
		break;
	case 4:
		result = (real)fabs(*(real *)(definition + 0x230));
		break;
	case 5:
		result = MAX((real)fabs(*(real *)(definition + 0x22c)), (real)fabs(*(real *)(definition + 0x230)));
		break;
	case 6:
		result = (real)fabs(*(real *)(definition + 0x204) * 0.017453292f);
		break;
	case 7:
		result = (real)fabs(*(real *)(definition + 0x208) * 0.017453292f);
		break;
	case 8:
		result = MAX((real)fabs(*(real *)(definition + 0x204) * 0.017453292f),
			(real)fabs(*(real *)(definition + 0x208) * 0.017453292f));
		break;
	default:
		__assume(0);
	}
	return result;
}

inline bool __stdcall word_flag_is_set(long bit, word const *flags);

/* Gives the function value of a name, from 0 to 1: the steering, speeds, brakes, boost, engine, wheels and
   more, mostly as parts of the definition's limits. active is true for a value above 0, always for
   0xb000597, and for 0xc0005a5 while the vehicle has a driver. Returns false for a name that is not a
   vehicle's. */
// @retail 0xf6d10
bool __stdcall vehicle_query_function_value(long vehicle_index, long name, real *value, bool *active)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool forced = false;
	real result = 0.0f;

	switch (name)
	{
	case 0x900000e:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->steering_angle),
			vehicle_get_control_limit(vehicle_index, 6));
		break;
	case 0xa00000f:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->steering_angle),
			vehicle_get_control_limit(vehicle_index, 7));
		break;
	case 0xa00001a:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->turn), vehicle_get_control_limit(vehicle_index, 3));
		break;
	case 0xb00001b:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->turn), vehicle_get_control_limit(vehicle_index, 4));
		break;
	case 0xb000713:
		if (vehicle->gear == (char)0xfe || vehicle->gear == NONE)
		{
			break;
		}
		result = vehicle_get_limit_fraction((real)fabs(vehicle->turn),
			vehicle_get_control_limit(vehicle_index, 5));
		result = (result + vehicle_get_limit_fraction(vehicle->engine_angular_velocity, VEHICLE_MAX_ANGULAR_VELOCITY(definition))) * 0.5f;
		break;
	case 0xe00057a:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->speed),
			vehicle_get_control_limit(vehicle_index, 2));
		break;
	case 0xd00057b:
	{
		/* a variable of its own to match the original's code */
		real forward = 0.0f > vehicle->speed ? 0.0f : vehicle->speed;

		result = vehicle_get_limit_fraction(forward, vehicle_get_control_limit(vehicle_index, 0));
		break;
	}
	case 0xe00057c:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->speed > 0.0f ? 0.0f : vehicle->speed),
			vehicle_get_control_limit(vehicle_index, 1));
		break;
	case 0xe00057d:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->turn),
			vehicle_get_control_limit(vehicle_index, 5));
		break;
	case 0x1300057e:
	{
		real driven = vehicle_get_limit_fraction((real)fabs(vehicle->speed),
			vehicle_get_control_limit(vehicle_index, 2));
		real turning = vehicle_get_limit_fraction((real)fabs(vehicle->turn),
			vehicle_get_control_limit(vehicle_index, 5));

		result = driven > turning ? driven : turning;
		break;
	}
	case 0xd00057f:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->steering_angle),
			vehicle_get_control_limit(vehicle_index, 8));
		break;
	case 0x4000580:
		result = (vehicle_is_braking(vehicle_index) || (vehicle->control_flags & 2) ||
			TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_handbrake_engaged)) ? 1.0f : 0.0f;
		break;
	case 0x5000581:
		if (vehicle->control_flags & 0x1000)
		{
			result = 1.0f;
		}
		else
		{
			result = unit_get_boost_fraction(vehicle_index);
		}
		break;
	case 0xc000582:
		result = vehicle_get_limit_fraction(magnitude3d(&vehicle->linear_velocity),
			vehicle_get_control_limit(vehicle_index, 2));
		break;
	case 0xe000583:
	{
		bool grounded = (vehicle->object_flags & 0xc) != 0;

		if (grounded)
		{
			result = vehicle_get_limit_fraction(magnitude3d(&vehicle->linear_velocity),
			vehicle_get_control_limit(vehicle_index, 2));
		}
		else
		{
			result = 0.0f;
		}
		break;
	}
	case 0xf000584:
		if (vehicle->contact_ticks > 0)
		{
			result = vehicle_get_limit_fraction(magnitude3d(&vehicle->linear_velocity),
				vehicle_get_control_limit(vehicle_index, 2));
		}
		else
		{
			result = 0.0f;
		}
		break;
	case 0x10000585:
		result = vehicle_get_limit_fraction((real)fabs(dot3f(&vehicle->forward, &vehicle->linear_velocity)),
			vehicle_get_control_limit(vehicle_index, 2));
		break;
	case 0xd000586:
	{
		/* variables of their own to match the original's code */
		vector3f const *forward = &vehicle->forward;
		vector3f const *velocity = &vehicle->linear_velocity;

		result = vehicle_get_limit_fraction((real)fabs(triple_product3f(&vehicle->up, forward, velocity)),
			vehicle_get_control_limit(vehicle_index, 2));
		break;
	}
	case 0xb000587:
	{
		/* variables of their own to match the original's code */
		vector3f const *up = &vehicle->up;
		vector3f const *velocity = &vehicle->linear_velocity;
		real component = dot3f(velocity, up);

		result = vehicle_get_limit_fraction((real)fabs(component), vehicle_get_control_limit(vehicle_index, 2));
		break;
	}
	case 0x13000588:
		result = vehicle_get_limit_fraction(vehicle->left_wheel_spin, *(real *)(definition + 0x20c));
		break;
	case 0x14000589:
		result = vehicle_get_limit_fraction(vehicle->right_wheel_spin, *(real *)(definition + 0x20c));
		break;
	case 0x1300058a:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->speed - vehicle->steering_angle),
			vehicle_get_control_limit(vehicle_index, 2));
		break;
	case 0x1400058b:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->steering_angle + vehicle->speed),
			vehicle_get_control_limit(vehicle_index, 2));
		break;
	case 0x1700058e:
	case 0x1800058c:
	case 0x1800058f:
	case 0x1900058d:
		result = vehicle_get_limit_fraction(vehicle->wheel_spin, *(real *)(definition + 0x20c));
		break;
	case 0x17000592:
	case 0x18000590:
	case 0x18000593:
	case 0x19000591:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->speed), vehicle_get_control_limit(vehicle_index, 2));
		break;
	case 0x10000594:
	{
		vector3f projection;
		vector3f rejection;

		vector3f_split_along_direction(&vehicle->linear_velocity, &vehicle->forward, &projection, &rejection);
		result = vehicle_get_limit_fraction(magnitude3d(&rejection), 0.3f);
		result *= result;
		break;
	}
	case 0x6000595:
		result = vehicle->turn_rate_fraction;
		break;
	case 0x5000596:
		result = vehicle->lift_speed;
		break;
	case 0xb000597:
	case 0xc0005a5:
		if (*(short *)(definition + 0x1f0) == 1 || *(short *)(definition + 0x1f0) == 0)
		{
			result = vehicle_get_limit_fraction(vehicle->engine_angular_velocity, VEHICLE_MAX_ANGULAR_VELOCITY(definition));
		}
		else
		{
			/* The reference and the second lookup match the original's code. */
			bool const &tracked = word_flag_is_set(7, (word *)&vehicle->driving_flags);
			vector3f const *velocity = tracked ? &vehicle->root_displacement : &vehicle->linear_velocity;
			bool tracked_speed = word_flag_is_set(7, (word *)&vehicle->driving_flags);
			vehicle = VEHICLE_GET(vehicle_index);
			real speed = tracked_speed ? vehicle->root_speed : vehicle->speed;
			real moving = vehicle_get_limit_fraction((real)fabs(dot3f(&vehicle->forward, velocity)),
				vehicle_get_control_limit(vehicle_index, 2));
			real driven = vehicle_get_limit_fraction((real)fabs(speed), vehicle_get_control_limit(vehicle_index, 0));
			real blend = ((vehicle->airborne_ticks * 0.2f) + 1.0f) * 0.5f;

			blend = PIN(blend, 0.0f, 1.0f);
			result = (1.0f - blend) * moving + blend * driven;
		}
		if (name == 0xc0005a5 && 0.0f >= vehicle->driver_presence)
		{
			result = 0.0f;
			forced = false;
			break;
		}
		forced = true;
		break;
	case 0xa000598:
		result = vehicle_get_limit_fraction(vehicle->engine_angular_velocity, VEHICLE_MAX_ANGULAR_VELOCITY(definition));
		break;
	case 0x14000599:
		result = vehicle_get_limit_fraction(magnitude3d(&vehicle->linear_velocity), vehicle_get_control_limit(vehicle_index, 0));
		result = vehicle_get_limit_fraction(result * vehicle->turn_rate_fraction - 0.15f, 0.15f);
		break;
	case 0xd00059a:
		result = vehicle->average_hover_compression;
		break;
	case 0x800061e:
		result = unit_action_active(vehicle_index, 0x32) ? 1.0f : 0.0f;
		break;
	default:
		return false;
	}
	result = PIN(result, 0.0f, 1.0f);

	*value = result;
	*active = result > 0.0f || forced;
	return true;
}

/* Whether a bit of a word of flags is set. */
// @retail 0xf8070
inline bool __stdcall word_flag_is_set(long bit, word const *flags)
{
	return TEST_FIELD_BIT(*flags & (1 << bit));
}

/* Collects the units of up to 16 players on foot and their centers, and returns how many there are. */
PRIVATE __forceinline long vehicle_players_on_foot(long *unit_indices, point3f *centers)
{
	s_record_pool_iterator iterator;
	byte *player;
	long count = 0;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = data_iterator_next_inlined(&iterator)) != NULL && count < 16)
	{
		if (*(long *)(player + 0x2c) != NONE && VEHICLE_GET(*(long *)(player + 0x2c))->parent_object_index == NONE)
		{
			unit_indices[count] = *(long *)(player + 0x2c);
			centers[count] = VEHICLE_GET(*(long *)(player + 0x2c))->center;
			count++;
		}
	}
	return count;
}

/* a walk over all vehicles: the current vehicle, then the object iterator */
struct s_vehicle_iterator
{
	s_vehicle *vehicle;
	s_object_table_cursor iterator;
};

/* Starts a walk over all vehicles. */
PRIVATE inline void vehicle_iterator_new(s_object_table_cursor *iterator)
{
	iterator->signature = 0x86868686;
	iterator->type_mask = 2;
	iterator->flags = 0;
	iterator->index = 0;
	iterator->object_index = NONE;
}

/* Finds a vehicle that moves at 1 unit per second or more within ten units of a player on foot. While there
   is one, no checkpoint is saved. */
// @retail 0xf7a60
bool __stdcall vehicle_find_moving_near_player(long *vehicle_index)
{
	long unit_indices[16];
	point3f centers[16];
	long count = vehicle_players_on_foot(unit_indices, centers);

	if (count > 0)
	{
		s_vehicle_iterator iterator;

		vehicle_iterator_new(&iterator.iterator);
		while ((iterator.vehicle = (s_vehicle *)object_advance_walk(&iterator.iterator)) != NULL)
		{
			short i;

			for (i = 0; i < count; i++)
			{
				if (VEHICLE_GET(unit_indices[i])->parent_object_index != iterator.iterator.object_index)
				{
					point3f const *center = &centers[i];
					real dx = iterator.vehicle->center.x - center->x;
					real dy = iterator.vehicle->center.y - center->y;
					real dz = iterator.vehicle->center.z - center->z;

					if (100.0f > dz * dz + dy * dy + dx * dx &&
						iterator.vehicle->linear_velocity.i * iterator.vehicle->linear_velocity.i +
						iterator.vehicle->linear_velocity.j * iterator.vehicle->linear_velocity.j +
						iterator.vehicle->linear_velocity.k * iterator.vehicle->linear_velocity.k >= 1.0f)
					{
						*vehicle_index = iterator.iterator.object_index;
						return true;
					}
				}
			}
		}
	}
	return false;
}

/* The state of a damage region of the vehicle (s_object_region_state in damage.cpp). The bits of flags above
   the lowest three are the ticks until a delayed stage of the damage comes. */
struct s_vehicle_seat_state
{
    byte unknown00[4];
    word flags;
    word unknown06;
};
typedef char assert_vehicle_seat_state_size[(sizeof(s_vehicle_seat_state) == 8) ? 1 : -1];

/* Finds a destroyed vehicle within ten units of a player's unit that still has a delayed stage of damage to
   come. While there is one, no checkpoint is saved. */
// @retail 0xf7ca0
bool __stdcall vehicle_find_wreck_pending_damage(long *vehicle_index)
{
	long unit_indices[16];
	point3f centers[16];
	s_record_pool_iterator iterator;
	byte *player;
	long count = 0;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (*(long *)(player + 0x2c) != NONE)
		{
			unit_indices[count] = *(long *)(player + 0x2c);
			centers[count] = VEHICLE_GET(*(long *)(player + 0x2c))->center;
			count++;
		}
	}

	if (count > 0)
	{
		s_vehicle_iterator iterator;

		vehicle_iterator_new(&iterator.iterator);
		while ((iterator.vehicle = (s_vehicle *)object_advance_walk(&iterator.iterator)) != NULL)
		{
			short i;

			for (i = 0; i < count; i++)
			{
				if (VEHICLE_GET(unit_indices[i])->parent_object_index != iterator.iterator.object_index)
				{
					point3f const *center = &centers[i];
					real dx = iterator.vehicle->center.x - center->x;
					real dy = iterator.vehicle->center.y - center->y;
					real dz = iterator.vehicle->center.z - center->z;

					if (100.0f > dz * dz + dy * dy + dx * dx && TEST_FIELD_BIT(VEHICLE_WORD_BITS(iterator.vehicle->vitality_flags)->has_fixed_motion))
					{
						long seat_count = (unsigned long)iterator.vehicle->region_states_size >> 3;
						s_vehicle_seat_state const *seat = (s_vehicle_seat_state const *)((byte *)iterator.vehicle + iterator.vehicle->region_states_offset);
						long j;

						for (j = 0; j < seat_count; j++)
						{
							if ((seat[j].flags & 0xfff8u) > 0)
							{
								*vehicle_index = iterator.iterator.object_index;
								return true;
							}
						}
					}
				}
			}
		}
	}
	return false;
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

/* Scales the pull of gravity (impulse) on a vehicle with a driver by its definition. When more than half of
   the contacts of a vehicle of type 0 or 1 hold on the ground, the part of the pull along the ground is cut
   to 0.45, so that it slides less on slopes. A boosting vehicle of type 5 feels less gravity the more
   throttle it has. */
// @retail 0xf7ed0
void vehicle_scale_impulse(long vehicle_index, vector3f *impulse)
{
	s_vehicle *vehicle = (s_vehicle *)object_try_get(vehicle_index, 2);

	if (vehicle->driver_presence != 0.0f)
	{
		byte *definition = VEHICLE_DEFINITION_GET(vehicle);
		real scale = *(real *)(definition + 0x2e0);

		impulse->i *= scale;
		impulse->j *= scale;
		impulse->k *= scale;
		switch (*(short *)(definition + 0x1f0))
		{
		case 0:
		case 1:
		{
			long seat_count = *(long *)(definition + 0x2f0);

			if (seat_count > 0)
			{
				long empty = 0;
				long i;

				for (i = 0; i < seat_count; i++)
				{
					if (!(vehicle->contact_flags & (1 << i)))
					{
						empty++;
					}
				}
				if (empty > seat_count >> 1)
				{
					vector3f const *up = &vehicle->up;
					real dot = up->i * impulse->i + up->j * impulse->j + up->k * impulse->k;

					if (0.0f > dot)
					{
						vector3f into;

						into.i = up->i * dot;
						into.j = up->j * dot;
						into.k = up->k * dot;
						impulse->i = (impulse->i - into.i) * 0.45f + into.i;
						impulse->j = (impulse->j - into.j) * 0.45f + into.j;
						impulse->k = (impulse->k - into.k) * 0.45f + into.k;
					}
				}
			}
			break;
		}
		case 5:
			if (unit_get_boost_fraction(vehicle_index) > 0.0f)
			{
				real damping = 1.0f - (vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle);

				impulse->i *= damping;
				impulse->j *= damping;
				impulse->k *= damping;
			}
			break;
		}
	}
}

void __stdcall simulation_event_send_vehicle_trick(long vehicle_index, long flip);
bool vehicle_start_trick(long vehicle_index, long flip);
matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
extern real g_vector_half_turn_radians;
extern real g_vector_full_turn_radians;

/* Turns a forward and an up vector in their own plane, by the sine and cosine of an angle. */
PRIVATE inline void vehicle_tilt(vector3f *forward, vector3f *up, real sine, real cosine)
{
	vector3f backward;

	vector3f_negate_ab(forward, &backward);
	forward->i = cosine * forward->i + sine * up->i;
	forward->j = cosine * forward->j + sine * up->j;
	forward->k = cosine * forward->k + sine * up->k;
	vehicle_turn_toward(&backward, sine, up, cosine);
}

/* The physics of type 5 vehicles, which fly forward like a plane. Starts a trick that the driver asks for,
   once the last one began long enough ago. A force pushes toward the wanted speed along the nose, faster in
   a dive or with the boost and slower in a climb, and another toward the sideways speed, not while boosting
   but with more force in a roll. Lift against gravity grows with the speed. A torque turns the vehicle to
   where the driver wants to face, or through the trick, and banks it into turns. */
// @retail 0xf4800
void __stdcall vehicle_update_flight_physics(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	if (vehicle->trick_ticks > vehicle_round(g_game_time_globals->ticks_per_second * g_vehicle_flight_trick_cooldown))
	{
		long flip = vehicle_get_requested_trick(vehicle_index);
		if (flip)
			vehicle_start_trick(vehicle_index, flip);
	}

	matrix3x3 facing;
	matrix3x3 flip_orientation;
	bool flipping = vehicle_build_trick_orientation(vehicle_index, &facing, state, &flip_orientation);
	vehicle->trick_ticks = (byte)MIN(vehicle->trick_ticks + 1, 0xfe);

	s_vehicle_hover_definition const *definition = (s_vehicle_hover_definition const *)VEHICLE_DEFINITION_GET(vehicle);
	vector3f const *forward = &vehicle->forward;
	real pitch = (real)atan2(vehicle->forward.k, magnitude2d((vector2f const *)&vehicle->forward));
	real slope_scale = (0.0f > pitch ? 1.0f : -1.0f) * PIN(ABSOLUTE(pitch), 0.0f, 0.58904862f) * g_vehicle_flight_pitch_speed_scale * 1.6976527f + 1.0f;
	real scale = TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_boosting) ?
		((definition->boost_scale - 1.0f) * unit_get_boost_fraction(vehicle_index)) + 1.0f : 1.0f;
	real maximum_speed = definition->speed.maximum * scale * slope_scale;

	vector3f linear_velocity;
	vector3f angular_velocity;
	object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
	vector3d_from_points3d((point3f const *)&g_physics_globals->vector, (point3f const *)&linear_velocity, &linear_velocity);

	vector3f target;
	real speed_target = vehicle->controls.speed * scale * slope_scale;
	target.i = forward->i * speed_target;
	target.j = forward->j * speed_target;
	target.k = forward->k * speed_target;

	real fraction;
	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_boosting) && !flipping && !TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_braking))
		fraction = 1.0f;
	else if (vehicle->controls.speed > 0.0f)
		fraction = 0.001f > ABSOLUTE(maximum_speed) ? 0.0f : vehicle->controls.speed / maximum_speed;
	else
		fraction = 0.001f > ABSOLUTE(definition->speed.minimum) ? 0.0f : -(vehicle->controls.speed / definition->speed.minimum);

	vector3f acceleration;
	vehicle_compute_limited_acceleration(&linear_velocity, &target, &acceleration, definition->speed.acceleration * fraction,
		definition->speed.deceleration * fraction, component_time_step());
	if (vehicle->controls.speed == 0.0f)
	{
		vector3f drift;
		vector3f_scale(&facing.left, dot3f(&facing.left, &linear_velocity), &drift);
		vector3d_from_points3d((point3f const *)&drift, (point3f const *)&linear_velocity, &drift);
		drift.k = 0.0f;
		if (vector3f_normalize_get_length(&drift) != 0.0f)
		{
			vector3f push;
			vector3f_scale(&drift, 0.0f - ABSOLUTE(definition->speed.deceleration) * g_vehicle_flight_idle_deceleration_scale, &push);
			vector3f_add(&acceleration, &push, &acceleration);
		}
	}
	if (0.0f >= vehicle->controls.speed)
	{
		vector3f next;
		vector3f_add(&acceleration, &linear_velocity, &next);
		for (long axis = 0; axis < 3; axis++)
		{
			bool slowing = 0.0f >= acceleration.n[axis];
			acceleration.n[axis] = (next.n[axis] >= 0.0f) == slowing ? acceleration.n[axis] : 0.0f - linear_velocity.n[axis];
		}
		acceleration.k = 0.0f;
	}

	bool rolling = vehicle_is_performing_trick(vehicle_index) && (vehicle->trick == 1 || vehicle->trick == 2);
	if (!TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->driving_flags)->is_boosting) || rolling)
	{
		real side_scale = rolling ? (1.0f - vehicle_get_trick_progress(vehicle_index)) * g_vehicle_roll_lateral_speed_scale * scale : 1.0f;
		real maximum = definition->speed.maximum * side_scale;
		real minimum = definition->speed.maximum * side_scale;
		real side_fraction;
		if (vehicle->controls.turn * side_scale > 0.0f)
			side_fraction = 0.001f > ABSOLUTE(maximum) ? 0.0f : vehicle->controls.turn * side_scale / maximum;
		else
			side_fraction = 0.001f > ABSOLUTE(minimum) ? 0.0f : -(vehicle->controls.turn * side_scale / minimum);

		vector3f side_target;
		vector3f_scale(&facing.left, vehicle->controls.turn * side_scale, &side_target);
		real side_speed = dot3f(&facing.left, &linear_velocity);
		vector3f side_velocity;
		vector3f_scale(&facing.left, side_speed, &side_velocity);
		vector3f side_acceleration;
		vehicle_compute_limited_acceleration(&side_velocity, &side_target, &side_acceleration, definition->slide.acceleration * side_fraction,
			(side_fraction * side_scale) * definition->slide.deceleration, component_time_step());
		vector3f lost;
		vector3f_scale(&facing.left, dot3f_kij(&facing.left, &acceleration) * side_fraction, &lost);
		vector3d_from_points3d((point3f const *)&lost, (point3f const *)&acceleration, &acceleration);
		vector3f_add(&side_acceleration, &acceleration, &acceleration);
		if (vehicle->controls.turn == 0.0f)
		{
			real limit = ABSOLUTE(side_speed);
			real clamped = PIN(g_vehicle_flight_idle_deceleration_scale * definition->slide.deceleration, -limit, limit);
			vector3f push;
			vector3f_scale(&facing.left, 0.0f > side_speed ? clamped : -clamped, &push);
			vector3f_add(&push, &acceleration, &acceleration);
		}
	}

	real horizontal_speed = magnitude2d((vector2f const *)&linear_velocity);
	real lift = MAX(ABSOLUTE(vehicle->controls.speed), MAX(ABSOLUTE(vehicle->controls.turn), horizontal_speed)) - g_vehicle_flight_lift_min_speed;
	lift = MIN(MAX(0.0f, lift), g_vehicle_flight_lift_max_speed) / (g_vehicle_flight_lift_max_speed - g_vehicle_flight_lift_min_speed);
	lift = PIN(lift, 0.0f, 1.0f);
	if (vehicle->controls.speed == 0.0f && !flipping)
		lift = lift * (1.0f - PIN(linear_velocity.k, 0.0f, 1.0f) * 0.2f);
	lift = PIN(lift, 0.0f, 1.0f);
	lift *= definition->lift;
	acceleration.k += lift * g_physics_globals->gravity;

	vector3f force;
	vector3f_scale(&acceleration, state->mass * vehicle->driver_presence, &force);

	real maximum_turn_rate = definition->maximum_turn_rate * 0.017453292f;
	real turn_rate = definition->maximum_turn_rate * 0.017453292f;
	matrix3x3 current;
	current.forward = vehicle->forward;
	cross3f_staged(&vehicle->up, &vehicle->forward, &current.left);
	current.up = vehicle->up;

	matrix3x3 desired;
	if (flipping)
	{
		desired = flip_orientation;
	}
	else
	{
		desired.forward = vehicle->local_velocity;
		vector3f_add_scaled(g_real_math_up3d, &desired.forward, 0.0f - desired.forward.k, &desired.up);
		if (normalize3d(&desired.up) == 0.0f)
			desired.up = *g_real_math_forward3d;
	}
	if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(vehicle->unit_flags)->steering_prevents_sleep) && !unit_is_controlled_by_actor(vehicle_index))
	{
		vehicle_tilt(&desired.forward, &desired.up, (real)sin(definition->unmanned_pitch), (real)cos(definition->unmanned_pitch));
	}
	if (!flipping || vehicle->trick != 3)
	{
		real maximum_bank = definition->maximum_steering * 0.017453292f;
		real speed_ratio = 0.001f > definition->speed.maximum ? 0.0f : ABSOLUTE(vehicle->controls.speed) / definition->speed.maximum;
		real steering_ratio = 0.001f > maximum_bank ? 0.0f : vehicle->controls.steering_angle / maximum_bank;
		real steering = (real)fabs(steering_ratio);
		real slide_ratio = 0.001f > definition->slide.maximum ? 0.0f : vehicle->controls.turn / definition->slide.maximum;
		real band = ABSOLUTE(steering) * 2.0f;
		real drift = cross_product2d((vector2f const *)&desired.forward, (vector2f const *)&linear_velocity);
		if (0.001f > ABSOLUTE(drift))
			drift = 0.0f;
		else if (0.0f > drift)
			drift = MIN(drift + band, 0.0f) - band;
		else
			drift = MAX(0.0f, drift - band) + band;
		real turn_bank = MAX(speed_ratio, steering) / maximum_speed * drift * maximum_bank;
		real slide_bank = slide_ratio * maximum_bank * -0.7f;
		real bank;
		if (0.0f > slide_bank)
			bank = 0.0f > turn_bank ? MIN(turn_bank, slide_bank) : slide_bank + turn_bank;
		else
			bank = turn_bank >= 0.0f ? MAX(turn_bank, slide_bank) : slide_bank + turn_bank;
		vector3f side;
		cross3f(&desired.forward, &desired.up, &side);
		vehicle_turn_toward(&side, (real)(sin(bank)), &desired.up, (real)cos(bank));
	}
	cross3f_staged(&desired.up, &desired.forward, &desired.left);

	quaternionf rotation;
	vector3f axis;
	real angle;
	matrix3x3_swap_rows_and_columns(&current, &current);
	quaternion_from_matrix3x3(matrix3x3_concatenate(&desired, &current, &flip_orientation), &rotation);
	axis = *(vector3f const *)&rotation;
	angle = (real)atan2(normalize3d(&axis), rotation.w) * 2.0f;
	if (angle > g_vector_half_turn_radians)
	{
		vector3f_negate_ab(&axis, &axis);
		angle = g_vector_full_turn_radians - angle;
	}

	real rate = angle * turn_rate * 0.31830987f;
	vector3f spin;
	vector3f_scale(&axis, rate, &spin);
	vector3d_from_points3d((point3f const *)&vehicle->angular_velocity, (point3f const *)&spin, &spin);
	vector3f_scale(&spin, 1.0f / component_time_step(), &spin);

	matrix3x3 inertia;
	matrix3x3 orientation = state->matrix.rotation;
	matrix3x3_concatenate(&orientation, (matrix3x3 const *)&state->rotational_inertia, &inertia);
	matrix3x3_concatenate(&inertia, matrix3x3_swap_rows_and_columns(&orientation, &orientation), &inertia);

	vector3f torque;
	matrix3x3_rotate_vector(&inertia, &spin, &torque);
	torque.i *= definition->turn_torque_scale * vehicle->driver_presence;
	torque.j *= definition->turn_torque_scale * vehicle->driver_presence;
	torque.k *= definition->turn_torque_scale * vehicle->driver_presence;

	real spin_ratio = (real)(sqrt(length_sq3f(&vehicle->angular_velocity)) / maximum_turn_rate);
	real change;
	if (spin_ratio > vehicle->turn_rate_fraction)
	{
		real remaining = 1.0f - vehicle->turn_rate_fraction;
		change = PIN(remaining * remaining * 0.2f, 0.01f, 0.05f);
		change = MIN(spin_ratio - vehicle->turn_rate_fraction, change);
	}
	else
	{
		change = -MAX(vehicle->turn_rate_fraction * vehicle->turn_rate_fraction * 0.05f, 0.005f);
		change = MAX(spin_ratio - vehicle->turn_rate_fraction, change);
	}
	vehicle->turn_rate_fraction += change;
	for (long point = 0; point < state->definition->point_count; point++)
		state->points[point].mass = vehicle->driver_presence;
	vehicle_apply_physics_step(vehicle_index, state, 0.0f, &force, &torque);
}

/* Counts the ticks since the vehicle last touched the ground, the ticks for which it has touched something,
   and those for which it has done so upside down, each up to 255. For type 5 the vehicle must lean over a
   little more to count as upside down. */
// @retail 0xf6bd0
void __stdcall vehicle_update_contact_timers(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real upside_down = *(short *)(definition + 0x1f0) == 5 ? -0.075f : 0.0f;
	bool touching = false;
	long i;

	if (vehicle->airborne_ticks < 0xff)
	{
		vehicle->airborne_ticks++;
	}
	for (i = 0; i < *(long *)(definition + 0x2e8); i++)
	{
		if (state->points[i].is_touching)
		{
			vehicle->airborne_ticks = 0;
			break;
		}
	}
	for (i = 0; i < *(long *)(definition + 0x2f0); i++)
	{
		if (state->contacts[i].is_touching_ground)
		{
			touching = true;
			break;
		}
	}
	if ((vehicle->havok_component_index != NONE &&
		havok_component_get(vehicle->havok_component_index)->contacts.size) || touching)
	{
		if (vehicle->contact_ticks < 0xff)
		{
			vehicle->contact_ticks++;
		}
		vehicle->airborne_ticks = 0;
		if (upside_down > vehicle->up.k)
		{
			if (vehicle->inverted_contact_ticks < 0xff)
			{
				vehicle->inverted_contact_ticks++;
			}
			return;
		}
	}
	else
	{
		vehicle->contact_ticks = 0;
	}
	vehicle->inverted_contact_ticks = 0;
}

/* the definition of the vehicle object type: its name, its callbacks and the types it is built on, itself
   last (s_object_type_definition in object_dispatch.h names the callbacks) */
struct s_vehicle_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void *functions[29];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

extern s_vehicle_type_definition_view g_object_type_vehicle;

/* callbacks that do nothing, and the object and unit types that the vehicle type builds on */
void callback_empty();
void __stdcall callback_ignore_argument(dword value);
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
struct s_unit_type_definition_view;
extern s_unit_type_definition_view g_object_type_unit;

s_vehicle_type_definition_view g_object_type_vehicle =
{
	"vehicle",
	'vehi',
	0x428,
	0x70,
	0x540078,
	{
		(void *)callback_empty, (void *)callback_empty, (void *)callback_empty, (void *)callback_empty,
		NULL, NULL, NULL, (void *)vehicle_create,
		(void *)vehicle_place, NULL, NULL, NULL,
		(void *)vehicle_on_simulation_tick, NULL, NULL, (void *)vehicle_query_function_value,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, (void *)vehicle_adjust_node_orientations,
		NULL, NULL, (void *)vehicle_on_physics_detached, NULL,
		(void *)callback_ignore_argument
	},
	{ &g_object_type_base, &g_object_type_unit, &g_object_type_vehicle }
};
