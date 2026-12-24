// Makes new particles, at a given point or from the shape of an emitter, together with the particle systems
// that are attached to each particle.

#include "base_definitions.h"
#include "effects.h"
#include "vector_products.h"

// @flags /O2 /arch:SSE /Gr

// The 17 particle inputs. A set bit in mask says that the value is up to date for the system, location and
// particle.
struct s_particle_spawn_inputs
{
	real values[17];
	dword mask;
	void *system;
	void *location;
	void const *particle;
};

struct s_particle_list_head
{
	word field_00;
	word particle_count;
	long first_particle_index;
};

// A particle (0x40 bytes). flags: bit 0 is dead, bit 1 touches a surface, bit 3 is at rest.
// collision_countdown is the number of ticks until its next collision test.
struct s_particle_spawn_record
{
	word field_00;
	union
	{
		word flags;
		struct
		{
			word : 13;
			word collision_countdown : 3;
		};
	};
	long next_index;
	real normalized_age;
	real inverse_lifetime;
	real system_age_at_birth;
	word horizontal_flip_seed;
	word sequence_seed;
	word property_seed;
	word mesh_seed;
	point3f position;
	vector3f velocity;
	real field_34;
	real rotation_phase;
	dword color;
};

// The interface of a particle tag: particle_count_attached_systems counts the particle systems attached to each particle and
// particle_point_child_system_definition returns one of them.
class c_particle_child_systems
{
public:
	virtual void particle_get_impact_effect_group() = 0;
	virtual void particle_get_impact_effect_index() = 0;
	virtual void particle_expiration_tag_class() = 0;
	virtual void particle_expiration_effect_tag() = 0;
	virtual void particle_spawn_tag_class() = 0;
	virtual void particle_spawn_effect_tag() = 0;
	virtual long particle_count_attached_systems() = 0;
	virtual s_effect_particle_system_definition *particle_point_child_system_definition(word index) = 0;
};

struct s_particle_spawn_definition;
struct s_particle_spawn_state;
void particle_initialize_at_point(s_particle_spawn_definition const *definition, s_particle_spawn_state *particle,
	point3f const *position, real const *values, vector3f const *velocity);
void __stdcall particle_evaluate_inputs(dword mask, void *system, void *location, void const *particle, real *values);

#if GAME_BUILD
/* The PC version works in double precision here, because the original keeps the number in a wider register
   until it is cut to a word. */
typedef double t_particle_random_fraction;
PRIVATE __forceinline void particle_spawn_random_fraction(dword *seed, double &fraction)
{
	fraction = (double)_random(seed, 0, 0) * (1.f / 65535.f);
}
#else
typedef real t_particle_random_fraction;
PRIVATE __forceinline void particle_spawn_random_fraction(dword *seed, real &fraction)
{
	fraction = random_next_real(seed, 0, 0);
}
#endif

// Makes a particle at a point with a given velocity and creates the particle systems attached to it. These
// get the particle's lifetime. Does nothing when the particle pool is full.
// @retail 0x247fd0
void particle_emitter_spawn_at_point(s_particle_list_head *emitter, s_particle_system_datum *emitting_system,
	point3f const *position, vector3f const *velocity, dword packed_color, s_particle_spawn_inputs *inputs)
{
	long particle_index = record_pool_allocate(g_particle_pool);
	if (particle_index != NONE)
	{
		s_particle_spawn_record *new_particle = &((s_particle_spawn_record *)g_particle_pool->data)[particle_index & 0xffff];
		s_effect_particle_system_definition *system_definition = emitting_system->particle_system_lookup_source_block();
		s_particle_spawn_definition const *spawn_definition = *(s_particle_spawn_definition const **)system_definition->emitters;
		new_particle->next_index = emitter->first_particle_index;
		emitter->first_particle_index = particle_index;
		new_particle->flags &= 0xe004;
		new_particle->flags |= 4;
		new_particle->collision_countdown = (_random(&g_random_seeds->seed, 0, 0) * 5) >> 16;
		new_particle->normalized_age = 0.f;
		t_particle_random_fraction random_fraction;
		particle_spawn_random_fraction(&g_random_seeds->seed, random_fraction);
		new_particle->horizontal_flip_seed = (word)real_truncate(random_fraction * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, random_fraction);
		new_particle->sequence_seed = (word)real_truncate(random_fraction * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, random_fraction);
		new_particle->property_seed = (word)real_truncate(random_fraction * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, random_fraction);
		new_particle->mesh_seed = (word)real_truncate(random_fraction * 65535.f);
		new_particle->system_age_at_birth = emitting_system->normalized_age;
		new_particle->rotation_phase = random_real_between(&g_random_seeds->seed, 0, 0, 0.f, 1.f);
		// 0xf80f selects the inputs that differ from particle to particle.
		if (new_particle != inputs->particle)
		{
			inputs->particle = new_particle;
			inputs->mask &= ~0xf80f;
		}
		particle_evaluate_inputs(~inputs->mask & 0xf80f, inputs->system, inputs->location, inputs->particle, inputs->values);
		inputs->mask |= 0xf80f;
		particle_initialize_at_point(spawn_definition, (s_particle_spawn_state *)new_particle, position, inputs->values, velocity);
		new_particle->color = packed_color;
		++emitter->particle_count;
		c_particle_child_systems *child_systems = (c_particle_child_systems *)particle_get_tag_interface(system_definition->tag_index);
		for (long child_index = 0; child_index < child_systems->particle_count_attached_systems(); ++child_index)
		{
			long tag_index = system_definition->tag_index;
			long effect_index = emitting_system->effect_index;
			long child_system_index = particle_system_create(child_systems->particle_point_child_system_definition((word)child_index), effect_index,
				tag_index, (short)child_index, NONE);
			child_systems = (c_particle_child_systems *)particle_object_for_tag(system_definition->tag_index);
			if (child_system_index != NONE)
			{
				s_particle_system_datum *child_system = DATUM(g_particle_system_pool, s_particle_system_datum, child_system_index);
				particle_system_link(DATUM(g_particle_system_pool, s_particle_system_datum, child_system_index), &emitting_system->first_child_index, &emitting_system->last_child_index);
				child_system->parent = emitting_system;
				child_system->parent_particle_index = particle_index;
				real lifetime = new_particle->inverse_lifetime > 0.f ? 1.f / new_particle->inverse_lifetime : 0.f;
				child_system->is_emitting = true;
				child_system->normalized_age = 0.f;
				if (lifetime > 0.f) child_system->inverse_lifetime = 1.f / lifetime;
				else child_system->inverse_lifetime = 1.f;
			}
		}
	}
}

struct s_particle_location_emitters
{
	long field_00;
	long first_emitter_index;
	long last_emitter_index;
};

struct s_particle_emitter_initial_state
{
	short field_00;
	word particle_count;
	long first_particle_index;
	long next_index;
	real emission_accumulator;
	byte field_10[0x4c - 0x10];
};

struct s_particle_emitter_datum;
void particle_location_link_emitter(s_particle_emitter_datum *emitter, long *first_index, long *last_index);

// Emits one particle from the first emitter of a location, which is created if there is none.
// @retail 0x248cc0
void particle_location_emit_particle(s_particle_location_emitters *location, s_particle_spawn_inputs *values, s_particle_system_datum *system,
	point3f const *position, vector3f const *velocity)
{
	s_record_pool *emitter_pool = g_particle_emitter_pool;
	if (location->first_emitter_index == NONE)
	{
		long emitter_index = record_pool_allocate(emitter_pool);
		if (emitter_index == NONE)
			return;
		s_particle_emitter_initial_state *new_emitter = &((s_particle_emitter_initial_state *)emitter_pool->data)[emitter_index & 0xffff];
		new_emitter->next_index = NONE;
		new_emitter->particle_count = 0;
		new_emitter->first_particle_index = NONE;
		new_emitter->emission_accumulator = 0.f;
		particle_location_link_emitter((s_particle_emitter_datum *)&((s_particle_emitter_initial_state *)emitter_pool->data)[emitter_index & 0xffff], &location->first_emitter_index, &location->last_emitter_index);
	}
	if (location->first_emitter_index != NONE)
		particle_emitter_spawn_at_point((s_particle_list_head *)&((s_particle_emitter_initial_state *)emitter_pool->data)[location->first_emitter_index & 0xffff], system, position, velocity, system->color, values);
}

#include "actor_shared_records.h"

struct s_particle_spawn_frame
{
	word field_0;
	word particle_count;
	long first_particle_index;
	byte field_8[8];
	matrix3x3 rotation;
	point3f position;
	point3f previous_position;
};

struct s_placement
{
	point3f position;
	vector3f direction;
	vector3f up;
	short material_index;
};

// The interface of a particle tag: particle_birth_effect_group returns the group of the birth effect, particle_child_system_count
// counts the particle systems attached to each particle and particle_shape_child_system_definition returns one of them.
class c_particle_birth_interface
{
public:
	virtual void particle_impact_effect_group() = 0;
	virtual void particle_impact_effect_index() = 0;
	virtual void particle_death_effect_group() = 0;
	virtual void particle_death_effect_index() = 0;
	virtual dword particle_birth_effect_group() = 0;
	virtual long particle_get_birth_effect() = 0;
	virtual long particle_child_system_count() = 0;
	virtual s_effect_particle_system_definition *particle_shape_child_system_definition(word index) = 0;
};

struct s_particle_velocity_view;
struct s_particle_impact;
void particle_initialize_from_shape(real const *values, s_particle_spawn_state *particle, s_particle_spawn_definition const *definition, s_particle_system_datum const *system);
vector3f *matrix3x3_apply_to_vector(matrix3x3 const *matrix, vector3f const *vector, vector3f *out);
/* A placement's material index. It is passed as an object to match the original's code. */
class c_placement_value
{
public:
	c_placement_value(short value) : m_value(value) {}
	short m_value;
};

void placement_set(s_placement *placement, point3f const *position, vector3f const *direction, vector3f const *up, c_placement_value value);
void particle_trigger_effect(s_particle_velocity_view const *particle, long definition_index, dword group, long tag_index, s_particle_impact const *impact);

struct s_particle_surface_hit
{
	long type;
	real t;
	point3f point;
	byte start_location[8];
	byte end_location[8];
	short material_type;
	byte unknown26[2];
	vector3f normal;
	real plane_d;
	long instance_index;
	long unknown3c;
	long unknown40;
	byte unknown44[0x4c - 0x44];
	long bsp_surface_reference[3];
	byte bsp_surface_flags[2];
	short bsp_surface_index;
};

/* The blended start point and the system's age, in one record to match the original's code. */
struct s_particle_blend_sample
{
	point3f blend;
	real age;
};

// Makes a particle from the shape of an emitter, unless the system's effect is hidden. step_fraction is the
// point of the step at which it leaves, from 0 to 1, and places it between the emitter's previous and current
// position. Both particle interfaces answer NONE for the birth effect, so none is triggered.
// @retail 0x247950
void particle_emitter_spawn_from_shape(s_particle_system_datum *emitting_system, s_particle_spawn_definition const *spawn_definition,
	dword packed_color, real step_fraction, real step_time, real position_scale, s_particle_spawn_frame *emitter, s_particle_spawn_inputs *inputs)
{
	bool suppressed = false;
	long source_effect_index = emitting_system->effect_index;
	if (source_effect_index != NONE)
	{
		s_effect_datum const *effect = DATUM(g_effects, s_effect_datum, source_effect_index);
		// The references in this function are there to match the original's code.
		s_effect_datum const *const &effect_ref = effect;
		suppressed = ((*(byte const *)((byte const *)effect_ref + 2) >> 3) & 1) != 0;
	}
	if (suppressed)
		return;
	long particle_index = record_pool_allocate(g_particle_pool);
	if (particle_index != NONE)
	{
		s_particle_blend_sample blend_sample;
		s_particle_spawn_record *new_particle = DATUM(g_particle_pool, s_particle_spawn_record, particle_index);
		s_effect_particle_system_definition *system_definition = emitting_system->particle_system_lookup_source_block();
		new_particle->next_index = emitter->first_particle_index;
		emitter->first_particle_index = particle_index;
		new_particle->flags &= 0xe004;
		new_particle->flags |= 4;
		new_particle->collision_countdown = random_index(&g_random_seeds->seed, 5);
		new_particle->normalized_age = 0.f;
		t_particle_random_fraction last_sample;
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		new_particle->horizontal_flip_seed = (word)real_truncate(last_sample * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		new_particle->sequence_seed = (word)real_truncate(last_sample * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		new_particle->property_seed = (word)real_truncate(last_sample * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		new_particle->mesh_seed = (word)real_truncate(last_sample * 65535.f);
		blend_sample.age = emitting_system->normalized_age;
		new_particle->system_age_at_birth = blend_sample.age;
		if (new_particle != inputs->particle)
		{
			inputs->particle = new_particle;
			inputs->mask &= ~0xf80f;
		}
		particle_evaluate_inputs(~inputs->mask & 0xf80f, inputs->system, inputs->location, inputs->particle, inputs->values);
		inputs->mask |= 0xf80f;
		particle_initialize_from_shape(inputs->values, (s_particle_spawn_state *)new_particle, spawn_definition, emitting_system);
		new_particle->position.x = position_scale * new_particle->position.x;
		new_particle->position.y = position_scale * new_particle->position.y;
		new_particle->position.z = position_scale * new_particle->position.z;
		// The age gains the part of the step before the particle leaves; in the emitter's own space its
		// motion gains the part after.
		new_particle->normalized_age += step_fraction * step_time * new_particle->inverse_lifetime;
		short const u0c = system_definition->coordinate_system;
		short const &u0c_ref = u0c;
		if (u0c_ref == 0)
		{
			vector3f const *velocity;
			if (source_effect_index != NONE)
			{
				s_effect_datum const *vel_eff = DATUM(g_effects, s_effect_datum, emitting_system->effect_index);
				s_effect_datum const *const &vel_ref = vel_eff;
				velocity = &vel_ref->velocity;
			}
			else
				velocity = g_real_math_zero_vector3d;
			real remaining = 1.f - step_fraction;
			blend_sample.blend.x = emitter->position.x * step_fraction;
			blend_sample.blend.x += emitter->previous_position.x * remaining;
			blend_sample.blend.y = emitter->previous_position.y * remaining;
			blend_sample.blend.y += emitter->position.y * step_fraction;
			blend_sample.blend.z = emitter->previous_position.z * remaining;
			blend_sample.blend.z += emitter->position.z * step_fraction;
			matrix3x3_apply_to_vector(&emitter->rotation, (vector3f *)&new_particle->position, (vector3f *)&new_particle->position);
			new_particle->position.x = blend_sample.blend.x + new_particle->position.x;
			new_particle->position.y = blend_sample.blend.y + new_particle->position.y;
			new_particle->position.z = blend_sample.blend.z + new_particle->position.z;
			matrix3x3_apply_to_vector(&emitter->rotation, &new_particle->velocity, &new_particle->velocity);
			if (*(long *)((byte const *)spawn_definition + 0x78) == 8)
			{
				// Shape 8: the particle rests on the surface found in the one unit above it, or dies if there
				// is none.
				point3f probe_point = new_particle->position;
				vector3f probe_dir;
				s_particle_surface_hit collision;
				vector3f_assign(&probe_dir, 0.f, 0.f, -1.f);
				collision.material_type = NONE;
				probe_point.z += 1.f;
				if (collision_trace_line(0x800005, &probe_point, &probe_dir, NONE, NONE, (s_collision_test_result *)&collision))
				{
					vector3f const *surface_normal = &collision.normal;
					vector3f_add_scaled((vector3f const *)&collision.point, surface_normal, 0.005f, (vector3f *)&new_particle->position);
					new_particle->flags |= 0xa;
					new_particle->velocity = *surface_normal;
				}
				else
					new_particle->flags |= 1;
			}
			if (TEST_FIELD_BIT(system_definition->inherits_velocity))
			{
				new_particle->velocity.i += velocity->i;
				new_particle->velocity.j = velocity->j + new_particle->velocity.j;
				new_particle->velocity.k = velocity->k + new_particle->velocity.k;
			}
		}
		else
		{
			real remaining_time = (1.f - step_fraction) * step_time;
			new_particle->position.x = new_particle->velocity.i * remaining_time + new_particle->position.x;
			new_particle->position.y = new_particle->velocity.j * remaining_time + new_particle->position.y;
			new_particle->position.z = new_particle->velocity.k * remaining_time + new_particle->position.z;
		}
		new_particle->color = packed_color;
		++emitter->particle_count;
		c_particle_birth_interface *tag_interface = (c_particle_birth_interface *)particle_get_tag_interface(system_definition->tag_index);
		{
			s_placement placement;
			placement.material_index = NONE;
			for (long child_index = 0; child_index < tag_interface->particle_child_system_count(); ++child_index)
			{
				long tag_index = system_definition->tag_index;
				long effect_index = emitting_system->effect_index;
				long child_system_index = particle_system_create(tag_interface->particle_shape_child_system_definition((word)child_index), effect_index, tag_index, child_index, NONE);
				long system_tag_index = system_definition->tag_index;
				c_particle_tag_interface *tag_obj = 0;
				byte const *group_bytes = (byte const *)&g_tag_instances[(short)system_tag_index];
				byte const *const &tag_ref = group_bytes;
				switch (*(dword const *)tag_ref)
				{
				case 'prt3': tag_obj = (c_particle_tag_interface *)&g_particle_tag_interface; break;
				case 'PRTM': tag_obj = (c_particle_tag_interface *)&g_particle_model_tag_interface; break;
				}
				if (tag_obj) tag_obj->initialize(system_tag_index);
				tag_interface = (c_particle_birth_interface *)tag_obj;
				if (child_system_index != NONE)
				{
					s_particle_system_datum *child_system = DATUM(g_particle_system_pool, s_particle_system_datum, child_system_index);
					particle_system_link(DATUM(g_particle_system_pool, s_particle_system_datum, child_system_index), &emitting_system->first_child_index, &emitting_system->last_child_index);
					child_system->parent = emitting_system;
					child_system->parent_particle_index = particle_index;
					real lifetime = new_particle->inverse_lifetime > 0.f ? 1.f / new_particle->inverse_lifetime : 0.f;
					child_system->is_emitting = true;
					child_system->normalized_age = 0.f;
					if (lifetime > 0.f) child_system->inverse_lifetime = 1.f / lifetime;
					else child_system->inverse_lifetime = 1.f;
				}
			}
			if (tag_interface->particle_get_birth_effect() != NONE)
			{
				placement_set(&placement, &new_particle->position, &new_particle->velocity, g_real_math_up3d, 0);
				system_definition = emitting_system->particle_system_lookup_source_block();
				long definition_tag_index = system_definition->tag_index;
				long birth_effect_index = tag_interface->particle_get_birth_effect();
				dword birth_effect_group = tag_interface->particle_birth_effect_group();
				particle_trigger_effect((s_particle_velocity_view const *)new_particle, definition_tag_index, birth_effect_group, birth_effect_index, (s_particle_impact const *)&placement);
			}
		}
	}
}
