// @flags /O2 /Gr /arch:SSE
#include "ai_object_iterators.h"
#include "globals.h"
#include "scenario_flocks.h"
#include <math.h>

struct s_flock_spawn_state
{
	short field_0;
	short definition_index;
	byte field_4[0xc];
	short active_source_mask;
	byte field_12[0x16];
};

struct s_flock_spawn_point
{
	point3f position;
	real yaw;
	byte field_10[4];
	real axis_spread;
	real weight;
};

struct s_flock_spawn_definition
{
	byte field_0[0xc];
	long source_count;
	s_flock_spawn_point *sources;
	long destination_count;
	byte field_18[8];
	real minimum_scale;
	real maximum_scale;
	byte field_28[4];
	long creature_definition_index;
	byte field_30[0x54];
};

struct s_scenario_flock_spawn_view
{
	byte field_0[0x350];
	long field_350;
	s_flock_spawn_definition *flocks;
};

struct s_flock_object_placement
{
	byte field_0[0x1c];
	point3f position;
	vector3f forward;
	byte field_34[0x24];
	real scale;
	byte field_5c[0x58];
	word controller_type;
	word controller_size;
	byte field_b8[0xc];
};

struct s_ai_wander_state
{
	short duration;
	short elapsed;
	vector3f current;
	vector3f previous;
};

struct s_flock_member_initial_state
{
	long flock_index;
	short destination_index;
	byte field_6[6];
	bool is_pending_deletion;
	bool is_moving;
	bool can_steer;
	byte field_f;
	short inactive_ticks;
	short field_12;
	long field_14;
	s_ai_wander_state wander_state;
};

struct s_effect_owner;
extern s_record_pool *g_ai_flock_pool;
void object_placement_set_defaults(void *arg_0, long arg_1, long arg_2, s_effect_owner const *arg_3);
long __stdcall object_new_from_placement(void *arg_0);
void __stdcall object_request_deletion(long arg_0);
bool flock_add_member(long arg_0, long arg_1);

__forceinline void vector3f_rotate_in_place(real arg_0, vector3f const *arg_1, vector3f *arg_2)
{
	real local_0 = (real)sin(arg_0);
	real local_1 = (real)cos(arg_0);
	real vector_i = arg_2->i;
	real vector_j = arg_2->j;
	real vector_k = arg_2->k;
	real one_minus_cosine = 1.0f - local_1;
	real local_2 = dot3f(arg_1, arg_2) * one_minus_cosine;
	real local_3 = arg_1->k * vector_j - vector_k * arg_1->j;
	real local_4 = vector_k * arg_1->i - arg_1->k * vector_i;
	real local_5 = vector_i * arg_1->j - arg_1->i * vector_j;
	real cosine_term_i = vector_i * local_1;
	real axis_term_i = arg_1->i * local_2;
	real cross_term_i = local_3 * local_0;
	real projected_term_i = cosine_term_i + axis_term_i;
	arg_2->i = projected_term_i - cross_term_i;
	real cosine_term_j = vector_j * local_1;
	real axis_term_j = arg_1->j * local_2;
	real cross_term_j = local_4 * local_0;
	real projected_term_j = cosine_term_j + axis_term_j;
	arg_2->j = projected_term_j - cross_term_j;
	real cosine_term_k = vector_k * local_1;
	real axis_term_k = arg_1->k * local_2;
	real cross_term_k = local_5 * local_0;
	real projected_term_k = cosine_term_k + axis_term_k;
	arg_2->k = projected_term_k - cross_term_k;
}

// Chooses a weighted active source, spawns a member nearby and assigns a random destination if available.
// @retail 0x293130
long __stdcall flock_spawn_member(long arg_0)
{
	s_flock_object_placement local_13;
	long flock_absolute_index = arg_0 & 0xffff;
	s_flock_spawn_state *local_2 = &((s_flock_spawn_state *)g_ai_flock_pool->data)[flock_absolute_index];
	s_scenario_flock_spawn_view *definition = (s_scenario_flock_spawn_view *)g_scenario;
	short source_index = local_2->definition_index;
	s_flock_spawn_definition *local_3 = &definition->flocks[source_index];
	long local_0 = NONE;
	if (local_3->creature_definition_index != NONE && local_3->source_count > 0 && local_2->active_source_mask > 0)
	{
		real local_5 = 0.0f;
		real total_weight = 0.0f;
		short local_6 = 0;
		short local_7;
		short local_17;
		short local_8 = NONE;
		for (local_7 = 0; local_7 < local_3->source_count; local_7++)
		{
			if (local_2->active_source_mask & (1 << local_7))
			{
				s_flock_spawn_point *entry = &local_3->sources[local_7];
				total_weight += entry->weight;
				local_6++;
			}
		}
		if (total_weight > 0.0f)
		{
			real random_fraction = _random(&g_random_seeds->deterministic_seed, NULL, 0) * (1.0f / 65535.0f);
			real selection_weight = total_weight * random_fraction;
			for (local_7 = 0; local_7 < local_3->source_count; local_7++)
			{
				if (local_2->active_source_mask & (1 << local_7))
				{
					s_flock_spawn_point *entry = &local_3->sources[local_7];
					local_5 += entry->weight;
					if (local_5 >= selection_weight)
					{
						local_8 = local_7;
						break;
					}
				}
			}
		}
		else if (local_6 > 0)
		{
			short local_9 = random_index(&g_random_seeds->deterministic_seed, local_6);
			short local_10 = 0;
			for (local_17 = 0; local_17 < local_3->source_count; local_17++)
			{
				if (local_2->active_source_mask & (1 << local_17))
				{
					if (local_9 == local_10)
					{
						local_8 = local_17;
						break;
					}
					local_10++;
				}
			}
		}
		if (local_8 != NONE)
		{
			s_flock_spawn_point *local_11 = &local_3->sources[local_8];
			long tag_absolute_index = local_3->creature_definition_index & 0xffff;
			byte *tag = g_tag_instances[tag_absolute_index].bytes;
			dword tag_flags = *(dword *)(tag + 0xd4);
			bool local_12 = !((tag_flags >> 4) & 1);
			object_placement_set_defaults(&local_13, local_3->creature_definition_index, NONE, NULL);
			local_13.controller_type = 1;
			local_13.controller_size = 0x34;
			if (local_3->minimum_scale > 0.0f && local_3->maximum_scale > 0.0f)
			{
				real scale = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, local_3->minimum_scale, local_3->maximum_scale);
				local_13.scale = scale;
			}
			local_13.position.x = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, -local_11->axis_spread, local_11->axis_spread) + local_11->position.x;
			local_13.position.y = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, -local_11->axis_spread, local_11->axis_spread) + local_11->position.y;
			if (local_12)
				local_13.position.z = local_11->position.z;
			else
				local_13.position.z = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, -local_11->axis_spread, local_11->axis_spread) + local_11->position.z;
			real local_18 = local_11->yaw;
			local_13.forward = *g_real_math_forward3d;
			vector3f_rotate_in_place(local_18, g_real_math_up3d, &local_13.forward);
			local_0 = object_new_from_placement(&local_13);
			if (local_0 != NONE)
			{
				long object_absolute_index = local_0 & 0xffff;
				s_flock_object_header *header = &((s_flock_object_header *)g_object_headers->data)[object_absolute_index];
				s_flock_object *object = header->object;
				s_flock_member_initial_state *local_15 = (s_flock_member_initial_state *)flock_object_get_member(object);
				if (local_15)
				{
					local_15->flock_index = NONE;
					local_15->destination_index = NONE;
					local_15->field_12 = NONE;
					local_15->field_14 = NONE;
					local_15->is_pending_deletion = false;
					local_15->is_moving = false;
					local_15->can_steer = true;
					local_15->inactive_ticks = 0;
					s_ai_wander_state *state = &local_15->wander_state;
					state->duration = NONE;
					state->elapsed = 0;
					state->previous = *(vector3f *)g_real_math_origin3d;
					flock_add_member(arg_0, local_0);
					if (local_3->destination_count > 0)
					{
						short drawn_index = random_index(&g_random_seeds->deterministic_seed, (short)local_3->destination_count);
						local_15->destination_index = drawn_index;
					}
				}
				else
				{
					object_request_deletion(local_0);
					local_0 = NONE;
				}
			}
		}
	}
	return local_0;
}
