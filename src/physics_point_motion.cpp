// @flags /O2 /arch:SSE /Gr
/* Moves a point through air or water for one time step, with up to three bounces. The nodes of antennas
   (antenna_simulate) and the points of contrails (contrail_age_and_move_points) are moved by it. */

#include "collision_flags.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "object_queries.h"
#include "physics_globals.h"
#include "physics_point_motion.h"
#include "physics_medium_masses.h"
#include "vocalization_selection.h"
#include "collision_queries.h"
#include "structure_location.h"

enum
{
	_collision_hit_level = 1,
	_collision_hit_fog_plane = 2,
	k_point_motion_maximum_bounces = 3
};

#define k_point_motion_use_wind_cell_flag 1
#define k_point_motion_in_water_bit 1
#define k_point_motion_no_collision_flag 4

#define k_point_mover_collide_level_geometry_flag 2
#define k_point_mover_collide_fog_flag 4
#define k_point_mover_wind_keep_direction_flag 8
#define k_point_mover_wind_apply_damping_flag 0x10
#define k_point_mover_ignore_gravity_flag 0x20

#define k_wind_keep_direction_flag 1
#define k_wind_apply_damping_flag 2

#define k_point_motion_result_in_air_flag 1
#define k_point_motion_result_in_water_flag 2
#define k_point_motion_result_hit_level_flag 4
#define k_point_motion_result_hit_fog_flag 8

#define k_point_motion_maximum_surface_offset 0.005f

/* Physics settings of a moving point. flags uses k_point_mover_*_flag; k_point_mover_collide_level_geometry_flag
   tests the level and its geometry instances, and k_point_mover_ignore_gravity_flag disables gravity and buoyancy. */
struct s_point_mover_settings
{
	dword flags;
	real unit_mass;
	byte unknown08[0x20 - 0x8];
	real density;
	real air_drag;
	real water_drag;
	real tangential_loss;
	real restitution;
};

struct s_collision_location
{
	long leaf_index;
	short cluster_index;
	short bsp_index;
};

/* Type 3 hits a geometry instance. A hit on an instance causes a bounce but sets no hit bit in the result of physics_move_point. */
struct s_collision_test_result
{
	long type;
	real t;
	point3f point;
	s_collision_location start_location;
	s_collision_location end_location;
	short material_type;
	byte unknown26[2];
	plane3f plane;
	byte unknown38[0x5c - 0x38];
};

// Mass scales with the cube of the radius and the drag coefficient with its square. Without
// k_point_motion_use_wind_cell_flag, the point is always in air because level_wind_sample_location
// always returns false. physics_point_motion.h describes the parameters and the result.
// @retail 0x211060
long physics_move_point(dword flags, void const *mover_settings, s_location *location, long cell_slot,
	point3f *position, vector3f *velocity, vector3f const *force, vector3f *normal, short *material_type, real radius,
	real dt)
{
	long result = 0;
	s_point_mover_settings const *physics = (s_point_mover_settings const *)mover_settings;

	if (dt != 0.0f)
	{
		// Sample wind velocity and determine whether the point is in water or air.
		long collision_flags = 0;
		real unit_mass = physics->unit_mass;
		real radius_squared = radius * radius;
		real radius_cubed = radius_squared * radius;
		dword wind_flags;
		if (physics->flags & k_point_mover_wind_keep_direction_flag)
		{
			wind_flags = k_wind_keep_direction_flag;
		}
		else
		{
			wind_flags = 0;
		}
		if (physics->flags & k_point_mover_wind_apply_damping_flag)
		{
			wind_flags |= k_wind_apply_damping_flag;
		}
		else
		{
			wind_flags &= ~k_wind_apply_damping_flag;
		}

		vector3f wind_velocity;
		bool in_water;
		if (flags & k_point_motion_use_wind_cell_flag)
		{
			in_water = (flags >> k_point_motion_in_water_bit) & 1;
			level_wind_sample_cell((short)cell_slot, position->n, (byte)wind_flags, &wind_velocity);
		}
		else
		{
			in_water = level_wind_sample_location((byte const *)location, position->n, (byte)wind_flags, &wind_velocity);
		}

		// The unit mass of the medium adds to the point's own. gravity_scale is (medium - point) / (medium + point)
		// of the densities: -1 falls with full gravity, 0 floats, 1 rises.
		real total_unit_mass;
		real gravity_scale;
		real drag_coefficient;
		if (in_water)
		{
			total_unit_mass = g_physics_water_unit_mass + unit_mass;
			gravity_scale = 1.0f - physics->density * 2.0f / (g_physics_globals->water_density + physics->density);
			drag_coefficient = physics->water_drag * radius_squared;
			result = k_point_motion_result_in_water_flag;
		}
		else
		{
			total_unit_mass = g_physics_air_unit_mass + unit_mass;
			gravity_scale = 1.0f - physics->density * 2.0f / (g_physics_globals->air_density + physics->density);
			drag_coefficient = physics->air_drag * radius_squared;
			result = k_point_motion_result_in_air_flag;
		}
		if (physics->flags & k_point_mover_ignore_gravity_flag)
		{
			gravity_scale = 0.0f;
		}

		// Apply external force, gravity, and drag toward the wind velocity.
		real drag;
		real mass = total_unit_mass * radius_cubed;
		if (mass != 0.0)
		{
			real dt_over_mass = dt / mass;
			drag = dt_over_mass * drag_coefficient;
			if (0.0f > drag)
			{
				drag = 0.0f;
			}
			else if (drag > 1.0f)
			{
				drag = 1.0f;
			}
			if (force)
			{
				velocity->i += force->i * dt_over_mass;
				velocity->j += force->j * dt_over_mass;
				velocity->k += force->k * dt_over_mass;
			}
		}
		else
		{
			drag = drag_coefficient != 0.0f ? 1.0f : 0.0f;
		}

		velocity->k += g_physics_globals->gravity * gravity_scale * dt;
		velocity->i += (wind_velocity.i - velocity->i) * drag;
		velocity->j += (wind_velocity.j - velocity->j) * drag;
		velocity->k += (wind_velocity.k - velocity->k) * drag;

		// Advance directly without collision, or trace and bounce up to the bounce limit.
		if (physics->flags & k_point_mover_collide_level_geometry_flag)
		{
			collision_flags = k_collision_level_geometry_mask;
		}
		if (physics->flags & k_point_mover_collide_fog_flag)
		{
			collision_flags |= (k_collision_fog_planes_flag | k_collision_entering_solid_flag);
		}
		if (collision_flags == 0 || (flags & k_point_motion_no_collision_flag))
		{
			s_location new_location;

			position->x += velocity->i * dt;
			position->y += velocity->j * dt;
			position->z += velocity->k * dt;
			location_find_for_position(&new_location, position);
			if (new_location.leaf_index != NONE)
			{
				*location = new_location;
			}
		}
		else
		{
			short bounce = 0;
			while (dt != 0.0f && bounce < k_point_motion_maximum_bounces)
			{
				vector3f displacement;
				s_collision_test_result collision;

				collision.material_type = NONE;
				displacement.i = velocity->i * dt;
				displacement.j = velocity->j * dt;
				displacement.k = velocity->k * dt;
				if (!collision_trace_line(collision_flags, position, &displacement, NONE, NONE, &collision))
				{
					if (collision.end_location.leaf_index != NONE)
					{
						*location = *(s_location *)&collision.end_location;
					}
					*position = collision.point;
					break;
				}

				// Record the hit surface and reflect velocity off its plane.
				real surface_offset = radius > k_point_motion_maximum_surface_offset ? k_point_motion_maximum_surface_offset : radius;
				if (collision.type == _collision_hit_fog_plane)
				{
					result |= k_point_motion_result_hit_fog_flag;
				}
				else if (collision.type == _collision_hit_level)
				{
					result |= k_point_motion_result_hit_level_flag;
				}
				if (normal)
				{
					*normal = collision.plane.n;
				}
				if (material_type)
				{
					*material_type = collision.material_type;
				}

				vector3f normal_velocity;
				vector3f_scale(&collision.plane.n,
					velocity->i * collision.plane.i + (velocity->j * collision.plane.j + velocity->k * collision.plane.k),
					&normal_velocity);
				vector3f tangent_velocity = { velocity->i - normal_velocity.i, velocity->j - normal_velocity.j, velocity->k - normal_velocity.k };
				velocity->i = (1.0f - physics->tangential_loss) * tangent_velocity.i - physics->restitution * normal_velocity.i;
				velocity->j = (1.0f - physics->tangential_loss) * tangent_velocity.j - physics->restitution * normal_velocity.j;
				velocity->k = (1.0f - physics->tangential_loss) * tangent_velocity.k - physics->restitution * normal_velocity.k;
				if (collision.end_location.leaf_index != NONE)
				{
					*location = *(s_location *)&collision.end_location;
				}
				position->x = collision.plane.i * surface_offset + collision.point.x;
				position->y = collision.plane.j * surface_offset + collision.point.y;
				position->z = collision.plane.k * surface_offset + collision.point.z;
				dt -= collision.t * dt;
				bounce++;
			}
		}
	}
	return result;
}
