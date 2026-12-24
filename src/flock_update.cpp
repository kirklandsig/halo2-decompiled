// @flags /O2 /Ob1 /Gr /arch:SSE
/* The update of one flock: it adds members over time, steers them and removes the ones that are done. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "real_math_types.h"
#include "actor_shared_records.h"

/* A flock. active_spawn_mask has a bit for each spawn point that lies in an active cluster. */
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

/* the flock's definition in the scenario; spawn_rate is in members per second */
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

/* The flock data of a member. can_steer is set while its object is active. */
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
bool flock_update_activity(long flock_index);
long __stdcall flock_spawn_member(long flock_datum_index);
void flock_update_nearby_players(long flock_index);
s_flock_object *flock_member_iterator_next(s_flock_member_iterator *iterator);
void flock_member_update_steering(long flock_index, long member_object_index);
void __stdcall object_request_deletion(long object_index);

// A random number of ticks from minimum up to, but not including, maximum. It advances the game's
// deterministic random seed.
__forceinline short flock_random_spawn_delay(short minimum, short maximum)
{
	dword next_seed = g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f;
	g_random_seeds->deterministic_seed = next_seed;
	return minimum + (short)(((g_random_seeds->deterministic_seed >> 16) * (maximum - minimum)) >> 16);
}

// Updates a flock of the loaded structure bsp. An active flock gets a new member from time to time until it
// has its maximum; the wait after each is 1 to 1.5 times the interval that spawn_rate gives (one second if
// none is set). Active members are steered. Those marked for deletion go, and a member that has been inactive
// for three seconds is marked.
// @retail 0x293b30
void flock_update(long flock_index)
{
	s_flock_update_state *flock = &((s_flock_update_state *)g_ai_flock_pool->data)[flock_index & 0xffff];
	s_scenario_flock_update_view *scenario = (s_scenario_flock_update_view *)g_scenario;
	if (flock->definition_index >= 0 && flock->definition_index < scenario->flock_count)
	{
		s_flock_population_definition *definition = &scenario->flocks[flock->definition_index];
		if (definition->level_section_index == g_scenario_loaded_structure)
		{
			if (flock_update_activity(flock_index))
			{
				if (flock->spawn_delay_ticks > 0)
					flock->spawn_delay_ticks--;
				if (flock->active_spawn_mask > 0 && flock->member_count < definition->maximum_member_count &&
					flock->spawn_delay_ticks <= 0 && flock->can_spawn)
				{
					real members_per_second = 1.0f;
					if (definition->spawn_rate > 0.0f)
						members_per_second = definition->spawn_rate;
					if (flock_spawn_member(flock_index) != NONE)
					{
						long minimum_delay = game_time_seconds_to_ticks(1.0f / members_per_second);
						short maximum_delay = (short)((3 * minimum_delay) / 2);
						flock->spawn_delay_ticks = flock_random_spawn_delay((short)minimum_delay, maximum_delay);
					}
				}
			}
			if (flock->member_count > 0)
			{
				flock_update_nearby_players(flock_index);
				s_flock_member_iterator member_iterator;
				member_iterator.next_object_index = ((s_flock_update_state *)g_ai_flock_pool->data)[flock_index & 0xffff].first_member_index;
				member_iterator.object_index = NONE;
				s_flock_member_object_view *member_object;
				while ((member_object = (s_flock_member_object_view *)flock_member_iterator_next(&member_iterator)) != NULL)
				{
					s_flock_member_activity *member = member_object->controller_type == 1 ?
						(s_flock_member_activity *)((byte *)member_object + member_object->flock_member_offset) : NULL;
					if (member)
					{
						if (member->is_pending_deletion)
							object_request_deletion(member_iterator.object_index);
						else if (member->can_steer)
						{
							flock_member_update_steering(flock_index, member_iterator.object_index);
							member->inactive_ticks = 0;
						}
						else
						{
							member->inactive_ticks++;
							if (member->inactive_ticks > real_to_long((real)g_game_time_globals->ticks_per_second * 3.0f))
								member->is_pending_deletion = true;
						}
					}
				}
			}
		}
		else
			flock->has_activity = false;
	}
}
