/* A vehicle tag adds driving controls, gears and ground contacts to a unit.
   Start with s_vehicle_tag_definition. Its physics member (s_vehicle_physics_definition) holds the hover points,
   the friction points and the shapes used to find the ground under the vehicle. */

#ifndef VEHICLE_TAG_DEFINITION_H
#define VEHICLE_TAG_DEFINITION_H

#include "object_tag_definitions.h"
#include "layout_checks.h"

/* The hints distinguish vehicles by the controls they ask the driver to use. */
enum e_vehicle_hint_type
{
	_vehicle_hint_none = 0,
	_vehicle_hint_offhand_trigger = 1,
	_vehicle_hint_fire_and_boost = 3,
	_vehicle_hint_tricks = 4
};

enum
{
	k_vehicle_disable_physics_step = 1,  /* in s_vehicle_physics_definition::flags */
	k_vehicle_has_query_bounds = 1,  /* in s_vehicle_contact_geometry::flags */
	k_vehicle_shape_children = 4,
	k_vehicle_shape_list_header_size = 0x18
};

struct s_vehicle_gear;
struct s_hover_point_definition;
struct s_friction_point_definition;
struct c_physics_model_sphere_set;

/* Both speed limits are magnitudes. Forward or left reaches maximum, reverse or right reaches
   -negative_limit. Acceleration and deceleration give the change per second away from zero and back. */
struct s_vehicle_rates
{
	real maximum;
	real negative_limit;
	real acceleration;
	real deceleration;
};

/* One set of up to eight contact spheres in the tag's shape list. Map loading clears the filter. */
struct s_vehicle_sphere_set_child
{
	c_physics_model_sphere_set *sphere_set;
	long collision_filter;
};
CHECK_SIZE(s_vehicle_sphere_set_child, 8);

/* Local bounds of the contact query box that moves with the vehicle. */
struct s_vehicle_query_bounds
{
	real_bounds x;
	real_bounds y;
	real_bounds z;
};
CHECK_SIZE(s_vehicle_query_bounds, 0x18);

/* Map loading builds the tag's shape list over its header and inline children.
   Its sphere sets occupy the storage immediately after this record. */
struct s_vehicle_contact_geometry
{
	byte list_header[k_vehicle_shape_list_header_size];
	s_vehicle_sphere_set_child children[k_vehicle_shape_children];
	long sphere_set_count;
	union
	{
		dword flags;
		byte flags_low;
	};
	byte unknown40[8];
	s_vehicle_query_bounds bounds;  /* Valid only with k_vehicle_has_query_bounds. */
};
CHECK_OFFSET(s_vehicle_contact_geometry, children, 0x18);
CHECK_OFFSET(s_vehicle_contact_geometry, sphere_set_count, 0x38);
CHECK_OFFSET(s_vehicle_contact_geometry, flags, 0x3c);
CHECK_OFFSET(s_vehicle_contact_geometry, bounds, 0x48);
CHECK_SIZE(s_vehicle_contact_geometry, 0x60);

/* Hover points provide lift. Friction points, such as wheels, provide support and grip.
   At rest, one contact compressed by ground_depth exerts a force equal to the vehicle's weight
   along the ground normal. slope_full and slope_none are the vertical components of that normal
   at full and zero grip. */
struct s_vehicle_physics_definition
{
	union
	{
		dword flags;
		byte flags_low;
	};
	real ground_friction;
	real ground_depth;
	real ground_damping;
	real ground_sliding_friction;
	real slope_full;
	real slope_none;
	byte unknown1c[0x2c - 0x1c];
	real bank_lift;  /* Changes the reach of the hover probes on opposite sides. */
	real bank_scale;
	real lift;
	byte unknown38[4];
	long hover_point_count;
	s_hover_point_definition *hover_points;
	long contact_count;
	s_friction_point_definition *friction_points;
	long geometry_count;
	s_vehicle_contact_geometry *geometry;
};

/* s_vehicle_tag_definition::type selects the physics that move a vehicle. */
enum e_vehicle_physics_type
{
	_vehicle_differential_drive = 0,  /* turns by driving its two sides at different speeds */
	_vehicle_wheel_drive = 1,  /* steers with its wheels */
	_vehicle_kind_hover = 3,  /* thrusts forward, sideways, up and down */
	_vehicle_skating = 4,  /* glides forward or sideways while it has grip */
	_vehicle_flight = 5,  /* flies forward, banks in turns and can roll or loop */
	_vehicle_no_drive = 6  /* no driver controls, such as a fixed gun */
};

/* s_vehicle_tag_definition::steering_mode says how the driver's controls turn the vehicle. */
enum e_vehicle_steering_mode
{
	_steer_toward_heading = 0,  /* toward the facing goal, the direction that the driver wants to face */
	_steer_direct = 2  /* by the direction of the stick, which also selects forward or reverse */
};

/* s_vehicle_tag_definition::specific_type is a variation within the physics type. */
enum e_vehicle_specific_type
{
	/* Skating. All three have a higher yaw acceleration limit than other skating vehicles.
	   The code treats 2 and 3 alike. */
	_skating_slope_sensitive = 1,  /* also lowers speed limits uphill and raises them downhill */
	_skating_blended_turn_2 = 2,
	_skating_blended_turn_3 = 3,
	/* Hover. A button raises the limit of the turn rate while it is held. */
	_hover_turn_boost = 4
};

/* Bits of s_vehicle_tag_definition::flags. The last three choose how an actor steers the vehicle. */
enum
{
	_vehicle_ai_collision_hazard_bit = 7, /* Actors can treat the moving vehicle as a collision hazard. */
	k_vehicle_aim_along_facing_bit = 8, /* A gunner's weapon points where the vehicle faces. */
	k_vehicle_actor_steering_bit = 11,
	k_vehicle_flight_bit = 12,
	k_vehicle_strafe_bit = 13
};

/* All vehicle physics types share this layout. maximum_steering_angle is in degrees, maximum_turn_rate in degrees
   per second and unmanned_pitch in radians. physics.lift scales both gravity in vehicle_scale_gravity and the
   lift that opposes it in flight.
   Vehicle entry uses s_vehicle_tag_view (actor_behavior_vehicle_enter.cpp) for the seat pointer and individual
   flag bits. */
struct s_vehicle_tag_definition : s_unit_definition
{
	dword flags;
	short type;  /* e_vehicle_physics_type */
	short steering_mode;  /* e_vehicle_steering_mode */
	s_vehicle_rates speed;
	/* Wheel limits in degrees. lo holds the upper limit and hi the lower one. Flight also scales its bank angle by
	   lo. */
	real_bounds steering_angles;
	real wheel_spin_period;  /* Distance in world units that a wheel rolls before its animation starts again. */
	real maximum_turn_rate;
	real region_switch_speed;  /* At this speed in either direction the model switches to its fast regions. */
	short specific_type;  /* e_vehicle_specific_type */
	short hint_type;  /* e_vehicle_hint_type, independent of the physics type */
	long flip_prompt;
	real steering_scale;
	byte unknown224[8];
	s_vehicle_rates slide;
	real_bounds flip_rate;
	/* A rider ignores moving vehicles ranked at or below its own. On a transport a vehicle of rank zero
	   goes in a seat for small cargo and any other in one for large cargo (e_squad_seat_type in units.h). */
	short ai_hazard_rank;
	byte unknown246[6];
	real unmanned_pitch;
	real maximum_steering_angle;  /* Zero uses one degree. */
	real steering_exponent;  /* Zero gives a linear response. */
	byte unknown258[4];
	real crouch_transition_rate;  /* Change in crouch fraction per second. */
	real engine_inertia;
	real maximum_angular_velocity;
	long gear_count;
	s_vehicle_gear *gears;
	real turn_torque_scale;
	real seat_entry_impulse_scale;
	real seat_exit_impulse_scale;
	real idle_friction_scale;
	real traction;
	byte unknown284[4];
	long suspension_sound_index;  /* NONE for no sound */
	byte unknown28c[0x2a0 - 0x28c];
	long engine_wash_effect_index;  /* NONE for no wash */
	byte unknown2a4[8];
	s_vehicle_physics_definition physics;
};

CHECK_SIZE(s_vehicle_rates, 0x10);
CHECK_OFFSET(s_vehicle_rates, maximum, 0x0);
CHECK_OFFSET(s_vehicle_rates, negative_limit, 0x4);
CHECK_OFFSET(s_vehicle_rates, acceleration, 0x8);
CHECK_OFFSET(s_vehicle_rates, deceleration, 0xc);
CHECK_SIZE(s_vehicle_physics_definition, 0x54);
CHECK_OFFSET(s_vehicle_physics_definition, ground_friction, 0x4);
CHECK_OFFSET(s_vehicle_physics_definition, slope_none, 0x18);
CHECK_OFFSET(s_vehicle_physics_definition, bank_lift, 0x2c);
CHECK_OFFSET(s_vehicle_physics_definition, bank_scale, 0x30);
CHECK_OFFSET(s_vehicle_physics_definition, flags, 0x0);
CHECK_OFFSET(s_vehicle_physics_definition, lift, 0x34);
CHECK_OFFSET(s_vehicle_physics_definition, hover_point_count, 0x3c);
CHECK_OFFSET(s_vehicle_physics_definition, hover_points, 0x40);
CHECK_OFFSET(s_vehicle_physics_definition, contact_count, 0x44);
CHECK_OFFSET(s_vehicle_physics_definition, friction_points, 0x48);
CHECK_OFFSET(s_vehicle_physics_definition, geometry_count, 0x4c);
CHECK_OFFSET(s_vehicle_physics_definition, geometry, 0x50);
CHECK_SIZE(s_vehicle_tag_definition, 0x300);
CHECK_OFFSET(s_vehicle_tag_definition, physics.geometry_count, 0x2f8);
CHECK_OFFSET(s_vehicle_tag_definition, physics.geometry, 0x2fc);
CHECK_OFFSET(s_vehicle_tag_definition, object.model_tag_index, 0x38);
CHECK_OFFSET(s_vehicle_tag_definition, flags, 0x1ec);
CHECK_OFFSET(s_vehicle_tag_definition, type, 0x1f0);
CHECK_OFFSET(s_vehicle_tag_definition, steering_mode, 0x1f2);
CHECK_OFFSET(s_vehicle_tag_definition, speed.maximum, 0x1f4);
CHECK_OFFSET(s_vehicle_tag_definition, speed.negative_limit, 0x1f8);
CHECK_OFFSET(s_vehicle_tag_definition, steering_angles, 0x204);
CHECK_OFFSET(s_vehicle_tag_definition, steering_angles.lo, 0x204);
CHECK_OFFSET(s_vehicle_tag_definition, steering_angles.hi, 0x208);
CHECK_OFFSET(s_vehicle_tag_definition, wheel_spin_period, 0x20c);
CHECK_OFFSET(s_vehicle_tag_definition, maximum_turn_rate, 0x210);
CHECK_OFFSET(s_vehicle_tag_definition, region_switch_speed, 0x214);
CHECK_OFFSET(s_vehicle_tag_definition, specific_type, 0x218);
CHECK_OFFSET(s_vehicle_tag_definition, hint_type, 0x21a);
CHECK_OFFSET(s_vehicle_tag_definition, flip_prompt, 0x21c);
CHECK_OFFSET(s_vehicle_tag_definition, steering_scale, 0x220);
CHECK_OFFSET(s_vehicle_tag_definition, slide.maximum, 0x22c);
CHECK_OFFSET(s_vehicle_tag_definition, slide.negative_limit, 0x230);
CHECK_OFFSET(s_vehicle_tag_definition, flip_rate.lo, 0x23c);
CHECK_OFFSET(s_vehicle_tag_definition, flip_rate.hi, 0x240);
CHECK_OFFSET(s_vehicle_tag_definition, ai_hazard_rank, 0x244);
CHECK_OFFSET(s_vehicle_tag_definition, unmanned_pitch, 0x24c);
CHECK_OFFSET(s_vehicle_tag_definition, maximum_steering_angle, 0x250);
CHECK_OFFSET(s_vehicle_tag_definition, steering_exponent, 0x254);
CHECK_OFFSET(s_vehicle_tag_definition, crouch_transition_rate, 0x25c);
CHECK_OFFSET(s_vehicle_tag_definition, engine_inertia, 0x260);
CHECK_OFFSET(s_vehicle_tag_definition, maximum_angular_velocity, 0x264);
CHECK_OFFSET(s_vehicle_tag_definition, gear_count, 0x268);
CHECK_OFFSET(s_vehicle_tag_definition, gears, 0x26c);
CHECK_OFFSET(s_vehicle_tag_definition, turn_torque_scale, 0x270);
CHECK_OFFSET(s_vehicle_tag_definition, seat_entry_impulse_scale, 0x274);
CHECK_OFFSET(s_vehicle_tag_definition, seat_exit_impulse_scale, 0x278);
CHECK_OFFSET(s_vehicle_tag_definition, idle_friction_scale, 0x27c);
CHECK_OFFSET(s_vehicle_tag_definition, traction, 0x280);
CHECK_OFFSET(s_vehicle_tag_definition, suspension_sound_index, 0x288);
CHECK_OFFSET(s_vehicle_tag_definition, engine_wash_effect_index, 0x2a0);
CHECK_OFFSET(s_vehicle_tag_definition, physics.flags_low, 0x2ac);
CHECK_OFFSET(s_vehicle_tag_definition, physics.lift, 0x2e0);
CHECK_OFFSET(s_vehicle_tag_definition, physics.hover_point_count, 0x2e8);
CHECK_OFFSET(s_vehicle_tag_definition, physics.hover_points, 0x2ec);
CHECK_OFFSET(s_vehicle_tag_definition, physics.contact_count, 0x2f0);
CHECK_OFFSET(s_vehicle_tag_definition, physics.friction_points, 0x2f4);
CHECK_OFFSET(s_vehicle_tag_definition, unit.boost.boost_peak_power, 0x1d0);

#endif
