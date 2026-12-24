// @flags /O2 /Oi /arch:SSE /Gr
/* The forces that the ground puts on a vehicle: the lift of its hover points and the support and friction of
   its contacts, such as wheels. It also keeps the impact effects of the contacts up to date. */

#include "base_definitions.h"
#include "globals.h"
#include "game_time_step.h"
#include "data_array.h"
#include "real_math_types.h"
#include "havok_components.h"
#include "physics_globals.h"
#include "impacts.h"
#include "havok_component_impact_list.h"
#include "havok_contact_queries.h"
#include "vehicle_ray.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include "interpolate_linear.h"
#include <math.h>

#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))
#define ABSOLUTE(n) ((n) >= 0.0f ? (n) : 0.0f - (n))
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

/* A hover point of the vehicle's definition. Its lift is full while the ground is less than radius below it
   and fades to nothing over the next height units. The lift also depends on how upright the vehicle stands:
   it is whole when the up component of its up axis is slope_full and gone at slope_none. */
struct s_hover_point_definition
{
	long name;
	dword flags;
	real strength;
	real offset;
	real height;
	real damping;
	real slope_full;
	real slope_none;
	real radius;
	byte unknown24[0x4c - 0x24];
};

struct s_friction_point_flags
{
	dword bit0 : 1;
	dword powered : 1;
	dword unknown : 30;
};

/* A friction point of the vehicle's definition. The contact slides when it moves over the ground faster than
   sliding_speed. The brake fields take the place of the common ones while its brake is on. */
struct s_friction_point_definition
{
	long name;
	s_friction_point_flags flags;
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
	byte unknown42[0x4c - 0x42];
};

/* The physics part of the vehicle's definition. A contact at rest that is pressed in by ground_depth carries
   the whole weight of the vehicle. Contacts have full grip on ground whose normal has an up component of
   slope_full or more, and none at slope_none or less. */
struct s_hover_definition
{
	dword flags;
	real ground_friction;
	real ground_depth;
	real ground_damping;
	real ground_sliding_friction;
	real slope_full;
	real slope_none;
	byte unknown1c[0x2c - 0x1c];
	real bank_lift;
	real bank_scale;
	byte unknown34[8];
	long point_count;
	s_hover_point_definition *points;
	long contact_count;
	s_friction_point_definition *contacts;
};

/* What a hover point and a contact of the physics state have in common. offset is measured from the center of
   mass. */
struct s_physics_point
{
	transform4x3f matrix;
	point3f position;
	vector3f offset;
	vector3f velocity;
	vector3f force;
	vector3f torque;
};

/* A hover point of the physics state. active is set for points on the root node, side is how far the point
   lies to the left of its node, and wobble is the share of the lift that noise can take away. */
struct s_hover_point
{
	s_physics_point base;
	byte unknown70[0x80 - 0x70];
	bool touching;
	bool active;
	byte unknown82[0x88 - 0x82];
	real side;
	byte unknown8c[4];
	vector3f lift;
	real mass;
	real wobble;
	real compression;
};
typedef char assert_hover_point_size[(sizeof(s_hover_point) == 0xa8) ? 1 : -1];

/* A contact of the physics state. speed is the speed at which the engine turns a powered contact, or the
   speed at which another one rolls. slip is the speed at which it moves over the ground beyond that. */
struct s_friction_point
{
	s_physics_point base;
	bool surface_moving;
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
	c_surface_material_index material;
	byte unknownb2;
	bool destroyed;
	byte unknownb4[0xd8 - 0xb4];
};
typedef char assert_friction_point_size[(sizeof(s_friction_point) == 0xd8) ? 1 : -1];

/* The vehicle's physics state, which vehicle_prepare_physics_state fills. lean is the sideways control input,
   steering an angle in radians, and wheel_speed the load that the ground puts on the engine. */
struct s_vehicle_physics_state
{
	long object_index;
	s_hover_definition *definition;
	transform4x3f matrix;
	byte unknown3c[0x60 - 0x3c];
	point3f mass_center;
	real mass;
	real wheel_speed;
	real throttle;
	real lean;
	byte unknown7c[0x8c - 0x7c];
	real steering;
	s_hover_point points[16];
	s_friction_point contacts[16];
};

/* the vehicle object as this file reads it */
struct s_hover_object
{
	byte unknown00[0x70];
	vector3f forward;
	vector3f up;
	vector3f velocity;
	byte unknown94[0xb4 - 0x94];
	long component_index;
};

struct s_hover_object_header
{
	byte unknown00[8];
	s_hover_object *object;
};

struct s_impact
{
	byte unknown00[8];
	short reference_count;
	byte unknown0a[3];
	char ground_contact_index;
	bool is_shared_sound;
	byte unknown0f[0x2c - 0xf];
	c_surface_material_index material_a;
	c_surface_material_index material_b;
	byte unknown30[0xa0 - 0x30];
};
typedef char assert_impact_size[(sizeof(s_impact) == 0xa0) ? 1 : -1];

/* the bounded part of the physics world that a component casts its rays in */
class c_bounded_query_world
{
public:
	bool havok_bounded_ray_find_nearest(s_vehicle_ray *ray, long ignore_index);
};

extern s_physics_globals *g_physics_globals;
extern s_record_pool *g_impacts;
extern s_record_pool *g_impact_arrays;
extern vector3f *g_real_math_down3d;

long game_time_clock_tick_count(void);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
real curve_evaluate_periodic(short function_type, real input);
real vector3f_normalize_get_length(vector3f *v);
real magnitude3d(vector3f const *v);
void __stdcall havok_component_query_ground_contacts(long component_index, real scale, s_query_batch_result *results, long count);
struct s_vehicle_contact_result;
void vehicle_apply_contact_result(s_vehicle_physics_state *state, long index, s_vehicle_contact_result const *result);
long vehicle_update_contact_impact(long const *object_index, s_impact_data const *data, vector3f const *vector, real scale, bool flag);
void vehicle_release_contact_impacts(long const *object_index, long type, bool preserve);
void impact_release(long impact_index, s_impact *impact);
void impact_set_contact_from_component(s_impact *impact);

inline s_hover_object *hover_object_get(long object_index)
{
	return ((s_hover_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

inline s_impact *impact_get(long impact_index)
{
	return &((s_impact *)g_impacts->data)[impact_index & 0xffff];
}

/* Limits a value to a range. PIN does the same; which of the two a place uses matches the original's code. */
static inline real real_pin(real value, real minimum, real maximum)
{
	return value < minimum ? minimum : value > maximum ? maximum : value;
}

/* the dot product a . b, summed (k + j) + i */
static inline real dot3f_kj_i(vector3f const *a, vector3f const *b)
{
	return (a->k * b->k + a->j * b->j) + a->i * b->i;
}

/* The helpers from here on do the same as the shared ones in real_math_types.h, normalize3d.h,
   vector_products.h and vector_split.h. Only the order of their products and sums differs, to match the
   original's code. */

/* the dot product a . b, summed (j + k) + i */
static inline real contact_dot(vector3f const *a, vector3f const *b)
{
	real result = a->j * b->j + a->k * b->k;
	return result + a->i * b->i;
}

/* the dot product a . b, summed (i + k) + j */
static inline real contact_dot_ikj(vector3f const *a, vector3f const *b)
{
	real sum = a->i * b->i;
	return sum + a->k * b->k + a->j * b->j;
}

/* the dot product a . b, with the j and k part from dot_product2d */
static inline real contact_dot_split(vector3f const *a, vector3f const *b)
{
	real result = dot_product2d((vector2f const *)&b->j, (vector2f const *)&a->j);
	result += a->i * b->i;
	return result;
}

/* v scaled by s into result (v and result may be the same vector) */
static __inline vector3f *contact_scale(vector3f const *v, real s, vector3f *result)
{
	real ai = v->i;
	real i = ai * s;
	result->i = i;
	real aj = v->j;
	real j = s * aj;
	result->j = j;
	real ak = v->k;
	real k = s * ak;
	result->k = k;
	return result;
}

/* the vector from p0 to p1 */
static inline void contact_offset(point3f const *p0, point3f const *p1, vector3f *out)
{
	real i = p1->x - p0->x;
	out->i = i;
	real j = p1->y - p0->y;
	out->j = j;
	real k = p1->z - p0->z;
	out->k = k;
}

/* the cross product a x b; result may be either input */
static inline void contact_cross(vector3f const *a, vector3f const *b, vector3f *result)
{
	real k = a->i * b->j - a->j * b->i;
	real j = a->k * b->i - a->i * b->k;
	real i = a->j * b->k - a->k * b->j;

	vector3f_assign(result, i, j, k);
}

/* the sum a + b; result may be either input */
static inline void contact_add(vector3f const *a, vector3f const *b, vector3f *result)
{
	vector3f_add_scaled(a, b, 1.0f, result);
}

/* splits a vector into the part along the unit normal and the rest */
static inline void contact_split(vector3f const *vector, vector3f const *normal, vector3f *rest, vector3f *along)
{
	real distance = contact_dot_ikj(vector, normal);

	contact_scale(normal, distance, along);
	contact_offset((point3f const *)along, (point3f const *)vector, rest);
}

/* Scales v to unit length and returns its old length. A vector shorter than 0.0001 is kept and gives 0. */
static __inline real contact_normalize(vector3f *v)
{
#if GAME_BUILD
	real m = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k); /* contact_dot would round the sum on the PC */
#else
	real m = (real)sqrt(contact_dot(v, v));
#endif
	if (!(fabs(m) < 0.0001f))
		contact_scale(v, 1.f / m, v);
	else
		m = 0.f;
	return m;
}

/* the same with another order of the sum */
static inline real contact_normalize_direction(vector3f *v)
{
	real m = (real)sqrt(v->j * v->j + (v->i * v->i + v->k * v->k));
	if (!(fabs(m) < 0.0001f))
		contact_scale(v, 1.f / m, v);
	else
		m = 0.f;
	return m;
}

// Adds up the forces and torques of all hover points and contacts into linear and angular, and pushes loose
// bodies that the vehicle stands on. Returns whether the parking brake may hold the vehicle: more than half
// of its intact contacts grip, none is on a moving surface, and the vehicle is not tilted too far.
// @retail 0x206090
bool __stdcall vehicle_compute_ground_forces(s_vehicle_physics_state *state, vector3f *linear, vector3f *angular)
{
	s_hover_object *object = hover_object_get(state->object_index);
	s_hover_definition *definition = state->definition;
	s_havok_component *component = havok_component_get(object->component_index);
	vector3f linear_velocity, angular_velocity;

	object_root_read_velocities(state->object_index, &linear_velocity, &angular_velocity);
	*linear = *g_real_math_zero_vector3d;
	*angular = *g_real_math_zero_vector3d;
	for (long i = 0; i < definition->point_count; i++)
	{
		s_hover_point *point = &state->points[i];
		s_hover_point_definition *point_definition = &definition->points[i];

		contact_offset(&state->mass_center, &point->base.position, &point->base.offset);
		contact_cross(&angular_velocity, &point->base.offset, &point->base.velocity);
		contact_add(&linear_velocity, &point->base.velocity, &point->base.velocity);

		/* The lift at this point. The stronger of the sideways input and the steering angle, less a dead zone
		   of 0.1, makes the points on one side reach further down than those on the other, which banks the
		   vehicle. The block around this matches the original's code. */
		{
			real radius = point_definition->radius;
			real side = point->side;
			real height = point_definition->height;
			real bank = PIN(definition->bank_scale * state->steering * 0.31830987f, -1.0f, 1.0f);
			bank = (state->throttle >= 0.0f ? -1.0f : 1.0f) * bank;
			real lean = 0.0f - state->lean * side;
			bank = (bank * bank) * (real)(bank != 0.0f ? (bank < 0.0f ? -1 : 1) : 0) * side;
			real tip = ABSOLUTE(lean) > ABSOLUTE(bank) ? lean : bank;
			tip = tip > 0.0f ? real_pin(tip - 0.1f, 0.0f, 1.0f) : real_pin(tip + 0.1f, -1.0f, 0.0f);
			real scale = definition->bank_lift * tip + 1.0f;
			radius *= scale;
			height *= scale;
			s_vehicle_ray ray;

			contact_scale(g_real_math_down3d, radius + height, &ray.vector);
			ray.point = point->base.position;
			if (point->active)
			{
				if (object->component_index != NONE)
				{
					s_havok_component *world_component = havok_component_get(object->component_index);

					if (TEST_FIELD_BIT(world_component->is_in_world) && world_component->query_bounds_volume &&
						((c_bounded_query_world *)world_component->query_bounds_volume)->havok_bounded_ray_find_nearest(&ray, NONE))
					{
						real distance = (radius + height) * ray.t - radius;
						real full = point_definition->slope_full;
						real none = point_definition->slope_none;
						real tilt;
						real slope = point->base.matrix.up.k;

						if (((full - none) >= 0.0f ? (full - none) : -(full - none)) < 0.001f ||
							((none - full) >= 0.0f ? (none - full) : -(none - full)) < 0.001f)
						{
							if (slope <= none)
								tilt = 0.0f;
							else
								tilt = 1.0f;
						}
						else if (full > none)
						{
							if (slope <= none)
								tilt = 0.0f;
							else if (slope >= full)
								tilt = 1.0f;
							else
								tilt = (slope - none) / (full - none);
						}
						else
						{
							if (slope <= full)
								tilt = 1.0f;
							else if (slope >= none)
								tilt = 0.0f;
							else
								tilt = (none - slope) / (none - full);
						}
						real compression = distance > 0.0f ? 1.0f - distance / height : 1.0f;
						real force = (physics_gravity_get() * compression * compression - point_definition->damping * dot3f_kj_i(&point->base.velocity, &ray.normal)) *
							point->mass * point_definition->strength * state->mass * tilt;
						/* Noise weakens the lift. The division is one of whole numbers, as in the original:
						   it gives 1 for the last point and 0 for all others. */
						if (point->wobble > 0.0f)
						{
							real phase = (((i + 1) / definition->point_count) * 0.10000002384185791f + 0.9f) *
								game_time_clock_tick_count() * component_time_step() * 0.3f + i * 42.0f;
							force *= 1.0f - point->wobble * (curve_evaluate_periodic(8, phase) * 0.55f + 0.45f);
						}
						vector3f_add_scaled(&point->lift, &ray.normal, force, &point->lift);
						point->touching = true;
						point->compression = compression;
					}
				}
			}
		}
		contact_add(&point->base.force, &point->lift, &point->base.force);
		contact_cross(&point->base.offset, &point->base.force, &point->base.torque);
		contact_add(linear, &point->base.force, linear);
		contact_add(angular, &point->base.torque, angular);
	}
	long gripping_count = 0, contact_count = 0, found_count = 0;
	bool on_surface = false;
	long found[32];
	s_query_batch_result results[16];

	if (definition->contact_count > 0)
		havok_component_query_ground_contacts(object->component_index, definition->slope_none, results, definition->contact_count);
	for (long i = 0; i < definition->contact_count; i++)
	{
		s_friction_point *contact = &state->contacts[i];

		if (!contact->destroyed)
		{
			s_friction_point_definition *contact_definition = &definition->contacts[i];
			bool powered = TEST_FIELD_BIT(contact_definition->flags.powered);
			vector3f friction = *g_real_math_zero_vector3d;
			s_query_batch_result *result = &results[i];
			contact_offset(&state->mass_center, &contact->base.position, &contact->base.offset);
			contact_count++;
			contact_cross(&angular_velocity, &contact->base.offset, &contact->base.velocity);
			contact_add(&linear_velocity, &contact->base.velocity, &contact->base.velocity);
			vehicle_apply_contact_result(state, i, (s_vehicle_contact_result const *)result);
			if (contact->surface_moving)
			{
				contact_offset((point3f const *)&contact->ground_velocity, (point3f const *)&contact->base.velocity, &contact->base.velocity);
				on_surface = true;
			}
			if (contact->compression > 0.0001f)
			{
				real normal_speed = contact_dot(&contact->base.velocity, &contact->normal);
				vector3f direction = *g_real_math_up3d;

				contact->load = (physics_gravity_get() / definition->ground_depth * contact->compression -
					definition->ground_damping * normal_speed) * state->mass;
				contact_scale(&contact->normal, contact->load, &contact->support);
				long component_index = result->index;
				if (component_index != NONE && contact->load > g_math_real_zero)
				{
					s_havok_component *other = havok_component_get(component_index);
					long body_index = result->other_index;
					/* Pushes a loose body under the contact away from the vehicle. The mass of the body
					   counts as at least a sixteenth and at most sixteen times that of the vehicle. */
					if (!havok_component_rigid_body_get(body_index, other)->m_fixed && !other->rigid_body_keyframed(body_index))
					{
						real push_speed = g_game_time_globals->ticks_per_second * normal_speed;
						hkRigidBody *rigid_body = havok_component_rigid_body_get(body_index, other);
						real body_mass = MAX(1.0f, rigid_body->m_motion->getMass());
						real mass = real_pin(body_mass, state->mass * 0.0625f, state->mass * 16.0f);
						real push = (contact->normal.k + 1.0f) * 0.5f;
						push = push / mass * contact->load;
						push *= push;
						push = MIN(push, MAX(8.0f, push_speed));
						vector3f change;
						push *= component_time_step();
						contact_scale(&contact->normal, push * -1.0f, &change);
						other->rigid_body_linear_velocity_change(body_index, &change);
					}
				}

				/* the forward axis of the contact along the ground */
				vector3f forward;
				vector3f projected_forward;
				contact_scale(&contact->normal, contact_dot_split(&contact->normal, &contact->base.matrix.forward), &projected_forward);
				contact_offset((point3f const *)&projected_forward, (point3f const *)&contact->base.matrix.forward, &forward);
				if (contact_normalize(&forward) != g_math_real_zero)
				{
					vector3f slide;
					vector3f along;
					vector3f slip;

					slide = contact->base.velocity;
					along = contact->normal;
					real into = contact_dot_split(&contact->normal, &contact->base.velocity);
					contact_scale(&along, into, &along);
					contact_offset((point3f const *)&along, (point3f const *)&contact->base.velocity, &slide);
					vector3f rolling;
					if (powered)
					{
						contact_scale(&forward, -contact->speed, &rolling);
						contact_add(&slide, &rolling, &slip);
					}
					else
					{
						real rolling_speed = dot3f_kj_i(&slide, &forward);
						contact_scale(&forward, rolling_speed, &rolling);
						contact_offset((point3f const *)&rolling, (point3f const *)&slide, &slip);
						contact->speed = (real)sqrt(dot3f_kj_i(&rolling, &rolling)) * (dot3f_kj_i(&rolling, &forward) > 0.0f ? 1.0f : -1.0f);
					}
					real speed = magnitude3d(&slip);

					contact->slip = speed;

					/* A contact that brakes or is locked does not roll, so its whole motion over the ground
					   counts as sliding speed. */
					bool stopping = contact->braking || contact->locked;
					real sliding_friction = contact->braking ? contact_definition->brake_sliding_friction : definition->ground_sliding_friction;
					real sliding_speed = contact->braking ? contact_definition->brake_sliding_speed : contact_definition->sliding_speed;
					real still_friction = contact->braking ? contact_definition->brake_friction : definition->ground_friction;
					real motion_speed = stopping ? magnitude3d(&slide) : speed;
					vector3f const *motion = stopping ? &slide : &slip;
					real grip = 1.0f - PIN((definition->slope_full - contact->normal.k) / (definition->slope_full - definition->slope_none), 0.0f, 1.0f);
					bool sliding = motion_speed > sliding_speed;
					if (sliding)
					{
						real coefficient = (real)sqrt(sliding_friction * 0.9f);
						vector3f heading = *motion;
						contact_normalize(&heading);
						contact_scale(&heading, 0.0f - (contact_definition->mass_fraction * coefficient * grip) * contact->load, &friction);
					}
					else
					{
						contact_scale(motion, -(((real)sqrt(still_friction * 0.9f) * contact_definition->mass_fraction * component_time_step() * grip) * contact->load), &friction);
					}
					if (sliding)
						contact->sliding = true;
					else
						gripping_count++;
					direction = slip;
				}
				contact->touching = true;
				if (contact_definition->radius > 0.0001f && contact->normal.k > definition->slope_none)
				{
					real strength = MAX(0.0f, contact->slip - contact_definition->sliding_speed);
					if (contact_normalize_direction(&direction) == 0.0f)
						direction = *g_real_math_up3d;
					point3f position;
					point_offset_along_vector(&contact->base.position, &contact->normal, 0.0f - (contact_definition->radius - contact->compression - 0.0001f), &position);
					s_impact_data data;
					impact_data_set(&data, false, object->component_index, 0, contact_definition->material, NONE, NONE,
						contact->material, &position, &contact->normal, i, NULL);

					/* one impact for the contact itself, and one for the sound that all contacts with the
					   same materials share */
					vehicle_update_contact_impact(&state->object_index, &data, &direction, strength, contact->braking || contact->locked);
					data.is_shared_sound = true;
					long impact_index = vehicle_update_contact_impact(&state->object_index, &data, &direction, strength, contact->braking || contact->locked);
					if (impact_index != NONE)
					{
						bool known = false;
						for (long k = 0; k < found_count; k++)
						{
							if (found[k] == impact_index)
							{
								known = true;
								break;
							}
						}
						if (!known && (dword)found_count < 32)
							found[found_count++] = impact_index;
					}
				}
			}
			else
			{
				vehicle_release_contact_impacts(&state->object_index, i, false);
				/* does nothing, because preserve is true; it matches the original's code */
				vehicle_release_contact_impacts(&state->object_index, i, true);
			}
			contact_add(&contact->base.force, &contact->support, &contact->base.force);
			contact_add(&friction, &contact->base.force, &contact->base.force);
			contact_cross(&contact->base.offset, &contact->base.force, &contact->base.torque);
			contact_add(linear, &contact->base.force, linear);
			contact_add(angular, &contact->base.torque, angular);

			/* the friction along the forward axis of a powered contact acts back on the engine, through
			   wheel_speed */
			if (powered && contact->touching)
			{
				vector3f side;
				vector3f drive;

				contact_split(&friction, &contact->base.matrix.forward, &side, &drive);
				real drive_force = magnitude3d(&drive);
				bool driving = contact_dot(&contact->base.matrix.forward, &friction) > g_math_real_zero;
				if (driving)
					state->wheel_speed -= drive_force;
				else
					state->wheel_speed += drive_force;
			}
		}
		else
		{
			vehicle_release_contact_impacts(&state->object_index, i, false);
			/* does nothing, because preserve is true; it matches the original's code */
			vehicle_release_contact_impacts(&state->object_index, i, true);
		}
	}

	/* An impact with a shared sound goes on, with the motion of the whole vehicle, if a contact used it above
	   and one with the same materials has an impact of its own. Otherwise it is released. */
	for (long i = 0; i < havok_impact_list_count(component->impact_list_index); i++)
	{
		long impact_index = havok_impact_list_get(component->impact_list_index)->impact_indices[i];
		s_impact *impact = impact_get(impact_index);

		if (impact->is_shared_sound)
		{
			bool active = false;

			for (long k = 0; k < found_count; k++)
			{
				if (found[k] == impact_index)
				{
					long j = 0;
					s_havok_impact_list *list = havok_impact_list_get(component->impact_list_index);

					for (; j < (component->impact_list_index == NONE ? 0 : list->count); j++)
					{
						s_impact *other = impact_get(havok_impact_list_get(component->impact_list_index)->impact_indices[j]);

						if (other->ground_contact_index != NONE && !other->is_shared_sound &&
							other->material_a == c_surface_material_index(impact->material_a) &&
							other->material_b == c_surface_material_index(impact->material_b))
						{
							active = true;
							break;
						}
					}
				}
			}
			if (active)
				impact_set_contact_from_component(impact);
			else
			{
				while (impact->reference_count > 0)
					impact_release(impact_index, impact);
			}
		}
	}
	return !on_surface && definition->contact_count && gripping_count > (contact_count >> 1) &&
		state->matrix.up.k > definition->slope_none;
}
