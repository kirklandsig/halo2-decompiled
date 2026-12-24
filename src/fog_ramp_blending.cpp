// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "scenario_ramps.h"
#include <string.h>

struct s_fog_cluster_distance
{
	long cluster_index;
	real distance;
	byte unknown08[0xc];
	long previous_index;
};

struct s_fog_entry_ramp_link
{
	byte field_0[0xc];
	short fog_entry_index;
	short interpolator_index;
};

struct s_fog_entry
{
	byte field_0[0xd8];
	long ramp_link_count;
	s_fog_entry_ramp_link *ramp_links;
	byte field_e0[0x14];
};

struct s_scenario_fog_entries_view
{
	byte field_0[0x340];
	long fog_entry_count;
	s_fog_entry *fog_entries;
	byte field_348[0x3c0 - 0x348];
	long interpolator_count;
};


/* the entry at index in the table, or NULL when the index is out of range */
static inline s_fog_entry *entry_at_index(s_scenario_fog_entries_view *table, long index)
{
	s_fog_entry *entry = NULL;
	if (index >= 0 && index < table->fog_entry_count)
		entry = &table->fog_entries[index];
	return entry;
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Blends the fog settings of each near cluster by its scenario ramps and returns how many were blended.
// @retail 0x12eb00
long fog_clusters_apply_ramps(long count, s_fog_cluster_distance *clusters, s_fog_entry *output)
{
	long local_1 = 0;
	long local_0[18][2] = {
		{4, 12}, {0x10, 4}, {0x18, 4}, {0x1c, 4}, {0x20, 4}, {0x24, 12},
		{0x34, 4}, {0x38, 4}, {0x3c, 4}, {0x44, 12}, {0x50, 4}, {0x54, 4},
		{0x58, 4}, {0x88, 24}, {0xa0, 4}, {0xa4, 4}, {0xa8, 4}, {0xac, 4}
	};
	if (g_scenario)
	{
		for (long i = 0; i < count; i++)
		{
			byte *local_3 = *(byte **)((byte *)g_loaded_level_section + 0xa0) + clusters[i].cluster_index * 0xb0;
			s_fog_entry *local_5 = NULL;
			if (*(signed char *)(local_3 + 0x6f) != NONE)
				local_5 = entry_at_index((s_scenario_fog_entries_view *)g_scenario, *(signed char *)(local_3 + 0x6f));
			if (local_5 && local_5->ramp_link_count > 0)
			{
				long local_9;
				real local_6 = 0.0f;
				real local_7 = 1.0f;
				real local_8[2];
				memset(local_8, 0, sizeof(local_8));
				for (local_9 = 0; local_9 < local_5->ramp_link_count; local_9++)
				{
					s_fog_entry_ramp_link *local_10 = &local_5->ramp_links[local_9];
					if (PIN(local_10->fog_entry_index, 0, ((s_scenario_fog_entries_view *)g_scenario)->fog_entry_count - 1) == local_10->fog_entry_index &&
						PIN(local_10->interpolator_index, 0, ((s_scenario_fog_entries_view *)g_scenario)->interpolator_count - 1) == local_10->interpolator_index)
					{
						real local_12 = scenario_ramp_evaluate_current(local_10->interpolator_index);
						local_12 = PIN(local_12, 0.0f, 1.0f);
						local_6 += local_12;
						local_8[local_9] = local_12;
						local_7 = local_7 * (1.0f - local_12);
					}
				}
				if (local_6 > 0.0f)
				{
					s_fog_entry local_13;
					memset(&local_13, 0, sizeof(local_13));
					real local_14 = 1.0f / local_6;
					for (local_9 = 0; local_9 < local_5->ramp_link_count; local_9++)
					{
						real weight = local_8[local_9];
						if (weight > 0.0f)
						{
							long local_16 = local_5->ramp_links[local_9].fog_entry_index;
							s_fog_entry *local_18 = entry_at_index((s_scenario_fog_entries_view *)g_scenario, local_16);
							for (long local_19 = 0; local_19 < 18; local_19++)
							{
								for (long local_20 = 0; local_20 < local_0[local_19][1]; local_20 += 4)
								{
									long local_21 = local_0[local_19][0] + local_20;
									*(real *)((byte *)&local_13 + local_21) += *(real *)((byte *)local_18 + local_21) * weight * local_14;
								}
							}
						}
					}
					clusters[i].previous_index = local_1;
					output[local_1] = *local_5;
					for (long local_22 = 0; local_22 < 18; local_22++)
					{
						for (long local_23 = 0; local_23 < local_0[local_22][1]; local_23 += 4)
						{
							long local_24 = local_0[local_22][0] + local_23;
							*(real *)((byte *)&output[local_1] + local_24) = *(real *)((byte *)&local_13 + local_24) * (1.0f - local_7) + *(real *)((byte *)local_5 + local_24) * local_7;
						}
					}
					local_1++;
				}
			}
		}
	}
	return local_1;
}
