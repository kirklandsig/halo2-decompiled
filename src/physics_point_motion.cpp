// @flags /O2 /arch:SSE /Gr
/* Moves a point through air or water for one time step, with up to three bounces. The nodes of antennas
   (antenna_simulate) and the points of contrails (contrail_age_and_move_points) are moved by it. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "object_queries.h"
#include "physics_globals.h"
#include "physics_point_motion.h"

/* Flag 2 tests the level and its geometry instances. Flag 4 tests fog planes. Flags 8 and 0x10
   become bits 0 and 1 for particle_direction_sample_cell. Flag 0x20 disables gravity and buoyancy. */
struct s_point_mover_settings
{
	dword flags;
	real unit_mass;
	byte unknown08[0x20 - 0x8];
	real density;
	real drag_unknown8;
	real drag_unknown4;
	real tangential_loss;
	real restitution;
};

struct s_collision_location
{
	long leaf_index;
	short cluster_index;
	short bsp_index;
};

/* For these traces, type 1 hits the level, 2 a fog plane and 3 a geometry instance.
   A hit on an instance causes a bounce but sets no hit bit in the result of physics_move_point. */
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

extern real g_physics_water_unit_mass;
extern real g_physics_air_unit_mass;

void particle_direction_sample_cell(short index, real const *position, byte flags, vector3f *out);
bool particle_direction_sample_location(byte const *location, real const *position, byte flags, vector3f *out);
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *collision);
void location_find_for_position(s_location *location, point3f const *point);

// Mass scales with the cube of the radius and the drag coefficient with its square. Without flag 1,
// the point is always in air because particle_direction_sample_location always returns false.
// physics_point_motion.h describes the parameters and the result.
// @retail 0x211060
long physics_move_point(dword flags, void const *mover_settings, s_location *location, long cell_slot,
	point3f *position, vector3f *velocity, vector3f const *force, vector3f *normal, short *material_type, real radius,
	real dt)
{
	long result = 0;
	s_point_mover_settings const *physics = (s_point_mover_settings const *)mover_settings;

	if (dt != 0.0f)
	{
		long collision_flags = 0;
		real unit_mass = physics->unit_mass;
		real radius_squared = radius * radius;
		real radius_cubed = radius_squared * radius;
		dword mode;
		if (physics->flags & 8)
			mode = 1;
		else
			mode = 0;
		if (physics->flags & 0x10)
			mode |= 2;
		else
			mode &= ~2;

		vector3f cell;
		bool medium_unknown4;
		if (flags & 1)
		{
			medium_unknown4 = (flags >> 1) & 1;
			particle_direction_sample_cell((short)cell_slot, position->n, (byte)mode, &cell);
		}
		else
		{
			medium_unknown4 = particle_direction_sample_location((byte const *)location, position->n, (byte)mode, &cell);
		}

		// The unit mass of the medium adds to the point's own. gravity_scale is (medium - point) / (medium + point)
		// of the densities: -1 falls with full gravity, 0 floats, 1 rises.
		real total_unit_mass;
		real gravity_scale;
		real coefficient;
		if (medium_unknown4)
		{
			total_unit_mass = g_physics_water_unit_mass + unit_mass;
			gravity_scale = 1.0f - physics->density * 2.0f / (g_physics_globals->water_density + physics->density);
			coefficient = physics->drag_unknown4 * radius_squared;
			result = 2;
		}
		else
		{
			total_unit_mass = g_physics_air_unit_mass + unit_mass;
			gravity_scale = 1.0f - physics->density * 2.0f / (g_physics_globals->air_density + physics->density);
			coefficient = physics->drag_unknown8 * radius_squared;
			result = 1;
		}
		if (physics->flags & 0x20)
			gravity_scale = 0.0f;

		real drag;
		real mass = total_unit_mass * radius_cubed;
		if (mass != 0.0)
		{
			real scale = dt / mass;
			drag = scale * coefficient;
			if (0.0f > drag)
				drag = 0.0f;
			else if (drag > 1.0f)
				drag = 1.0f;
			if (force)
			{
				velocity->i += force->i * scale;
				velocity->j += force->j * scale;
				velocity->k += force->k * scale;
			}
		}
		else
		{
			drag = coefficient != 0.0f ? 1.0f : 0.0f;
		}

		velocity->k += g_physics_globals->gravity * gravity_scale * dt;
		velocity->i += (cell.i - velocity->i) * drag;
		velocity->j += (cell.j - velocity->j) * drag;
		velocity->k += (cell.k - velocity->k) * drag;

		if (physics->flags & 2)
			collision_flags = 0x800005;
		if (physics->flags & 4)
			collision_flags |= 0x800002;
		if (collision_flags == 0 || (flags & 4))
		{
			s_location new_location;

			position->x += velocity->i * dt;
			position->y += velocity->j * dt;
			position->z += velocity->k * dt;
			location_find_for_position(&new_location, position);
			if (new_location.leaf_index != NONE)
				*location = new_location;
		}
		else
		{
			short bounce = 0;
			while (dt != 0.0f && bounce < 3)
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
						*location = *(s_location *)&collision.end_location;
					*position = collision.point;
					break;
				}

				real offset = radius > 0.005f ? 0.005f : radius;
				if (collision.type == 2)
					result |= 8;
				else if (collision.type == 1)
					result |= 4;
				if (normal)
					*normal = collision.plane.n;
				if (material_type)
					*material_type = collision.material_type;

				vector3f along;
				vector3f_scale(&collision.plane.n,
					velocity->i * collision.plane.i + (velocity->j * collision.plane.j + velocity->k * collision.plane.k),
					&along);
				vector3f tangent = { velocity->i - along.i, velocity->j - along.j, velocity->k - along.k };
				velocity->i = (1.0f - physics->tangential_loss) * tangent.i - physics->restitution * along.i;
				velocity->j = (1.0f - physics->tangential_loss) * tangent.j - physics->restitution * along.j;
				velocity->k = (1.0f - physics->tangential_loss) * tangent.k - physics->restitution * along.k;
				if (collision.end_location.leaf_index != NONE)
					*location = *(s_location *)&collision.end_location;
				position->x = collision.plane.i * offset + collision.point.x;
				position->y = collision.plane.j * offset + collision.point.y;
				position->z = collision.plane.k * offset + collision.point.z;
				dt -= collision.t * dt;
				bounce++;
			}
		}
	}
	return result;
}
