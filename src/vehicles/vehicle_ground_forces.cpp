// @flags /O2 /Oi /arch:SSE /Gr
// Computes the forces and torques the ground exerts on a vehicle for its physics step.
// Start with vehicle_compute_ground_forces, after the vector helpers. It adds lift from the hover points, then
// support and friction from the friction points such as wheels. It also pushes loose bodies under the wheels,
// adds up the load on the engine, updates the slip effects and sounds and tells whether the parking brake can hold.
// A marker is a named position and orientation on the model. A contact is a friction point on the vehicle.
// Its normal points out of the ground. Slip is the motion along the ground that rolling does not account for.
// An impact is the record of a contact between two materials that can play effects and sounds (impacts.h).

#include "base_definitions.h"
#include "globals.h"
#include "game_time_step.h"
#include "data_array.h"
#include "object_datum.h"
#include "real_math_types.h"
#include "physlib_components.h"
#include "physics_globals.h"
#include "impacts.h"
#include "physlib_component_impact_list.h"
#include "physlib_contact_queries.h"
#include "vehicle_ray.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include "object_script_values.h"
#include "bitstream_vectors.h"
#include <math.h>
#include "vehicle_ground_forces.h"
#include "game_state_module_callbacks.h"
#include "vector_basis_and_quaternion.h"
#include "game_time.h"
#include "object_queries.h"
#include "curve_tables.h"
#include "vector_magnitudes.h"
#include "vehicles.h"
#include "vehicle_contact_impacts.h"
#include "layout_checks.h"
#include "physlib_bounded_ray.h"
#include "value_limits.h"
#include "unrounded_products.h"
#include "port_differences.h"

#define ABSOLUTE(n) ((n) >= 0.0f ? (n) : 0.0f - (n))

enum
{
	k_shared_impact_capacity = k_maximum_impacts  /* room for every impact in the game */
};

/* Hover points: how banking changes their reach, when slope thresholds count as equal and how noise varies lift. */
#define k_bank_steering_scale 0.31830987f /* 1 / pi, because steering is a heading error of at most pi radians */
#define k_bank_dead_zone 0.1f
#define k_slope_step_threshold 0.001f
#define k_last_point_rate_bonus 0.100000024f
#define k_hover_noise_base_rate 0.9f
#define k_hover_noise_rate 0.3f
#define k_hover_noise_phase_step 42.0f
#define k_hover_noise_range 0.55f
#define k_hover_noise_bias 0.45f

/* Friction points: the limits on the push against a loose body and the ground's share of the friction. */
#define k_minimum_body_mass_ratio 0.0625f
#define k_maximum_body_mass_ratio 16.0f
#define k_minimum_push_limit 8.0f
#define k_ground_friction_scale 0.9f

/* Returns the impact record at the index. The impact of a single friction point plays only effects.
   One that several points share plays only sounds. Either can find nothing to play. */
inline s_impact *impact_get(long impact_index)
{
	return &((s_impact *)g_impacts->data)[impact_index & k_record_pool_index_mask];
}

/* Keeps value between minimum and maximum. The helper evaluates each argument once, and the choice between it
   and PIN matches the original's code. */
static inline real real_pin(real value, real minimum, real maximum)
{
	return value < minimum ? minimum : value > maximum ? maximum : value;
}

/* The four functions that follow all return the dot product. They differ in the order of their products and sums,
   which matches the original's code. Rounding can change the result. */
static inline real dot3f_kj_i(vector3f const *first, vector3f const *second)
{
	return (first->k * second->k + first->j * second->j) + first->i * second->i;
}

static inline real contact_dot(vector3f const *first, vector3f const *second)
{
	real result = first->j * second->j + first->k * second->k;
	return result + first->i * second->i;
}

static inline real contact_dot_ikj(vector3f const *first, vector3f const *second)
{
	real sum = first->i * second->i;
	return sum + first->k * second->k + first->j * second->j;
}

static inline real contact_dot_split(vector3f const *first, vector3f const *second)
{
	// The two adjacent components j and k form the pair for the planar dot product.
	real result = dot_product2d((vector2f const *)&second->j, (vector2f const *)&first->j);
	result += first->i * second->i;
	return result;
}

// Scales a vector into result and returns that pointer. Each component is read before it is written,
// so result can be the input.
static __inline vector3f *contact_scale(vector3f const *vector, real scale, vector3f *result)
{
	real source_i = vector->i;
	real i = source_i * scale;
	result->i = i;
	real source_j = vector->j;
	real j = scale * source_j;
	result->j = j;
	real source_k = vector->k;
	real k = scale * source_k;
	result->k = k;
	return result;
}

/* Writes the vector from start to end to out. For velocities and directions this subtracts start from end.
   Those callers cast whole vectors instead of naming their xyz to match the original's code. */
static inline void contact_offset(point3f const *start, point3f const *end, vector3f *out)
{
	real i = end->x - start->x;
	out->i = i;
	real j = end->y - start->y;
	out->j = j;
	real k = end->z - start->z;
	out->k = k;
}

/* Writes the cross product of first and second to result, which may be either input. */
static inline void contact_cross(vector3f const *first, vector3f const *second, vector3f *result)
{
	real k = first->i * second->j - first->j * second->i;
	real j = first->k * second->i - first->i * second->k;
	real i = first->j * second->k - first->k * second->j;

	vector3f_assign(result, i, j, k);
}

/* Writes the sum of two vectors to result, which may be either input. */
static inline void contact_add(vector3f const *first, vector3f const *second, vector3f *result)
{
	vector3f_add_scaled(first, second, 1.0f, result);
}

/* Splits the vector into its part along the unit normal and the rest, which is perpendicular to it. */
static inline void contact_split(vector3f const *vector, vector3f const *normal, vector3f *rest, vector3f *along)
{
	real distance = contact_dot_ikj(vector, normal);

	contact_scale(normal, distance, along);
	contact_offset((point3f const *)along, (point3f const *)vector, rest);
}

// Scales the vector to unit length and returns its original length. A vector shorter than 0.0001 stays
// unchanged and gives zero.
static __inline real contact_normalize(vector3f *vector)
{
	real length = (real)sqrt(PORT_OR_CONSOLE(length_sq3f_unrounded_jki(vector), contact_dot(vector, vector)));
	if (!(fabs(length) < k_real_epsilon))
		contact_scale(vector, 1.f / length, vector);
	else
		length = 0.f;
	return length;
}

/* Scales the direction to unit length and returns its original length. A vector shorter than 0.0001
   stays unchanged and gives zero. The squares are added in a different order from contact_normalize
   to match the original's code. */
static inline real contact_normalize_direction(vector3f *vector)
{
	real length = (real)sqrt(vector->j * vector->j + (vector->i * vector->i + vector->k * vector->k));
	if (!(fabs(length) < k_real_epsilon))
		contact_scale(vector, 1.f / length, vector);
	else
		length = 0.f;
	return length;
}

// Sums lift, support and friction into net_force and net_torque and returns true if the parking brake can hold.
// Loaded contacts can push loose bodies.
// The parking brake holds if more than half of the intact contacts grip, none reports a surface velocity, even
// zero, and the vertical component of the vehicle's up axis exceeds slope_none.
// A contact grips if three things are true. It is compressed by more than 0.0001. Its forward axis, projected onto
// the ground, is at least 0.0001 long. Its speed along the ground is at most brake_sliding_speed where the
// handbrake holds it and sliding_speed elsewhere. That speed leaves out rolling unless the handbrake or the
// brakes of the wheel drive hold the contact.
// @retail 0x206090
bool __stdcall vehicle_compute_ground_forces(s_vehicle_physics_state *state, vector3f *net_force, vector3f *net_torque)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(state->object_index);
	s_vehicle_physics_definition *definition = state->definition;
	s_physlib_component *component = physlib_component_get(object->physlib_component_index);
	vector3f linear_velocity, angular_velocity;

	object_root_read_velocities(state->object_index, &linear_velocity, &angular_velocity);
	*net_force = *g_real_math_zero_vector3d;
	*net_torque = *g_real_math_zero_vector3d;

	// Hover points lift the vehicle off the ground below them. The velocity of a marker includes the vehicle's
	// rotation. Damping uses the component along the surface normal, which can differ from vertical speed.
	for (long i = 0; i < definition->hover_point_count; i++)
	{
		s_hover_point *point = &state->points[i];
		s_hover_point_definition *point_definition = &definition->hover_points[i];

		contact_offset(&state->mass_center, &point->base.position, &point->base.offset);
		contact_cross(&angular_velocity, &point->base.offset, &point->base.velocity);
		contact_add(&linear_velocity, &point->base.velocity, &point->base.velocity);

		/* Banking changes the reach of the hover points on opposite sides. It follows the sideways input
		   in lean or the heading error in steering, which only the skating drive sets. The heading error
		   is scaled, limited to the range from -1 to 1 and squared with its sign kept. Reverse throttle
		   turns its direction around. The larger of the two effects at this point counts, less a dead zone
		   of 0.1. The extra block matches the original's code. */
		{
			real radius = point_definition->radius;
			real side = point->node_local_position.y;
			real height = point_definition->height;
			real bank = PIN(definition->bank_scale * state->steering * k_bank_steering_scale, -1.0f, 1.0f);
			bank = (state->throttle >= 0.0f ? -1.0f : 1.0f) * bank;
			real lean = 0.0f - state->lean * side;
			bank = (bank * bank) * (real)(bank != 0.0f ? (bank < 0.0f ? -1 : 1) : 0) * side;
			real tip = ABSOLUTE(lean) > ABSOLUTE(bank) ? lean : bank;
			tip = tip > 0.0f ? real_pin(tip - k_bank_dead_zone, 0.0f, 1.0f) : real_pin(tip + k_bank_dead_zone, -1.0f, 0.0f);
			real scale = definition->bank_lift * tip + 1.0f;
			radius *= scale;
			height *= scale;
			s_vehicle_ray ray;

			// The ray runs straight down from the marker over the whole reach. Only points on the root node cast it.
			contact_scale(g_real_math_down3d, radius + height, &ray.vector);
			ray.point = point->base.position;
			if (point->active)
			{
				if (object->physlib_component_index != NONE)
				{
					// This is the same component as above. It stores the address of its ray query volume as a long.
					s_physlib_component *world_component = physlib_component_get(object->physlib_component_index);

					if (TEST_FIELD_BIT(world_component->is_in_world) && world_component->query_bounds_volume_address &&
						((c_physlib_bounds_volume_ray_query *)world_component->query_bounds_volume_address)->
							physlib_bounded_ray_find_nearest(&ray, NONE))
					{
						// The query clamps both ends of the ray to the volume, and ray.t is a fraction of what is left.
						// Applied to the whole reach, it gives the true distance only for a ray inside the volume.
						real distance = (radius + height) * ray.t - radius;
						real full = point_definition->slope_full;
						real none = point_definition->slope_none;
						real slope_lift_scale;
						real slope = point->base.matrix.up.k;

						/* Lift grows from none at slope_none to all of it at slope_full, by the vertical component
						   of the vehicle's up axis. The friction of wheels scales with the ground normal instead.
						   Thresholds less than 0.001 apart switch lift on only above slope_none. If slope_none exceeds
						   slope_full by at least 0.001, lift shrinks as the vehicle comes upright.
						   Both subtraction orders match the original's code. */
						if (((full - none) >= 0.0f ? (full - none) : -(full - none)) < k_slope_step_threshold ||
							((none - full) >= 0.0f ? (none - full) : -(none - full)) < k_slope_step_threshold)
						{
							if (slope <= none)
								slope_lift_scale = 0.0f;
							else
								slope_lift_scale = 1.0f;
						}
						else if (full > none)
						{
							if (slope <= none)
								slope_lift_scale = 0.0f;
							else if (slope >= full)
								slope_lift_scale = 1.0f;
							else
								slope_lift_scale = (slope - none) / (full - none);
						}
						else
						{
							if (slope <= full)
								slope_lift_scale = 1.0f;
							else if (slope >= none)
								slope_lift_scale = 0.0f;
							else
								slope_lift_scale = (none - slope) / (none - full);
						}

						// Compression is 1 for a distance up to zero, within the radius. It falls to 0 over the height.
						real compression = distance > 0.0f ? 1.0f - distance / height : 1.0f;
						real force = (physics_gravity_get() * compression * compression -
							point_definition->damping * dot3f_kj_i(&point->base.velocity, &ray.normal)) *
							point->driver_power_scale * point_definition->strength * state->mass * slope_lift_scale;

						// Damage can make the lift of a point wobble with noise.
						// Integer division gives only the last point the higher noise rate.
						if (point->wobble > 0.0f)
						{
							real phase = (((i + 1) / definition->hover_point_count) * k_last_point_rate_bonus +
								k_hover_noise_base_rate) * game_time_clock_tick_count() * game_time_step() *
								k_hover_noise_rate + i * k_hover_noise_phase_step;
							force *= 1.0f - point->wobble * (curve_evaluate_periodic(_periodic_curve_noise_rough, phase) *
								k_hover_noise_range + k_hover_noise_bias);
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
		contact_add(net_force, &point->base.force, net_force);
		contact_add(net_torque, &point->base.torque, net_torque);
	}

	// Friction points such as wheels support the vehicle and resist slip. One query finds the ground under all of
	// them. Destroyed ones do not count toward the parking brake.
	long gripping_count = 0;
	long intact_contact_count = 0;
	long shared_sound_count = 0;
	bool has_surface_velocity = false;
	long shared_sounds[k_shared_impact_capacity];
	s_query_batch_result results[k_vehicle_contact_capacity];

	if (definition->contact_count > 0)
		physlib_component_query_ground_contacts(object->physlib_component_index, definition->slope_none,
			results, definition->contact_count);

	for (long i = 0; i < definition->contact_count; i++)
	{
		s_friction_point *contact = &state->contacts[i];

		if (!contact->destroyed)
		{
			s_friction_point_definition *contact_definition = &definition->friction_points[i];
			bool powered = TEST_FIELD_BIT(contact_definition->flags.powered);
			vector3f friction = *g_real_math_zero_vector3d;
			s_query_batch_result *result = &results[i];
			contact_offset(&state->mass_center, &contact->base.position, &contact->base.offset);
			intact_contact_count++;
			contact_cross(&angular_velocity, &contact->base.offset, &contact->base.velocity);
			contact_add(&linear_velocity, &contact->base.velocity, &contact->base.velocity);
			vehicle_apply_contact_result(state, i, result);

			// Ground such as a conveyor belt reports a velocity of its own. Slip is measured relative to it, and the
			// parking brake cannot hold, even at zero speed.
			if (contact->has_surface_velocity)
			{
				contact_offset((point3f const *)&contact->ground_velocity,
					(point3f const *)&contact->base.velocity, &contact->base.velocity);
				has_surface_velocity = true;
			}
			if (contact->compression > k_real_epsilon)
			{
				real normal_speed = contact_dot(&contact->base.velocity, &contact->normal);
				vector3f slip_direction = *g_real_math_up3d;

				// Compression supports the vehicle. Damping opposes movement along the normal.
				contact->load = (physics_gravity_get() / definition->ground_depth * contact->compression -
					definition->ground_damping * normal_speed) * state->mass;
				contact_scale(&contact->normal, contact->load, &contact->support);
				long component_index = result->hit_component_index;
				if (component_index != NONE && contact->load > g_math_real_zero)
				{
					s_physlib_component *other = physlib_component_get(component_index);
					long body_index = result->hit_rigid_body_index;
					/* Pushes a loose body under the contact away from the vehicle. The mass of the body
					   counts as at least a sixteenth and at most sixteen times that of the vehicle.
					   The push starts as the acceleration that the load would give the body, half as much on a wall
					   as on level ground. Its square is limited to 8, or to normal_speed divided by the length of a
					   tick if that is larger. */
					if (!physlib_component_rigid_body_get(body_index, other)->m_fixed && !other->rigid_body_keyframed(body_index))
					{
						real normal_speed_over_tick_duration = g_game_time_globals->ticks_per_second * normal_speed;
						c_physlib_rigid_body_view *rigid_body = physlib_component_rigid_body_get(body_index, other);
						real body_mass = MAX(1.0f, rigid_body->m_motion->getMass());
						real mass = real_pin(body_mass, state->mass * k_minimum_body_mass_ratio,
							state->mass * k_maximum_body_mass_ratio);
						real push = (contact->normal.k + 1.0f) * 0.5f;
						push = push / mass * contact->load;
						push *= push;
						push = MIN(push, MAX(k_minimum_push_limit, normal_speed_over_tick_duration));
						vector3f change;
						push *= game_time_step();
						contact_scale(&contact->normal, push * -1.0f, &change);
						other->rigid_body_linear_velocity_change(body_index, &change);
					}
				}

				/* Project the contact's forward axis onto the ground to find its rolling direction. */
				vector3f forward;
				vector3f forward_along_normal;
				contact_scale(&contact->normal,
					contact_dot_split(&contact->normal, &contact->base.matrix.forward), &forward_along_normal);
				contact_offset((point3f const *)&forward_along_normal, (point3f const *)&contact->base.matrix.forward, &forward);
				if (contact_normalize(&forward) != g_math_real_zero)
				{
					// Motion parallel to the ground includes rolling even when the wheel grips.
					// The first copy has no effect, because contact_offset writes the whole vector below.
					vector3f tangential_velocity;
					vector3f normal_velocity;
					vector3f slip;

					tangential_velocity = contact->base.velocity;
					normal_velocity = contact->normal;
					real normal_component = contact_dot_split(&contact->normal, &contact->base.velocity);
					contact_scale(&normal_velocity, normal_component, &normal_velocity);
					contact_offset((point3f const *)&normal_velocity, (point3f const *)&contact->base.velocity,
						&tangential_velocity);

					// Powered wheels supply their rolling speed. Free wheels follow the ground.
					vector3f rolling;
					if (powered)
					{
						contact_scale(&forward, -contact->speed, &rolling);
						contact_add(&tangential_velocity, &rolling, &slip);
					}
					else
					{
						real rolling_speed = dot3f_kj_i(&tangential_velocity, &forward);
						contact_scale(&forward, rolling_speed, &rolling);
						contact_offset((point3f const *)&rolling, (point3f const *)&tangential_velocity, &slip);
						contact->speed = (real)sqrt(dot3f_kj_i(&rolling, &rolling)) *
							(dot3f_kj_i(&rolling, &forward) > 0.0f ? 1.0f : -1.0f);
					}
					real slip_speed = magnitude3d(&slip);

					contact->slip = slip_speed;

					// The handbrake sets braking at the contacts that use it. The wheel drive sets locked at every
					// contact while its brakes are on. Both make friction oppose all motion along the ground,
					// rolling included. Only braking selects the brake friction and brake_sliding_speed.
					// Impacts leave out rolling and use sliding_speed in either case.
					bool stopping = contact->braking || contact->locked;
					real sliding_friction = contact->braking ?
						contact_definition->brake_sliding_friction : definition->ground_sliding_friction;
					real sliding_speed = contact->braking ?
						contact_definition->brake_sliding_speed : contact_definition->sliding_speed;
					real nonsliding_friction = contact->braking ?
						contact_definition->brake_friction : definition->ground_friction;
					real motion_speed = stopping ? magnitude3d(&tangential_velocity) : slip_speed;
					vector3f const *motion = stopping ? &tangential_velocity : &slip;
					// Friction is full on ground up to the steepness of slope_full and none from slope_none on.
					real slope_friction_scale = 1.0f - PIN((definition->slope_full - contact->normal.k) /
						(definition->slope_full - definition->slope_none), 0.0f, 1.0f);
					bool sliding = motion_speed > sliding_speed;
					// Sliding friction uses a unit direction unless the speed is below 0.0001. Below that limit
					// or without sliding, friction scales with speed.
					// Either coefficient is the geometric mean of the tag's friction and 0.9.
					if (sliding)
					{
						real coefficient = (real)sqrt(sliding_friction * k_ground_friction_scale);
						vector3f heading = *motion;
						contact_normalize(&heading);
						contact_scale(&heading,
							0.0f - (contact_definition->mass_fraction * coefficient * slope_friction_scale) * contact->load,
							&friction);
					}
					else
					{
						contact_scale(motion, -(((real)sqrt(nonsliding_friction * k_ground_friction_scale) *
							contact_definition->mass_fraction * game_time_step() * slope_friction_scale) * contact->load),
							&friction);
					}
					if (sliding)
						contact->sliding = true;
					else
						gripping_count++;
					slip_direction = slip;
				}

				// The contact touches the ground even without a usable rolling direction. Its slip is then zero and
				// slip_direction still points up. If its radius exceeds 0.0001 and the ground normal's vertical
				// component exceeds slope_none, it updates its impacts every tick, also at zero excess speed.
				contact->touching = true;
				if (contact_definition->radius > k_real_epsilon && contact->normal.k > definition->slope_none)
				{
					real excess_slip_speed = MAX(0.0f, contact->slip - contact_definition->sliding_speed);
					if (contact_normalize_direction(&slip_direction) == 0.0f)
						slip_direction = *g_real_math_up3d;
					point3f position;
					point_offset_along_vector(&contact->base.position, &contact->normal,
						0.0f - (contact_definition->radius - contact->compression - k_real_epsilon), &position);
					s_impact_data impact_data;
					// Read the material index through a cast to match the original's code.
					// Calling the constructor generates different code.
					impact_data_set(&impact_data, false, object->physlib_component_index, k_vehicle_main_body,
						contact_definition->material, NONE, NONE, *(c_surface_material_index const *)&contact->material_index,
						&position, &contact->normal, i, NULL);

					// Each point has its own impact for effects but can share one for sounds. Lookup accepts either
					// material order, but the final check requires the same order. With no room for a new impact the
					// index is NONE.
					vehicle_update_contact_impact(&state->object_index,
						&impact_data, &slip_direction, excess_slip_speed, contact->braking || contact->locked);
					impact_data.is_shared_sound = true;
					long impact_index = vehicle_update_contact_impact(&state->object_index,
						&impact_data, &slip_direction, excess_slip_speed, contact->braking || contact->locked);
					if (impact_index != NONE)
					{
						bool already_listed = false;
						for (long k = 0; k < shared_sound_count; k++)
						{
							if (shared_sounds[k] == impact_index)
							{
								already_listed = true;
								break;
							}
						}
						if (!already_listed && (dword)shared_sound_count < NUMBEROF(shared_sounds))
							shared_sounds[shared_sound_count++] = impact_index;
					}
				}
			}
			else
			{
				// Off the ground, the contact lets go of its impacts.
				vehicle_release_contact_impacts(&state->object_index, i, false);
				// This call releases no references with preserve set. It matches the original's code.
				vehicle_release_contact_impacts(&state->object_index, i, true);
			}

			// Each intact contact adds a force and a torque about the center of mass.
			contact_add(&contact->base.force, &contact->support, &contact->base.force);
			contact_add(&friction, &contact->base.force, &contact->base.force);
			contact_cross(&contact->base.offset, &contact->base.force, &contact->base.torque);
			contact_add(net_force, &contact->base.force, net_force);
			contact_add(net_torque, &contact->base.torque, net_torque);

			// At a powered contact on the ground, the friction along its own forward axis changes the load on the
			// engine. Forward friction reduces engine_load_torque. Backward friction increases it.
			if (powered && contact->touching)
			{
				vector3f side;
				vector3f drive;

				contact_split(&friction, &contact->base.matrix.forward, &side, &drive);
				real drive_force = magnitude3d(&drive);
				bool friction_points_forward = contact_dot(&contact->base.matrix.forward, &friction) > g_math_real_zero;
				if (friction_points_forward)
					state->engine_load_torque -= drive_force;
				else
					state->engine_load_torque += drive_force;
			}
		}
		else
		{
			vehicle_release_contact_impacts(&state->object_index, i, false);
			// This call releases no references with preserve set. It matches the original's code.
			vehicle_release_contact_impacts(&state->object_index, i, true);
		}
	}

	/* Keep a shared sound only if a contact used it this tick and a separate point impact
	   has the same materials in the same order. The sound follows the whole vehicle.
	   Otherwise release all its references. */
	for (long i = 0; i < physlib_impact_list_count(component->impact_list_index); i++)
	{
		long impact_index = physlib_impact_list_get(component->impact_list_index)->impact_indices[i];
		s_impact *impact = impact_get(impact_index);

		if (impact->is_shared_sound)
		{
			bool active = false;

			for (long k = 0; k < shared_sound_count; k++)
			{
				if (shared_sounds[k] == impact_index)
				{
					long j = 0;
					s_physlib_impact_list *list = physlib_impact_list_get(component->impact_list_index);

					for (; j < (component->impact_list_index == NONE ? 0 : list->count); j++)
					{
						s_impact *other = impact_get(physlib_impact_list_get(component->impact_list_index)->impact_indices[j]);

						if (other->friction_point_index != NONE && !other->is_shared_sound &&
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
	return !has_surface_velocity && definition->contact_count && gripping_count > (intact_contact_count >> 1) &&
		state->matrix.up.k > definition->slope_none;
}
