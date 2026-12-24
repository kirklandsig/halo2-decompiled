#include "base_definitions.h"
#include "effects.h"
#include "vector_products.h"

// @flags /O2 /arch:SSE /Gr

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

class c_particle_child_systems
{
public:
	virtual void function_248228() = 0;
	virtual void function_248229() = 0;
	virtual void function_24822a() = 0;
	virtual void function_24822b() = 0;
	virtual void function_24822c() = 0;
	virtual void function_24822d() = 0;
	virtual long function_24822e() = 0;
	virtual s_effect_particle_system_definition *function_24822f(word arg_0) = 0;
};

struct s_particle_spawn_definition;
struct s_particle_spawn_state;
void particle_initialize_at_point(s_particle_spawn_definition const *arg_0, s_particle_spawn_state *arg_1,
	point3f const *arg_2, real const *arg_3, vector3f const *arg_4);
void __stdcall particle_evaluate_inputs(dword arg_0, void *arg_1, void *arg_2, void const *arg_3, real *arg_4);

#if GAME_BUILD
/* retail keeps the number on the float unit until it is cut to a word */
typedef double t_particle_random_fraction;
PRIVATE __forceinline void particle_spawn_random_fraction(dword *arg_0, double &arg_1)
{
	arg_1 = (double)_random(arg_0, 0, 0) * (1.f / 65535.f);
}
#else
typedef real t_particle_random_fraction;
PRIVATE __forceinline void particle_spawn_random_fraction(dword *arg_0, real &arg_1)
{
	arg_1 = random_next_real(arg_0, 0, 0);
}
#endif

// allocates a particle for a particle system, seeds it from the random stream and spawns its child systems
// @retail 0x247fd0
void particle_emitter_spawn_at_point(s_particle_list_head *arg_1, s_particle_system_datum *arg_2,
	point3f const *arg_3, vector3f const *arg_4, dword arg_5, s_particle_spawn_inputs *arg_0)
{
	long local_0 = record_pool_allocate(g_particle_pool);
	if (local_0 != NONE)
	{
		s_particle_spawn_record *local_1 = &((s_particle_spawn_record *)g_particle_pool->data)[local_0 & 0xffff];
		s_effect_particle_system_definition *local_2 = arg_2->particle_system_lookup_source_block();
		s_particle_spawn_definition const *local_3 = *(s_particle_spawn_definition const **)local_2->emitters;
		local_1->next_index = arg_1->first_particle_index;
		arg_1->first_particle_index = local_0;
		local_1->flags &= 0xe004;
		local_1->flags |= 4;
		local_1->collision_countdown = (_random(&g_random_seeds->seed, 0, 0) * 5) >> 16;
		local_1->normalized_age = 0.f;
		t_particle_random_fraction local_9;
		particle_spawn_random_fraction(&g_random_seeds->seed, local_9);
		local_1->horizontal_flip_seed = (word)real_truncate(local_9 * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, local_9);
		local_1->sequence_seed = (word)real_truncate(local_9 * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, local_9);
		local_1->property_seed = (word)real_truncate(local_9 * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, local_9);
		local_1->mesh_seed = (word)real_truncate(local_9 * 65535.f);
		local_1->system_age_at_birth = arg_2->normalized_age;
		local_1->rotation_phase = random_real_between(&g_random_seeds->seed, 0, 0, 0.f, 1.f);
		if (local_1 != arg_0->particle)
		{
			arg_0->particle = local_1;
			arg_0->mask &= ~0xf80f;
		}
		particle_evaluate_inputs(~arg_0->mask & 0xf80f, arg_0->system, arg_0->location, arg_0->particle, arg_0->values);
		arg_0->mask |= 0xf80f;
		particle_initialize_at_point(local_3, (s_particle_spawn_state *)local_1, arg_3, arg_0->values, arg_4);
		local_1->color = arg_5;
		++arg_1->particle_count;
		c_particle_child_systems *local_4 = (c_particle_child_systems *)particle_get_tag_interface(local_2->tag_index);
		for (long local_5 = 0; local_5 < local_4->function_24822e(); ++local_5)
		{
			long tag_index = local_2->tag_index;
			long effect_index = arg_2->effect_index;
			long local_6 = particle_system_create(local_4->function_24822f((word)local_5), effect_index,
				tag_index, (short)local_5, NONE);
			local_4 = (c_particle_child_systems *)particle_object_for_tag(local_2->tag_index);
			if (local_6 != NONE)
			{
				s_particle_system_datum *local_7 = DATUM(g_particle_system_pool, s_particle_system_datum, local_6);
				particle_system_link(DATUM(g_particle_system_pool, s_particle_system_datum, local_6), &arg_2->first_child_index, &arg_2->last_child_index);
				local_7->parent = arg_2;
				local_7->parent_particle_index = local_0;
				real local_8 = local_1->inverse_lifetime > 0.f ? 1.f / local_1->inverse_lifetime : 0.f;
				local_7->is_emitting = true;
				local_7->normalized_age = 0.f;
				if (local_8 > 0.f) local_7->inverse_lifetime = 1.f / local_8;
				else local_7->inverse_lifetime = 1.f;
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
void particle_location_link_emitter(s_particle_emitter_datum *arg_0, long *arg_1, long *arg_2);

// Creates the first emitter at a location if needed and uses it to emit one particle.
// @retail 0x248cc0
void particle_location_emit_particle(s_particle_location_emitters *arg_0, s_particle_spawn_inputs *arg_1, s_particle_system_datum *arg_2,
	point3f const *arg_3, vector3f const *arg_4)
{
	s_record_pool *local_0 = g_particle_emitter_pool;
	if (arg_0->first_emitter_index == NONE)
	{
		long local_1 = record_pool_allocate(local_0);
		if (local_1 == NONE)
			return;
		s_particle_emitter_initial_state *local_2 = &((s_particle_emitter_initial_state *)local_0->data)[local_1 & 0xffff];
		local_2->next_index = NONE;
		local_2->particle_count = 0;
		local_2->first_particle_index = NONE;
		local_2->emission_accumulator = 0.f;
		particle_location_link_emitter((s_particle_emitter_datum *)&((s_particle_emitter_initial_state *)local_0->data)[local_1 & 0xffff], &arg_0->first_emitter_index, &arg_0->last_emitter_index);
	}
	if (arg_0->first_emitter_index != NONE)
		particle_emitter_spawn_at_point((s_particle_list_head *)&((s_particle_emitter_initial_state *)local_0->data)[arg_0->first_emitter_index & 0xffff], arg_2, arg_3, arg_4, arg_2->color, arg_1);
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

class c_particle_birth_interface
{
public:
	virtual void function_247952() = 0;
	virtual void function_247953() = 0;
	virtual void function_247954() = 0;
	virtual void function_247955() = 0;
	virtual dword function_247956() = 0;
	virtual long particle_get_birth_effect() = 0;
	virtual long function_247958() = 0;
	virtual s_effect_particle_system_definition *function_247959(word arg_0) = 0;
};

struct s_particle_velocity_view;
struct s_particle_impact;
void particle_initialize_from_shape(real const *arg_0, s_particle_spawn_state *arg_1, s_particle_spawn_definition const *arg_2, s_particle_system_datum const *arg_3);
vector3f *matrix3x3_apply_to_vector(matrix3x3 const *arg_1, vector3f const *arg_0, vector3f *arg_2);
/* the placement's word-sized value: callers build it in the stack argument slot */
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

/* the blended start point and the age, copied through one record */
struct s_particle_blend_sample
{
	point3f blend;
	real age;
};

// Places a particle from the emitter shape and motion, links its child systems and triggers its birth effect.
// @retail 0x247950
void particle_emitter_spawn_from_shape(s_particle_system_datum *arg_2, s_particle_spawn_definition const *arg_3,
	dword arg_4, real arg_5, real arg_6, real arg_7, s_particle_spawn_frame *arg_1, s_particle_spawn_inputs *arg_0)
{
	bool suppressed = false;
	long local_0 = arg_2->effect_index;
	if (local_0 != NONE)
	{
		s_effect_datum const *effect = DATUM(g_effects, s_effect_datum, local_0);
		s_effect_datum const *const &effect_ref = effect;
		suppressed = ((*(byte const *)((byte const *)effect_ref + 2) >> 3) & 1) != 0;
	}
	if (suppressed)
		return;
	long local_1 = record_pool_allocate(g_particle_pool);
	if (local_1 != NONE)
	{
		s_particle_blend_sample blend_sample;
		s_particle_spawn_record *local_2 = DATUM(g_particle_pool, s_particle_spawn_record, local_1);
		s_effect_particle_system_definition *local_3 = arg_2->particle_system_lookup_source_block();
		local_2->next_index = arg_1->first_particle_index;
		arg_1->first_particle_index = local_1;
		local_2->flags &= 0xe004;
		local_2->flags |= 4;
		local_2->collision_countdown = random_index(&g_random_seeds->seed, 5);
		local_2->normalized_age = 0.f;
		t_particle_random_fraction last_sample;
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		local_2->horizontal_flip_seed = (word)real_truncate(last_sample * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		local_2->sequence_seed = (word)real_truncate(last_sample * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		local_2->property_seed = (word)real_truncate(last_sample * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		local_2->mesh_seed = (word)real_truncate(last_sample * 65535.f);
		blend_sample.age = arg_2->normalized_age;
		local_2->system_age_at_birth = blend_sample.age;
		if (local_2 != arg_0->particle)
		{
			arg_0->particle = local_2;
			arg_0->mask &= ~0xf80f;
		}
		particle_evaluate_inputs(~arg_0->mask & 0xf80f, arg_0->system, arg_0->location, arg_0->particle, arg_0->values);
		arg_0->mask |= 0xf80f;
		particle_initialize_from_shape(arg_0->values, (s_particle_spawn_state *)local_2, arg_3, arg_2);
		local_2->position.x = arg_7 * local_2->position.x;
		local_2->position.y = arg_7 * local_2->position.y;
		local_2->position.z = arg_7 * local_2->position.z;
		local_2->normalized_age += arg_5 * arg_6 * local_2->inverse_lifetime;
		short const u0c = local_3->coordinate_system;
		short const &u0c_ref = u0c;
		if (u0c_ref == 0)
		{
			vector3f const *velocity;
			if (local_0 != NONE)
			{
				s_effect_datum const *vel_eff = DATUM(g_effects, s_effect_datum, arg_2->effect_index);
				s_effect_datum const *const &vel_ref = vel_eff;
				velocity = &vel_ref->velocity;
			}
			else
				velocity = g_real_math_zero_vector3d;
			real remaining = 1.f - arg_5;
			blend_sample.blend.x = arg_1->position.x * arg_5;
			blend_sample.blend.x += arg_1->previous_position.x * remaining;
			blend_sample.blend.y = arg_1->previous_position.y * remaining;
			blend_sample.blend.y += arg_1->position.y * arg_5;
			blend_sample.blend.z = arg_1->previous_position.z * remaining;
			blend_sample.blend.z += arg_1->position.z * arg_5;
			matrix3x3_apply_to_vector(&arg_1->rotation, (vector3f *)&local_2->position, (vector3f *)&local_2->position);
			local_2->position.x = blend_sample.blend.x + local_2->position.x;
			local_2->position.y = blend_sample.blend.y + local_2->position.y;
			local_2->position.z = blend_sample.blend.z + local_2->position.z;
			matrix3x3_apply_to_vector(&arg_1->rotation, &local_2->velocity, &local_2->velocity);
			if (*(long *)((byte const *)arg_3 + 0x78) == 8)
			{
				point3f probe_point = local_2->position;
				vector3f probe_dir;
				s_particle_surface_hit collision;
				vector3f_assign(&probe_dir, 0.f, 0.f, -1.f);
				collision.material_type = NONE;
				probe_point.z += 1.f;
				if (collision_trace_line(0x800005, &probe_point, &probe_dir, NONE, NONE, (s_collision_test_result *)&collision))
				{
					vector3f const *local_10 = &collision.normal;
					vector3f_add_scaled((vector3f const *)&collision.point, local_10, 0.005f, (vector3f *)&local_2->position);
					local_2->flags |= 0xa;
					local_2->velocity = *local_10;
				}
				else
					local_2->flags |= 1;
			}
			if (TEST_FIELD_BIT(local_3->inherits_velocity))
			{
				local_2->velocity.i += velocity->i;
				local_2->velocity.j = velocity->j + local_2->velocity.j;
				local_2->velocity.k = velocity->k + local_2->velocity.k;
			}
		}
		else
		{
			real local_11 = (1.f - arg_5) * arg_6;
			local_2->position.x = local_2->velocity.i * local_11 + local_2->position.x;
			local_2->position.y = local_2->velocity.j * local_11 + local_2->position.y;
			local_2->position.z = local_2->velocity.k * local_11 + local_2->position.z;
		}
		local_2->color = arg_4;
		++arg_1->particle_count;
		c_particle_birth_interface *local_12 = (c_particle_birth_interface *)particle_get_tag_interface(local_3->tag_index);
		{
			s_placement placement;
			placement.material_index = NONE;
			for (long local_13 = 0; local_13 < local_12->function_247958(); ++local_13)
			{
				long tag_index = local_3->tag_index;
				long effect_index = arg_2->effect_index;
				long local_14 = particle_system_create(local_12->function_247959((word)local_13), effect_index, tag_index, local_13, NONE);
				long system_tag_index = local_3->tag_index;
				c_particle_tag_interface *tag_obj = 0;
				byte const *group_bytes = (byte const *)&g_tag_instances[(short)system_tag_index];
				byte const *const &tag_ref = group_bytes;
				switch (*(dword const *)tag_ref)
				{
				case 'prt3': tag_obj = (c_particle_tag_interface *)&g_particle_tag_interface; break;
				case 'PRTM': tag_obj = (c_particle_tag_interface *)&g_particle_model_tag_interface; break;
				}
				if (tag_obj) tag_obj->initialize(system_tag_index);
				local_12 = (c_particle_birth_interface *)tag_obj;
				if (local_14 != NONE)
				{
					s_particle_system_datum *local_15 = DATUM(g_particle_system_pool, s_particle_system_datum, local_14);
					particle_system_link(DATUM(g_particle_system_pool, s_particle_system_datum, local_14), &arg_2->first_child_index, &arg_2->last_child_index);
					local_15->parent = arg_2;
					local_15->parent_particle_index = local_1;
					real local_16 = local_2->inverse_lifetime > 0.f ? 1.f / local_2->inverse_lifetime : 0.f;
					local_15->is_emitting = true;
					local_15->normalized_age = 0.f;
					if (local_16 > 0.f) local_15->inverse_lifetime = 1.f / local_16;
					else local_15->inverse_lifetime = 1.f;
				}
			}
			if (local_12->particle_get_birth_effect() != NONE)
			{
				placement_set(&placement, &local_2->position, &local_2->velocity, g_real_math_up3d, 0);
				local_3 = arg_2->particle_system_lookup_source_block();
				long local_19 = local_3->tag_index;
				long local_20 = local_12->particle_get_birth_effect();
				dword local_21 = local_12->function_247956();
				particle_trigger_effect((s_particle_velocity_view const *)local_2, local_19, local_21, local_20, (s_particle_impact const *)&placement);
			}
		}
	}
}
