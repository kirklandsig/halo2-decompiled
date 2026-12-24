// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "globals.h"
#include <string.h>

struct s_fog_cluster_distance
{
	long cluster_index;
	real distance;
	long source_kind;
	long source_index;
	real source_weight;
	long previous_index;
};

struct s_fog_entry_ramp_link;
struct s_fog_entry
{
	byte field_0[0xd8];
	long field_d8;
	s_fog_entry_ramp_link *field_dc;
	byte field_e0[0x14];
};
struct s_scenario_fog_entries_view
{
	byte field_0[0x340];
	long fog_entry_count;
	s_fog_entry *fog_entries;
};
struct s_palette_owner;
struct s_fog_accumulator
{
	color3f color;
	real intensity;
	real distance;
	real height;
	real weight;
	real remaining;
};
struct s_screen_gamma_accumulator
{
	color3f weighted_bloom;
	real weighted_gamma;
	real total_weight;
	real remaining_weight;
};
struct s_weighted_accumulator
{
	real a[3];
	real b[3];
	real c[4];
	real weight;
	real remainder;
};
struct s_fog_cluster_blend_result
{
	byte field_0[0x1c];
	real first_layer[6];
	real second_layer[6];
	real third_layer[4];
	byte field_5c[0x10];
	long sheets_tag_index;
	real sheet_settings[10];
	byte field_98[0x30];
	real plane_blend_settings[6];
	real bloom_and_gamma[4];
	long flags;
};

long scenario_fog_clusters_find(long cluster_index, point3f const *point, s_fog_cluster_distance *clusters);
long fog_clusters_apply_ramps(long arg_0, s_fog_cluster_distance *arg_1, s_fog_entry *arg_2);
long cluster_choose_fog_sky(s_palette_owner const *owner, long *palette_index);
void sky_get_fog_for_direction(long tag_index, vector3f const *view_direction, s_fog_accumulator *first, s_fog_accumulator *second, s_fog_accumulator *third);
void fog_accumulate_layer_settings(real const *a, real const *b, real c0, real c1, real c2, real c3, real t, s_weighted_accumulator *acc);

extern real const g_math_real_one;

real g_fog_default_blend_distance = g_math_real_one;

static __forceinline real fog_weight_pin(real arg_0)
{
	if (arg_0 < 0.0f) arg_0 = 0.0f;
	else if (arg_0 > 1.0f) arg_0 = 1.0f;
	return arg_0;
}

static __forceinline void fog_accumulator_add_values(s_fog_accumulator *arg_0, real const *arg_1, real arg_2, real arg_3, real arg_4, real arg_5)
{
	arg_5 = arg_5 < 0.0f ? 0.0f : (arg_5 > 1.0f ? 1.0f : arg_5);
	vector3f_add_scaled((vector3f const *)&arg_0->color, (vector3f const *)arg_1, arg_5, (vector3f *)&arg_0->color);
	arg_0->intensity += arg_2 * arg_5;
	arg_0->distance += arg_3 * arg_5;
	arg_0->height += arg_4 * arg_5;
	arg_0->weight += arg_5;
	arg_0->remaining *= 1.0f - arg_5;
}

static __forceinline void fog_accumulator_add_average(s_fog_accumulator *arg_0, s_fog_accumulator const *arg_1, real arg_2)
{
	arg_2 = arg_2 < 0.0f ? 0.0f : (arg_2 > 1.0f ? 1.0f : arg_2);
	real weight = arg_1->weight;
	if (weight > 0.0f)
	{
		real local_0 = arg_2 / weight;
		arg_0->color.red += arg_1->color.red * local_0;
		arg_0->color.green += arg_1->color.green * local_0;
		arg_0->color.blue += arg_1->color.blue * local_0;
		arg_0->intensity += arg_1->intensity * local_0;
		arg_0->distance += arg_1->distance * local_0;
		arg_0->height += arg_1->height * local_0;
	}
	arg_0->weight += arg_2;
	arg_0->remaining *= 1.0f - arg_2;
}

static __forceinline void screen_gamma_accumulator_add(s_screen_gamma_accumulator *arg_0, real r, real g, real b, real alpha, real arg_2)
{
	arg_2 = arg_2 < 0.0f ? 0.0f : (arg_2 > 1.0f ? 1.0f : arg_2);
	arg_0->weighted_gamma += (alpha == 0.0f ? 1.0f : alpha) * arg_2;
	arg_0->weighted_bloom.red += r * arg_2;
	arg_0->weighted_bloom.green += g * arg_2;
	arg_0->weighted_bloom.blue += b * arg_2;
	arg_0->total_weight += arg_2;
	arg_0->remaining_weight *= 1.0f - arg_2;
}

static inline s_fog_entry *entry_at_index(s_scenario_fog_entries_view *table, long index)
{
	s_fog_entry *entry = NULL;
	if (table && index >= 0 && index < table->fog_entry_count)
		entry = &table->fog_entries[index];
	return entry;
}

// Blends the fog of the clusters near a point by their distance into the fog state of a view.
// @retail 0x12efb0
void fog_state_blend_clusters(long arg_0, point3f const *arg_1, vector3f const *arg_2, s_fog_cluster_blend_result *arg_3)
{
	s_fog_cluster_distance local_0[512];
	s_fog_entry local_1[24];
	long local_2 = NONE;
	real local_3 = 0.0f;
	long local_4 = scenario_fog_clusters_find(arg_0, arg_1, local_0);
	fog_clusters_apply_ramps(local_4, local_0, local_1);
	s_fog_accumulator local_5;
	s_fog_accumulator local_6;
	s_fog_accumulator local_7;
	s_fog_accumulator local_8;
	s_screen_gamma_accumulator local_9;
	s_weighted_accumulator local_10;
	memset(&local_5, 0, sizeof(local_5));
	memset(&local_6, 0, sizeof(local_6));
	memset(&local_7, 0, sizeof(local_7));
	memset(&local_8, 0, sizeof(local_8));
	memset(&local_10, 0, sizeof(local_10));
	memset(&local_9, 0, sizeof(local_9));
	local_5.remaining = 1.0f;
	local_6.remaining = 1.0f;
	local_7.remaining = 1.0f;
	local_8.remaining = 1.0f;
	local_10.remainder = 1.0f;
	local_9.remaining_weight = 1.0f;
	for (long local_11 = 0; local_11 < local_4; local_11++)
	{
		s_fog_cluster_distance *local_12 = &local_0[local_11];
		byte *local_13 = *(byte **)((byte *)g_loaded_level_section + 0xa0) + local_12->cluster_index * 0xb0;
		long local_14 = NONE;
		long local_15 = cluster_choose_fog_sky((s_palette_owner const *)local_13, &local_14);
		bool local_16 = false;
		local_12->source_kind = 0;
		local_12->source_index = NONE;
		local_12->source_weight = 0.0f;
		if (*(signed char *)(local_13 + 0x6f) != NONE)
		{
			long slot_index = *(signed char *)(local_13 + 0x6f);
			s_fog_entry *local_18;
			if (local_12->previous_index != NONE)
				local_18 = &local_1[local_12->previous_index];
			else
				local_18 = entry_at_index((s_scenario_fog_entries_view *)g_scenario, slot_index);
			if (local_18)
			{
				real const *local_19 = (real const *)local_18;
				real local_20 = local_19[4] > 0.0f ? (local_19[4] < 10.0f ? local_19[4] : 10.0f) : g_fog_default_blend_distance;
				real local_21 = fog_weight_pin(1.0f - local_12->distance / local_20);
				if (local_12->cluster_index == arg_0)
					arg_3->flags = *(word *)((byte *)local_18 + 0xf0);
				if (local_21 > 0.0f)
				{
					fog_accumulator_add_values(&local_5, local_19 + 1, local_19[6], local_19[7], local_19[8], local_21);
					fog_accumulator_add_values(&local_6, local_19 + 9, local_19[13], local_19[14], local_19[15], local_21);
					fog_accumulator_add_values(&local_7, local_19 + 17, local_19[20], local_19[22], local_19[21], local_21);
					if (local_19[0x29] > 0.0f)
					{
						real const *local_22 = local_19 + 0x22;
						long tag = *(long *)((byte *)local_22 + 0x4c);
						if (tag != NONE && local_22[7] > 0.0f)
						{
							fog_accumulate_layer_settings(local_22, local_22 + 3, local_22[6], local_22[7], local_22[8], local_22[9], local_21, &local_10);
							if (local_12->cluster_index == arg_0 || local_21 > local_3)
							{
								local_2 = tag;
								local_3 = local_21;
							}
							local_16 = true;
						}
					}
					if (local_19[0x38] > 0.0f)
						screen_gamma_accumulator_add(&local_9, local_19[0x38], local_19[0x39], local_19[0x3a], local_19[0x3b], local_21);
					local_12->source_kind = 2;
					local_12->source_index = *(signed char *)(local_13 + 0x6f);
					local_12->source_weight = local_21;
				}
			}
			else
				goto local_30;
		}
		else if (local_15 != NONE)
		{
			byte *local_23 = g_tag_instances[local_15 & 0xffff].bytes;
			real local_24 = *(real *)(local_23 + 0x44) > 0.0f ? (*(real *)(local_23 + 0x44) < 10.0f ? *(real *)(local_23 + 0x44) : 10.0f) : g_fog_default_blend_distance;
			real raw_weight = 1.0f - local_12->distance / local_24;
			real local_25 = raw_weight < 0.0f ? 0.0f : (raw_weight > 1.0f ? 1.0f : raw_weight);
			if (local_25 > 0.0f)
			{
				s_fog_accumulator local_26, local_27, local_28;
				sky_get_fog_for_direction(local_15, arg_2, &local_26, &local_27, &local_28);
				fog_accumulator_add_average(&local_5, &local_26, local_25);
				fog_accumulator_add_average(&local_6, &local_27, local_25);
				fog_accumulator_add_average(&local_8, &local_28, local_25);
				local_7.weight += local_25;
				if (*(long *)(local_23 + 0x60) > 0)
				{
					real const *local_29 = *(real **)(local_23 + 0x64);
					long tag = *(long *)((byte *)local_29 + 0x4c);
					if (tag != NONE && local_29[7] > 0.0f)
					{
						fog_accumulate_layer_settings(local_29, local_29 + 3, local_29[6], local_29[7], local_29[8], local_29[9], local_25, &local_10);
						if (local_12->cluster_index == arg_0 || local_25 > local_3)
						{
							local_2 = tag;
							local_3 = local_25;
						}
						local_16 = true;
					}
				}
				if (*(real *)(local_23 + 0x68) > 0.0f)
					screen_gamma_accumulator_add(&local_9, *(real *)(local_23 + 0x68), *(real *)(local_23 + 0x6c), *(real *)(local_23 + 0x70), *(real *)(local_23 + 0x74), local_25);
				local_12->source_kind = 3;
				local_12->source_index = local_14;
				local_12->source_weight = local_25;
			}
		}
		else
		{
local_30:
			real local_31 = 1.0f - local_12->distance / g_fog_default_blend_distance;
			if (local_31 < 0.0f) local_31 = 0.0f;
			local_5.weight += local_31;
			local_6.weight += local_31;
			local_7.weight += local_31;
			local_8.weight += local_31;
			local_10.weight += local_31;
			local_12->source_kind = 1;
			local_12->source_index = NONE;
			local_12->source_weight = local_31;
		}
		if (!local_16)
		{
			real local_32 = 1.0f - local_12->distance / g_fog_default_blend_distance;
			if (local_32 < 0.0f) local_32 = 0.0f;
			local_10.weight += local_32;
		}
	}
	if (local_5.weight > 0.0f && local_5.intensity > 0.0f)
	{
		real inv = 1.0f / local_5.weight;
		arg_3->first_layer[0] = local_5.color.red * inv;
		arg_3->first_layer[1] = local_5.color.green * inv;
		arg_3->first_layer[2] = local_5.color.blue * inv;
		arg_3->first_layer[3] = local_5.intensity * inv;
		arg_3->first_layer[4] = local_5.distance * inv;
		arg_3->first_layer[5] = local_5.height * inv;
	}
	if (local_6.weight > 0.0f && local_6.intensity > 0.0f)
	{
		real inv = 1.0f / local_6.weight;
		arg_3->second_layer[0] = local_6.color.red * inv;
		arg_3->second_layer[1] = local_6.color.green * inv;
		arg_3->second_layer[2] = local_6.color.blue * inv;
		arg_3->second_layer[3] = local_6.intensity * inv;
		arg_3->second_layer[4] = local_6.distance * inv;
		arg_3->second_layer[5] = local_6.height * inv;
	}
	if (local_7.weight > 0.0f && local_7.intensity > 0.0f)
	{
		real inv = 1.0f / local_7.weight;
		arg_3->plane_blend_settings[0] = local_7.color.red * inv;
		arg_3->plane_blend_settings[1] = local_7.color.green * inv;
		arg_3->plane_blend_settings[2] = local_7.color.blue * inv;
		arg_3->plane_blend_settings[3] = local_7.intensity * inv;
		arg_3->plane_blend_settings[4] = local_7.distance * inv;
		arg_3->plane_blend_settings[5] = local_7.height * inv;
	}
	if (local_8.weight > 0.0f && local_8.intensity > 0.0f)
	{
		real local_33 = 1.0f / local_8.weight;
		arg_3->third_layer[0] = local_8.color.red * local_33;
		arg_3->third_layer[1] = local_8.color.green * local_33;
		arg_3->third_layer[2] = local_8.color.blue * local_33;
		arg_3->third_layer[3] = local_8.intensity * local_33;
	}
	if (local_2 != NONE && local_10.weight > 0.0f && local_10.c[1] > 0.0f)
	{
		arg_3->sheets_tag_index = local_2;
		real local_34 = 1.0f / local_10.weight;
		arg_3->sheet_settings[0] = local_10.a[0] * local_34;
		arg_3->sheet_settings[1] = local_10.a[1] * local_34;
		arg_3->sheet_settings[2] = local_10.a[2] * local_34;
		arg_3->sheet_settings[3] = local_10.b[0] * local_34;
		arg_3->sheet_settings[4] = local_10.b[1] * local_34;
		arg_3->sheet_settings[5] = local_10.b[2] * local_34;
		arg_3->sheet_settings[6] = local_10.c[0] * local_34;
		arg_3->sheet_settings[7] = local_10.c[1] * local_34;
		arg_3->sheet_settings[8] = local_10.c[2] * local_34;
		arg_3->sheet_settings[9] = local_10.c[3] * local_34;
	}
	if (local_9.total_weight > 0.0f)
	{
		real local_35 = 1.0f / local_9.total_weight;
		arg_3->bloom_and_gamma[0] = fog_weight_pin((1.0f - local_9.remaining_weight) * local_9.weighted_bloom.red * local_35);
		arg_3->bloom_and_gamma[1] = fog_weight_pin(local_9.weighted_bloom.green * local_35);
		arg_3->bloom_and_gamma[2] = fog_weight_pin(local_9.weighted_bloom.blue * local_35);
		arg_3->bloom_and_gamma[3] = local_9.weighted_gamma * local_35;
	}
}
