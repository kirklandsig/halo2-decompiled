// @flags /O2 /Ob1 /Gr /arch:SSE
/* Spawns and steers the members of one flock. Reaching a destination or staying inactive too long
   marks a member for deletion on the next update. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "real_math_types.h"
#include "scenario_flocks.h"
#include "layout_checks.h"
#include "flock_update.h"
#include "ai.h"
#include "flock_spawning.h"
#include "flock_steering.h"
#include "object_deletion.h"
#include "game_time_conversion.h"

/* Creature controller types: 0 is a swarm, 1 is a flock. */
enum e_creature_controller_type
{
	_creature_controller_flock = 1
};

#define k_random_seed_multiplier 0x19660d
#define k_random_seed_increment 0x3c6ef35f
#define k_default_spawn_rate 1.0f
#define k_maximum_inactive_seconds 3.0f

/* A flock. active_spawn_mask has a bit for each spawn point that lies in an active cluster. */
struct s_flock_update_state
{
	short salt;
	short definition_index;
	long first_member_index;
	short member_count;
	short spawn_delay_ticks;
	bool has_activity;
	byte unknown0d;
	bool can_spawn;
	byte unknown0f;
	short active_spawn_mask;
	word nearby_player_mask;
	point3f disturbance_position;
	real disturbance_scale;
	short disturbance_ticks;
	byte unknown26[2];
};

/* The scenario gives spawn_rate in members per second. */
struct s_flock_population_definition
{
	short level_section_index;
	byte unknown02[0x1a];
	real spawn_rate;
	byte unknown20[0x12];
	short maximum_member_count;
	byte unknown34[0x50];
};

CHECK_SIZE(s_flock_update_state, 0x28);
CHECK_SIZE(s_flock_population_definition, 0x84);

struct s_scenario_flock_update_view
{
	byte unknown00[0x350];
	long flock_count;
	s_flock_population_definition *flocks;
};

/* The flock data of a member. can_steer is set while its object is active. */
struct s_flock_member_activity
{
	long flock_index;
	short destination_index;
	byte unknown06[2];
	long next_object_index;
	bool is_pending_deletion;
	bool is_moving;
	bool can_steer;
	byte unknown0f;
	short inactive_ticks;
};

bool flock_update_activity(long flock_index);
void flock_update_nearby_players(long flock_index);
s_flock_object *flock_member_iterator_next(s_flock_member_iterator *iterator);

// Draw a delay in ticks from the deterministic seed. The upper bound is exclusive when the bounds
// differ. Equal bounds give a fixed delay and still advance the seed.
__forceinline short flock_random_spawn_delay(short minimum, short maximum)
{
	dword next_seed = g_random_seeds->deterministic_seed * k_random_seed_multiplier + k_random_seed_increment;
	g_random_seeds->deterministic_seed = next_seed;
	return minimum + (short)(((g_random_seeds->deterministic_seed >> k_random_result_shift) *
		(maximum - minimum)) >> k_random_result_shift);
}

// Active flocks in the loaded BSP can spawn below the population limit.
// Members get steering updates while active. More than three seconds of inactivity marks a member
// for deletion on the next update.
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
			// Refresh each member's can_steer flag and, if spawning is enabled, the active spawn mask.
			// Only active flocks count down to their next spawn.
			if (flock_update_activity(flock_index))
			{
				if (flock->spawn_delay_ticks > 0)
					flock->spawn_delay_ticks--;
				if (flock->active_spawn_mask > 0 && flock->member_count < definition->maximum_member_count &&
					flock->spawn_delay_ticks <= 0 && flock->can_spawn)
				{
					real members_per_second = k_default_spawn_rate;
					if (definition->spawn_rate > 0.0f)
						members_per_second = definition->spawn_rate;
					if (flock_spawn_member(flock_index) != NONE)
					{
						// Round the base interval to ticks before adding up to half an interval of delay.
						// At zero or one tick the two bounds coincide.
						long minimum_delay = game_time_seconds_to_ticks(1.0f / members_per_second);
						short maximum_delay = (short)((3 * minimum_delay) / 2);
						flock->spawn_delay_ticks = flock_random_spawn_delay((short)minimum_delay, maximum_delay);
					}
				}
			}

			// Inactive flocks still need to age out their members.
			if (flock->member_count > 0)
			{
				flock_update_nearby_players(flock_index);
				s_flock_member_iterator member_iterator;
				// Repeat the pool lookup to match the original's code.
				member_iterator.next_object_index =
					((s_flock_update_state *)g_ai_flock_pool->data)[flock_index & 0xffff].first_member_index;
				member_iterator.object_index = NONE;
				s_flock_object *member_object;
				while ((member_object = flock_member_iterator_next(&member_iterator)) != NULL)
				{
					// Keep the conditional lookup here to match the original's code.
					s_flock_member_activity *member = member_object->controller_type == _creature_controller_flock ?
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
							if (member->inactive_ticks > real_to_long(
								(real)g_game_time_globals->ticks_per_second * k_maximum_inactive_seconds))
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
