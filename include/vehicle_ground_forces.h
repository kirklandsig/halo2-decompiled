/* The forces that the ground puts on a vehicle: the lift of its hover points and the support and friction
   of its contacts, such as wheels. */

#ifndef VEHICLE_GROUND_FORCES_H
#define VEHICLE_GROUND_FORCES_H

#include "vehicle_tag_definition.h"
#include "impacts.h"

enum
{
	k_vehicle_hover_point_capacity = 16,
	k_vehicle_contact_capacity = 16,
	k_vehicle_main_body = 0
};

// object_get_region_arrays returns one record per damage region.
struct s_vehicle_damage_region
{
	char permutation;
	char state;
	byte unknown02[6];
};
CHECK_SIZE(s_vehicle_damage_region, 8);
CHECK_OFFSET(s_vehicle_damage_region, state, 1);

/* Compression is full within radius and falls to zero over the next height units. Its square scales
   the gravity term. The vertical component of the vehicle's up axis scales the damped lift between
   slope_none and slope_full. */
struct s_hover_point_definition
{
	long marker_name;
	dword flags;
	real strength;
	real offset;
	real height;
	real damping;
	real slope_full;
	real slope_none;
	real radius;
	byte unknown24[0x32 - 0x24];
	short region_index;
	byte unknown34[4];
	real strengths[5];
};

struct s_friction_point_flags
{
	dword : 1;
	dword powered : 1;
	dword : 2;
	dword uses_handbrake : 1;
	dword can_be_destroyed : 1;
	dword : 26;
};

/* Sliding starts when slip exceeds sliding_speed. Braking or locking counts all motion along the
   surface as slip for this test. Only braking selects the brake threshold and friction values. */
struct s_friction_point_definition
{
	long marker_name;
	union
	{
		s_friction_point_flags flags;
		dword flag_bits;
	};
	real mass_fraction;
	real radius;
	real damaged_radius;
	byte unknown14[4];
	real sliding_speed;
	real brake_sliding_friction;
	real brake_friction;
	real brake_sliding_speed;
	byte unknown28[0x40 - 0x28];
	c_surface_material_index material;
	short damage_state_threshold;
	long damage_region_name;
	long region_index;
};

CHECK_SIZE(s_hover_point_definition, 0x4c);
CHECK_OFFSET(s_hover_point_definition, region_index, 0x32);
CHECK_OFFSET(s_hover_point_definition, strengths, 0x38);
CHECK_SIZE(s_friction_point_definition, 0x4c);
CHECK_OFFSET(s_friction_point_definition, flags, 4);
CHECK_OFFSET(s_friction_point_definition, material, 0x40);
CHECK_OFFSET(s_friction_point_definition, damage_state_threshold, 0x42);
CHECK_OFFSET(s_friction_point_definition, damage_region_name, 0x44);
CHECK_OFFSET(s_friction_point_definition, region_index, 0x48);

// The offset from the center of mass determines the torque produced by the force at this point.
struct s_physics_point
{
	transform4x3f matrix;
	point3f position;
	vector3f offset;
	vector3f velocity;
	vector3f force;
	vector3f torque;
};

// Only root markers provide lift. Their local y coordinates give the lever arm for banking.
// Wobble is the fraction of lift that noise can take away.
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
	real wobble;
	real compression;
};
CHECK_SIZE(s_hover_point, 0xa8);

/* speed is the signed rolling speed, supplied by the drive for powered contacts and measured along
   the ground for others. slip is the speed relative to the surface after subtracting rolling. */
struct s_friction_point
{
	s_physics_point base;
	union
	{
		bool surface_moving;
		byte surface_moving_byte;
	};
	byte unknown71[3];
	vector3f ground_velocity;
	bool touching;
	bool sliding;
	bool braking;
	bool locked;
	real compression;
	real load;
	real speed;
	real slip;
	vector3f support;
	vector3f normal;
	long contact_handle;
	// The driver clears these explicitly. A material constructor would also write them on entry.
	short material_index;
	byte unknownb2;
	bool destroyed;
	byte unknownb4[0xd8 - 0xb4];
};
CHECK_SIZE(s_friction_point, 0xd8);

// Setup supplies the body and marker transforms. The drive sets steering in radians
// and the rolling speeds. Ground friction then contributes to engine_load_torque.
struct s_vehicle_physics_state
{
	long object_index;
	s_vehicle_physics_definition *definition;
	transform4x3f matrix;
	matrix3x3 world_inertia_tensor;
	point3f mass_center;
	real mass;
	real engine_load_torque;
	/* Throttle, sideways input and lift. vehicle_compute_ground_forces reads the first two as plain reals
	   to match the original's code. */
	union
	{
		vector3f movement_input;
		struct { real throttle; real lean; };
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
CHECK_OFFSET(s_vehicle_physics_state, world_inertia_tensor, 0x3c);
CHECK_OFFSET(s_vehicle_physics_state, mass_center, 0x60);
CHECK_OFFSET(s_vehicle_physics_state, mass, 0x6c);
CHECK_OFFSET(s_vehicle_physics_state, movement_input, 0x74);
CHECK_OFFSET(s_vehicle_physics_state, local_motion_direction, 0x80);
CHECK_OFFSET(s_vehicle_physics_state, steering, 0x8c);
CHECK_OFFSET(s_vehicle_physics_state, points, 0x90);
CHECK_OFFSET(s_vehicle_physics_state, contacts, 0xb10);
CHECK_SIZE(s_vehicle_physics_state, 0x1890);

/* Adds up the forces and torques of all hover points and contacts into linear and angular, and pushes
   loose bodies that the vehicle stands on. */
bool __stdcall vehicle_compute_ground_forces(
	s_vehicle_physics_state *state, vector3f *linear, vector3f *angular);

#endif
