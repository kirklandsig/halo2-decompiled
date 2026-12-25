#ifndef VEHICLE_TAG_DEFINITION_H
#define VEHICLE_TAG_DEFINITION_H

#include "object_tag_definitions.h"
#include "layout_checks.h"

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

/* All vehicle physics types share this layout. maximum_steering is in degrees, maximum_turn_rate in degrees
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
	real crouch_transition_rate;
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

CHECK_SIZE(s_vehicle_rates, 0x10);
CHECK_OFFSET(s_vehicle_rates, maximum, 0x0);
CHECK_OFFSET(s_vehicle_rates, minimum, 0x4);
CHECK_OFFSET(s_vehicle_rates, acceleration, 0x8);
CHECK_OFFSET(s_vehicle_rates, deceleration, 0xc);
CHECK_SIZE(s_vehicle_physics_definition, 0x4c);
CHECK_OFFSET(s_vehicle_physics_definition, flags, 0x0);
CHECK_OFFSET(s_vehicle_physics_definition, lift, 0x34);
CHECK_OFFSET(s_vehicle_physics_definition, point_count, 0x3c);
CHECK_OFFSET(s_vehicle_physics_definition, grip_points, 0x40);
CHECK_OFFSET(s_vehicle_physics_definition, contact_count, 0x44);
CHECK_OFFSET(s_vehicle_physics_definition, contacts, 0x48);
CHECK_SIZE(s_vehicle_tag_definition, 0x2f8);
CHECK_OFFSET(s_vehicle_tag_definition, object.model_tag_index, 0x38);
CHECK_OFFSET(s_vehicle_tag_definition, flags, 0x1ec);
CHECK_OFFSET(s_vehicle_tag_definition, type, 0x1f0);
CHECK_OFFSET(s_vehicle_tag_definition, steering_mode, 0x1f2);
CHECK_OFFSET(s_vehicle_tag_definition, speed.maximum, 0x1f4);
CHECK_OFFSET(s_vehicle_tag_definition, speed.minimum, 0x1f8);
CHECK_OFFSET(s_vehicle_tag_definition, steering_angles, 0x204);
CHECK_OFFSET(s_vehicle_tag_definition, steering_angles.lo, 0x204);
CHECK_OFFSET(s_vehicle_tag_definition, steering_angles.hi, 0x208);
CHECK_OFFSET(s_vehicle_tag_definition, wheel_spin_limit, 0x20c);
CHECK_OFFSET(s_vehicle_tag_definition, maximum_turn_rate, 0x210);
CHECK_OFFSET(s_vehicle_tag_definition, region_switch_speed, 0x214);
CHECK_OFFSET(s_vehicle_tag_definition, specific_type, 0x218);
CHECK_OFFSET(s_vehicle_tag_definition, steering_scale, 0x220);
CHECK_OFFSET(s_vehicle_tag_definition, slide.maximum, 0x22c);
CHECK_OFFSET(s_vehicle_tag_definition, slide.minimum, 0x230);
CHECK_OFFSET(s_vehicle_tag_definition, flip_rate.lo, 0x23c);
CHECK_OFFSET(s_vehicle_tag_definition, flip_rate.hi, 0x240);
CHECK_OFFSET(s_vehicle_tag_definition, unknown244, 0x244);
CHECK_OFFSET(s_vehicle_tag_definition, unmanned_pitch, 0x24c);
CHECK_OFFSET(s_vehicle_tag_definition, maximum_steering_angle, 0x250);
CHECK_OFFSET(s_vehicle_tag_definition, steering_exponent, 0x254);
CHECK_OFFSET(s_vehicle_tag_definition, crouch_transition_rate, 0x25c);
CHECK_OFFSET(s_vehicle_tag_definition, engine_inertia, 0x260);
CHECK_OFFSET(s_vehicle_tag_definition, maximum_angular_velocity, 0x264);
CHECK_OFFSET(s_vehicle_tag_definition, gear_count, 0x268);
CHECK_OFFSET(s_vehicle_tag_definition, gears, 0x26c);
CHECK_OFFSET(s_vehicle_tag_definition, turn_torque_scale, 0x270);
CHECK_OFFSET(s_vehicle_tag_definition, idle_friction_scale, 0x27c);
CHECK_OFFSET(s_vehicle_tag_definition, traction, 0x280);
CHECK_OFFSET(s_vehicle_tag_definition, suspension_sound_index, 0x288);
CHECK_OFFSET(s_vehicle_tag_definition, engine_wash_effect_index, 0x2a0);
CHECK_OFFSET(s_vehicle_tag_definition, physics.flags_low, 0x2ac);
CHECK_OFFSET(s_vehicle_tag_definition, physics.lift, 0x2e0);
CHECK_OFFSET(s_vehicle_tag_definition, physics.point_count, 0x2e8);
CHECK_OFFSET(s_vehicle_tag_definition, physics.grip_points, 0x2ec);
CHECK_OFFSET(s_vehicle_tag_definition, physics.contact_count, 0x2f0);
CHECK_OFFSET(s_vehicle_tag_definition, physics.contact_data, 0x2f4);
CHECK_OFFSET(s_vehicle_tag_definition, unit.boost.boost_peak_power, 0x1d0);

#endif
