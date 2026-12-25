#ifndef VEHICLE_TAG_DEFINITION_H
#define VEHICLE_TAG_DEFINITION_H

#include "object_tag_definitions.h"

struct s_vehicle_gear;
struct s_vehicle_friction_point;
struct s_vehicle_contact_definition;

/* The limits of a speed in the vehicle definition, forward or left (maximum) and in reverse or right
   (minimum), and the rates at which it changes away from zero and back. */
struct s_vehicle_rates
{
	real maximum;
	real minimum;
	real acceleration;
	real deceleration;
};

/* Bit 0 of the physics flags starts the vehicle at rest and skips the driving and suspension updates. */
struct s_vehicle_physics_definition
{
	union { dword flags; byte flags_low; };
	byte unknown04[0x34 - 0x4];
	real lift;
	byte unknown38[4];
	long point_count;
	struct s_vehicle_friction_point *grip_points;
	long contact_count;
	union { struct s_vehicle_contact_definition *contacts; byte *contact_data; };
};

/* Types 3, 4 and 5 share this definition. maximum_steering is in degrees, maximum_turn_rate in degrees
   per second and unmanned_pitch in radians. lift scales both gravity in vehicle_scale_impulse and the
   lift that opposes it in flight. */
struct s_vehicle_tag_definition : s_unit_definition
{
	dword flags;
	short type;
	short steering_mode;
	s_vehicle_rates speed;
	real_bounds steering_angles;
	real wheel_spin_limit;
	real maximum_turn_rate;
	real region_switch_speed;
	short specific_type;
	byte unknown21a[6];
	real steering_scale;
	byte unknown224[8];
	s_vehicle_rates slide;
	real_bounds flip_rate;
	short unknown244;
	byte unknown246[6];
	real unmanned_pitch;
	real maximum_steering_angle;
	real steering_exponent;
	byte unknown258[4];
	real boost_rate;
	real engine_inertia;
	real maximum_angular_velocity;
	long gear_count;
	s_vehicle_gear *gears;
	real turn_torque_scale;
	byte unknown274[8];
	real idle_friction_scale;
	real traction;
	byte unknown284[4];
	long suspension_sound_index;
	byte unknown28c[0x2a0 - 0x28c];
	long engine_wash_effect_index;
	byte unknown2a4[8];
	s_vehicle_physics_definition physics;
};

typedef char assert_vehicle_rates_size[(sizeof(s_vehicle_rates) == 0x10) ? 1 : -1];
typedef char assert_vehicle_rates_maximum[(offsetof(s_vehicle_rates, maximum) == 0x0) ? 1 : -1];
typedef char assert_vehicle_rates_minimum[(offsetof(s_vehicle_rates, minimum) == 0x4) ? 1 : -1];
typedef char assert_vehicle_rates_acceleration[(offsetof(s_vehicle_rates, acceleration) == 0x8) ? 1 : -1];
typedef char assert_vehicle_rates_deceleration[(offsetof(s_vehicle_rates, deceleration) == 0xc) ? 1 : -1];
typedef char assert_vehicle_physics_definition_size[(sizeof(s_vehicle_physics_definition) == 0x4c) ? 1 : -1];
typedef char assert_vehicle_physics_definition_flags[(offsetof(s_vehicle_physics_definition, flags) == 0x0) ? 1 : -1];
typedef char assert_vehicle_physics_definition_lift[(offsetof(s_vehicle_physics_definition, lift) == 0x34) ? 1 : -1];
typedef char assert_vehicle_physics_definition_point_count[(offsetof(s_vehicle_physics_definition, point_count) == 0x3c) ? 1 : -1];
typedef char assert_vehicle_physics_definition_grip_points[(offsetof(s_vehicle_physics_definition, grip_points) == 0x40) ? 1 : -1];
typedef char assert_vehicle_physics_definition_contact_count[(offsetof(s_vehicle_physics_definition, contact_count) == 0x44) ? 1 : -1];
typedef char assert_vehicle_physics_definition_contacts[(offsetof(s_vehicle_physics_definition, contacts) == 0x48) ? 1 : -1];
typedef char assert_vehicle_tag_definition_size[(sizeof(s_vehicle_tag_definition) == 0x2f8) ? 1 : -1];
typedef char assert_vehicle_tag_definition_object_model_tag_index[(offsetof(s_vehicle_tag_definition, object.model_tag_index) == 0x38) ? 1 : -1];
typedef char assert_vehicle_tag_definition_flags[(offsetof(s_vehicle_tag_definition, flags) == 0x1ec) ? 1 : -1];
typedef char assert_vehicle_tag_definition_type[(offsetof(s_vehicle_tag_definition, type) == 0x1f0) ? 1 : -1];
typedef char assert_vehicle_tag_definition_steering_mode[(offsetof(s_vehicle_tag_definition, steering_mode) == 0x1f2) ? 1 : -1];
typedef char assert_vehicle_tag_definition_speed_maximum[(offsetof(s_vehicle_tag_definition, speed.maximum) == 0x1f4) ? 1 : -1];
typedef char assert_vehicle_tag_definition_speed_minimum[(offsetof(s_vehicle_tag_definition, speed.minimum) == 0x1f8) ? 1 : -1];
typedef char assert_vehicle_tag_definition_steering_angles[(offsetof(s_vehicle_tag_definition, steering_angles) == 0x204) ? 1 : -1];
typedef char assert_vehicle_tag_definition_steering_angles_lo[(offsetof(s_vehicle_tag_definition, steering_angles.lo) == 0x204) ? 1 : -1];
typedef char assert_vehicle_tag_definition_steering_angles_hi[(offsetof(s_vehicle_tag_definition, steering_angles.hi) == 0x208) ? 1 : -1];
typedef char assert_vehicle_tag_definition_wheel_spin_limit[(offsetof(s_vehicle_tag_definition, wheel_spin_limit) == 0x20c) ? 1 : -1];
typedef char assert_vehicle_tag_definition_maximum_turn_rate[(offsetof(s_vehicle_tag_definition, maximum_turn_rate) == 0x210) ? 1 : -1];
typedef char assert_vehicle_tag_definition_region_switch_speed[(offsetof(s_vehicle_tag_definition, region_switch_speed) == 0x214) ? 1 : -1];
typedef char assert_vehicle_tag_definition_specific_type[(offsetof(s_vehicle_tag_definition, specific_type) == 0x218) ? 1 : -1];
typedef char assert_vehicle_tag_definition_steering_scale[(offsetof(s_vehicle_tag_definition, steering_scale) == 0x220) ? 1 : -1];
typedef char assert_vehicle_tag_definition_slide_maximum[(offsetof(s_vehicle_tag_definition, slide.maximum) == 0x22c) ? 1 : -1];
typedef char assert_vehicle_tag_definition_slide_minimum[(offsetof(s_vehicle_tag_definition, slide.minimum) == 0x230) ? 1 : -1];
typedef char assert_vehicle_tag_definition_flip_rate_lo[(offsetof(s_vehicle_tag_definition, flip_rate.lo) == 0x23c) ? 1 : -1];
typedef char assert_vehicle_tag_definition_flip_rate_hi[(offsetof(s_vehicle_tag_definition, flip_rate.hi) == 0x240) ? 1 : -1];
typedef char assert_vehicle_tag_definition_unknown244[(offsetof(s_vehicle_tag_definition, unknown244) == 0x244) ? 1 : -1];
typedef char assert_vehicle_tag_definition_unmanned_pitch[(offsetof(s_vehicle_tag_definition, unmanned_pitch) == 0x24c) ? 1 : -1];
typedef char assert_vehicle_tag_definition_maximum_steering_angle[(offsetof(s_vehicle_tag_definition, maximum_steering_angle) == 0x250) ? 1 : -1];
typedef char assert_vehicle_tag_definition_steering_exponent[(offsetof(s_vehicle_tag_definition, steering_exponent) == 0x254) ? 1 : -1];
typedef char assert_vehicle_tag_definition_boost_rate[(offsetof(s_vehicle_tag_definition, boost_rate) == 0x25c) ? 1 : -1];
typedef char assert_vehicle_tag_definition_engine_inertia[(offsetof(s_vehicle_tag_definition, engine_inertia) == 0x260) ? 1 : -1];
typedef char assert_vehicle_tag_definition_maximum_angular_velocity[(offsetof(s_vehicle_tag_definition, maximum_angular_velocity) == 0x264) ? 1 : -1];
typedef char assert_vehicle_tag_definition_gear_count[(offsetof(s_vehicle_tag_definition, gear_count) == 0x268) ? 1 : -1];
typedef char assert_vehicle_tag_definition_gears[(offsetof(s_vehicle_tag_definition, gears) == 0x26c) ? 1 : -1];
typedef char assert_vehicle_tag_definition_turn_torque_scale[(offsetof(s_vehicle_tag_definition, turn_torque_scale) == 0x270) ? 1 : -1];
typedef char assert_vehicle_tag_definition_idle_friction_scale[(offsetof(s_vehicle_tag_definition, idle_friction_scale) == 0x27c) ? 1 : -1];
typedef char assert_vehicle_tag_definition_traction[(offsetof(s_vehicle_tag_definition, traction) == 0x280) ? 1 : -1];
typedef char assert_vehicle_tag_definition_suspension_sound_index[(offsetof(s_vehicle_tag_definition, suspension_sound_index) == 0x288) ? 1 : -1];
typedef char assert_vehicle_tag_definition_engine_wash_effect_index[(offsetof(s_vehicle_tag_definition, engine_wash_effect_index) == 0x2a0) ? 1 : -1];
typedef char assert_vehicle_tag_definition_physics_flags_low[(offsetof(s_vehicle_tag_definition, physics.flags_low) == 0x2ac) ? 1 : -1];
typedef char assert_vehicle_tag_definition_physics_lift[(offsetof(s_vehicle_tag_definition, physics.lift) == 0x2e0) ? 1 : -1];
typedef char assert_vehicle_tag_definition_physics_point_count[(offsetof(s_vehicle_tag_definition, physics.point_count) == 0x2e8) ? 1 : -1];
typedef char assert_vehicle_tag_definition_physics_grip_points[(offsetof(s_vehicle_tag_definition, physics.grip_points) == 0x2ec) ? 1 : -1];
typedef char assert_vehicle_tag_definition_physics_contact_count[(offsetof(s_vehicle_tag_definition, physics.contact_count) == 0x2f0) ? 1 : -1];
typedef char assert_vehicle_tag_definition_physics_contact_data[(offsetof(s_vehicle_tag_definition, physics.contact_data) == 0x2f4) ? 1 : -1];
typedef char assert_vehicle_tag_definition_unit_boost_boost_peak_power[(offsetof(s_vehicle_tag_definition, unit.boost.boost_peak_power) == 0x1d0) ? 1 : -1];

#endif
