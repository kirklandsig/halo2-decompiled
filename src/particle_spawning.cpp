#include "unknown_11c920.h"
#include "effects.h"
#include "vector_products.h"

// @flags /O2 /arch:SSE /Gr

struct s_247fd0
{
	real field_00[17];
	dword field_44;
	void *field_48;
	void *field_4c;
	void const *field_50;
};

struct s_247fd3
{
	word field_00;
	word field_02;
	long field_04;
};

struct s_248000
{
	word field_00;
	union
	{
		word field_02;
		struct
		{
			word : 13;
			word field_02_13 : 3;
		};
	};
	long field_04;
	real field_08;
	real field_0c;
	real field_10;
	word field_14;
	word field_16;
	word field_18;
	word field_1a;
	point3f field_1c;
	vector3f field_28;
	real field_34;
	real field_38;
	dword field_3c;
};

class c_248228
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
void function_249aa0(s_particle_spawn_definition const *arg_0, s_particle_spawn_state *arg_1,
	point3f const *arg_2, real const *arg_3, vector3f const *arg_4);
void __stdcall function_173ba0(dword arg_0, void *arg_1, void *arg_2, void const *arg_3, real *arg_4);

#if GAME_BUILD
/* retail keeps the number on the float unit until it is cut to a word */
typedef double t_random_248076;
PRIVATE __forceinline void function_248076(dword *arg_0, double &arg_1)
{
	arg_1 = (double)_random(arg_0, 0, 0) * (1.f / 65535.f);
}
#else
typedef real t_random_248076;
PRIVATE __forceinline void function_248076(dword *arg_0, real &arg_1)
{
	arg_1 = function_x82e52f(arg_0, 0, 0);
}
#endif

// allocates a particle for a particle system, seeds it from the random stream and spawns its child systems
// @retail 0x247fd0
void function_247fd0(s_247fd3 *arg_1, s_particle_system_datum *arg_2,
	point3f const *arg_3, vector3f const *arg_4, dword arg_5, s_247fd0 *arg_0)
{
	long local_0 = record_pool_allocate(g_51ec84);
	if (local_0 != NONE)
	{
		s_248000 *local_1 = &((s_248000 *)g_51ec84->data)[local_0 & 0xffff];
		s_effect_particle_system_definition *local_2 = arg_2->function_1751d0();
		s_particle_spawn_definition const *local_3 = *(s_particle_spawn_definition const **)local_2->unknown34;
		local_1->field_04 = arg_1->field_04;
		arg_1->field_04 = local_0;
		local_1->field_02 &= 0xe004;
		local_1->field_02 |= 4;
		local_1->field_02_13 = (_random(&g_4e7408->seed, 0, 0) * 5) >> 16;
		local_1->field_08 = 0.f;
		t_random_248076 local_9;
		function_248076(&g_4e7408->seed, local_9);
		local_1->field_14 = (word)real_truncate(local_9 * 65535.f);
		function_248076(&g_4e7408->seed, local_9);
		local_1->field_16 = (word)real_truncate(local_9 * 65535.f);
		function_248076(&g_4e7408->seed, local_9);
		local_1->field_18 = (word)real_truncate(local_9 * 65535.f);
		function_248076(&g_4e7408->seed, local_9);
		local_1->field_1a = (word)real_truncate(local_9 * 65535.f);
		local_1->field_10 = arg_2->unknown04;
		local_1->field_38 = function_259d0(&g_4e7408->seed, 0, 0, 0.f, 1.f);
		if (local_1 != arg_0->field_50)
		{
			arg_0->field_50 = local_1;
			arg_0->field_44 &= ~0xf80f;
		}
		function_173ba0(~arg_0->field_44 & 0xf80f, arg_0->field_48, arg_0->field_4c, arg_0->field_50, arg_0->field_00);
		arg_0->field_44 |= 0xf80f;
		function_249aa0(local_3, (s_particle_spawn_state *)local_1, arg_3, arg_0->field_00, arg_4);
		local_1->field_3c = arg_5;
		++arg_1->field_02;
		c_248228 *local_4 = (c_248228 *)function_137bd0(local_2->tag_index);
		for (long local_5 = 0; local_5 < local_4->function_24822e(); ++local_5)
		{
			long tag_index = local_2->tag_index;
			long effect_index = arg_2->effect_index;
			long local_6 = function_173fd0(local_4->function_24822f((word)local_5), effect_index,
				tag_index, (short)local_5, NONE);
			local_4 = (c_248228 *)particle_object_for_tag(local_2->tag_index);
			if (local_6 != NONE)
			{
				s_particle_system_datum *local_7 = DATUM(g_510c74, s_particle_system_datum, local_6);
				particle_system_link(DATUM(g_510c74, s_particle_system_datum, local_6), &arg_2->first_child_index, &arg_2->last_child_index);
				local_7->parent = arg_2;
				local_7->unknown4c = local_0;
				real local_8 = local_1->field_0c > 0.f ? 1.f / local_1->field_0c : 0.f;
				local_7->flag0 = true;
				local_7->unknown04 = 0.f;
				if (local_8 > 0.f) local_7->unknown08 = 1.f / local_8;
				else local_7->unknown08 = 1.f;
			}
		}
	}
}

struct s_248cc0
{
	long field_00;
	long field_04;
	long field_08;
};

struct s_248ce2
{
	short field_00;
	word field_02;
	long field_04;
	long field_08;
	real field_0c;
	byte field_10[0x4c - 0x10];
};

struct s_particle_emitter_datum;
void function_2483f0(s_particle_emitter_datum *arg_0, long *arg_1, long *arg_2);

// @retail 0x248cc0
void function_248cc0(s_248cc0 *arg_0, s_247fd0 *arg_1, s_particle_system_datum *arg_2,
	point3f const *arg_3, vector3f const *arg_4)
{
	s_record_pool *local_0 = g_51ec88;
	if (arg_0->field_04 == NONE)
	{
		long local_1 = record_pool_allocate(local_0);
		if (local_1 == NONE)
			return;
		s_248ce2 *local_2 = &((s_248ce2 *)local_0->data)[local_1 & 0xffff];
		local_2->field_08 = NONE;
		local_2->field_02 = 0;
		local_2->field_04 = NONE;
		local_2->field_0c = 0.f;
		function_2483f0((s_particle_emitter_datum *)&((s_248ce2 *)local_0->data)[local_1 & 0xffff], &arg_0->field_04, &arg_0->field_08);
	}
	if (arg_0->field_04 != NONE)
		function_247fd0((s_247fd3 *)&((s_248ce2 *)local_0->data)[arg_0->field_04 & 0xffff], arg_2, arg_3, arg_4, arg_2->color, arg_1);
}

#include "unknown_0259a0.h"

struct s_247950
{
	word field_0;
	word field_2;
	long field_4;
	byte field_8[8];
	matrix3x3 field_10;
	point3f field_34;
	point3f field_40;
};

struct s_placement
{
	point3f position;
	vector3f direction;
	vector3f up;
	short value24;
};

class c_247951
{
public:
	virtual void function_247952() = 0;
	virtual void function_247953() = 0;
	virtual void function_247954() = 0;
	virtual void function_247955() = 0;
	virtual dword function_247956() = 0;
	virtual long function_247957() = 0;
	virtual long function_247958() = 0;
	virtual s_effect_particle_system_definition *function_247959(word arg_0) = 0;
};

struct s_object_246eb0;
struct s_particle_impact;
void function_249170(real const *arg_0, s_particle_spawn_state *arg_1, s_particle_spawn_definition const *arg_2, s_particle_system_datum const *arg_3);
vector3f *function_143070(matrix3x3 const *arg_1, vector3f const *arg_0, vector3f *arg_2);
/* the placement's word-sized value: callers build it in the stack argument slot */
class c_placement_value
{
public:
	c_placement_value(short value) : m_value(value) {}
	short m_value;
};

void placement_set(s_placement *placement, point3f const *position, vector3f const *direction, vector3f const *up, c_placement_value value);
void function_246e60(s_object_246eb0 const *particle, long definition_index, dword group, long tag_index, s_particle_impact const *impact);

struct s_probe_hit_247950
{
	long type;
	real t;
	point3f point;
	byte start_location[8];
	byte end_location[8];
	short unknown24;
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

// @retail 0x247950
void function_247950(s_particle_system_datum *arg_2, s_particle_spawn_definition const *arg_3,
	dword arg_4, real arg_5, real arg_6, real arg_7, s_247950 *arg_1, s_247fd0 *arg_0)
{
	bool suppressed = false;
	long local_0 = arg_2->effect_index;
	if (local_0 != NONE)
	{
		s_effect_datum const *effect = DATUM(g_4ea93c, s_effect_datum, local_0);
		s_effect_datum const *const &effect_ref = effect;
		suppressed = ((*(byte const *)((byte const *)effect_ref + 2) >> 3) & 1) != 0;
	}
	if (suppressed)
		return;
	long local_1 = record_pool_allocate(g_51ec84);
	if (local_1 != NONE)
	{
		s_particle_blend_sample blend_sample;
		s_248000 *local_2 = DATUM(g_51ec84, s_248000, local_1);
		s_effect_particle_system_definition *local_3 = arg_2->function_1751d0();
		local_2->field_04 = arg_1->field_4;
		arg_1->field_4 = local_1;
		local_2->field_02 &= 0xe004;
		local_2->field_02 |= 4;
		local_2->field_02_13 = random_index(&g_4e7408->seed, 5);
		local_2->field_08 = 0.f;
		t_random_248076 last_sample;
		function_248076(&g_4e7408->seed, last_sample);
		local_2->field_14 = (word)real_truncate(last_sample * 65535.f);
		function_248076(&g_4e7408->seed, last_sample);
		local_2->field_16 = (word)real_truncate(last_sample * 65535.f);
		function_248076(&g_4e7408->seed, last_sample);
		local_2->field_18 = (word)real_truncate(last_sample * 65535.f);
		function_248076(&g_4e7408->seed, last_sample);
		local_2->field_1a = (word)real_truncate(last_sample * 65535.f);
		blend_sample.age = arg_2->unknown04;
		local_2->field_10 = blend_sample.age;
		if (local_2 != arg_0->field_50)
		{
			arg_0->field_50 = local_2;
			arg_0->field_44 &= ~0xf80f;
		}
		function_173ba0(~arg_0->field_44 & 0xf80f, arg_0->field_48, arg_0->field_4c, arg_0->field_50, arg_0->field_00);
		arg_0->field_44 |= 0xf80f;
		function_249170(arg_0->field_00, (s_particle_spawn_state *)local_2, arg_3, arg_2);
		local_2->field_1c.x = arg_7 * local_2->field_1c.x;
		local_2->field_1c.y = arg_7 * local_2->field_1c.y;
		local_2->field_1c.z = arg_7 * local_2->field_1c.z;
		local_2->field_08 += arg_5 * arg_6 * local_2->field_0c;
		short const u0c = local_3->unknown0c;
		short const &u0c_ref = u0c;
		if (u0c_ref == 0)
		{
			vector3f const *velocity;
			if (local_0 != NONE)
			{
				s_effect_datum const *vel_eff = DATUM(g_4ea93c, s_effect_datum, arg_2->effect_index);
				s_effect_datum const *const &vel_ref = vel_eff;
				velocity = &vel_ref->velocity;
			}
			else
				velocity = g_4687a4;
			real remaining = 1.f - arg_5;
			blend_sample.blend.x = arg_1->field_34.x * arg_5;
			blend_sample.blend.x += arg_1->field_40.x * remaining;
			blend_sample.blend.y = arg_1->field_40.y * remaining;
			blend_sample.blend.y += arg_1->field_34.y * arg_5;
			blend_sample.blend.z = arg_1->field_40.z * remaining;
			blend_sample.blend.z += arg_1->field_34.z * arg_5;
			function_143070(&arg_1->field_10, (vector3f *)&local_2->field_1c, (vector3f *)&local_2->field_1c);
			local_2->field_1c.x = blend_sample.blend.x + local_2->field_1c.x;
			local_2->field_1c.y = blend_sample.blend.y + local_2->field_1c.y;
			local_2->field_1c.z = blend_sample.blend.z + local_2->field_1c.z;
			function_143070(&arg_1->field_10, &local_2->field_28, &local_2->field_28);
			if (*(long *)((byte const *)arg_3 + 0x78) == 8)
			{
				point3f probe_point = local_2->field_1c;
				vector3f probe_dir;
				s_probe_hit_247950 collision;
				vector3f_assign(&probe_dir, 0.f, 0.f, -1.f);
				collision.unknown24 = NONE;
				probe_point.z += 1.f;
				if (function_1697c0(0x800005, &probe_point, &probe_dir, NONE, NONE, (s_collision_result_1697c0 *)&collision))
				{
					vector3f const *local_10 = &collision.normal;
					vector3f_add_scaled((vector3f const *)&collision.point, local_10, 0.005f, (vector3f *)&local_2->field_1c);
					local_2->field_02 |= 0xa;
					local_2->field_28 = *local_10;
				}
				else
					local_2->field_02 |= 1;
			}
			if (TEST_FIELD_BIT(local_3->flag4))
			{
				local_2->field_28.i += velocity->i;
				local_2->field_28.j = velocity->j + local_2->field_28.j;
				local_2->field_28.k = velocity->k + local_2->field_28.k;
			}
		}
		else
		{
			real local_11 = (1.f - arg_5) * arg_6;
			local_2->field_1c.x = local_2->field_28.i * local_11 + local_2->field_1c.x;
			local_2->field_1c.y = local_2->field_28.j * local_11 + local_2->field_1c.y;
			local_2->field_1c.z = local_2->field_28.k * local_11 + local_2->field_1c.z;
		}
		local_2->field_3c = arg_4;
		++arg_1->field_2;
		c_247951 *local_12 = (c_247951 *)function_137bd0(local_3->tag_index);
		{
			s_placement placement;
			placement.value24 = NONE;
			for (long local_13 = 0; local_13 < local_12->function_247958(); ++local_13)
			{
				long tag_index = local_3->tag_index;
				long effect_index = arg_2->effect_index;
				long local_14 = function_173fd0(local_12->function_247959((word)local_13), effect_index, tag_index, local_13, NONE);
				long system_tag_index = local_3->tag_index;
				c_type_4e7709 *tag_obj = 0;
				byte const *group_bytes = (byte const *)&g_4e3b44[(short)system_tag_index];
				byte const *const &tag_ref = group_bytes;
				switch (*(dword const *)tag_ref)
				{
				case 'prt3': tag_obj = (c_type_4e7709 *)&g_479868; break;
				case 'PRTM': tag_obj = (c_type_4e7709 *)&g_479874; break;
				}
				if (tag_obj) tag_obj->initialize(system_tag_index);
				local_12 = (c_247951 *)tag_obj;
				if (local_14 != NONE)
				{
					s_particle_system_datum *local_15 = DATUM(g_510c74, s_particle_system_datum, local_14);
					particle_system_link(DATUM(g_510c74, s_particle_system_datum, local_14), &arg_2->first_child_index, &arg_2->last_child_index);
					local_15->parent = arg_2;
					local_15->unknown4c = local_1;
					real local_16 = local_2->field_0c > 0.f ? 1.f / local_2->field_0c : 0.f;
					local_15->flag0 = true;
					local_15->unknown04 = 0.f;
					if (local_16 > 0.f) local_15->unknown08 = 1.f / local_16;
					else local_15->unknown08 = 1.f;
				}
			}
			if (local_12->function_247957() != NONE)
			{
				placement_set(&placement, &local_2->field_1c, &local_2->field_28, g_4687b0, 0);
				local_3 = arg_2->function_1751d0();
				long local_19 = local_3->tag_index;
				long local_20 = local_12->function_247957();
				dword local_21 = local_12->function_247956();
				function_246e60((s_object_246eb0 const *)local_2, local_19, local_21, local_20, (s_particle_impact const *)&placement);
			}
		}
	}
}
