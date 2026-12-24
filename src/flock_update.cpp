// @flags /O2 /Ob1 /Gr /arch:SSE
#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "real_math_types.h"
#include "actor_shared_records.h"

struct s_flock_update_state
{
	short field_0;
	short definition_index;
	long first_member_index;
	short member_count;
	short spawn_delay_ticks;
	bool has_activity;
	byte field_d;
	bool can_spawn;
	byte field_f;
	short active_spawn_mask;
	word field_12;
	point3f field_14;
	real field_20;
	short field_24;
	byte field_26[2];
};

struct s_flock_population_definition
{
	short level_section_index;
	byte field_2[0x1a];
	real spawn_rate;
	byte field_20[0x12];
	short maximum_member_count;
	byte field_34[0x50];
};

struct s_scenario_flock_update_view
{
	byte field_0[0x350];
	long flock_count;
	s_flock_population_definition *flocks;
};

struct s_flock_member_object_view
{
	byte field_0[0x134];
	long controller_type;
	byte field_138[2];
	short flock_member_offset;
};

struct s_flock_member_activity
{
	long field_0;
	long field_4;
	long field_8;
	bool is_pending_deletion;
	byte field_d;
	bool can_steer;
	byte field_f;
	short inactive_ticks;
};

struct s_flock_member_iterator
{
	long next_object_index;
	long object_index;
};

struct s_flock_object;
extern s_record_pool *g_ai_flock_pool;
bool flock_update_activity(long arg_0);
long __stdcall flock_spawn_member(long arg_0);
void flock_update_nearby_players(long arg_0);
s_flock_object *flock_member_iterator_next(s_flock_member_iterator *arg_0);
void flock_member_update_steering(long arg_0, long arg_1);
void __stdcall object_request_deletion(long arg_0);

__forceinline short flock_random_spawn_delay(short arg_0, short arg_1)
{
	dword local_0 = g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f;
	g_random_seeds->deterministic_seed = local_0;
	return arg_0 + (short)(((g_random_seeds->deterministic_seed >> 16) * (arg_1 - arg_0)) >> 16);
}

// Updates activity, spawns members up to the limit, steers active members and removes expired ones.
// @retail 0x293b30
void flock_update(long arg_0)
{
	s_flock_update_state *local_0 = &((s_flock_update_state *)g_ai_flock_pool->data)[arg_0 & 0xffff];
	s_scenario_flock_update_view *local_1 = (s_scenario_flock_update_view *)g_scenario;
	if (local_0->definition_index >= 0 && local_0->definition_index < local_1->flock_count)
	{
		s_flock_population_definition *local_2 = &local_1->flocks[local_0->definition_index];
		if (local_2->level_section_index == g_scenario_loaded_structure)
		{
			if (flock_update_activity(arg_0))
			{
				if (local_0->spawn_delay_ticks > 0)
					local_0->spawn_delay_ticks--;
				if (local_0->active_spawn_mask > 0 && local_0->member_count < local_2->maximum_member_count &&
					local_0->spawn_delay_ticks <= 0 && local_0->can_spawn)
				{
					real local_3 = 1.0f;
					if (local_2->spawn_rate > 0.0f)
						local_3 = local_2->spawn_rate;
					if (flock_spawn_member(arg_0) != NONE)
					{
						long local_4 = game_time_seconds_to_ticks(1.0f / local_3);
						short local_5 = (short)((3 * local_4) / 2);
						local_0->spawn_delay_ticks = flock_random_spawn_delay((short)local_4, local_5);
					}
				}
			}
			if (local_0->member_count > 0)
			{
				flock_update_nearby_players(arg_0);
				s_flock_member_iterator local_6;
				local_6.next_object_index = ((s_flock_update_state *)g_ai_flock_pool->data)[arg_0 & 0xffff].first_member_index;
				local_6.object_index = NONE;
				s_flock_member_object_view *local_7;
				while ((local_7 = (s_flock_member_object_view *)flock_member_iterator_next(&local_6)) != NULL)
				{
					s_flock_member_activity *local_8 = local_7->controller_type == 1 ?
						(s_flock_member_activity *)((byte *)local_7 + local_7->flock_member_offset) : NULL;
					if (local_8)
					{
						if (local_8->is_pending_deletion)
							object_request_deletion(local_6.object_index);
						else if (local_8->can_steer)
						{
							flock_member_update_steering(arg_0, local_6.object_index);
							local_8->inactive_ticks = 0;
						}
						else
						{
							local_8->inactive_ticks++;
							if (local_8->inactive_ticks > real_to_long((real)g_game_time_globals->ticks_per_second * 3.0f))
								local_8->is_pending_deletion = true;
						}
					}
				}
			}
		}
		else
			local_0->has_activity = false;
	}
}
