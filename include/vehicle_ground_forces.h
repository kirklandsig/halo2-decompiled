/* Defines the vehicle's driving flags and the ground contacts used in each physics step.
   The flags track driving and motion and help select which model regions show fast motion.
   Hover points lift the vehicle. Wheels and other friction points support it, grip the ground and slip.
   A skating vehicle (_vehicle_skating in the tag) glides forward or sideways.
   Each tick the drive combines the forces at these markers and tests whether the parking brake can hold. */

#ifndef VEHICLE_GROUND_FORCES_H
#define VEHICLE_GROUND_FORCES_H

#include "vehicle_tag_definition.h"
#include "object_region_choices.h"
#include "impacts.h"

/* The room for points in one physics step, and the body of the vehicle that takes the forces. */
enum
{
	k_vehicle_hover_point_capacity = 16,
	k_vehicle_contact_capacity = 16,
	k_hover_damage_state_count = 5,
	k_vehicle_main_body = 0
};

// These flags describe the vehicle's driving and motion state. The two bytes share a word for flag updates.
// At the region switch speed, the vehicle marks model regions as fast. With the handbrake engaged,
// it excludes the regions of wheels that use the handbrake. has_masked_fast_regions records that case.
// Direct steering marks reverse input above 0.3 in magnitude.
struct s_vehicle_driving_flags
{
	word has_fast_regions : 1;
	word has_masked_fast_regions : 1;
	word has_fixed_motion : 1;
	word is_braking : 1;
	word is_boosting : 1;
	word is_handbrake_engaged : 1;
	word is_flipping : 1;
	word tracks_root_motion : 1;
	word update_suspension : 1;
	word reversing : 1;
	word : 6;
};

CHECK_SIZE(s_vehicle_driving_flags, 2);

/* One hover marker in the vehicle tag. Compression is full within radius and falls to zero over the next
   height units. Its square scales the gravity term. The vertical component of the up axis scales
   damped lift between slope_none and slope_full. */
struct s_hover_point_definition
{
	long marker_name;
	dword flags;  /* Bit 0 lets damage to this region make a skating vehicle's lift fluctuate. */
	real strength;
	real offset;  /* No code reads it. It is zero in every vehicle on the disc. */
	real height;
	real damping;
	real slope_full;
	real slope_none;
	real radius;
	byte unknown24[0x32 - 0x24];
	short region_index;  /* Outside the region array, damage causes no wobble. */
	byte unknown34[4];
	real wobble_by_damage_state[k_hover_damage_state_count];  /* Fraction of lift that noise can remove at each damage state. */
};

/* The vehicle tag selects which contacts the drive powers, the handbrake stops or damage can destroy. */
struct s_friction_point_flags
{
	dword : 1;
	dword powered : 1;
	dword steers_with_input : 1;  /* The wheel turns with the driver's steering. */
	dword steers_against_input : 1;  /* It turns the opposite way. No vehicle on the disc has such a wheel. */
	dword uses_handbrake : 1;
	dword can_be_destroyed : 1;
	dword : 26;
};

/* One wheel or other ground contact in the tag. Slip above sliding_speed starts a slide.
   Braking or locking counts all motion along the surface for this test. Only braking selects
   the brake threshold and friction values. Both speed thresholds are in world units per second. */
struct s_friction_point_definition
{
	long marker_name;
	union
	{
		s_friction_point_flags flags;
		dword flag_bits;
	};
	real mass_fraction;  /* Scales the friction force. */
	real radius;
	real damaged_radius;  /* No code reads it. On the disc it is less than radius for wheels that can be destroyed. */
	byte unknown14[4];
	real sliding_speed;
	real brake_sliding_friction;
	real brake_friction;
	real brake_sliding_speed;
	byte unknown28[0x40 - 0x28];
	c_surface_material_index material;
	short damage_state_threshold;
	long damage_region_name;
	long region_index;  /* NONE prevents damage from disabling this point. A valid region also requires can_be_destroyed
	                    for damage at or above damage_state_threshold to disable the point. */
};

CHECK_SIZE(s_hover_point_definition, 0x4c);
CHECK_OFFSET(s_hover_point_definition, region_index, 0x32);
CHECK_OFFSET(s_hover_point_definition, wobble_by_damage_state, 0x38);
CHECK_SIZE(s_friction_point_definition, 0x4c);
CHECK_OFFSET(s_friction_point_definition, flags, 4);
CHECK_OFFSET(s_friction_point_definition, material, 0x40);
CHECK_OFFSET(s_friction_point_definition, damage_state_threshold, 0x42);
CHECK_OFFSET(s_friction_point_definition, damage_region_name, 0x44);
CHECK_OFFSET(s_friction_point_definition, region_index, 0x48);

/* World transform and marker motion shared by both kinds of point during a physics step.
   The offset from the center of mass determines the torque produced by the force here. */
struct s_physics_point
{
	transform4x3f matrix;  /* Vehicle transform, with steering applied at wheels that turn. */
	point3f position;  /* Marker position in world space. */
	vector3f offset;
	vector3f velocity;
	vector3f force;
	vector3f torque;
};

/* A hover point in this step. Only markers on the root node are active.
   Their local y coordinates give the lever arm for banking. */
struct s_hover_point
{
	s_physics_point base;
	byte unknown70[0x80 - 0x70];
	bool touching;
	bool active;
	byte unknown82[2];
	point3f node_local_position;
	vector3f lift;
	real driver_power_scale;
	real wobble;  /* Fraction of lift that noise can take away. */
	real compression;  /* 0 at the end of the probe, 1 within the radius */
};
CHECK_SIZE(s_hover_point, 0xa8);

/* A contact in this step. The drive supplies the signed rolling speed for powered contacts.
   Free wheels follow the ground. Slip is the remaining speed relative to the surface after rolling.
   Both speeds are in world units per second. */
struct s_friction_point
{
	s_physics_point base;
	bool has_surface_velocity;
	byte unknown71[3];
	vector3f ground_velocity;
	bool touching;
	bool sliding;
	bool braking;  /* The handbrake is engaged and this point uses it. */
	bool locked;  /* The wheel brakes make friction oppose all motion along the surface.
	                 The drive sets the rolling speed of powered wheels to zero. */
	real compression;  /* Radius minus hit distance in world units, clamped to 0.001 through radius on a hit,
	                      zero on a miss. */
	real load;  /* Support force along the normal. */
	real speed;
	real slip;
	vector3f support;
	vector3f normal;
	long contact_handle;  /* Set to NONE when the ground query finds a hit. No code reads it. */
	/* A plain short, not a c_surface_material_index, because the constructor of that type would also
	   write the index on entry. vehicle_clear_contact_materials clears it explicitly. */
	short material_index;
	byte unknownb2;
	bool destroyed;
	byte unknownb4[0xd8 - 0xb4];
};
CHECK_SIZE(s_friction_point, 0xd8);

/* One tick of the vehicle's physics. Setup supplies the body and marker transforms.
   The skating drive stores the heading error in radians in steering. The wheel drive
   turns the contact matrices. The drive supplies rolling speeds for powered contacts.
   Ground friction then contributes to engine_load_torque. */
struct s_vehicle_physics_state
{
	long object_index;
	s_vehicle_physics_definition *definition;
	transform4x3f matrix;
	matrix3x3 local_inertia_tensor;
	point3f mass_center;
	real mass;
	real engine_load_torque;  /* Powered contacts subtract forward friction and add backward friction. */
	/* Throttle, sideways input and lift. vehicle_compute_ground_forces reads the first two as plain reals
	   to match the original's code. */
	union
	{
		vector3f movement_input;
		struct
		{
			real throttle;
			real lean;
		};
	};
	vector3f local_motion_direction;
	real steering;
	s_hover_point points[k_vehicle_hover_point_capacity];
	s_friction_point contacts[k_vehicle_contact_capacity];
};

CHECK_SIZE(s_physics_point, 0x70);
CHECK_OFFSET(s_hover_point, active, 0x81);
CHECK_OFFSET(s_hover_point, node_local_position, 0x84);
CHECK_OFFSET(s_hover_point, node_local_position.y, 0x88);
CHECK_OFFSET(s_friction_point, touching, 0x80);
CHECK_OFFSET(s_friction_point, sliding, 0x81);
CHECK_OFFSET(s_friction_point, braking, 0x82);
CHECK_OFFSET(s_friction_point, locked, 0x83);
CHECK_OFFSET(s_friction_point, speed, 0x8c);
CHECK_OFFSET(s_friction_point, material_index, 0xb0);
CHECK_OFFSET(s_friction_point, destroyed, 0xb3);
CHECK_OFFSET(s_vehicle_physics_state, matrix.rotation, 0xc);
CHECK_OFFSET(s_vehicle_physics_state, local_inertia_tensor, 0x3c);
CHECK_OFFSET(s_vehicle_physics_state, mass_center, 0x60);
CHECK_OFFSET(s_vehicle_physics_state, mass, 0x6c);
CHECK_OFFSET(s_vehicle_physics_state, movement_input, 0x74);
CHECK_OFFSET(s_vehicle_physics_state, local_motion_direction, 0x80);
CHECK_OFFSET(s_vehicle_physics_state, steering, 0x8c);
CHECK_OFFSET(s_vehicle_physics_state, points, 0x90);
CHECK_OFFSET(s_vehicle_physics_state, contacts, 0xb10);
CHECK_SIZE(s_vehicle_physics_state, 0x1890);

/* Writes the net force and net torque of the ground and returns true if the parking brake can hold.
   It also pushes loose bodies and updates slip effects.
   More than half of the intact contacts must grip. A contact grips if it is compressed, has a usable
   rolling direction along the ground and stays within the selected sliding speed threshold.
   No intact contact may report a surface velocity, even one of zero. The vertical component of the
   vehicle's up axis must exceed slope_none. */
bool __stdcall vehicle_compute_ground_forces(
	s_vehicle_physics_state *state, vector3f *net_force, vector3f *net_torque);

#endif
