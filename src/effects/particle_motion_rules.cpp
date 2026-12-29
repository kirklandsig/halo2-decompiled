// @flags /O2 /arch:SSE /Gr
/* Motion rules change the velocity and spin of an emitter's particles. Only collisions change their positions here.
   particle_simulation.cpp moves the particles before it applies the rules. A motion rule tag lists the rules
   for gravity and drag, collisions with the level and its objects, flocking or wind. Flocking adjusts each particle's
   heading and spacing relative to its nearest neighbor.
   Start at particle_apply_motion_rules, which runs each rule over the emitter's particle chain.
   particle_impact_set also records the direction and surface for birth and collision effects. */

#include <stddef.h>
#include "square_root_estimate.h"
#include <math.h>
#include "tag_groups.h"
#include "collision_flags.h"
#include "collision_queries.h"
#include "collision_result.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "physics_globals.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "reciprocal_normalize.h"
#include "particle_motion_rules.h"
#include "vector_basis_and_quaternion.h"
#include "vector_magnitudes.h"
#include "particle_simulation_and_rendering.h"
#include "level_wind.h"
#include "curve_tables.h"
#include "game_time.h"
#include "particle_effects.h"
#include "particle_records.h"
#include "particle_locations.h"
#include "particle_properties.h"
#include "particle_property_inputs.h"
#include "effects.h"
#include "globals.h"
#include "structure_geometry.h"
#include "particle_tag_interface.h"

// Records the position, direction, surface normal and material for a particle's birth or collision effect.
// A direction shorter than 0.0001 becomes straight down. Otherwise it is normalized.
// The surface normal is copied unchanged.
// @retail 0x2ba3e0
void particle_impact_set(s_particle_impact *impact, point3f const *position, vector3f const *direction, vector3f const *normal,
	c_particle_surface_material material)
{
	vector3f unit_direction = *direction;

	vector3f_normalize_or_default(&unit_direction, g_real_math_down3d);
	impact->material_index = material.m_index;
	impact->position = *position;
	impact->direction = unit_direction;
	impact->normal = *normal;
}

// Finds the closest other particle in the chain that starts at index, or returns null if there is none. The
// heading worked out at the start is not used.
// @retail 0x2b9670
s_particle_datum *particle_find_nearest_neighbor(s_particle_datum *particle, long index)
{
	s_particle_datum *result = 0;
	vector3f velocity = particle->velocity;
	real squared = velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k;
	if (squared != 0.0f)
	{
		real inverse = vector_inverse_square_root(squared);
		velocity.i *= inverse;
		velocity.j *= inverse;
		velocity.k *= inverse;
	}
	real closest_distance_squared = 0.0f;
	while (index != NONE)
	{
		s_particle_datum *other = &((s_particle_datum *)g_particle_pool->data)[index & k_record_pool_index_mask];
		index = other->next_index;
		if (other != particle)
		{
			vector3f delta;
			delta.i = particle->position.x - other->position.x;
			delta.j = particle->position.y - other->position.y;
			delta.k = particle->position.z - other->position.z;
			real distance_squared = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k;
			if (distance_squared < closest_distance_squared || !result)
			{
				result = other;
				closest_distance_squared = distance_squared;
			}
		}
	}
	return result;
}

// Adds the difference between the neighbor's heading and the particle's heading to result,
// multiplied by strength. Positive strength steers toward the neighbor's heading.
// The neighbor's position does not matter.
// @retail 0x2b98b0
void particle_add_alignment_force(s_particle_datum const *particle, s_particle_datum const *neighbor,
	real strength, vector3f *result)
{
	vector3f heading = particle->velocity;
	vector3f neighbor_heading = neighbor->velocity;
	particle_vector_normalize(&heading);
	particle_direction_normalize(&neighbor_heading);
	vector3f delta;
	scaled_difference3f(heading.n, neighbor_heading.n, strength, delta.n);
	for (long component = 0; component < (long)k_real_axis_count; ++component)
		result->n[component] += delta.n[component];
}

/* Estimates a distance from its square by shifting the bits of the floating-point number. */
PRIVATE __forceinline real particle_estimate_distance(real squared)
{
	real estimate;
	*(long *)&estimate = (*(long *)&squared >> 1) + k_square_root_exponent_bias;
	return estimate;
}

#define k_particle_minimum_spacing 0.1f
#define k_particle_spacing_strength_threshold 0.0001f

// Adds a force to result that adjusts the distance between the particle and its neighbor.
// A strength smaller than 0.0001 in magnitude has no effect. The radius is at least 0.1.
// Positive strength pulls the particles together when their estimated distance reaches or exceeds
// the radius. Inside it, the force pushes them apart and weakens as the gap closes.
// Negative strength reverses both directions.
// @retail 0x2b9750
void particle_add_spacing_force(s_particle_datum const *particle, s_particle_datum const *neighbor,
	real radius, real strength, vector3f *result)
{
	if (fabs(strength) < k_particle_spacing_strength_threshold)
		return;
	vector3f delta;
	vector3d_from_points3d(&neighbor->position, &particle->position, &delta);
	real initial_squared = dot3f(&delta, &delta);
	real bounded_radius = radius > k_particle_minimum_spacing ? radius : k_particle_minimum_spacing;
	real ratio = particle_estimate_distance(initial_squared) / bounded_radius;
	vector3d_from_points3d(&particle->position, &neighbor->position, &delta);
	particle_direction_normalize(&delta);
	vector3f force;
	if (ratio < 1.0f)
		vector3f_scale(&delta, 0.0f - ratio * strength, &force);
	else
		vector3f_scale(&delta, strength, &force);
	result->i += force.i;
	result->j += force.j;
	result->k += force.k;
}

/* What a rule does */
enum e_particle_motion_rule
{
	_particle_motion_rule_gravity_and_drag = 0,
	_particle_motion_rule_collisions = 1,
	_particle_motion_rule_flocking = 2,
	_particle_motion_rule_wind = 3,
};

/* The properties of each kind of rule */
enum
{
	_gravity_property_scale = 0,  /* of the game's gravity */
	_gravity_property_drag = 1,  /* the part of the velocity that is lost per second */
	_gravity_property_spin_drag = 2,
	k_gravity_property_count = 3,

	_collision_property_friction = 0,  /* the part of the velocity along the surface, and of the spin, that a hit takes */
	_collision_property_bounce = 1,  /* the part of the velocity toward the surface that it gives back */
	k_collision_property_count = 2,

	_flocking_property_spacing = 0,  /* the distance to the nearest particle that it aims at */
	_flocking_property_spacing_strength = 1,
	_flocking_property_attraction_radius = 2,  /* the pull is about the given strength here and keeps growing beyond it */
	_flocking_property_attraction_strength = 3,
	_flocking_property_alignment_strength = 4,  /* how much it turns to the heading of the nearest particle */
	_flocking_property_look_ahead_distance = 5,
	_flocking_property_minimum_speed = 6,
	_flocking_property_maximum_speed = 7,
	_flocking_property_maximum_change = 8,  /* of the velocity before blending and limiting the speed */

	_wind_property_strength = 0,
	_wind_property_time_offset = 1,  /* steps */
	_wind_property_spin_strength = 2,
	k_wind_property_count = 3,
};

/* one setting of a rule */
struct s_particle_motion_parameter
{
	long unused;
	s_particle_property property;
};

/* One rule. Bit i of constant_mask says that property i is the same for all particles. input_mask has a bit for each
   input (e_particle_input) that the properties use. */
struct s_particle_motion_rule
{
	word kind;  /* e_particle_motion_rule */
	byte unknown02[6];
	s_particle_motion_parameter *properties;
	dword constant_mask;
	dword input_mask;

	void particle_apply_flocking(
		s_particle_location_datum const *location, long first, real step_seconds, s_particle_system_datum *system) const;
};

/* What the particles of a rule tag collide with. At least one of the first four is needed, even for vehicles and
   bipeds. */
enum
{
	k_particles_test_collision_flag = 1,  /* counts as one of the four and adds nothing */
	k_particles_hit_structure_flag = 2,  /* the level's surfaces and instances */
	k_particles_hit_fog_planes_flag = 4,
	k_particles_hit_scenery_flag = 8,
	k_particles_hit_vehicles_flag = 0x10,
	k_particles_hit_bipeds_flag = 0x20,
};

/* A motion rule tag. Its rules give no location to the inputs, so those that come from the location are zero. */
struct s_particle_motion_rules
{
	byte unknown00[8];
	long collision_mode;  /* k_particles_hit_ flags */
	long count;
	s_particle_motion_rule *entries;
};

void particle_apply_motion_rule(s_particle_motion_rule const *definition, s_particle_system_datum *system,
	long first, s_particle_location_datum const *location, real step_seconds, long collision_mode);

// Applies each rule to the particle chain for one simulation step.
// @retail 0x2ba3a0
void particle_apply_motion_rules(s_particle_motion_rules const *rules, long first_particle_index,
	s_particle_system_datum *system, s_particle_location_datum const *location, real step_seconds)
{
	for (long i = 0; i < rules->count; ++i)
	{
		particle_apply_motion_rule(&rules->entries[i], system, first_particle_index, location,
			step_seconds, rules->collision_mode);
	}
}

real device_tick_length(); /* the length of a game tick in seconds, from src/objects/devices.cpp */

/* Wind and drag read only the low byte of flags. The offset reads for flags and age and
   the update of rotation_rate match the original's code. */
#define PARTICLE_FIELD(type, particle, field) (*(type *)((byte *)(particle) + offsetof(s_particle_datum, field)))

enum { k_particle_wind_sample_flags = 8 };

// Accelerates particles along or against the wind in a cluster (a region of the level) and adjusts their spin.
// The same noise value controls both changes. Below 0.5 it reverses them.
// For nonnegative sample times the noise stays between 0 and 1.
// Spin can change even when the wind is zero.
// Dead and resting particles are skipped.
// @retail 0x2ba100
void particle_apply_wind(s_particle_motion_rule const *definition, s_particle_system_datum *system, long first, real step_seconds)
{
	s_particle_motion_parameter *properties = definition->properties;
	long next = first;
	s_particle_input_cache cache;
	cache.mask = 0;
	cache.system = 0;
	cache.location = 0;
	cache.particle = 0;
	real values[k_wind_property_count] = { 0.0f, 0.0f, 0.0f };
	dword remaining = definition->constant_mask;
	if (system)
	{
		cache.system = system;
		cache.mask = 0;
	}
	// The whole chain shares the rule's constant wind properties.
	dword requested = definition->input_mask & k_particle_inputs_shared;
	particle_evaluate_inputs(requested, cache.system, cache.location, cache.particle, cache.values);
	cache.mask |= requested;
	for (dword i = 0; i < k_wind_property_count && remaining; ++i)
	{
		dword bit = 1 << i;
		if (remaining & bit)
		{
			values[i] = particle_evaluate_scalar_property(&properties[i].property, cache.values);
			remaining &= ~bit;
		}
	}
	while (next != NONE)
	{
		s_particle_datum *particle = &((s_particle_datum *)g_particle_pool->data)[next & k_record_pool_index_mask];
		next = particle->next_index;
		if (!(PARTICLE_FIELD(byte, particle, flags) & (k_particle_dead_flag | k_particle_at_rest_flag)) &&
			PARTICLE_FIELD(real, particle, normalized_age) <= 1.0f)
		{
			// The remaining wind properties vary from particle to particle.
			if (particle != cache.particle)
			{
				cache.particle = particle;
				cache.mask &= ~k_particle_inputs_of_particle;
			}
			requested = definition->input_mask & k_particle_inputs_of_particle;
			particle_evaluate_inputs(requested & ~cache.mask, cache.system, cache.location, cache.particle, cache.values);
			cache.mask |= requested;
			for (dword j = 0; j < k_wind_property_count; ++j)
			{
				if (!(definition->constant_mask & (1 << j)))
					values[j] = particle_evaluate_scalar_property(&properties[j].property, cache.values);
			}
			// The system's cluster determines which weather supplies the wind.
			long weather_index = NONE;
			short cluster = system->location.cluster_index;
			if (cluster != NONE)
				weather_index = g_loaded_level_section->clusters[cluster].weather_index;
			vector3f wind;
			// Neither k_wind_keep_direction_flag nor k_wind_apply_damping_flag is set here, so noise replaces part of the
			// source direction and there is no damping.
			level_wind_sample_cell(weather_index, particle->position.n, k_particle_wind_sample_flags, &wind);
			// The same gust drives both spin and drift.
			real time = (real)game_time_clock_tick_count() * device_tick_length();
			real noise = curve_evaluate_periodic(_periodic_curve_noise_smooth, time + values[_wind_property_time_offset] * step_seconds);
			real amount = (noise - 0.5f) * step_seconds;
			PARTICLE_FIELD(real, particle, rotation_rate) += amount * values[_wind_property_spin_strength];
			real wind_i = wind.i;
			real linear = amount * values[_wind_property_strength];
			vector3f delta;
			delta.i = wind_i * linear;
			delta.j = wind.j * linear;
			delta.k = wind.k * linear;
			vector3f_add(&particle->velocity, &delta, &particle->velocity);
		}
	}
}

// Looks ahead along the particle's velocity for the given distance and, if the level is in the way, adds the
// normal of the surface to the steering vector.
// @retail 0x2b9a00
void particle_add_obstacle_avoidance(s_particle_datum const *particle, real distance, vector3f *result)
{
	vector3f direction = particle->velocity;
	s_collision_test_result collision;
	collision.material_type = NONE;
	real squared = particle_direction_length_squared(&direction);
	if (squared != 0.0f)
	{
		real inverse = vector_inverse_square_root(squared);
		particle_vector_scale(inverse, &direction);
	}
	particle_vector_scale(distance, &direction);
	if (collision_trace_line(k_collision_level_geometry_mask, &particle->position, &direction, NONE, NONE, &collision))
	{
		result->i += collision.plane.n.i;
		result->j += collision.plane.n.j;
		result->k += collision.plane.n.k;
	}
}

/* Normalize a nonzero velocity in place with an approximate reciprocal square root.
   Both helpers leave a zero velocity unchanged. particle_velocity_normalize also returns
   the address of the vector. The separate forms match the original's code. */
PRIVATE __forceinline vector3f *particle_velocity_normalize(vector3f *v)
{
	real squared = v->i * v->i + v->j * v->j + v->k * v->k;
	if (squared != 0.0f)
	{
		real inverse = vector_inverse_square_root(squared);
		v->i *= inverse;
		v->j *= inverse;
		v->k *= inverse;
	}
	return v;
}

// Makes a nonzero velocity a unit vector before the speed limit is applied.
PRIVATE __forceinline void particle_speed_normalize(vector3f *v)
{
	real k = v->k;
	real squared = v->i * v->i;
	squared += v->j * v->j;
	squared += k * k;
	if (squared != 0.0f)
	{
		real inverse = vector_inverse_square_root(squared);
		particle_vector_scale(inverse, v);
	}
}

#define k_flocking_previous_velocity_weight 0.75f
#define k_flocking_new_velocity_weight 0.25f

// Steers every particle, even a dead or resting one, by its nearest neighbor, by the location that emits it and by what
// is in its way.
// @retail 0x2b9b10
void s_particle_motion_rule::particle_apply_flocking(
	s_particle_location_datum const *location, long first, real step_seconds, s_particle_system_datum *system) const
{
	s_particle_motion_parameter *properties = this->properties;
	long next = first;
	s_particle_input_cache cache;
	cache.mask = 0;
	cache.system = 0;
	cache.location = 0;
	cache.particle = 0;
	if (system)
	{
		cache.system = system;
		cache.mask = 0;
	}
	dword requested = this->input_mask & k_particle_inputs_shared;
	particle_evaluate_inputs(requested, cache.system, cache.location, cache.particle, cache.values);
	cache.mask |= requested;
	while (next != NONE)
	{
		s_particle_datum *particle = &((s_particle_datum *)g_particle_pool->data)[next & k_record_pool_index_mask];
		if (particle != cache.particle)
		{
			cache.particle = particle;
			cache.mask &= ~k_particle_inputs_of_particle;
		}
		requested = this->input_mask & k_particle_inputs_of_particle;
		particle_evaluate_inputs(requested & ~cache.mask, cache.system, cache.location, cache.particle, cache.values);
		cache.mask |= requested;
		next = particle->next_index;
		// The nearest neighbor supplies both the spacing and heading corrections.
		s_particle_datum *nearest = particle_find_nearest_neighbor(particle, first);
		real minimum_speed = particle_evaluate_scalar_property(
			&properties[_flocking_property_minimum_speed].property, cache.values);
		real maximum_speed = particle_evaluate_scalar_property(
			&properties[_flocking_property_maximum_speed].property, cache.values);
		real maximum_change = particle_evaluate_scalar_property(
			&properties[_flocking_property_maximum_change].property, cache.values);

		vector3f change;
		change.k = change.j = change.i = 0.0f;
		if (nearest)
		{
			particle_add_spacing_force(particle, nearest,
				particle_evaluate_scalar_property(&properties[_flocking_property_spacing].property, cache.values),
				particle_evaluate_scalar_property(&properties[_flocking_property_spacing_strength].property, cache.values), &change);
			particle_add_alignment_force(particle, nearest,
				particle_evaluate_scalar_property(&properties[_flocking_property_alignment_strength].property, cache.values), &change);
		}

		// A positive radius enables the pull toward the emitting location.
		real attraction_strength = particle_evaluate_scalar_property(
			&properties[_flocking_property_attraction_strength].property, cache.values);
		real attraction_radius = particle_evaluate_scalar_property(
			&properties[_flocking_property_attraction_radius].property, cache.values);
		if (attraction_radius > 0.0f)
		{
			point3f const *center = &location->position;
			vector3f delta;
			vector3d_from_points3d(&particle->position, center, &delta);
			real squared = particle_direction_length_squared(&delta);
			real amount = particle_estimate_distance(squared) / attraction_radius * attraction_strength;
			particle_direction_normalize(&delta);
			vector3f_add(&change, vector3f_scale(&delta, amount, &delta), &change);
		}
		particle_add_obstacle_avoidance(particle,
			particle_evaluate_scalar_property(&properties[_flocking_property_look_ahead_distance].property, cache.values), &change);
		// The change for this step, within its limit
		change.i *= step_seconds;
		change.j *= step_seconds;
		change.k *= step_seconds;
		real squared = change.k * change.k + change.j * change.j + change.i * change.i;
		if (particle_estimate_distance(squared) > maximum_change)
		{
			if (squared != 0.0f)
			{
				real inverse = vector_inverse_square_root(squared);
				particle_vector_scale(inverse, &change);
			}
			change.i *= maximum_change;
			change.j *= maximum_change;
			change.k *= maximum_change;
		}
		// A quarter of the new velocity and three quarters of the old one, then the limits of the speed
		vector3f previous = particle->velocity;
		particle_vector_scale(k_flocking_previous_velocity_weight, &previous);
		vector3f_add(&particle->velocity, &change, &particle->velocity);
		particle_vector_scale(k_flocking_new_velocity_weight, &particle->velocity);
		vector3f_add(&particle->velocity, &previous, &particle->velocity);
		squared = dot3f(&particle->velocity, &particle->velocity);
		if (squared > maximum_speed * maximum_speed)
		{
			particle_speed_normalize(&particle->velocity);
			vector3f_scale(&particle->velocity, maximum_speed, &particle->velocity);
		}
		else if (minimum_speed * minimum_speed > squared)
		{
			particle_velocity_normalize(&particle->velocity);
			vector3f_scale(&particle->velocity, minimum_speed, &particle->velocity);
		}
	}
}

// Applies gravity and drag to the emitter's particles. It is declared noinline so that particle_apply_motion_rule
// calls it.
PRIVATE __declspec(noinline) void particle_apply_gravity_and_drag(s_particle_motion_rule const *definition,
	s_particle_system_datum *system, long first, real step_seconds);

// Applies gravity, then drag to the velocity and to the spin. Dead and resting particles are skipped.
// @retail 0x2b8e10
PRIVATE void particle_apply_gravity_and_drag(s_particle_motion_rule const *definition,
	s_particle_system_datum *system, long first, real step_seconds)
{
	s_particle_motion_parameter *properties = definition->properties;
	long next = first;
	s_particle_input_cache cache;
	cache.mask = 0;
	cache.system = 0;
	cache.location = 0;
	cache.particle = 0;
	real values[k_gravity_property_count] = { 0.0f, 0.0f, 0.0f };
	dword remaining = definition->constant_mask;
	if (system)
	{
		cache.system = system;
		cache.mask = 0;
	}
	// The whole chain shares constant gravity and drag properties.
	dword requested = definition->input_mask & k_particle_inputs_shared;
	particle_evaluate_inputs(requested, cache.system, cache.location, cache.particle, cache.values);
	cache.mask |= requested;
	for (dword i = 0; i < k_gravity_property_count && remaining; ++i)
	{
		dword bit = 1 << i;
		if (remaining & bit)
		{
			values[i] = particle_evaluate_scalar_property(&properties[i].property, cache.values);
			remaining &= ~bit;
		}
	}
	while (next != NONE)
	{
		s_particle_datum *particle = &((s_particle_datum *)g_particle_pool->data)[next & k_record_pool_index_mask];
		next = particle->next_index;
		if (!(PARTICLE_FIELD(byte, particle, flags) & (k_particle_dead_flag | k_particle_at_rest_flag)) &&
			PARTICLE_FIELD(real, particle, normalized_age) <= 1.0f)
		{
			// The remaining properties vary from particle to particle.
			if (particle != cache.particle)
			{
				cache.particle = particle;
				cache.mask &= ~k_particle_inputs_of_particle;
			}
			requested = definition->input_mask & k_particle_inputs_of_particle;
			particle_evaluate_inputs(requested & ~cache.mask, cache.system, cache.location, cache.particle, cache.values);
			cache.mask |= requested;
			for (dword j = 0; j < k_gravity_property_count; ++j)
			{
				if (!(definition->constant_mask & (1 << j)))
					values[j] = particle_evaluate_scalar_property(&properties[j].property, cache.values);
			}
			// Drag can stop motion or spin without reversing either.
			real linear = values[_gravity_property_drag] * step_seconds;
			real angular = values[_gravity_property_spin_drag] * step_seconds;
			linear = linear < 0.0f ? 0.0f : (linear > 1.0f ? 1.0f : linear);
			angular = angular < 0.0f ? 0.0f : (angular > 1.0f ? 1.0f : angular);
			particle->velocity.k -= g_physics_globals->gravity * values[_gravity_property_scale] * step_seconds;
			particle_vector_scale(1.0f - linear, &particle->velocity);
			PARTICLE_FIELD(real, particle, rotation_rate) *= 1.0f - angular;
		}
	}
}

void __stdcall particle_resolve_collisions(s_particle_motion_rule const *definition, s_particle_system_datum *system,
	long first, real step_seconds, long collision_mode);

// The part of the sweep, one sixth, in which a hit counts as an impact now. It is set when the game starts.
real g_particle_collision_sweep_fraction = g_particle_immediate_impact_fraction;

/* The length of the collision test in steps. It starts one step behind the particle. */
#define k_particle_collision_sweep_steps 12.0f

/* A surface that faces up more than this counts as a floor, on which a slow particle comes to rest. */
#define k_particle_floor_normal_minimum_z 0.8f

// Tests for collisions along each moving particle's path. A hit in the first sixth of the sweep applies bounce
// and friction and can start an impact effect or mark the particle dead. A later hit is tested again next update.
// A miss skips the next k_particle_collision_test_interval eligible updates.
// @retail 0x2b9060
void __stdcall particle_resolve_collisions(s_particle_motion_rule const *definition, s_particle_system_datum *system,
	long first, real step_seconds, long collision_mode)
{
	s_particle_motion_parameter *properties = definition->properties;
	c_particle_tag_interface *tag_interface =
		particle_get_tag_interface(system->find_definition()->tag_index);
	long next = first;
	s_particle_input_cache cache;
	cache.mask = 0;
	cache.system = 0;
	cache.location = 0;
	cache.particle = 0;
	/* Only constant friction and bounce properties are evaluated. The first loop clears their bits
	   from remaining. The loop at a hit tests the same bits, so properties that vary by particle
	   stay zero. */
	real values[k_collision_property_count] = { 0.0f, 0.0f };
	dword remaining = definition->constant_mask;
	if (system)
	{
		cache.system = system;
		cache.mask = 0;
	}
	dword requested = definition->input_mask & k_particle_inputs_shared;
	particle_evaluate_inputs(requested, cache.system, cache.location, cache.particle, cache.values);
	cache.mask |= requested;
	for (dword i = 0; i < k_collision_property_count && remaining; ++i)
	{
		dword bit = 1 << i;
		if (remaining & bit)
		{
			values[i] = particle_evaluate_scalar_property(&properties[i].property, cache.values);
			remaining &= ~bit;
		}
	}
	while (next != NONE)
	{
		s_particle_datum *particle = &((s_particle_datum *)g_particle_pool->data)[next & k_record_pool_index_mask];
		next = particle->next_index;
		if ((particle->flags & (k_particle_dead_flag | k_particle_at_rest_flag)) || !(particle->normalized_age <= 1.0f))
			continue;
		word countdown = particle->flags >> _particle_collision_countdown_bit;
		if (countdown == 0)
		{
			s_collision_test_result collision;
			if (particle != cache.particle)
			{
				cache.particle = particle;
				cache.mask &= ~k_particle_inputs_of_particle;
			}
			requested = definition->input_mask & k_particle_inputs_of_particle;
			particle_evaluate_inputs(requested & ~cache.mask, cache.system, cache.location, cache.particle, cache.values);
			cache.mask |= requested;
			// The flags of the query
			long hits_structure = collision_mode & k_particles_hit_structure_flag;
			/* The sum adds k_collision_level_flag. */
			dword collision_flags = (long)k_collision_entering_solid_flag + (hits_structure != 0);
			if (hits_structure)
				collision_flags |= k_collision_instances_flag;
			else
				collision_flags &= ~k_collision_instances_flag;
			if (collision_mode & k_particles_hit_fog_planes_flag)
				collision_flags |= k_collision_fog_planes_flag;
			else
				collision_flags &= ~k_collision_fog_planes_flag;
			if (collision_mode & k_particles_hit_vehicles_flag)
				collision_flags |= k_collision_vehicle_flag;
			else
				collision_flags &= ~k_collision_vehicle_flag;
			if (collision_mode & k_particles_hit_scenery_flag)
				collision_flags |= k_collision_scenery_flag;
			else
				collision_flags &= ~k_collision_scenery_flag;
			if (collision_mode & k_particles_hit_bipeds_flag)
				collision_flags |= k_collision_biped_flag;
			else
				collision_flags &= ~k_collision_biped_flag;
			if (collision_flags & (k_collision_biped_flag | k_collision_vehicle_flag | k_collision_scenery_flag))
				collision_flags |= k_collision_with_objects_flag;
			// This skips the trace for particles set to hit only vehicles or bipeds.
			if (!(collision_mode & k_particles_test_collision_flag) && !hits_structure &&
				!(collision_mode & k_particles_hit_fog_planes_flag) && !(collision_mode & k_particles_hit_scenery_flag))
			{
				particle->flags &= ~k_particle_touches_surface_flag;
				continue;
			}
			// The sweep
			vector3f displacement;
			vector3f sweep;
			displacement.i = particle->velocity.i * step_seconds;
			point3f start = particle->position;
			sweep.i = displacement.i * k_particle_collision_sweep_steps;
			displacement.j = particle->velocity.j * step_seconds;
			sweep.j = displacement.j * k_particle_collision_sweep_steps;
			displacement.k = particle->velocity.k * step_seconds;
			sweep.k = displacement.k * k_particle_collision_sweep_steps;
			collision.material_type = NONE;
			start.x -= displacement.i;
			start.y -= displacement.j;
			start.z -= displacement.k;
			if (collision_trace_line(collision_flags, &start, &sweep, NONE, NONE, &collision))
			{
				// The sweep starts one step behind the particle. Its first sixth spans two steps. Two fields of the
				// result are read by their offsets, here and in the bounce, to match the original's code.
				if (g_particle_collision_sweep_fraction >
					*(real const *)((byte const *)&collision + (long)offsetof(s_collision_test_result, t)))
				{
					for (dword j = 0; j < k_collision_property_count && remaining; ++j)
					{
						dword bit = 1 << j;
						if (remaining & bit)
						{
							values[j] = particle_evaluate_scalar_property(&properties[j].property, cache.values);
							remaining &= ~bit;
						}
					}
					// Friction reduces the tangential velocity and spin. Bounce reverses the normal component. The
					// repeated sums are written this way to match the original's code.
					vector3f *velocity = &particle->velocity;
					vector3f const *normal =
						(vector3f const *)((byte const *)&collision + (long)offsetof(s_collision_test_result, plane.n));
					real keep = 1.0f - values[_collision_property_friction];
					real const *velocity_j = &velocity->j;
					real const *velocity_k = &velocity->k;
					vector3f perpendicular;
					perpendicular.i = (velocity->i * normal->i + *velocity_j * normal->j + *velocity_k * normal->k) * normal->i;
					perpendicular.j = (velocity->i * normal->i + *velocity_j * normal->j + *velocity_k * normal->k) * normal->j;
					perpendicular.k = (velocity->i * normal->i + *velocity_j * normal->j + *velocity_k * normal->k) * normal->k;
					vector3f tangent;
					tangent.i = velocity->i - perpendicular.i;
					tangent.j = *velocity_j - perpendicular.j;
					tangent.k = *velocity_k - perpendicular.k;
					s_particle_impact impact;
					impact.material_index = NONE;
					particle->position.x = normal->i * k_particle_distance_from_surface + collision.point.x;
					particle->position.y = normal->j * k_particle_distance_from_surface + collision.point.y;
					particle->position.z = normal->k * k_particle_distance_from_surface + collision.point.z;
					// The cast reads the material as a c_particle_surface_material, to match the original's code.
					particle_impact_set(&impact, &particle->position, velocity, normal,
						*(c_particle_surface_material const *)&collision.material_type);
					particle->velocity.i = tangent.i * keep - perpendicular.i * values[_collision_property_bounce];
					particle->velocity.j = tangent.j * keep - perpendicular.j * values[_collision_property_bounce];
					particle->velocity.k = tangent.k * keep - perpendicular.k * values[_collision_property_bounce];
					particle->rotation_rate *= keep;
					// Start the effect once per contact. A miss or a collision mode that skips the trace clears
					// contact. A system that is only seen on first person weapons has no impact effect.
					if (!(particle->flags & k_particle_touches_surface_flag))
					{
						if (system->find_definition()->location_mode != _effect_location_first_person &&
							tag_interface->impact_effect_index() != NONE)
						{
							long particle_tag_index = system->find_definition()->tag_index;
							long tag_index = tag_interface->impact_effect_index();
							dword group = tag_interface->impact_effect_group();
							if (tag_index != NONE)
							{
								switch (group)
								{
								case _tag_code_sound: particle_play_sound(particle, tag_index); break;
								case _tag_code_material_effects:
									particle_play_material_effects(particle, &impact, particle_tag_index, tag_index);
									break;
								case _tag_code_effect: particle_spawn_effect(particle, &impact, tag_index); break;
								}
							}
						}
						particle->flags |= k_particle_touches_surface_flag;
					}
					if (normal->k > k_particle_floor_normal_minimum_z)
						particle->flags |= k_particle_on_floor_flag;
					else
						particle->flags &= ~k_particle_on_floor_flag;
					if ((collision.type == _collision_hit_level && tag_interface->dies_on_surface()) ||
						(collision.type == _collision_hit_instance && tag_interface->dies_on_surface()) ||
						(collision.type == _collision_hit_fog_plane && tag_interface->dies_on_fog_plane()))
						particle->flags |= k_particle_dead_flag;
				}
				else
					particle->flags &= k_particle_flags_mask;
			}
			else
				particle->flags = (particle->flags & (k_particle_flags_mask & ~k_particle_touches_surface_flag)) |
					(k_particle_collision_test_interval << _particle_collision_countdown_bit);
		}
		else
		{
			particle->flags = (particle->flags & k_particle_flags_mask) | ((countdown - 1) << _particle_collision_countdown_bit);
		}
	}
}

// Applies one motion rule to the emitter's particle chain for one step.
// The rule selects gravity and drag, collisions, flocking or wind.
// @retail 0x2b8da0
void particle_apply_motion_rule(s_particle_motion_rule const *definition, s_particle_system_datum *system,
	long first, s_particle_location_datum const *location, real step_seconds, long collision_mode)
{
	switch (definition->kind)
	{
	case _particle_motion_rule_gravity_and_drag:
		particle_apply_gravity_and_drag(definition, system, first, step_seconds);
		break;
	case _particle_motion_rule_collisions:
		particle_resolve_collisions(definition, system, first, step_seconds, collision_mode);
		break;
	case _particle_motion_rule_flocking:
		definition->particle_apply_flocking(location, first, step_seconds, system);
		break;
	case _particle_motion_rule_wind:
		particle_apply_wind(definition, system, first, step_seconds);
		break;
	}
}
